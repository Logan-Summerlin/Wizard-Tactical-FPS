// Tests of the UDP transports, engine/net/enet_transport.h and gns_transport.h, over real sockets on 127.0.0.1 with
// ephemeral ports and short timeouts.
#include <doctest.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "engine/core/time.h"
#include "engine/net/enet_transport.h"
#include "engine/net/fake_net.h"
#include "engine/net/gns_transport.h"
#include "net_test_util.h"

using namespace net_test;

namespace {

EnetTransportConfig enet_config(u32 timeout_ms = 2000) {
    EnetTransportConfig c;
    c.bind_address = NetAddress::localhost(0);
    c.timeout_ms = timeout_ms;
    c.timeout_min_ms = timeout_ms / 2;
    c.ping_interval_ms = 100;
    c.shutdown_linger_ms = 0;
    return c;
}

// The constructor argument of a transport bound to localhost.
template <typename T>
auto udp_config() {
    if constexpr (std::is_same_v<T, EnetTransport>) return enet_config();
    else return NetAddress::localhost(0);
}

// A transport and everything it received.
struct Node {
    Transport& transport;
    std::vector<Recorded> events;

    explicit Node(Transport& t) : transport(t) {}
    void pump() {
        for (const Recorded& r : drain(transport)) events.push_back(r);
        transport.flush();
    }
    size_t count(NetEventType type) const {
        return static_cast<size_t>(
            std::count_if(events.begin(), events.end(), [&](const Recorded& r) { return r.event.type == type; }));
    }
    bool connected() const { return count(NetEventType::Connected) > 0; }
    bool disconnected() const { return count(NetEventType::Disconnected) > 0; }
    std::vector<std::string> texts(NetChannel channel = NetChannel::Reliable, PeerId from = kInvalidPeerId) const {
        std::vector<std::string> out;
        for (const Recorded& r : events) {
            if (r.event.type != NetEventType::Received || r.event.channel != channel) continue;
            if (from == kInvalidPeerId || r.event.peer == from) out.push_back(r.text);
        }
        return out;
    }
};

// Pumps every node until `done` or the timeout (real time).
bool pump_until(const std::vector<Node*>& nodes, const std::function<bool()>& done, double timeout_seconds = 5.0) {
    const double deadline = time_seconds() + timeout_seconds;
    for (;;) {
        for (Node* n : nodes) n->pump();
        if (done()) return true;
        if (time_seconds() > deadline) return false;
        sleep_ms(1);
    }
}

NetAddress address_of(const Transport& server) { return NetAddress::localhost(server.local_address().port); }

template <typename T>
struct Client {
    T transport{udp_config<T>()};
    Node node{transport};
    PeerId to_server = 0;
};

}  // namespace

TEST_CASE_TEMPLATE("UDP: clients exchange reliable and unreliable messages", T, EnetTransport, GnsTransport) {
    const LogCapture quiet;
    T server(udp_config<T>());
    REQUIRE(server.listen(0, 8).ok());
    CHECK(server.local_address().is_ipv4());
    CHECK(server.local_address().ipv4 == 0x7F000001u);
    REQUIRE(server.local_address().port != 0);
    Node at_server(server);
    std::vector<std::unique_ptr<Client<T>>> clients;
    std::vector<PeerId> peers;  // at the server, by client
    std::vector<Node*> all{&at_server};
    for (size_t i = 0; i < 3; ++i) {
        clients.push_back(std::make_unique<Client<T>>());
        Client<T>& c = *clients.back();
        all.push_back(&c.node);
        REQUIRE(c.transport.connect(address_of(server), &c.to_server).ok());
        REQUIRE(
            pump_until(all, [&] { return at_server.count(NetEventType::Connected) == i + 1 && c.node.connected(); }));
        CHECK(c.node.events[0].event.peer == c.to_server);
        peers.push_back(at_server.events.back().event.peer);
    }
    CHECK(server.peers(nullptr, 0) == 3);

    // Interleaved: reliable messages all arrive in order, unreliable ones never after a newer one.
    std::vector<std::string> numbers;
    for (int n = 0; n < 50; ++n) {
        numbers.push_back(std::to_string(100 + n));
        for (const auto& c : clients) {
            REQUIRE(send_text(c->transport, c->to_server, NetChannel::Reliable, numbers.back()));
            REQUIRE(send_text(c->transport, c->to_server, NetChannel::Unreliable, numbers.back()));
        }
        if (n % 10 == 9) {
            for (Node* node : all) node->pump();
        }
    }
    REQUIRE(pump_until(all, [&] { return at_server.texts().size() == 150; }));
    for (const PeerId peer : peers) {
        CHECK(at_server.texts(NetChannel::Reliable, peer) == numbers);
        const std::vector<std::string> unreliable = at_server.texts(NetChannel::Unreliable, peer);
        CHECK(unreliable.size() >= 1);  // usually all of them on 127.0.0.1
        CHECK(std::is_sorted(unreliable.begin(), unreliable.end()));
    }
    // Server to client, with a message that needs many datagrams.
    std::string big(100 * 1024, '\0');
    for (size_t k = 0; k < big.size(); ++k) big[k] = static_cast<char>('a' + (k * 7) % 26);
    for (size_t i = 0; i < 3; ++i) {
        for (const std::string& text : {"first " + std::to_string(i), big, std::string("last")}) {
            REQUIRE(send_text(server, peers[i], NetChannel::Reliable, text));
        }
    }
    for (size_t i = 0; i < 3; ++i) {
        const Node& node = clients[i]->node;
        REQUIRE(pump_until(all, [&] { return node.texts().size() == 3; }));
        CHECK((node.texts() == std::vector<std::string>{"first " + std::to_string(i), big, "last"}));
        CHECK(clients[i]->transport.peers(nullptr, 0) == 1);
    }

    Client<T>& first = *clients[0];
    const std::string datagram(kNetMaxUnreliableSize, 'd');
    CHECK(send_text(first.transport, first.to_server, NetChannel::Unreliable, datagram));
    CHECK_FALSE(send_text(first.transport, first.to_server, NetChannel::Unreliable, datagram + "+"));
    CHECK_FALSE(send_text(first.transport, first.to_server, NetChannel::Reliable, ""));
    CHECK_FALSE(send_text(first.transport, first.to_server + 1, NetChannel::Reliable, "nobody"));
    NetPeerStats stats;
    REQUIRE(server.peer_stats(peers[1], &stats));
    CHECK(stats.packets_in >= 51);
    CHECK(stats.bytes_out > big.size());
    if (!server.encrypted()) CHECK(stats.mtu == kEnetDefaultMtu);
    NetAddress address;
    REQUIRE(server.peer_address(peers[1], &address));
    CHECK(address.ipv4 == 0x7F000001u);

    // A disconnect comes after the last data and carries its reason; the side that disconnects gets no event.
    REQUIRE(send_text(first.transport, first.to_server, NetChannel::Reliable, "goodbye"));
    first.transport.disconnect(first.to_server, kNetDisconnectUser + 3);
    CHECK_FALSE(first.transport.is_active());
    REQUIRE(pump_until(all, [&] { return at_server.disconnected(); }));
    CHECK(at_server.texts(NetChannel::Reliable, peers[0]).back() == "goodbye");
    CHECK(is_disconnect(at_server.events.back(), kNetDisconnectUser + 3));
    CHECK(at_server.events.back().event.peer == peers[0]);
    CHECK(server.peers(nullptr, 0) == 2);
    CHECK_FALSE(first.node.disconnected());
    server.shutdown();
    CHECK_FALSE(server.is_active());
    for (const auto& c : {clients[1].get(), clients[2].get()}) {
        REQUIRE(pump_until({&c->node}, [&] { return c->node.disconnected(); }));
        CHECK(is_disconnect(c->node.events.back(), kNetDisconnectShutdown));
    }
}

TEST_CASE_TEMPLATE("UDP: a client can reconnect right after disconnecting", T, EnetTransport, GnsTransport) {
    const LogCapture quiet;
    T server(udp_config<T>());
    REQUIRE(server.listen(0, 4).ok());
    Node at_server(server);
    Client<T> c;
    for (size_t round = 1; round <= 3; ++round) {
        REQUIRE(c.transport.connect(address_of(server), &c.to_server).ok());
        REQUIRE(pump_until({&at_server, &c.node}, [&] { return c.node.count(NetEventType::Connected) == round; }));
        REQUIRE(send_text(c.transport, c.to_server, NetChannel::Reliable, "round " + std::to_string(round)));
        c.transport.disconnect(c.to_server, kNetDisconnectClosed);
    }
    REQUIRE(pump_until({&at_server, &c.node}, [&] { return at_server.count(NetEventType::Disconnected) == 3; }));
    CHECK(at_server.count(NetEventType::Connected) == 3);
    CHECK(at_server.texts() == std::vector<std::string>{"round 1", "round 2", "round 3"});
}

TEST_CASE("enet: a client with another protocol id is refused") {
    const LogCapture quiet;
    EnetTransport server(enet_config());
    REQUIRE(server.listen(0, 4).ok());
    EnetTransportConfig other = enet_config();
    other.protocol_id = kEnetDefaultProtocolId + 1;
    EnetTransport client(other);
    REQUIRE(client.connect(address_of(server)).ok());
    Node s(server), c(client);
    REQUIRE(pump_until({&s, &c}, [&] { return c.disconnected(); }));
    CHECK_FALSE(c.connected());
    CHECK(is_disconnect(c.events.back(), kNetDisconnectProtocolMismatch));
    CHECK_FALSE(s.connected());
    CHECK(server.peers(nullptr, 0) == 0);
    CHECK_FALSE(client.is_active());
}

TEST_CASE("enet: a silent peer times out on both ends; nobody listening times out") {
    const LogCapture quiet;
    EnetTransport server(enet_config(600)), client(enet_config(600)), lonely(enet_config(600));
    REQUIRE(server.listen(0, 4).ok());
    REQUIRE(client.connect(address_of(server)).ok());
    Node s(server), c(client), l(lonely);
    REQUIRE(pump_until({&s, &c}, [&] { return c.connected(); }));
    const double frozen_at = time_seconds();  // the client stops running
    REQUIRE(pump_until({&s}, [&] { return s.disconnected(); }));
    CHECK(time_seconds() - frozen_at >= 0.25);
    CHECK(is_disconnect(s.events.back(), kNetDisconnectTimeout));
    REQUIRE(pump_until({&c}, [&] { return c.disconnected(); }));  // it wakes up and finds its server gone
    CHECK(is_disconnect(c.events.back(), kNetDisconnectTimeout));
    CHECK_FALSE(client.is_active());

    REQUIRE(lonely.connect(NetAddress::localhost(1)).ok());
    REQUIRE(pump_until({&l}, [&] { return l.disconnected(); }));
    CHECK(is_disconnect(l.events.back(), kNetDisconnectTimeout));
    CHECK_FALSE(l.connected());
}

TEST_CASE("enet: NetConnection handshake and acks over UDP with fake lag") {
    const LogCapture quiet;
    EnetTransport server_udp(enet_config()), client_udp(enet_config());
    REQUIRE(server_udp.listen(0, 4).ok());
    FakeNetConditions client_transport(client_udp, 5);
    FakeNetSettings fake;
    fake.lag_ms = 20.0f;
    client_transport.set_settings(fake);
    PeerId to_server = 0;
    REQUIRE(client_transport.connect(address_of(server_udp), &to_server).ok());
    NetConnection client, server;
    client.init_client(client_transport, to_server, {}, "udp player");
    int at_server = 0, at_client = 0;
    bool closed = false;
    const auto frame = [&] {  // 64 Hz or slower, with traffic both ways
        NetEvent ev;
        NetMessage m;
        while (server_udp.poll(&ev)) {
            if (ev.type == NetEventType::Connected) server.init_server(server_udp, ev.peer, ev.address, {});
            else if (server.process(ev, &m)) {
                if (m.type == NetMessageType::ClientHello) REQUIRE(server.accept(ev.peer, 64, "udp server"));
                at_server += m.type == NetMessageType::Unreliable ? 1 : 0;
                closed = closed || m.type == NetMessageType::Disconnected;
            }
        }
        server.update(&m);
        while (client_transport.poll(&ev)) {
            if (client.process(ev, &m)) at_client += m.type == NetMessageType::Unreliable ? 1 : 0;
        }
        client.update(&m);
        if (client.is_connected()) client.send_unreliable("cmd", 3);
        if (server.is_connected()) server.send_unreliable("snapshot", 8);
        client_transport.flush();
        server_udp.flush();
        sleep_ms(15);
    };
    for (const double end = time_seconds() + 5.0; time_seconds() < end && (at_server < 40 || at_client < 40);) frame();
    CHECK(at_server >= 40);
    CHECK(at_client >= 40);
    CHECK(client.welcome().server_info == "udp server");
    CHECK(server.hello().client_name == "udp player");
    CHECK(client.stats().acked_packets > 20);
    CHECK(client.stats().rtt_ms > 15.0f);  // no upper bound: a loaded machine can be arbitrarily slow
    client.disconnect(kNetDisconnectClosed, "done");
    for (const double end = time_seconds() + 5.0; time_seconds() < end && !closed;) frame();
    CHECK(closed);
    CHECK(std::string(server.disconnect_text()) == "done");
}

TEST_CASE("enet: address resolution and misuse") {
    const LogCapture quiet;
    const auto resolved = EnetTransport::resolve("127.0.0.1:1234"), named = EnetTransport::resolve("localhost", 99);
    REQUIRE(resolved.ok());
    CHECK(resolved.value() == NetAddress::localhost(1234));
    REQUIRE(named.ok());
    CHECK(named.value() == NetAddress::localhost(99));
    CHECK_FALSE(EnetTransport::resolve("host:notaport").ok());
    CHECK_FALSE(EnetTransport::resolve("").ok());

    EnetTransport t(enet_config());
    CHECK_FALSE(t.connect(NetAddress::loopback()).ok());
    CHECK_FALSE(t.connect(NetAddress::any(0)).ok());
    CHECK_FALSE(t.listen(0, 0).ok());
    REQUIRE(t.listen(0, 2).ok());
    CHECK_FALSE(t.listen(0, 2).ok());
    CHECK_FALSE(t.connect(address_of(t)).ok());
    char text[256];
    t.describe(text, sizeof(text));
    CHECK(std::string(text).starts_with("enet server 127.0.0.1:"));
    t.shutdown();
    CHECK_FALSE(t.is_active());
    CHECK(t.listen(0, 2).ok());  // reusable after a shutdown
}

TEST_CASE("enet: shutdown lingers so data sent just before it and the reason arrive") {
    const LogCapture quiet;
    EnetTransportConfig config = enet_config();
    config.shutdown_linger_ms = 1000;  // returns as soon as the client acknowledged
    EnetTransport server(config), client(enet_config());
    REQUIRE(server.listen(0, 2).ok());
    REQUIRE(client.connect(address_of(server)).ok());
    Node s(server), c(client);
    REQUIRE(pump_until({&s, &c}, [&] { return s.connected() && c.connected(); }));

    // The client runs on its own thread while the server shuts down; its events belong to that thread until join().
    std::atomic<bool> stop{false}, done{false};
    std::thread pumping([&] {
        while (!stop && !c.disconnected()) {
            c.pump();
            sleep_ms(1);
        }
        done = true;
    });
    const std::string words(3000, 'w');  // more than one datagram
    CHECK(send_text(server, s.events[0].event.peer, NetChannel::Reliable, "final"));
    CHECK(send_text(server, s.events[0].event.peer, NetChannel::Reliable, words));
    const double started = time_seconds();
    server.shutdown();
    CHECK(time_seconds() - started < 0.9);  // not the full linger
    for (const double end = time_seconds() + 3.0; time_seconds() < end && !done;) sleep_ms(1);
    stop = true;
    pumping.join();
    CHECK(c.texts() == std::vector<std::string>{"final", words});
    CHECK(is_disconnect(c.events.back(), kNetDisconnectShutdown));
}

TEST_CASE("gns: a full server refuses with its reason; a taken port and misuse are errors") {
    const LogCapture quiet;
    GnsTransport server(NetAddress::localhost(0)), second(NetAddress::localhost(0));
    REQUIRE(server.listen(0, 1).ok());
    CHECK_FALSE(server.listen(0, 1).ok());
    const NetAddress address = address_of(server);
    CHECK_FALSE(second.listen(address.port, 1).ok());
    CHECK_FALSE(second.is_active());

    Client<GnsTransport> first, late;
    Node s(server);
    REQUIRE(first.transport.connect(address, &first.to_server).ok());
    CHECK_FALSE(first.transport.connect(address).ok());  // one server per client transport
    REQUIRE(pump_until({&s, &first.node}, [&] { return first.node.connected(); }));
    REQUIRE(late.transport.connect(address, &late.to_server).ok());
    REQUIRE(pump_until({&s, &first.node, &late.node}, [&] { return late.node.disconnected(); }));
    CHECK_FALSE(late.node.connected());
    CHECK(is_disconnect(late.node.events.back(), kNetDisconnectServerFull));
    CHECK_FALSE(late.transport.is_active());
    CHECK(server.peers(nullptr, 0) == 1);
    CHECK(s.count(NetEventType::Connected) == 1);

    first.transport.disconnect(first.to_server, kNetDisconnectClosed);  // now there is room
    REQUIRE(pump_until({&s, &first.node}, [&] { return s.disconnected(); }));
    REQUIRE(late.transport.connect(address, &late.to_server).ok());
    REQUIRE(pump_until({&s, &late.node}, [&] { return late.node.connected(); }));
    CHECK(send_text(late.transport, late.to_server, NetChannel::Reliable, "x"));
}

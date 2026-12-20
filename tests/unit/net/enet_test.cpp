// Tests for engine/net/enet_transport.h over real UDP sockets on 127.0.0.1
// with ephemeral ports. Timeouts are shortened so the whole file runs in a
// few seconds.
#include <doctest.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "engine/core/time.h"
#include "engine/net/connection.h"
#include "engine/net/enet_transport.h"
#include "engine/net/fake_net.h"
#include "engine/net/gns_transport.h"
#include "net_test_util.h"

using namespace grim;
using namespace net_test;

namespace {

EnetTransportConfig test_config() {
    EnetTransportConfig c;
    c.bind_address = NetAddress::localhost(0);
    c.timeout_ms = 2000;
    c.timeout_min_ms = 1000;
    c.ping_interval_ms = 100;
    c.shutdown_linger_ms = 0;
    return c;
}

// The constructor argument of a UDP transport bound to localhost: ENet's test settings, or the
// bind address of a GnsTransport.
template <typename T>
auto udp_config() {
    if constexpr (std::is_same_v<T, EnetTransport>) return test_config();
    else return NetAddress::localhost(0);
}

struct Node {
    explicit Node(Transport& t) : transport(&t) {}
    void pump() {
        NetEvent ev;
        while (transport->poll(&ev)) events.push_back(record(ev, time_seconds()));
        transport->flush();
    }
    size_t count(NetEventType type) const { return count_type(events, type); }
    std::vector<Recorded> received_from(PeerId peer, NetChannel channel) const {
        std::vector<Recorded> out;
        for (const auto& e : events) {
            if (e.type == NetEventType::Received && e.peer == peer && e.channel == channel) out.push_back(e);
        }
        return out;
    }
    Transport* transport;
    std::vector<Recorded> events;
};

// Pumps every node until `done` or the timeout (real time).
bool pump_until(const std::vector<Node*>& nodes, const std::function<bool()>& done, double timeout_seconds) {
    const double deadline = time_seconds() + timeout_seconds;
    for (;;) {
        for (Node* n : nodes) n->pump();
        if (done()) return true;
        if (time_seconds() > deadline) return false;
        sleep_ms(1);
    }
}

}  // namespace

TEST_CASE_TEMPLATE("UDP: three clients exchange reliable and unreliable messages", T, EnetTransport, GnsTransport) {
    QuietLog quiet;
    auto config = [] { return udp_config<T>(); };
    T server(config());
    REQUIRE(server.listen(0, 8).ok());
    const NetAddress local = server.local_address();
    REQUIRE(local.is_ipv4());
    REQUIRE(local.port != 0);  // ephemeral port
    CHECK(local.ipv4 == 0x7F000001u);

    constexpr int kClients = 3;
    std::vector<std::unique_ptr<T>> clients;
    std::vector<std::unique_ptr<Node>> client_nodes;
    std::vector<PeerId> to_server(kClients);
    Node server_node(server);
    std::vector<Node*> all{&server_node};
    for (int i = 0; i < kClients; ++i) {
        clients.push_back(std::make_unique<T>(config()));
        REQUIRE(clients.back()->connect(NetAddress::localhost(local.port), &to_server[static_cast<size_t>(i)]).ok());
        client_nodes.push_back(std::make_unique<Node>(*clients.back()));
        all.push_back(client_nodes.back().get());
    }
    REQUIRE(pump_until(
        all,
        [&] {
            if (server_node.count(NetEventType::Connected) < kClients) return false;
            for (auto& n : client_nodes) {
                if (n->count(NetEventType::Connected) < 1) return false;
            }
            return true;
        },
        5.0));
    CHECK(server.peers(nullptr, 0) == kClients);
    for (int i = 0; i < kClients; ++i) {
        CHECK(client_nodes[static_cast<size_t>(i)]->events[0].peer == to_server[static_cast<size_t>(i)]);
        CHECK(clients[static_cast<size_t>(i)]->peers(nullptr, 0) == 1);
    }

    // Identify which server peer is which client.
    for (int i = 0; i < kClients; ++i) {
        REQUIRE(send_text(*clients[static_cast<size_t>(i)], to_server[static_cast<size_t>(i)], NetChannel::Reliable,
                          "hello " + std::to_string(i)));
    }
    std::map<int, PeerId> peer_of;
    REQUIRE(pump_until(
        all,
        [&] {
            for (const auto& e : server_node.events) {
                if (e.type == NetEventType::Received && e.text().rfind("hello ", 0) == 0) {
                    peer_of[std::stoi(e.text().substr(6))] = e.peer;
                }
            }
            return peer_of.size() == kClients;
        },
        3.0));

    // 50 reliable and 50 unreliable messages from every client, interleaved.
    constexpr int kMessages = 50;
    for (int n = 0; n < kMessages; ++n) {
        for (int i = 0; i < kClients; ++i) {
            T& c = *clients[static_cast<size_t>(i)];
            const PeerId s = to_server[static_cast<size_t>(i)];
            REQUIRE(send_text(c, s, NetChannel::Reliable, "r" + std::to_string(i) + "-" + std::to_string(n)));
            REQUIRE(send_text(c, s, NetChannel::Unreliable, "u" + std::to_string(i) + "-" + std::to_string(n)));
        }
        if (n % 10 == 9) {
            for (Node* node : all) node->pump();
        }
    }
    REQUIRE(pump_until(
        all,
        [&] {
            for (int i = 0; i < kClients; ++i) {
                if (server_node.received_from(peer_of[i], NetChannel::Reliable).size() < kMessages + 1) return false;
            }
            return true;
        },
        5.0));
    for (int i = 0; i < kClients; ++i) {
        const auto reliable = server_node.received_from(peer_of[i], NetChannel::Reliable);
        REQUIRE(reliable.size() == kMessages + 1);
        for (int n = 0; n < kMessages; ++n) {
            CHECK(reliable[static_cast<size_t>(n + 1)].text() == "r" + std::to_string(i) + "-" + std::to_string(n));
        }
        const auto unreliable = server_node.received_from(peer_of[i], NetChannel::Unreliable);
        CHECK(unreliable.size() >= 1);  // usually all of them on 127.0.0.1
        int previous = -1;
        for (const auto& u : unreliable) {
            const int n = std::stoi(u.text().substr(u.text().find('-') + 1));
            CHECK(n > previous);  // sequenced: never older than one already delivered
            previous = n;
        }
    }

    // Server -> clients, including a 100 KB message fragmented by ENet.
    std::string big(100 * 1024, '\0');
    for (size_t k = 0; k < big.size(); ++k) big[k] = static_cast<char>('a' + (k * 7) % 26);
    for (int i = 0; i < kClients; ++i) {
        for (int n = 0; n < 20; ++n)
            REQUIRE(send_text(server, peer_of[i], NetChannel::Reliable, "s" + std::to_string(n)));
        REQUIRE(send_text(server, peer_of[i], NetChannel::Reliable, big));
    }
    REQUIRE(pump_until(
        all,
        [&] {
            for (int i = 0; i < kClients; ++i) {
                const auto& n = *client_nodes[static_cast<size_t>(i)];
                if (n.received_from(to_server[static_cast<size_t>(i)], NetChannel::Reliable).size() < 21) return false;
            }
            return true;
        },
        5.0));
    for (int i = 0; i < kClients; ++i) {
        const auto got = client_nodes[static_cast<size_t>(i)]->received_from(to_server[static_cast<size_t>(i)],
                                                                             NetChannel::Reliable);
        REQUIRE(got.size() == 21);
        for (int n = 0; n < 20; ++n) CHECK(got[static_cast<size_t>(n)].text() == "s" + std::to_string(n));
        CHECK(got[20].text() == big);
    }

    // Limits.
    std::vector<u8> datagram(kNetMaxUnreliableSize, 0x5A);
    CHECK(clients[0]->send(to_server[0], NetChannel::Unreliable, datagram.data(), kNetMaxUnreliableSize));
    CHECK_FALSE(clients[0]->send(to_server[0], NetChannel::Unreliable, datagram.data(), kNetMaxUnreliableSize + 1));
    CHECK_FALSE(clients[0]->send(to_server[0], NetChannel::Reliable, datagram.data(), 0));

    NetPeerStats stats;
    REQUIRE(server.peer_stats(peer_of[1], &stats));
    CHECK(stats.packets_in >= kMessages + 1);
    CHECK(stats.bytes_out > big.size());
    if (!server.encrypted()) CHECK(stats.mtu == kEnetDefaultMtu);
    NetAddress address;
    REQUIRE(server.peer_address(peer_of[1], &address));
    CHECK(address.ipv4 == 0x7F000001u);

    // Graceful disconnect with an application reason.
    REQUIRE(send_text(*clients[0], to_server[0], NetChannel::Reliable, "goodbye"));
    clients[0]->disconnect(to_server[0], kNetDisconnectUser + 3);
    CHECK_FALSE(clients[0]->is_active());
    REQUIRE(pump_until(all, [&] { return server_node.count(NetEventType::Disconnected) >= 1; }, 3.0));
    const auto from0 = server_node.received_from(peer_of[0], NetChannel::Reliable);
    CHECK(from0.back().text() == "goodbye");
    for (const auto& e : server_node.events) {
        if (e.type == NetEventType::Disconnected) {
            CHECK(e.peer == peer_of[0]);
            CHECK(e.reason == kNetDisconnectUser + 3);
        }
    }
    CHECK(server.peers(nullptr, 0) == kClients - 1);
    CHECK(client_nodes[0]->count(NetEventType::Disconnected) == 0);  // no local event

    // Server shutdown: the remaining clients learn why.
    server.shutdown();
    CHECK_FALSE(server.is_active());
    std::vector<Node*> rest{client_nodes[1].get(), client_nodes[2].get()};
    REQUIRE(pump_until(
        rest,
        [&] {
            return client_nodes[1]->count(NetEventType::Disconnected) == 1 &&
                   client_nodes[2]->count(NetEventType::Disconnected) == 1;
        },
        3.0));
    for (int i = 1; i < kClients; ++i) {
        for (const auto& e : client_nodes[static_cast<size_t>(i)]->events) {
            if (e.type == NetEventType::Disconnected) CHECK(e.reason == kNetDisconnectShutdown);
        }
    }
}

TEST_CASE("enet: a client with another protocol id is refused") {
    QuietLog quiet;
    EnetTransport server(test_config());
    REQUIRE(server.listen(0, 4).ok());
    EnetTransportConfig other = test_config();
    other.protocol_id = kEnetDefaultProtocolId + 1;
    EnetTransport client(other);
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::localhost(server.local_address().port), &to_server).ok());
    Node s(server), c(client);
    REQUIRE(pump_until({&s, &c}, [&] { return c.count(NetEventType::Disconnected) == 1; }, 4.0));
    CHECK(c.count(NetEventType::Connected) == 0);
    CHECK(c.events.back().reason == kNetDisconnectProtocolMismatch);
    CHECK(c.events.back().peer == to_server);
    CHECK(s.count(NetEventType::Connected) == 0);
    CHECK(server.peers(nullptr, 0) == 0);
    CHECK_FALSE(client.is_active());
}

TEST_CASE("enet: a silent peer times out on both ends; nobody listening times out") {
    QuietLog quiet;
    EnetTransportConfig config = test_config();
    config.timeout_ms = 600;
    config.timeout_min_ms = 300;
    EnetTransport server(config);
    REQUIRE(server.listen(0, 4).ok());
    EnetTransport client(config);
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::localhost(server.local_address().port), &to_server).ok());
    Node s(server), c(client);
    REQUIRE(pump_until({&s, &c}, [&] { return c.count(NetEventType::Connected) == 1; }, 3.0));

    // The client freezes (stops servicing): the server drops it.
    const double frozen_at = time_seconds();
    REQUIRE(pump_until({&s}, [&] { return s.count(NetEventType::Disconnected) == 1; }, 4.0));
    const double detected = time_seconds() - frozen_at;
    CHECK(detected >= 0.25);
    CHECK(detected < 3.0);
    CHECK(s.events.back().reason == kNetDisconnectTimeout);

    // When the client wakes up, its server is gone: it times out too.
    REQUIRE(pump_until({&c}, [&] { return c.count(NetEventType::Disconnected) == 1; }, 4.0));
    CHECK(c.events.back().reason == kNetDisconnectTimeout);
    CHECK_FALSE(client.is_active());

    // Connecting to a port where nobody listens: Disconnected(timeout).
    EnetTransport lonely(config);
    PeerId nobody = 0;
    REQUIRE(lonely.connect(NetAddress::localhost(1), &nobody).ok());
    Node l(lonely);
    REQUIRE(pump_until({&l}, [&] { return l.count(NetEventType::Disconnected) == 1; }, 4.0));
    CHECK(l.events.back().reason == kNetDisconnectTimeout);
    CHECK(l.count(NetEventType::Connected) == 0);
}

TEST_CASE("enet: NetConnection handshake and acks over UDP with fake lag") {
    QuietLog quiet;
    EnetTransport server_udp(test_config());
    REQUIRE(server_udp.listen(0, 4).ok());
    EnetTransport client_udp(test_config());
    FakeNetConditions client_transport(client_udp, 5);
    FakeNetSettings fake;
    fake.lag_ms = 20.0f;
    client_transport.set_settings(fake);
    PeerId to_server = 0;
    REQUIRE(client_transport.connect(NetAddress::localhost(server_udp.local_address().port), &to_server).ok());

    NetConnection client, server;
    NetConnectionConfig config;
    config.protocol_version = 7;
    client.init_client(client_transport, to_server, config, "udp player");
    int server_unreliable = 0, client_unreliable = 0;
    bool welcomed = false;
    const double deadline = time_seconds() + 5.0;
    double next_tick = time_seconds();
    while (time_seconds() < deadline && (server_unreliable < 40 || client_unreliable < 40)) {
        NetEvent ev;
        NetMessage m;
        while (server_udp.poll(&ev)) {
            if (ev.type == NetEventType::Connected) {
                server.init_server(server_udp, ev.peer, ev.address, config);
            } else if (server.process(ev, &m)) {
                if (m.type == NetMessageType::ClientHello) REQUIRE(server.accept(ev.peer, 64, "udp server"));
                if (m.type == NetMessageType::Unreliable) ++server_unreliable;
            }
        }
        server.update(&m);
        while (client_transport.poll(&ev)) {
            if (client.process(ev, &m)) {
                if (m.type == NetMessageType::Connected) welcomed = true;
                if (m.type == NetMessageType::Unreliable) ++client_unreliable;
            }
        }
        client.update(&m);
        if (time_seconds() >= next_tick) {  // 64 Hz traffic both ways
            next_tick += 1.0 / 64.0;
            if (client.is_connected()) client.send_unreliable("cmd", 3);
            if (server.is_connected()) server.send_unreliable("snapshot", 8);
        }
        client_transport.flush();
        server_udp.flush();
        sleep_ms(1);
    }
    CHECK(welcomed);
    CHECK(std::string(client.welcome().server_info.c_str()) == "udp server");
    CHECK(std::string(server.hello().client_name.c_str()) == "udp player");
    CHECK(server_unreliable >= 40);
    CHECK(client_unreliable >= 40);
    CHECK(client.stats().acked_packets > 20);
    // The fake 20 ms (client -> server only) shows in the connection's RTT.
    // No upper bound: real sockets under a loaded sanitizer build can be
    // arbitrarily slow, and unit tests assert no wall-clock budgets.
    CHECK(client.stats().rtt_ms > 15.0f);
    MESSAGE("enet loopback rtt " << client.stats().rtt_ms << " ms");

    client.disconnect(kNetDisconnectClosed, "done");
    NetMessage last;
    bool closed = false;
    const double until = time_seconds() + 2.0;
    while (!closed && time_seconds() < until) {
        client_transport.flush();
        NetEvent ev;
        while (server_udp.poll(&ev)) {
            if (server.process(ev, &last) && last.type == NetMessageType::Disconnected) closed = true;
        }
        sleep_ms(1);
    }
    CHECK(closed);
    CHECK(std::string(server.disconnect_text()) == "done");
}

TEST_CASE("enet: address resolution and misuse") {
    QuietLog quiet;
    auto r = EnetTransport::resolve("127.0.0.1:1234");
    REQUIRE(r.ok());
    CHECK(r.value() == NetAddress::localhost(1234));
    r = EnetTransport::resolve("localhost", 99);
    REQUIRE(r.ok());
    CHECK(r.value() == NetAddress::localhost(99));
    CHECK_FALSE(EnetTransport::resolve("host:notaport").ok());
    CHECK_FALSE(EnetTransport::resolve("").ok());

    EnetTransport t(test_config());
    CHECK_FALSE(t.connect(NetAddress::loopback()).ok());
    CHECK_FALSE(t.connect(NetAddress::any(0)).ok());
    CHECK_FALSE(t.listen(0, 0).ok());
    REQUIRE(t.listen(0, 2).ok());
    CHECK_FALSE(t.listen(0, 2).ok());
    CHECK_FALSE(t.connect(NetAddress::localhost(t.local_address().port)).ok());
    char text[256];
    t.describe(text, sizeof(text));
    CHECK(std::string(text).find("enet server 127.0.0.1:") == 0);
    t.shutdown();
    CHECK_FALSE(t.is_active());
    REQUIRE(t.listen(0, 2).ok());  // reusable after shutdown
}

TEST_CASE("enet: shutdown lingers so data sent just before it and the reason arrive") {
    QuietLog quiet;
    EnetTransportConfig config = test_config();
    config.shutdown_linger_ms = 1000;  // returns as soon as the client acknowledged
    EnetTransport server(config);
    REQUIRE(server.listen(0, 2).ok());
    EnetTransport client(test_config());
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::localhost(server.local_address().port), &to_server).ok());
    Node s(server), c(client);
    REQUIRE(pump_until(
        {&s, &c}, [&] { return s.count(NetEventType::Connected) == 1 && c.count(NetEventType::Connected) == 1; }, 3.0));
    const PeerId to_client = s.events[0].peer;

    // The client keeps servicing on its own thread while the server shuts down.
    // c.events belongs to that thread until join(); the main thread only
    // watches the atomic flag (reading the vector while it grows is a data race).
    std::atomic<bool> stop{false};
    std::atomic<bool> disconnected{false};
    std::thread pumping([&] {
        while (!stop.load()) {
            c.pump();
            if (c.count(NetEventType::Disconnected) > 0) {
                disconnected.store(true);
                break;
            }
            sleep_ms(1);
        }
    });
    const std::string words(3000, 'w');  // fragmented reliable message
    REQUIRE(send_text(server, to_client, NetChannel::Reliable, "final"));
    REQUIRE(send_text(server, to_client, NetChannel::Reliable, words));
    const double started = time_seconds();
    server.shutdown();
    const double lingered = time_seconds() - started;
    const double wait_until = time_seconds() + 3.0;
    while (!disconnected.load() && time_seconds() < wait_until) sleep_ms(1);
    stop.store(true);
    pumping.join();
    CHECK(lingered < 0.9);  // did not wait for the full linger
    REQUIRE(c.count(NetEventType::Disconnected) == 1);
    const auto got = c.received_from(to_server, NetChannel::Reliable);
    REQUIRE(got.size() == 2);
    CHECK(got[0].text() == "final");
    CHECK(got[1].text() == words);
    CHECK(c.events.back().type == NetEventType::Disconnected);
    CHECK(c.events.back().reason == kNetDisconnectShutdown);
}

TEST_CASE_TEMPLATE("UDP: a client can reconnect right after disconnecting", T, EnetTransport, GnsTransport) {
    QuietLog quiet;
    T server(udp_config<T>());
    REQUIRE(server.listen(0, 4).ok());
    const NetAddress address = NetAddress::localhost(server.local_address().port);
    T client(udp_config<T>());
    Node s(server), c(client);
    for (int round = 0; round < 3; ++round) {
        PeerId to_server = 0;
        REQUIRE(client.connect(address, &to_server).ok());
        const size_t connected_before = c.count(NetEventType::Connected);
        REQUIRE(pump_until({&s, &c}, [&] { return c.count(NetEventType::Connected) == connected_before + 1; }, 3.0));
        REQUIRE(send_text(client, to_server, NetChannel::Reliable, "round " + std::to_string(round)));
        client.disconnect(to_server, kNetDisconnectClosed);  // immediately reconnect next round
    }
    REQUIRE(pump_until({&s, &c}, [&] { return s.count(NetEventType::Disconnected) == 3; }, 3.0));
    CHECK(s.count(NetEventType::Connected) == 3);
    std::vector<std::string> texts;
    for (const auto& e : s.events) {
        if (e.type == NetEventType::Received) texts.push_back(e.text());
    }
    CHECK(texts == std::vector<std::string>{"round 0", "round 1", "round 2"});
}

TEST_CASE("gns: a full server refuses with its reason; a taken port and misuse are errors") {
    QuietLog quiet;
    GnsTransport server(NetAddress::localhost(0));
    REQUIRE(server.listen(0, 1).ok());
    CHECK_FALSE(server.listen(0, 1).ok());  // already listening
    const NetAddress address = NetAddress::localhost(server.local_address().port);
    GnsTransport second(NetAddress::localhost(0));
    CHECK_FALSE(second.listen(address.port, 1).ok());  // the port is taken
    CHECK_FALSE(second.is_active());

    GnsTransport first_client, late_client;
    PeerId to_server = 0, late = 0;
    REQUIRE(first_client.connect(address, &to_server).ok());
    CHECK_FALSE(first_client.connect(address).ok());  // one server per client transport
    Node s(server), a(first_client), b(late_client);
    REQUIRE(pump_until({&s, &a}, [&] { return a.count(NetEventType::Connected) == 1; }, 3.0));
    REQUIRE(late_client.connect(address, &late).ok());
    REQUIRE(pump_until({&s, &a, &b}, [&] { return b.count(NetEventType::Disconnected) == 1; }, 3.0));
    CHECK(b.count(NetEventType::Connected) == 0);
    CHECK(b.events.back().reason == kNetDisconnectServerFull);
    CHECK_FALSE(late_client.is_active());
    CHECK(server.peers(nullptr, 0) == 1);
    CHECK(s.count(NetEventType::Connected) == 1);

    // The refused client can try again once there is room.
    first_client.disconnect(to_server, kNetDisconnectClosed);
    REQUIRE(pump_until({&s, &a}, [&] { return s.count(NetEventType::Disconnected) == 1; }, 3.0));
    REQUIRE(late_client.connect(address, &late).ok());
    REQUIRE(pump_until({&s, &b}, [&] { return b.count(NetEventType::Connected) == 1; }, 3.0));
    CHECK_FALSE(late_client.send(late + 1, NetChannel::Reliable, "x", 1));  // unknown peer
    CHECK(late_client.send(late, NetChannel::Reliable, "x", 1));
}

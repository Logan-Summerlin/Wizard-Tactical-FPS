// Tests for engine/net/connection.h: handshake, sequencing and acks
// (including wraparound), stale drops, keepalive/timeout, disconnects, stats.
#include <doctest.h>

#include <cmath>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "engine/net/connection.h"
#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "net_test_util.h"

using namespace grim;
using namespace net_test;

namespace {

// Two NetConnections joined by hand through CaptureTransports.
struct CapturedPair {
    explicit CapturedPair(u16 initial_sequence = 0, u32 client_version = 1, u32 server_version = 1) {
        NetConnectionConfig cc;
        cc.clock = &clock;
        cc.protocol_version = client_version;
        cc.initial_sequence = initial_sequence;
        cc.keepalive_seconds = 0.0f;  // only explicit traffic
        NetConnectionConfig sc = cc;
        sc.protocol_version = server_version;
        client.set_delivery_callback(&CapturedPair::on_delivery, &client_deliveries);
        server.set_delivery_callback(&CapturedPair::on_delivery, &server_deliveries);
        client.init_client(client_link, client_link.peer_id, cc, "tester", true, "extra");
        server.init_server(server_link, server_link.peer_id, NetAddress::loopback(9), sc);
    }

    bool handshake() {
        auto hello = client_link.take();
        REQUIRE(hello.size() == 1);
        NetMessage m = deliver(server, hello[0]);
        if (m.type != NetMessageType::ClientHello) return false;
        CHECK(std::string(m.text) == "tester");
        REQUIRE(server.accept(77, 64, "Test Server"));
        auto welcome = server_link.take();
        REQUIRE(welcome.size() == 1);
        m = deliver(client, welcome[0]);
        REQUIRE(m.type == NetMessageType::Connected);
        CHECK(std::string(m.text) == "Test Server");
        return true;
    }

    static void on_delivery(void* user, u16 sequence, bool delivered) {
        (*static_cast<std::map<u16, bool>*>(user))[sequence] = delivered;
    }

    ManualNetClock clock{10.0};
    CaptureTransport client_link{0x1001};
    CaptureTransport server_link{0x2002};
    NetConnection client;
    NetConnection server;
    std::map<u16, bool> client_deliveries;
    std::map<u16, bool> server_deliveries;
};

u16 send_u(NetConnection& c, const std::string& s) {
    u16 seq = 0;
    REQUIRE(c.send_unreliable(s.data(), static_cast<u32>(s.size()), &seq));
    return seq;
}

// Loopback-backed pair with a manual clock (real transports, real routing).
struct LoopbackConnections {
    explicit LoopbackConnections(NetConnectionConfig base = NetConnectionConfig{}) {
        base.clock = &clock;
        client_config = base;
        server_config = base;
        REQUIRE(server_transport.listen(0, 4).ok());
        REQUIRE(client_transport.connect(NetAddress::loopback(), &to_server).ok());
        client.init_client(client_transport, to_server, client_config, "player one");
    }

    // One "frame" on both sides; returns the application messages.
    void pump(std::vector<NetMessage>* client_msgs = nullptr, std::vector<NetMessage>* server_msgs = nullptr) {
        NetEvent ev;
        NetMessage m;
        while (server_transport.poll(&ev)) {
            if (ev.type == NetEventType::Connected) {
                server.init_server(server_transport, ev.peer, ev.address, server_config);
                continue;
            }
            if (server.process(ev, &m)) {
                if (m.type == NetMessageType::ClientHello && auto_accept) server.accept(ev.peer, 64, "loop");
                if (server_msgs) server_msgs->push_back(copy(m));
            }
        }
        if (server.update(&m) && server_msgs) server_msgs->push_back(copy(m));
        while (client_transport.poll(&ev)) {
            if (client.process(ev, &m) && client_msgs) client_msgs->push_back(copy(m));
        }
        if (client.update(&m) && client_msgs) client_msgs->push_back(copy(m));
    }

    // Keeps payload bytes alive past the next poll.
    NetMessage copy(const NetMessage& m) {
        NetMessage out = m;
        texts.emplace_back(m.text);
        payloads.emplace_back(m.data, m.data + m.size);
        out.text = texts.back().c_str();
        out.data = payloads.back().data();
        return out;
    }

    ManualNetClock clock{100.0};
    LoopbackHub hub;
    LoopbackTransport server_transport{hub};
    LoopbackTransport client_transport{hub};
    NetConnectionConfig client_config;
    NetConnectionConfig server_config;
    NetConnection client;
    NetConnection server;
    PeerId to_server = kInvalidPeerId;
    bool auto_accept = true;
    std::deque<std::string> texts;  // deque: growth keeps earlier elements in place
    std::deque<std::vector<u8>> payloads;
};

}  // namespace

TEST_CASE("sequence helpers handle wraparound") {
    CHECK(net_sequence_newer(1, 0));
    CHECK_FALSE(net_sequence_newer(0, 1));
    CHECK_FALSE(net_sequence_newer(5, 5));
    CHECK(net_sequence_newer(0, 65535));
    CHECK(net_sequence_newer(10, 65530));
    CHECK_FALSE(net_sequence_newer(65530, 10));
    CHECK(net_sequence_diff(2, 65534) == 4);
    CHECK(net_sequence_diff(65534, 2) == -4);
    CHECK(net_timeout_seconds() == 10.0f);
}

TEST_CASE("connection: handshake and opaque payloads over captured packets") {
    CapturedPair p;
    CHECK(p.client.state() == NetConnectionState::Handshaking);
    CHECK(p.server.state() == NetConnectionState::Handshaking);
    REQUIRE(p.handshake());
    CHECK(p.client.is_connected());
    CHECK(p.server.is_connected());
    CHECK(p.client.welcome().client_id == 77);
    CHECK(p.client.welcome().tick_rate == 64);
    CHECK(std::string(p.server.hello().client_name.c_str()) == "tester");
    CHECK(p.server.hello().connect_data == "extra");

    const u16 seq = send_u(p.client, "cmd");
    auto pk = p.client_link.take();
    REQUIRE(pk.size() == 1);
    CHECK(pk[0].bytes.size() == kNetUnreliableHeaderSize + 3);
    NetMessage m = deliver(p.server, pk[0]);
    REQUIRE(m.type == NetMessageType::Unreliable);
    CHECK(m.sequence == seq);
    CHECK(std::string(reinterpret_cast<const char*>(m.data), m.size) == "cmd");

    const std::string big(5000, 'z');  // framed in scratch memory
    REQUIRE(p.server.send_reliable(big.data(), static_cast<u32>(big.size())));
    REQUIRE(p.server.send_reliable("r", 1));
    pk = p.server_link.take();
    REQUIRE(pk.size() == 2);
    m = deliver(p.client, pk[0]);
    REQUIRE(m.type == NetMessageType::Reliable);
    CHECK(std::string(reinterpret_cast<const char*>(m.data), m.size) == big);
    m = deliver(p.client, pk[1]);
    CHECK(m.size == 1);
}

TEST_CASE("connection: acks and ack bits across the 65535 wraparound") {
    CapturedPair p(65520);
    REQUIRE(p.handshake());
    std::vector<u16> sent;
    // 40 packets from the client: 65520..65535, 0..23; every third one is lost.
    for (int i = 0; i < 40; ++i) {
        sent.push_back(send_u(p.client, "c" + std::to_string(i)));
        auto pk = p.client_link.take();
        REQUIRE(pk.size() == 1);
        if (i % 3 != 2) {
            NetMessage m = deliver(p.server, pk[0]);
            CHECK(m.type == NetMessageType::Unreliable);
        }
        // The server answers every 4 packets, carrying acks.
        if (i % 4 == 3) {
            send_u(p.server, "s");
            for (auto& back : p.server_link.take()) deliver(p.client, back);
        }
    }
    CHECK(sent.front() == 65520);
    CHECK(sent[15] == 65535);
    CHECK(sent[16] == 0);
    CHECK(sent.back() == 23);
    CHECK(p.server.remote_sequence() == 23);  // i = 39 was delivered (39 % 3 == 0)

    // Flush the tail: the server acknowledges once more.
    send_u(p.server, "final");
    for (auto& back : p.server_link.take()) deliver(p.client, back);

    for (int i = 0; i < 40; ++i) {
        const u16 seq = sent[static_cast<size_t>(i)];
        const bool delivered = i % 3 != 2;
        if (delivered) {
            CHECK_MESSAGE(p.client.ack_state(seq) == NetAckState::Acked, "seq " << seq);
            CHECK(p.client_deliveries.count(seq) == 1);
            CHECK(p.client_deliveries[seq] == true);
        } else {
            // Not acknowledged: still pending while inside the 33-packet window.
            CHECK(p.client.ack_state(seq) != NetAckState::Acked);
        }
    }
    CHECK(p.client.ack_state(static_cast<u16>(sent.back() + 1)) == NetAckState::Unknown);
}

TEST_CASE("connection: lost packets resolve as lost once they leave the ack window") {
    CapturedPair p(65500);
    REQUIRE(p.handshake());
    const u16 lost = send_u(p.client, "lost");
    p.client_link.take();  // never delivered
    for (int i = 0; i < 32; ++i) {
        send_u(p.client, "x");
        for (auto& pk : p.client_link.take()) deliver(p.server, pk);
    }
    send_u(p.server, "ack");
    for (auto& back : p.server_link.take()) deliver(p.client, back);
    // ack = lost + 32, so `lost` is exactly the oldest sequence the ack bits cover.
    CHECK(p.client.ack_state(lost) == NetAckState::Pending);
    send_u(p.client, "y");
    for (auto& pk : p.client_link.take()) deliver(p.server, pk);
    send_u(p.server, "ack2");
    for (auto& back : p.server_link.take()) deliver(p.client, back);
    CHECK(p.client.ack_state(lost) == NetAckState::Lost);
    REQUIRE(p.client_deliveries.count(lost) == 1);
    CHECK(p.client_deliveries[lost] == false);
    CHECK(p.client.stats().lost_packets == 1);
    CHECK(p.client.stats().acked_packets == 33);
}

TEST_CASE("connection: stale and duplicate unreliable packets are dropped and not acked") {
    CapturedPair p(65534);
    REQUIRE(p.handshake());
    const u16 a = send_u(p.client, "a");  // 65534
    const u16 b = send_u(p.client, "b");  // 65535
    const u16 c = send_u(p.client, "c");  // 0
    auto pk = p.client_link.take();
    REQUIRE(pk.size() == 3);
    CHECK(deliver(p.server, pk[0]).type == NetMessageType::Unreliable);
    CHECK(deliver(p.server, pk[2]).type == NetMessageType::Unreliable);  // c before b
    CHECK(deliver(p.server, pk[1]).type == NetMessageType::None);        // b is stale now
    CHECK(deliver(p.server, pk[2]).type == NetMessageType::None);        // duplicate
    CHECK(p.server.stats().stale_dropped == 2);
    CHECK(p.server.stats().loss_in_pct == 0.0f);  // computed on update

    send_u(p.server, "ack");
    for (auto& back : p.server_link.take()) deliver(p.client, back);
    CHECK(p.client.ack_state(a) == NetAckState::Acked);
    CHECK(p.client.ack_state(b) == NetAckState::Pending);  // dropped as stale: never acknowledged
    CHECK(p.client.ack_state(c) == NetAckState::Acked);
}

TEST_CASE("connection: hostile and malformed input") {
    QuietLog quiet;
    CapturedPair p;
    REQUIRE(p.handshake());
    send_u(p.server, "s");  // so that acks are checked against something sent
    // Short and garbage unreliable packets are counted and ignored.
    CaptureTransport::Packet junk{NetChannel::Unreliable, {1, 2, 3}};
    CHECK(deliver(p.server, junk).type == NetMessageType::None);
    junk.bytes.assign(kNetUnreliableHeaderSize, 0xEE);
    CHECK(deliver(p.server, junk).type == NetMessageType::None);
    CHECK(p.server.stats().malformed == 2);
    // An ack for a sequence never sent is ignored.
    std::vector<u8> forged(kNetUnreliableHeaderSize + 1, 0);
    forged[0] = 0x81;  // unreliable, has ack
    forged[1] = 0x10;  // sequence 0x0010
    forged[3] = 0x00;
    forged[4] = 0x50;  // ack 0x5000: far in the future
    CHECK(deliver(p.server, {NetChannel::Unreliable, forged}).type == NetMessageType::Unreliable);
    CHECK(p.server.stats().malformed == 3);
    CHECK(p.server.is_connected());
    // An unknown reliable message type is a protocol error: the connection closes.
    NetMessage m = deliver(p.server, {NetChannel::Reliable, {0x7F, 1, 2}});
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolError);
    CHECK(p.server_link.disconnects == 1);
    // The client hears about it.
    for (auto& back : p.server_link.take()) m = deliver(p.client, back);
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolError);
    CHECK_FALSE(p.client.is_connected());
}

TEST_CASE("connection: malformed handshakes") {
    QuietLog quiet;
    ManualNetClock clock;
    CaptureTransport link;
    NetConnection server;
    NetConnectionConfig config;
    config.clock = &clock;
    server.init_server(link, link.peer_id, NetAddress::loopback(2), config);
    // Truncated Hello.
    NetMessage m = deliver(server, {NetChannel::Reliable, {2, 0x47, 0x52}});
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolMismatch);

    // Name length larger than the remaining bytes.
    server.init_server(link, link.peer_id, NetAddress::loopback(2), config);
    std::vector<u8> hello = {2, 0x47, 0x52, 0x49, 0x4D, 1, 0, 0, 0, 200, 'a'};
    m = deliver(server, {NetChannel::Reliable, hello});
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolError);

    for (u8 length : {u8{1}, u8{64}}) {
        server.init_server(link, link.peer_id, NetAddress::loopback(2), config);
        hello = {2, 0x47, 0x52, 0x49, 0x4D, 1, 0, 0, 0, 0, length};
        hello.insert(hello.end(), length, length == 1 ? '\n' : 'x');
        m = deliver(server, {NetChannel::Reliable, hello});
        CHECK(m.reason == kNetDisconnectProtocolError);
    }

    // Control characters in names are neutralised.
    server.init_server(link, link.peer_id, NetAddress::loopback(2), config);
    hello = {2, 0x47, 0x52, 0x49, 0x4D, 1, 0, 0, 0, 4, 'a', '\n', 0x1B, 'b', 0};
    m = deliver(server, {NetChannel::Reliable, hello});
    REQUIRE(m.type == NetMessageType::ClientHello);
    CHECK(std::string(m.text) == "a??b");
    // Data before accept() is a protocol error.
    m = deliver(server, {NetChannel::Reliable, {5, 1}});
    CHECK(m.type == NetMessageType::Disconnected);
}

TEST_CASE("connection: protocol version mismatch is rejected with a reason") {
    CapturedPair p(0, 2, 1);
    auto hello = p.client_link.take();
    REQUIRE(hello.size() == 1);
    NetMessage m = deliver(p.server, hello[0]);
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolMismatch);
    CHECK(p.server.state() == NetConnectionState::Disconnected);
    auto back = p.server_link.take();
    REQUIRE(back.size() == 1);
    m = deliver(p.client, back[0]);
    CHECK(m.type == NetMessageType::Rejected);
    CHECK(m.reason == kNetDisconnectProtocolMismatch);
    CHECK(std::string(m.text).find("mismatch (server 1, client 2)") != std::string::npos);
    CHECK(p.client.state() == NetConnectionState::Disconnected);
}

TEST_CASE("connection: full handshake, traffic, acks and RTT over loopback") {
    LoopbackConnections c;
    std::vector<NetMessage> cm, sm;
    c.pump(&cm, &sm);
    c.pump(&cm, &sm);
    REQUIRE(c.client.is_connected());
    REQUIRE(c.server.is_connected());
    REQUIRE(sm.size() == 1);
    CHECK(sm[0].type == NetMessageType::ClientHello);
    CHECK(std::string(sm[0].text) == "player one");
    REQUIRE(cm.size() == 1);
    CHECK(cm[0].type == NetMessageType::Connected);
    CHECK(c.client.welcome().client_id == c.server.peer());
    cm.clear();
    sm.clear();

    // 64 Hz exchange for two seconds: the server polls 10 ms after the client
    // sent, the client 5.6 ms after the server answered.
    for (int tick = 0; tick < 128; ++tick) {
        std::string cmd = "cmd" + std::to_string(tick);
        REQUIRE(c.client.send_unreliable(cmd.data(), static_cast<u32>(cmd.size())));
        c.clock.advance(0.010);
        c.pump(&cm, &sm);
        std::string snap = "snap" + std::to_string(tick);
        REQUIRE(c.server.send_unreliable(snap.data(), static_cast<u32>(snap.size())));
        c.clock.advance(1.0 / 64.0 - 0.010);
        c.pump(&cm, &sm);
    }
    CHECK(sm.size() == 128);
    CHECK(cm.size() == 128);
    const NetStats& cs = c.client.stats();
    CHECK(cs.rtt_samples > 120);
    // A command waits 10 ms for the server's poll and the answer 5.6 ms for
    // the client's: one tick of round trip (the answer leaves at once, so the
    // ack delay is ~0).
    CHECK(cs.rtt_ms == doctest::Approx(1000.0 / 64.0).epsilon(0.02));
    CHECK(c.server.stats().rtt_ms == doctest::Approx(1000.0 / 64.0).epsilon(0.02));
    CHECK(cs.jitter_ms < 1.0f);
    CHECK(cs.loss_out_pct == 0.0f);
    CHECK(cs.packets_out_per_sec == doctest::Approx(64.0).epsilon(0.05));
    CHECK(c.server.stats().packets_in_per_sec == doctest::Approx(64.0).epsilon(0.05));
    CHECK(cs.acked_packets > 120);
}

TEST_CASE("connection: keepalive keeps an idle link up, silence times it out") {
    NetConnectionConfig base;
    base.timeout_seconds = 2.0f;
    base.keepalive_seconds = 0.25f;
    LoopbackConnections c(base);
    c.pump();
    c.pump();
    REQUIRE(c.client.is_connected());
    const u64 before = c.client.stats().total_packets_out;
    // Ten idle seconds: keepalives flow both ways, nothing reaches the app.
    std::vector<NetMessage> cm, sm;
    for (int i = 0; i < 100; ++i) {
        c.clock.advance(0.1);
        c.pump(&cm, &sm);
    }
    CHECK(cm.empty());
    CHECK(sm.empty());
    CHECK(c.client.is_connected());
    CHECK(c.server.is_connected());
    const u64 keepalives = c.client.stats().total_packets_out - before;
    CHECK(keepalives >= 30);
    CHECK(keepalives <= 45);
    CHECK(c.client.stats().acked_packets > 20);

    // The client stops pumping: the server times out after 2 s.
    NetMessage m;
    bool timed_out = false;
    for (int i = 0; i < 30 && !timed_out; ++i) {
        c.clock.advance(0.1);
        NetEvent ev;
        while (c.server_transport.poll(&ev)) c.server.process(ev, &m);
        if (c.server.update(&m)) {
            timed_out = true;
            CHECK(m.type == NetMessageType::Disconnected);
            CHECK(m.reason == kNetDisconnectTimeout);
        }
    }
    CHECK(timed_out);
    CHECK(c.server.time_since_receive() > 2.0);
    CHECK(c.server.time_since_receive() < 2.2);
    // The client learns the reason from the server's Disconnect message.
    cm.clear();
    c.pump(&cm, nullptr);
    REQUIRE(cm.size() == 1);
    CHECK(cm[0].type == NetMessageType::Disconnected);
    CHECK(cm[0].reason == kNetDisconnectTimeout);
    CHECK(std::string(cm[0].text) == "timed out");
}

TEST_CASE("connection: clean disconnect with a reason string; application reject") {
    {
        LoopbackConnections c;
        c.pump();
        c.pump();
        REQUIRE(c.client.is_connected());
        const std::string last = "last reliable";
        REQUIRE(c.client.send_reliable(last.data(), static_cast<u32>(last.size())));
        c.client.disconnect(kNetDisconnectUser + 9, "rage quit");
        CHECK(c.client.state() == NetConnectionState::Disconnected);
        CHECK_FALSE(c.client.send_reliable("x", 1));
        std::vector<NetMessage> sm;
        c.pump(nullptr, &sm);
        REQUIRE(sm.size() == 2);
        CHECK(sm[0].type == NetMessageType::Reliable);
        CHECK(std::string(reinterpret_cast<const char*>(sm[0].data), sm[0].size) == last);
        CHECK(sm[1].type == NetMessageType::Disconnected);
        CHECK(sm[1].reason == kNetDisconnectUser + 9);
        CHECK(std::string(sm[1].text) == "rage quit");
        CHECK(c.server.state() == NetConnectionState::Disconnected);
        CHECK(c.server.disconnect_reason() == kNetDisconnectUser + 9);
    }
    {
        LoopbackConnections c;
        c.auto_accept = false;
        std::vector<NetMessage> cm, sm;
        c.pump(&cm, &sm);  // transport connects, the client sends its Hello
        c.pump(&cm, &sm);  // the server reads the Hello
        REQUIRE(sm.size() == 1);
        REQUIRE(sm[0].type == NetMessageType::ClientHello);
        CHECK(c.server.state() == NetConnectionState::PendingAccept);
        CHECK_FALSE(c.server.send_unreliable("x", 1));
        c.server.reject(kNetDisconnectServerFull, "server is full");
        c.pump(&cm, &sm);
        REQUIRE(cm.size() == 1);
        CHECK(cm[0].type == NetMessageType::Rejected);
        CHECK(cm[0].reason == kNetDisconnectServerFull);
        CHECK(std::string(cm[0].text) == "server is full");
        CHECK(c.client.state() == NetConnectionState::Disconnected);
        CHECK(c.server_transport.peers(nullptr, 0) == 0);
    }
}

TEST_CASE("connection: loss statistics under fake loss match the configured rate") {
    ManualNetClock clock(50.0);
    LoopbackHub hub;
    LoopbackTransport server_transport(hub), client_udp(hub);
    FakeNetConditions client_transport(client_udp, 99, &clock);
    FakeNetSettings fake;
    fake.loss_pct = 10.0f;
    fake.lag_ms = 25.0f;
    client_transport.set_settings(fake);

    NetConnectionConfig config;
    config.clock = &clock;
    REQUIRE(server_transport.listen(0, 2).ok());
    PeerId to_server = 0;
    REQUIRE(client_transport.connect(NetAddress::loopback(), &to_server).ok());
    NetConnection client, server;
    client.init_client(client_transport, to_server, config, "lossy");
    std::map<u16, bool> outcomes;
    client.set_delivery_callback(
        [](void* user, u16 seq, bool delivered) { (*static_cast<std::map<u16, bool>*>(user))[seq] = delivered; },
        &outcomes);

    int server_received = 0;
    for (int tick = 0; tick < 64 * 8; ++tick) {
        NetEvent ev;
        NetMessage m;
        while (server_transport.poll(&ev)) {
            if (ev.type == NetEventType::Connected) {
                server.init_server(server_transport, ev.peer, ev.address, config);
            } else if (server.process(ev, &m)) {
                if (m.type == NetMessageType::ClientHello) server.accept(1, 64, "");
                if (m.type == NetMessageType::Unreliable) ++server_received;
            }
        }
        server.update(&m);
        if (server.is_connected()) server.send_unreliable("snap", 4);
        while (client_transport.poll(&ev)) client.process(ev, &m);
        client.update(&m);
        if (client.is_connected()) client.send_unreliable("cmd", 3);
        client_transport.flush();
        clock.advance(1.0 / 64.0);
    }
    REQUIRE(client.is_connected());
    const NetStats& cs = client.stats();
    const double resolved = cs.acked_packets + cs.lost_packets;
    CHECK(resolved > 400);
    CHECK(std::fabs(static_cast<double>(cs.lost_packets) / resolved - 0.10) < 0.035);
    CHECK(cs.loss_out_pct == doctest::Approx(10.0f).epsilon(0.5));
    // The receiver sees the same loss as sequence gaps.
    server.update(nullptr);
    CHECK(server.stats().loss_in_pct > 3.0f);
    CHECK(server.stats().loss_in_pct < 20.0f);
    // RTT includes the 25 ms of fake lag, rounded up to the 64 Hz flushes
    // and polls of this loop: a command leaves at the second flush after it
    // was sent and is read by the next server poll, three ticks in all.
    CHECK(cs.rtt_ms == doctest::Approx(3000.0 / 64.0).epsilon(0.02));
    // Every resolved outcome was reported once, consistent with ack_state().
    size_t lost = 0;
    for (const auto& [seq, delivered] : outcomes) {
        lost += delivered ? 0 : 1;
        const NetAckState st = client.ack_state(seq);
        if (st != NetAckState::Unknown) CHECK(st == (delivered ? NetAckState::Acked : NetAckState::Lost));
    }
    CHECK(lost == cs.lost_packets);
    CHECK(server_received > 400);
}

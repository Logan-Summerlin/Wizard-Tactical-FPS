// Tests for engine/net/connection.h: handshake, sequencing and acks (including wraparound), stale drops, keepalive and
// timeout, disconnects, stats.
#include <doctest.h>

#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "net_test_util.h"

using namespace net_test;

namespace {

struct Packet {
    NetChannel channel;
    std::vector<u8> bytes;
};

// Records what is sent, so that the test can deliver it by hand, in any order.
class CaptureTransport final : public Transport {
public:
    static constexpr PeerId kPeer = 0x1001;

    const char* name() const override { return "capture"; }
    Status listen(u16, u32) override { return {}; }
    Status connect(const NetAddress&, PeerId*) override { return {}; }
    bool send(PeerId, NetChannel channel, const void* data, u32 size) override {
        const u8* bytes = static_cast<const u8*>(data);
        sent.push_back({channel, std::vector<u8>(bytes, bytes + size)});
        return true;
    }
    void disconnect(PeerId, u32) override { ++disconnects; }
    bool poll(NetEvent*) override { return false; }
    void flush() override {}
    void shutdown() override {}
    bool peer_stats(PeerId, NetPeerStats*) const override { return false; }
    bool peer_address(PeerId, NetAddress*) const override { return false; }
    u32 peers(PeerId*, u32) const override { return 0; }
    bool is_server() const override { return false; }
    bool is_active() const override { return true; }
    NetAddress local_address() const override { return {}; }

    std::vector<Packet> take() { return std::exchange(sent, {}); }

    std::vector<Packet> sent;
    int disconnects = 0;
};

NetMessage deliver(NetConnection& to, const Packet& p) {
    NetEvent ev;
    ev.type = NetEventType::Received;
    ev.channel = p.channel;
    ev.peer = to.peer();
    ev.address = NetAddress::loopback(7);
    ev.data = p.bytes.data();
    ev.size = static_cast<u32>(p.bytes.size());
    NetMessage msg;
    to.process(ev, &msg);
    return msg;
}

// Two connections joined by hand.
struct CapturedPair {
    ManualNetClock clock{10.0};
    CaptureTransport client_link, server_link;
    NetConnection client, server;
    std::map<u16, bool> deliveries;  // what the client's callback reported

    explicit CapturedPair(u16 initial_sequence = 0, u32 client_version = 1) {
        NetConnectionConfig config;
        config.clock = &clock;
        config.initial_sequence = initial_sequence;
        config.keepalive_seconds = 0.0f;  // only explicit traffic
        server.init_server(server_link, CaptureTransport::kPeer, NetAddress::loopback(9), config);
        config.protocol_version = client_version;
        client.set_delivery_callback(
            [](void* user, u16 sequence, bool delivered) {
                (*static_cast<std::map<u16, bool>*>(user))[sequence] = delivered;
            },
            &deliveries);
        client.init_client(client_link, CaptureTransport::kPeer, config, "tester", true, "extra");
    }

    void handshake() {
        CHECK(client.state() == NetConnectionState::Handshaking);
        CHECK(server.state() == NetConnectionState::Handshaking);
        const NetMessage hello = deliver(server, client_link.take().at(0));
        REQUIRE(hello.type == NetMessageType::ClientHello);
        CHECK(std::string(hello.text) == "tester");
        REQUIRE(server.accept(77, 64, "Test Server"));
        const NetMessage welcome = deliver(client, server_link.take().at(0));
        REQUIRE(welcome.type == NetMessageType::Connected);
        CHECK(std::string(welcome.text) == "Test Server");
    }

    u16 send_from_client(bool arrives = true) {
        u16 sequence = 0;
        REQUIRE(client.send_unreliable("x", 1, &sequence));
        for (const Packet& p : client_link.take()) {
            if (arrives) CHECK(deliver(server, p).type == NetMessageType::Unreliable);
        }
        return sequence;
    }
    void acknowledge() {  // any packet of the server carries acks
        REQUIRE(server.send_unreliable("ack", 3));
        for (const Packet& p : server_link.take()) deliver(client, p);
    }
};

// A message that stays valid after the next poll.
struct Received {
    NetMessageType type;
    u32 reason;
    std::string text;
    std::string data;
};

// Two connections over loopback transports, a manual clock and, on the client's side, fake conditions.
struct Link {
    ManualNetClock clock{100.0};
    LoopbackHub hub;
    LoopbackTransport server_transport{hub};
    LoopbackTransport loopback{hub};
    FakeNetConditions client_transport;
    NetConnectionConfig config;
    NetConnection client, server;
    std::vector<Received> at_client, at_server;
    bool auto_accept = true;

    explicit Link(NetConnectionConfig base = {}, const FakeNetSettings& fake = {})
        : client_transport(loopback, 99, &clock), config(base) {
        client_transport.set_settings(fake);
        config.clock = &clock;
        PeerId to_server = 0;
        REQUIRE(server_transport.listen(0, 4).ok());
        REQUIRE(client_transport.connect(NetAddress::loopback(), &to_server).ok());
        client.init_client(client_transport, to_server, config, "player one");
    }

    static void note(std::vector<Received>& to, const NetMessage& m) {
        to.push_back({m.type, m.reason, m.text, text_of(m)});
    }
    void pump_server() {
        NetEvent ev;
        NetMessage m;
        while (server_transport.poll(&ev)) {
            if (ev.type == NetEventType::Connected) {
                server.init_server(server_transport, ev.peer, ev.address, config);
            } else if (server.process(ev, &m)) {
                if (m.type == NetMessageType::ClientHello && auto_accept) server.accept(ev.peer, 64, "loop");
                note(at_server, m);
            }
        }
        if (server.update(&m)) note(at_server, m);
    }
    void pump() {
        pump_server();
        NetEvent ev;
        NetMessage m;
        while (client_transport.poll(&ev)) {
            if (client.process(ev, &m)) note(at_client, m);
        }
        if (client.update(&m)) note(at_client, m);
        client_transport.flush();
    }
    void connect() {
        pump();
        pump();
        REQUIRE(client.is_connected());
        REQUIRE(server.is_connected());
        REQUIRE(at_server.size() == 1);
        CHECK(at_server[0].type == NetMessageType::ClientHello);
        CHECK(at_server[0].text == "player one");
        REQUIRE(at_client.size() == 1);
        CHECK(at_client[0].type == NetMessageType::Connected);
        CHECK(client.welcome().client_id == server.peer());
        at_client.clear();
        at_server.clear();
    }
};

}  // namespace

TEST_CASE("sequence helpers handle wraparound") {
    CHECK(net_sequence_newer(1, 0));
    CHECK_FALSE(net_sequence_newer(0, 1));
    CHECK_FALSE(net_sequence_newer(5, 5));
    CHECK(net_sequence_newer(0, 65535));
    CHECK_FALSE(net_sequence_newer(65530, 10));
    CHECK(net_sequence_diff(2, 65534) == 4);
    CHECK(net_sequence_diff(65534, 2) == -4);
}

TEST_CASE("connection: handshake and opaque payloads") {
    CapturedPair p;
    p.handshake();
    CHECK(p.client.is_connected());
    CHECK(p.server.is_connected());
    CHECK(p.client.welcome().client_id == 77);
    CHECK(p.client.welcome().tick_rate == 64);
    CHECK(p.server.hello().connect_data == "extra");

    u16 sequence = 0;
    REQUIRE(p.client.send_unreliable("cmd", 3, &sequence));
    const Packet packet = p.client_link.take().at(0);
    CHECK(packet.bytes.size() == kNetMinUnreliableHeaderSize + 3);  // nothing to acknowledge yet
    NetMessage m = deliver(p.server, packet);
    CHECK(m.type == NetMessageType::Unreliable);
    CHECK(m.sequence == sequence);
    CHECK(text_of(m) == "cmd");
    const std::string big(5000, 'z');
    REQUIRE(p.server.send_reliable(big.data(), 5000));
    const Packet reply = p.server_link.take().at(0);  // the message points into it
    m = deliver(p.client, reply);
    CHECK(m.type == NetMessageType::Reliable);
    CHECK(text_of(m) == big);
}

TEST_CASE("connection: acks across the wraparound; what leaves the window unacknowledged is lost") {
    CapturedPair p(65520);
    p.handshake();
    std::vector<u16> sent;
    for (int i = 0; i < 40; ++i) {  // 65520 .. 65535, 0 .. 23; every third packet is lost
        sent.push_back(p.send_from_client(i % 3 != 2));
        if (i % 4 == 3) p.acknowledge();
    }
    CHECK(sent[15] == 65535);
    CHECK(sent[16] == 0);
    CHECK(p.server.remote_sequence() == 23);
    for (size_t i = 0; i < sent.size(); ++i) {
        CAPTURE(sent[i]);
        CHECK((p.client.ack_state(sent[i]) == NetAckState::Acked) == (i % 3 != 2));
        if (i % 3 != 2) CHECK(p.deliveries.at(sent[i]));
    }
    CHECK(p.client.ack_state(24) == NetAckState::Unknown);

    p.acknowledge();
    const u16 lost = p.send_from_client(false);
    for (u32 i = 0; i < kNetAckBitCount; ++i) p.send_from_client();
    p.acknowledge();
    CHECK(p.client.ack_state(lost) == NetAckState::Pending);  // the oldest sequence that the ack bits cover
    p.send_from_client();
    p.acknowledge();
    CHECK(p.client.ack_state(lost) == NetAckState::Lost);
    CHECK_FALSE(p.deliveries.at(lost));
    CHECK(p.client.stats().lost_packets == 13 + 1);
    CHECK(p.client.stats().acked_packets == 27 + 33);
}

TEST_CASE("connection: a header says in few bytes what arrived, and says all of it") {
    CapturedPair p;
    p.handshake();
    const auto header_size = [&] {
        REQUIRE(p.server.send_unreliable("abc", 3));
        const Packet packet = p.server_link.take().at(0);
        CHECK(deliver(p.client, packet).size == 3);
        return packet.bytes.size() - 3;
    };
    p.send_from_client();
    CHECK(header_size() == kNetUnreliableHeaderSize);  // the packets before the first count as missing
    for (u32 i = 0; i < kNetAckBitCount; ++i) p.send_from_client();
    CHECK(header_size() == 6);  // everything arrived
    const u16 lost = p.send_from_client(false);
    const u16 next = p.send_from_client();
    CHECK(header_size() == 7);
    CHECK(p.client.ack_state(lost) == NetAckState::Pending);
    CHECK(p.client.ack_state(next) == NetAckState::Acked);
    for (u32 i = 0; i < 12; ++i) p.send_from_client();
    p.send_from_client(false);
    p.send_from_client();
    CHECK(header_size() == 8);  // one missing in each of two bytes
}

TEST_CASE("connection: stale and duplicate unreliable packets are dropped and not acked") {
    CapturedPair p(65534);
    p.handshake();
    u16 a = 0, b = 0, c = 0;
    REQUIRE(p.client.send_unreliable("a", 1, &a));
    REQUIRE(p.client.send_unreliable("b", 1, &b));
    REQUIRE(p.client.send_unreliable("c", 1, &c));
    const std::vector<Packet> packets = p.client_link.take();
    REQUIRE(packets.size() == 3);
    CHECK(deliver(p.server, packets[0]).type == NetMessageType::Unreliable);
    CHECK(deliver(p.server, packets[2]).type == NetMessageType::Unreliable);
    CHECK(deliver(p.server, packets[1]).type == NetMessageType::None);  // older than c
    CHECK(deliver(p.server, packets[2]).type == NetMessageType::None);  // a duplicate
    CHECK(p.server.stats().stale_dropped == 2);
    p.acknowledge();
    CHECK(p.client.ack_state(a) == NetAckState::Acked);
    CHECK(p.client.ack_state(b) == NetAckState::Pending);
    CHECK(p.client.ack_state(c) == NetAckState::Acked);
}

TEST_CASE("connection: hostile and malformed input") {
    const LogCapture quiet;
    CapturedPair p;
    p.handshake();
    p.acknowledge();
    CHECK(deliver(p.server, {NetChannel::Unreliable, {1, 2}}).type == NetMessageType::None);
    const Packet garbage{NetChannel::Unreliable, std::vector<u8>(kNetUnreliableHeaderSize, 0xEE)};
    CHECK(deliver(p.server, garbage).type == NetMessageType::None);
    const Packet cut{NetChannel::Unreliable, {0xF9, 1, 0, 0, 0, 0, 0, 0, 0}};  // announces four bytes and has three
    CHECK(deliver(p.server, cut).type == NetMessageType::None);
    CHECK(p.server.stats().malformed == 3);
    // An ack (0x5000) of a sequence that was never sent is ignored; the packet itself is delivered.
    const Packet forged{NetChannel::Unreliable, {0x81, 0x10, 0, 0, 0x50, 0, 0}};
    CHECK(deliver(p.server, forged).type == NetMessageType::Unreliable);
    CHECK(p.server.stats().malformed == 4);
    CHECK(p.server.is_connected());
    // An unknown reliable message closes the connection, and the client hears why.
    NetMessage m = deliver(p.server, {NetChannel::Reliable, {0x7F, 1, 2}});
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolError);
    CHECK(p.server_link.disconnects == 1);
    m = deliver(p.client, p.server_link.take().at(0));
    CHECK(m.type == NetMessageType::Disconnected);
    CHECK(m.reason == kNetDisconnectProtocolError);
    CHECK_FALSE(p.client.is_connected());
}

TEST_CASE("connection: malformed and mismatched handshakes") {
    const LogCapture quiet;
    CaptureTransport link;
    NetConnection server;
    // A Hello: the type, the magic, the protocol version (1), then two strings with their lengths.
    const auto hello = [&](std::vector<u8> tail) {
        server.init_server(link, CaptureTransport::kPeer, NetAddress::loopback(2), {});
        std::vector<u8> bytes = {2, 0x47, 0x52, 0x49, 0x4D, 1, 0, 0, 0};
        bytes.insert(bytes.end(), tail.begin(), tail.end());
        return deliver(server, {NetChannel::Reliable, bytes});
    };
    std::vector<u8> long_data(66, 'x');
    long_data[0] = 0;
    long_data[1] = 64;
    for (const std::vector<u8>& tail : {std::vector<u8>{200, 'a'}, std::vector<u8>{0, 1, '\n'}, long_data}) {
        const NetMessage m = hello(tail);
        CHECK(m.type == NetMessageType::Disconnected);
        CHECK(m.reason == kNetDisconnectProtocolError);
    }
    NetMessage m = hello({4, 'a', '\n', 0x1B, 'b', 0});  // control characters in names are neutralised
    REQUIRE(m.type == NetMessageType::ClientHello);
    CHECK(std::string(m.text) == "a??b");
    m = deliver(server, {NetChannel::Reliable, {5, 1}});  // data before accept()
    CHECK(m.type == NetMessageType::Disconnected);
    server.init_server(link, CaptureTransport::kPeer, NetAddress::loopback(2), {});
    CHECK(deliver(server, {NetChannel::Reliable, {2, 0x47, 0x52}}).reason == kNetDisconnectProtocolMismatch);

    CapturedPair p(0, 2);  // a client of version 2
    CHECK(deliver(p.server, p.client_link.take().at(0)).reason == kNetDisconnectProtocolMismatch);
    CHECK(p.server.state() == NetConnectionState::Disconnected);
    m = deliver(p.client, p.server_link.take().at(0));
    CHECK(m.type == NetMessageType::Rejected);
    CHECK(m.reason == kNetDisconnectProtocolMismatch);
    CHECK(std::string(m.text).find("mismatch (server 1, client 2)") != std::string::npos);
    CHECK(p.client.state() == NetConnectionState::Disconnected);
}

TEST_CASE("connection: traffic, acks and RTT over loopback") {
    Link link;
    link.connect();
    for (int tick = 0; tick < 128; ++tick) {  // the server polls 10 ms after the client sent, and answers at once
        REQUIRE(link.client.send_unreliable("cmd", 3));
        link.clock.advance(0.010);
        link.pump();
        REQUIRE(link.server.send_unreliable("snap", 4));
        link.clock.advance(1.0 / 64.0 - 0.010);
        link.pump();
    }
    CHECK(link.at_server.size() == 128);
    CHECK(link.at_client.size() == 128);
    CHECK(link.at_server.back().data == "cmd");
    CHECK(link.at_client.back().data == "snap");
    for (const NetStats& s : {link.client.stats(), link.server.stats()}) {
        CHECK(s.rtt_samples > 120);
        CHECK(s.rtt_ms == doctest::Approx(1000.0 / 64.0).epsilon(0.02));
        CHECK(s.jitter_ms < 1.0f);
        CHECK(s.loss_out_pct == 0.0f);
        CHECK(s.packets_out_per_sec == doctest::Approx(64.0).epsilon(0.05));
        CHECK(s.packets_in_per_sec == doctest::Approx(64.0).epsilon(0.05));
        CHECK(s.acked_packets > 120);
    }
}

TEST_CASE("connection: keepalive keeps an idle link up, silence times it out") {
    NetConnectionConfig config;
    config.timeout_seconds = 2.0f;
    config.keepalive_seconds = 0.25f;
    Link link(config);
    link.connect();
    const u64 before = link.client.stats().total_packets_out;
    for (int i = 0; i < 100; ++i) {
        link.clock.advance(0.1);
        link.pump();
    }
    CHECK(link.at_client.empty());  // keepalives do not reach the application
    CHECK(link.at_server.empty());
    CHECK(link.client.is_connected());
    CHECK(link.server.is_connected());
    const u64 keepalives = link.client.stats().total_packets_out - before;
    CHECK(keepalives >= 30);
    CHECK(keepalives <= 45);
    CHECK(link.client.stats().acked_packets > 20);

    int silent = 0;  // tenths of a second in which the client does not run
    for (; link.at_server.empty() && silent < 30; ++silent) {
        link.clock.advance(0.1);
        link.pump_server();
    }
    CHECK(silent >= 20);
    CHECK(silent <= 22);
    REQUIRE(link.at_server.size() == 1);
    CHECK(link.at_server[0].type == NetMessageType::Disconnected);
    CHECK(link.at_server[0].reason == kNetDisconnectTimeout);
    link.pump();  // the client learns the reason from the server
    REQUIRE(link.at_client.size() == 1);
    CHECK(link.at_client[0].type == NetMessageType::Disconnected);
    CHECK(link.at_client[0].reason == kNetDisconnectTimeout);
    CHECK(link.at_client[0].text == "timed out");
}

TEST_CASE("connection: a disconnect carries its reason after the last data; the application may reject") {
    Link link;
    link.connect();
    REQUIRE(link.client.send_reliable("last", 4));
    link.client.disconnect(kNetDisconnectUser + 9, "rage quit");
    CHECK(link.client.state() == NetConnectionState::Disconnected);
    CHECK_FALSE(link.client.send_reliable("x", 1));
    link.pump();
    REQUIRE(link.at_server.size() == 2);
    CHECK(link.at_server[0].data == "last");
    CHECK(link.at_server[1].type == NetMessageType::Disconnected);
    CHECK(link.at_server[1].reason == kNetDisconnectUser + 9);
    CHECK(link.at_server[1].text == "rage quit");
    CHECK(link.server.state() == NetConnectionState::Disconnected);
    CHECK(link.server.disconnect_reason() == kNetDisconnectUser + 9);

    Link refused;
    refused.auto_accept = false;
    refused.pump();
    refused.pump();
    REQUIRE(refused.at_server.size() == 1);
    CHECK(refused.server.state() == NetConnectionState::PendingAccept);
    CHECK_FALSE(refused.server.send_unreliable("x", 1));
    refused.server.reject(kNetDisconnectServerFull, "server is full");
    refused.pump();
    REQUIRE(refused.at_client.size() == 1);
    CHECK(refused.at_client[0].type == NetMessageType::Rejected);
    CHECK(refused.at_client[0].reason == kNetDisconnectServerFull);
    CHECK(refused.at_client[0].text == "server is full");
    CHECK(refused.client.state() == NetConnectionState::Disconnected);
    CHECK(refused.server_transport.peers(nullptr, 0) == 0);
}

TEST_CASE("connection: loss statistics match the configured rate") {
    FakeNetSettings fake;
    fake.loss_pct = 10.0f;
    fake.lag_ms = 25.0f;
    Link link({}, fake);
    std::map<u16, bool> outcomes;
    link.client.set_delivery_callback(
        [](void* user, u16 sequence, bool delivered) {
            (*static_cast<std::map<u16, bool>*>(user))[sequence] = delivered;
        },
        &outcomes);
    for (int tick = 0; tick < 64 * 8; ++tick) {
        link.pump_server();
        if (link.server.is_connected()) link.server.send_unreliable("snap", 4);
        link.pump();
        if (link.client.is_connected()) link.client.send_unreliable("cmd", 3);
        link.client_transport.flush();
        link.clock.advance(1.0 / 64.0);
    }
    REQUIRE(link.client.is_connected());
    const NetStats& s = link.client.stats();
    const double resolved = s.acked_packets + s.lost_packets;
    CHECK(resolved > 400);
    CHECK(std::fabs(s.lost_packets / resolved - 0.10) < 0.035);
    CHECK(s.loss_out_pct == doctest::Approx(10.0f).epsilon(0.5));
    link.server.update(nullptr);  // the receiver sees the same loss as gaps
    CHECK(link.server.stats().loss_in_pct > 3.0f);
    CHECK(link.server.stats().loss_in_pct < 20.0f);
    // The 25 ms of lag end at the second flush after the send; the server reads the command a tick later.
    CHECK(s.rtt_ms == doctest::Approx(3000.0 / 64.0).epsilon(0.02));
    size_t lost = 0;  // every outcome was reported once
    for (const auto& [sequence, delivered] : outcomes) {
        lost += delivered ? 0 : 1;
        const NetAckState state = link.client.ack_state(sequence);
        if (state != NetAckState::Unknown) CHECK(state == (delivered ? NetAckState::Acked : NetAckState::Lost));
    }
    CHECK(lost == s.lost_packets);
}

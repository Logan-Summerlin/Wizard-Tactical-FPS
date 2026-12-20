// Fuzz target: engine/net connection protocol (engine/net/connection.h) and
// address parsing (NetAddress::parse). The remote peer is hostile: every
// received packet comes from the input.
//
// Input: the first line (up to '\n', at most 64 bytes) is parsed as a
// NetAddress; byte 0 of the rest picks client or server role, then a stream
// of operations drives one NetConnection over an in-memory transport with a
// manual clock: raw reliable/unreliable packets, well-formed Hello / Welcome /
// unreliable headers with fuzzed fields (to get past the handshake quickly),
// transport Connected/Disconnected events, events of other peers, clock
// advances with update() (keepalive, timeout), application sends,
// accept/reject, ack queries, disconnect and reset/re-init.
// Checks: messages only point into the packet that produced them, texts are
// NUL-terminated and bounded, the state machine only reports Connected
// traffic in the Connected state, and nothing is sent after Disconnected.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "engine/net/connection.h"
#include "engine/net/net_types.h"
#include "engine/net/transport.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

constexpr PeerId kPeer = 7;
constexpr PeerId kOtherPeer = 9;

class FuzzTransport final : public Transport {
public:
    const char* name() const override { return "fuzz"; }
    Status listen(u16, u32) override { return {}; }
    Status connect(const NetAddress&, PeerId* out_peer) override {
        if (out_peer) *out_peer = kPeer;
        return {};
    }
    bool send(PeerId peer, NetChannel channel, const void* data, u32 size) override {
        check(peer == kPeer);
        check(data != nullptr && size > 0);
        check(channel == NetChannel::Reliable ? size <= kNetMaxMessageSize : size <= kNetMaxUnreliableSize);
        ++sends;
        last_size = size;
        return send_ok;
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
    NetAddress local_address() const override { return NetAddress::loopback(1); }

    u32 sends = 0;
    u32 disconnects = 0;
    u32 last_size = 0;
    bool send_ok = true;
};

u32 g_deliveries = 0;

void on_delivery(void* user, u16 sequence, bool delivered) {
    (void)user;
    (void)sequence;
    (void)delivered;
    ++g_deliveries;
}

void check_message(const NetMessage& m, const u8* packet, u32 packet_size, const NetConnection& c) {
    check(m.text != nullptr);
    check(std::strlen(m.text) <= 255);
    switch (m.type) {
        case NetMessageType::Unreliable:
        case NetMessageType::Reliable:
            check(c.state() == NetConnectionState::Connected);
            check(m.data != nullptr && m.size > 0);
            check(packet != nullptr && m.data >= packet && m.data + m.size <= packet + packet_size);
            break;
        case NetMessageType::Disconnected:
        case NetMessageType::Rejected: check(c.state() == NetConnectionState::Disconnected); break;
        case NetMessageType::ClientHello:
            check(c.state() == NetConnectionState::PendingAccept && !c.is_client());
            break;
        case NetMessageType::Connected: check(c.state() == NetConnectionState::Connected && c.is_client()); break;
        case NetMessageType::None: check(m.data == nullptr); break;
    }
}

void put_u16(u8* p, u16 v) { std::memcpy(p, &v, 2); }
void put_u32(u8* p, u32 v) { std::memcpy(p, &v, 4); }

// Address parsing: the first line of the input (at most 64 bytes of it).
void check_address_parsing(grim_fuzz::Reader& in) {
    const std::string_view line = in.until('\n').substr(0, 64);
    NetAddress addr = NetAddress::from_octets(1, 2, 3, 4, 5);
    const NetAddress before = addr;
    if (NetAddress::parse(line, &addr, 27500)) {
        check(addr.is_valid());
        char text[40];
        const usize n = addr.format(text, sizeof(text));
        check(n == std::strlen(text));
        NetAddress again;
        check(NetAddress::parse(text, &again, 1) && again == addr);  // format/parse round trip
    } else {
        check(addr == before);  // unchanged on failure
    }
}

// One NetConnection under test, driven over the in-memory transport with a
// manual clock. Bit 0 of `role` picks client or server.
struct Session {
    FuzzTransport transport;
    ManualNetClock clock{1000.0};
    NetConnectionConfig config;
    u8 role = 0;
    bool client = false;
    NetConnection conn;
    u8 packet[1400];  // the packet of the event being delivered
    NetMessage msg;

    explicit Session(u8 role_byte);
    void init();
    bool remote_event(u8 op, grim_fuzz::Reader& in, NetEvent* out);
    void local_operation(u8 op, grim_fuzz::Reader& in);
    void deliver(const NetEvent& ev);
};

Session::Session(u8 role_byte) : role(role_byte), client((role_byte & 1u) != 0) {
    config.clock = &clock;
    config.timeout_seconds = 5.0f;
    config.initial_sequence = static_cast<u16>(role * 257u);
    conn.set_delivery_callback(&on_delivery, nullptr);
    init();
}

// (Re)initialises the connection for its role.
void Session::init() {
    if (client) {
        conn.init_client(transport, kPeer, config, "fuzzer", (role & 2u) != 0);
    } else {
        conn.init_server(transport, kPeer, NetAddress::localhost(27500), config);
    }
}

// Operations 0..6 are events from the transport: a packet from the peer (raw
// bytes, or a well-formed unreliable / Hello / Welcome header with fuzzed
// fields), a transport connect or disconnect, or a packet of another peer.
// Builds the event in `out` (its data is `packet`) and returns true; returns
// false, with nothing read from the input, for any other operation.
bool Session::remote_event(u8 op, grim_fuzz::Reader& in, NetEvent* out) {
    NetEvent ev;
    ev.type = NetEventType::Received;
    ev.peer = kPeer;
    ev.address = NetAddress::localhost(27500);
    u32 n = 0;
    switch (op % 14u) {
        case 0:
        case 1: {
            const std::string_view p = in.chunk8();
            std::memcpy(packet, p.data(), p.size());
            n = static_cast<u32>(p.size());
            ev.channel = (op % 14u) == 0 ? NetChannel::Reliable : NetChannel::Unreliable;
            break;
        }
        case 2: {
            // Unreliable header with fuzzed fields + payload.
            packet[0] = static_cast<u8>(1u | (in.u8() & 0xF0u));
            put_u16(packet + 1, in.u16());
            put_u16(packet + 3, in.u16());
            put_u32(packet + 5, in.u32());
            packet[9] = in.u8();
            const std::string_view p = in.chunk8();
            std::memcpy(packet + 10, p.data(), p.size());
            n = 10u + static_cast<u32>(p.size());
            ev.channel = NetChannel::Unreliable;
            break;
        }
        case 3: {
            // Hello: magic, version (mostly the right one), name.
            packet[0] = 2;
            put_u32(packet + 1, kNetHandshakeMagic);
            put_u32(packet + 5, (in.u8() & 0x80u) ? in.u32() : config.protocol_version);
            const std::string_view name = in.chunk8().substr(0, 40);
            packet[9] = static_cast<u8>(name.size());
            std::memcpy(packet + 10, name.data(), name.size());
            n = 10u + static_cast<u32>(name.size());
            packet[n++] = 0;
            ev.channel = NetChannel::Reliable;
            break;
        }
        case 4: {
            // Welcome: magic, version, client id, tick rate, info.
            packet[0] = 3;
            put_u32(packet + 1, kNetHandshakeMagic);
            put_u32(packet + 5, (in.u8() & 0x80u) ? in.u32() : config.protocol_version);
            put_u32(packet + 9, in.u32());
            put_u16(packet + 13, in.u16());
            const std::string_view info = in.chunk8();
            put_u16(packet + 15, static_cast<u16>(info.size()));
            std::memcpy(packet + 17, info.data(), info.size());
            n = 17u + static_cast<u32>(info.size());
            ev.channel = NetChannel::Reliable;
            break;
        }
        case 5:
            ev.type = (in.u8() & 1u) ? NetEventType::Connected : NetEventType::Disconnected;
            ev.reason = in.u32();
            break;
        case 6:
            ev.peer = kOtherPeer;
            ev.channel = NetChannel::Reliable;
            packet[0] = 6;
            n = 1;
            break;
        default: return false;
    }
    ev.data = n ? packet : nullptr;
    ev.size = n;
    *out = ev;
    return true;
}

// Operations 7..13 act on the connection itself: time passing with update(),
// application sends, accept / reject, ack queries, disconnect, a transport
// that refuses to send, and reset + re-init.
void Session::local_operation(u8 op, grim_fuzz::Reader& in) {
    switch (op % 14u) {
        case 7: {
            clock.advance(static_cast<f64>(in.u16()) * 0.001);
            const bool had = conn.update(&msg);
            check_message(msg, nullptr, 0, conn);
            if (had) check(msg.type == NetMessageType::Disconnected);
            break;
        }
        case 8: {
            const std::string_view p = in.chunk8();
            const NetConnectionState st = conn.state();
            u16 seq = 0;
            const bool sent = (op & 0x80u) ? conn.send_reliable(p.data(), static_cast<u32>(p.size()))
                                           : conn.send_unreliable(p.data(), static_cast<u32>(p.size()), &seq);
            if (sent) check(st == NetConnectionState::Connected && !p.empty());
            break;
        }
        case 9:
            if (op & 0x80u) {
                const bool ok = conn.accept(in.u32(), in.u16(), in.chunk8());
                if (ok) check(conn.state() == NetConnectionState::Connected);
            } else {
                conn.reject(in.u32(), in.chunk8());
                check(conn.state() == NetConnectionState::Disconnected || conn.is_client());
            }
            break;
        case 10:
            grim_fuzz::consume(conn.ack_state(in.u16()));
            conn.note_choked(in.u8());
            grim_fuzz::consume(conn.stats().rtt_ms);
            break;
        case 11:
            conn.disconnect(in.u32(), in.chunk8());
            check(conn.state() == NetConnectionState::Disconnected);
            break;
        case 12: transport.send_ok = (in.u8() & 3u) != 0; break;
        default:
            conn.reset();
            check(conn.state() == NetConnectionState::Disconnected);
            init();
            break;
    }
}

// Hands an event to the connection and checks what it reports.
void Session::deliver(const NetEvent& ev) {
    const u32 sends_before = transport.sends;
    const NetConnectionState before = conn.state();
    const bool got = conn.process(ev, &msg);
    check_message(msg, ev.data, ev.size, conn);
    if (!got) check(msg.type == NetMessageType::None);
    if (ev.peer != kPeer) check(!got && conn.state() == before);
    if (before == NetConnectionState::Disconnected) check(!got && transport.sends == sends_before);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim_fuzz::Reader in(data, size);
    check_address_parsing(in);

    Session s(in.u8());
    for (int ops = 0; ops < 512 && !in.empty(); ++ops) {
        const u8 op = in.u8();
        NetEvent ev;
        if (s.remote_event(op, in, &ev)) {
            s.deliver(ev);
        } else {
            s.local_operation(op, in);
        }
    }
    s.conn.reset();
    g_deliveries = 0;
    return 0;
}

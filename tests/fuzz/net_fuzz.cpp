// Fuzz target: the connection protocol of engine/net/connection.h and NetAddress::parse. Input: an address line, a role
// byte, then operations (transport events and calls on the connection). Checks: messages only point into the packet that
// produced them, traffic is only reported in the Connected state, and nothing is sent after Disconnected.
#include "engine/net/connection.h"

#include <cstring>
#include <string_view>

#include "engine/net/net_types.h"
#include "engine/net/transport.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

constexpr PeerId kPeer = 7;
constexpr PeerId kOtherPeer = 9;

class FuzzTransport final : public Transport {
public:
    const char* name() const override { return "fuzz"; }
    Status listen(u16, u32) override { return {}; }
    Status connect(const NetAddress&, PeerId*) override { return {}; }
    bool send(PeerId peer, NetChannel channel, const void* data, u32 size) override {
        check(peer == kPeer);
        check(data != nullptr && size > 0);
        check(size <= (channel == NetChannel::Reliable ? kNetMaxMessageSize : kNetMaxUnreliableSize));
        ++sends;
        return send_ok;
    }
    void disconnect(PeerId, u32) override {}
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
    bool send_ok = true;
};

void check_message(const NetMessage& m, const u8* packet, u32 packet_size, const NetConnection& c) {
    check(m.text != nullptr && std::strlen(m.text) <= 255);
    const NetConnectionState state = c.state();
    switch (m.type) {
        case NetMessageType::Unreliable:
        case NetMessageType::Reliable:
            check(state == NetConnectionState::Connected);
            check(m.data != nullptr && m.size > 0);
            check(packet != nullptr && m.data >= packet && m.data + m.size <= packet + packet_size);
            break;
        case NetMessageType::Disconnected:
        case NetMessageType::Rejected: check(state == NetConnectionState::Disconnected); break;
        case NetMessageType::ClientHello: check(state == NetConnectionState::PendingAccept && !c.is_client()); break;
        case NetMessageType::Connected: check(state == NetConnectionState::Connected && c.is_client()); break;
        case NetMessageType::None: check(m.data == nullptr); break;
    }
}

void check_address_parsing(std::string_view line) {
    NetAddress addr = NetAddress::from_octets(1, 2, 3, 4, 5);
    const NetAddress before = addr;
    if (!NetAddress::parse(line, &addr, 27500)) {
        check(addr == before);  // unchanged on failure
        return;
    }
    check(addr.is_valid());
    char text[40];
    check(addr.format(text, sizeof(text)) == std::strlen(text));
    NetAddress again;
    check(NetAddress::parse(text, &again, 1) && again == addr);
}

// The packet of the event being delivered.
struct Packet {
    u8 bytes[1400];
    u32 size = 0;

    template <typename T>
    void put(T v) {
        std::memcpy(bytes + size, &v, sizeof(v));
        size += sizeof(v);
    }
    void put(std::string_view s) {
        std::memcpy(bytes + size, s.data(), s.size());
        size += static_cast<u32>(s.size());
    }
};

// One NetConnection under test, driven with a manual clock. Bit 0 of `role` picks client or server.
struct Session {
    FuzzTransport transport;
    ManualNetClock clock{1000.0};
    NetConnectionConfig config;
    u8 role;
    NetConnection conn;
    Packet packet;
    NetMessage msg;

    explicit Session(u8 role_byte) : role(role_byte) {
        config.clock = &clock;
        config.timeout_seconds = 5.0f;
        config.initial_sequence = static_cast<u16>(role * 257u);
        conn.set_delivery_callback([](void*, u16, bool) {}, nullptr);
        init();
    }
    void init() {
        if ((role & 1u) != 0) {
            conn.init_client(transport, kPeer, config, "fuzzer", (role & 2u) != 0);
        } else {
            conn.init_server(transport, kPeer, NetAddress::localhost(27500), config);
        }
    }
    void handshake_header(u8 type, Reader& in);
    bool remote_event(u8 op, Reader& in, NetEvent* ev);
    void local_operation(u8 op, Reader& in);
    void deliver(const NetEvent& ev);
};

// Type, magic and version (mostly the right one).
void Session::handshake_header(u8 type, Reader& in) {
    packet.put(type);
    packet.put(kNetHandshakeMagic);
    packet.put((in.u8() & 0x80u) ? u32{in.u32()} : u32{config.protocol_version});
}

// Operations 0..6 are events from the transport: a packet from the peer (raw bytes, or a well-formed unreliable / Hello
// / Welcome header with fuzzed fields), a transport connect or disconnect, or a packet of another peer.
bool Session::remote_event(u8 op, Reader& in, NetEvent* ev) {
    ev->type = NetEventType::Received;
    ev->peer = kPeer;
    ev->address = NetAddress::localhost(27500);
    ev->channel = NetChannel::Reliable;
    packet.size = 0;
    switch (op % 14u) {
        case 0:
        case 1:
            packet.put(in.chunk8());
            if (op % 14u == 1) ev->channel = NetChannel::Unreliable;
            break;
        case 2:
            packet.put(static_cast<u8>(1u | (in.u8() & 0xF0u)));
            packet.put(in.u16());
            packet.put(in.u16());
            packet.put(in.u32());
            packet.put(in.u8());
            packet.put(in.chunk8());
            ev->channel = NetChannel::Unreliable;
            break;
        case 3: {
            handshake_header(2, in);
            const std::string_view name = in.chunk8().substr(0, 40);
            packet.put(static_cast<u8>(name.size()));
            packet.put(name);
            packet.put(u8{0});
            break;
        }
        case 4: {
            handshake_header(3, in);
            packet.put(in.u32());  // client id
            packet.put(in.u16());  // tick rate
            const std::string_view info = in.chunk8();
            packet.put(static_cast<u16>(info.size()));
            packet.put(info);
            break;
        }
        case 5:
            ev->type = in.boolean() ? NetEventType::Connected : NetEventType::Disconnected;
            ev->reason = in.u32();
            break;
        case 6:
            ev->peer = kOtherPeer;
            packet.put(u8{6});
            break;
        default: return false;
    }
    ev->data = packet.size ? packet.bytes : nullptr;
    ev->size = packet.size;
    return true;
}

// Operations 7..13 act on the connection itself.
void Session::local_operation(u8 op, Reader& in) {
    const bool variant = (op & 0x80u) != 0;
    switch (op % 14u) {
        case 7: {
            clock.advance(static_cast<f64>(in.u16()) * 0.001);
            const bool got = conn.update(&msg);
            check_message(msg, nullptr, 0, conn);
            check(!got || msg.type == NetMessageType::Disconnected);
            break;
        }
        case 8: {
            const std::string_view p = in.chunk8();
            const u32 size = static_cast<u32>(p.size());
            const bool connected = conn.state() == NetConnectionState::Connected;
            u16 seq = 0;
            const bool sent = variant ? conn.send_reliable(p.data(), size) : conn.send_unreliable(p.data(), size, &seq);
            check(!sent || (connected && size > 0));
            break;
        }
        case 9:
            if (variant) {
                const u32 client_id = in.u32();
                const u16 tick_rate = in.u16();
                const bool ok = conn.accept(client_id, tick_rate, in.chunk8());
                check(!ok || conn.state() == NetConnectionState::Connected);
            } else {
                const u32 reason = in.u32();
                conn.reject(reason, in.chunk8());
                check(conn.state() == NetConnectionState::Disconnected || conn.is_client());
            }
            break;
        case 10:
            consume(conn.ack_state(in.u16()));
            conn.note_choked(in.u8());
            consume(conn.stats().rtt_ms);
            break;
        case 11: {
            const u32 reason = in.u32();
            conn.disconnect(reason, in.chunk8());
            check(conn.state() == NetConnectionState::Disconnected);
            break;
        }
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
    check(got || msg.type == NetMessageType::None);
    if (ev.peer != kPeer) check(!got && conn.state() == before);
    if (before == NetConnectionState::Disconnected) check(!got && transport.sends == sends_before);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string_view rest = as_text(data, size);
    check_address_parsing(next_part(rest, '\n').substr(0, 64));
    Reader in(reinterpret_cast<const u8*>(rest.data()), rest.size());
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
    return 0;
}

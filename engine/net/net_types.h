// Fundamental networking types shared by every transport and the connection
// layer (docs/design/net.md).
//
//   NetAddress     IPv4 host:port, or the in-process "loopback" pseudo address
//   PeerId         transport-assigned id of one connection (stable for its life)
//   NetChannel     Unreliable (sequenced: older packets dropped) or Reliable
//                  (ordered, never lost)
//   NetEvent       Connected / Disconnected / Received, as returned by
//                  Transport::poll()
//   NetPeerStats   per-peer counters kept by a transport
//   NetClock       time source (real or manual) so conditioning, statistics
//                  and timeouts are testable without sleeping
//
// Limits (PROJECT_PLAN 3.6, ADR-0008): one unreliable message is one datagram
// of at most kNetMaxUnreliableSize (1,200) payload bytes; reliable messages
// may be up to kNetMaxMessageSize bytes and are fragmented by the transport.
#pragma once

#include <span>
#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/types.h"

namespace grim {

// ---------------------------------------------------------------------------
// Limits and constants
// ---------------------------------------------------------------------------

// Default UDP port of servers (`-port` / `sv_port` override it in the game).
inline constexpr u16 kNetDefaultPort = 27500;

// Largest unreliable message (one datagram of game payload, PROJECT_PLAN 3.6).
inline constexpr u32 kNetMaxUnreliableSize = 1200;

// Largest reliable message. Larger game data (e.g. an initial gamestate) must
// be split by the caller. Also bounds what a hostile peer can make us buffer.
inline constexpr u32 kNetMaxMessageSize = 256 * 1024;

// Upper bound for Transport::listen(max_peers) (PeerId slot index is 12 bits).
inline constexpr u32 kNetMaxPeers = 4095;

// ---------------------------------------------------------------------------
// PeerId
// ---------------------------------------------------------------------------

// Identifies one connection on one transport. Assigned when the connection is
// created (connect() on the client, the Connected event on the server) and
// never reused for another connection while the transport lives (a slot index
// plus a per-slot generation). 0 is never a valid id.
using PeerId = u32;
inline constexpr PeerId kInvalidPeerId = 0;

// ---------------------------------------------------------------------------
// Channels
// ---------------------------------------------------------------------------

enum class NetChannel : u8 {
    Unreliable = 0,  // may be lost; sequenced: older than the newest received is dropped
    Reliable = 1,    // never lost (while connected), delivered in send order
};
inline constexpr u32 kNetChannelCount = 2;

const char* net_channel_name(NetChannel channel);  // "unreliable" / "reliable"

// ---------------------------------------------------------------------------
// Disconnect reasons
// ---------------------------------------------------------------------------
//
// Transports carry a 32-bit reason with every disconnect. Values below
// kNetDisconnectUser are engine reasons; the game may use any value from
// kNetDisconnectUser upward.
enum NetDisconnectReason : u32 {
    kNetDisconnectNone = 0,              // unspecified
    kNetDisconnectTimeout = 1,           // nothing heard from the peer for too long
    kNetDisconnectClosed = 2,            // the remote closed the connection normally
    kNetDisconnectProtocolMismatch = 3,  // transport protocol id or protocol version differ
    kNetDisconnectServerFull = 4,        // no free peer slot
    kNetDisconnectRejected = 5,          // the handshake was refused by the server
    kNetDisconnectKicked = 6,            // removed by an administrator
    kNetDisconnectShutdown = 7,          // the remote transport shut down
    kNetDisconnectProtocolError = 8,     // malformed or unexpected message
    kNetDisconnectUnreachable = 9,       // no server at the address (loopback)
    kNetDisconnectUser = 256,            // first application-defined reason
};

// Short name of an engine reason ("timeout", "server full", ...), or "user"
// for values >= kNetDisconnectUser, "unknown" otherwise.
const char* net_disconnect_reason_name(u32 reason);

// ---------------------------------------------------------------------------
// NetAddress
// ---------------------------------------------------------------------------

struct NetAddress {
    enum class Kind : u8 {
        None,      // invalid / unset
        Loopback,  // in-process LoopbackTransport (port = endpoint number, informational)
        Ipv4,      // UDP over IPv4
    };

    Kind kind = Kind::None;
    u16 port = 0;
    u32 ipv4 = 0;  // host byte order: 127.0.0.1 == 0x7F000001; 0 = any interface

    static constexpr NetAddress loopback(u16 endpoint = 0) {
        NetAddress a;
        a.kind = Kind::Loopback;
        a.port = endpoint;
        return a;
    }
    static constexpr NetAddress from_ipv4(u32 host_order_ip, u16 port) {
        NetAddress a;
        a.kind = Kind::Ipv4;
        a.ipv4 = host_order_ip;
        a.port = port;
        return a;
    }
    static constexpr NetAddress from_octets(u8 a, u8 b, u8 c, u8 d, u16 port) {
        return from_ipv4((static_cast<u32>(a) << 24) | (static_cast<u32>(b) << 16) | (static_cast<u32>(c) << 8) |
                             static_cast<u32>(d),
                         port);
    }
    // 0.0.0.0:port (bind to every interface).
    static constexpr NetAddress any(u16 port = 0) { return from_ipv4(0, port); }
    // 127.0.0.1:port.
    static constexpr NetAddress localhost(u16 port) { return from_ipv4(0x7F000001u, port); }

    bool is_valid() const { return kind != Kind::None; }
    bool is_loopback() const { return kind == Kind::Loopback; }
    bool is_ipv4() const { return kind == Kind::Ipv4; }

    // Parses (surrounding whitespace ignored, case-insensitive keywords):
    //   "loopback" / "loopback:<n>"   the in-process pseudo address
    //   "localhost[:port]"            127.0.0.1
    //   "a.b.c.d[:port]"              dotted decimal, each octet 0..255
    // A missing port becomes `default_port`. Ports are 0..65535 (0 = any,
    // only meaningful for binding). Host names are not resolved here (see
    // EnetTransport::resolve). Returns false and leaves *out unchanged on
    // malformed text.
    static bool parse(std::string_view text, NetAddress* out, u16 default_port = kNetDefaultPort);

    // "loopback", "loopback:3", "127.0.0.1:27500" or "none". Returns the
    // length written (truncated to cap - 1, always NUL-terminated when cap > 0).
    usize format(char* out, usize cap) const;
    FixedString<32> to_string() const;

    bool operator==(const NetAddress& other) const {
        return kind == other.kind && port == other.port && ipv4 == other.ipv4;
    }
    bool operator!=(const NetAddress& other) const { return !(*this == other); }
};

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

enum class NetEventType : u8 {
    None,
    Connected,     // a connection is established (client: the server accepted us)
    Disconnected,  // the connection is gone (reason); never sent for a local disconnect()
    Received,      // a message arrived (channel, data, size)
};

const char* net_event_type_name(NetEventType type);

struct NetEvent {
    NetEventType type = NetEventType::None;
    NetChannel channel = NetChannel::Unreliable;  // Received
    PeerId peer = kInvalidPeerId;
    u32 reason = 0;            // Disconnected: NetDisconnectReason or an application value
    NetAddress address;        // remote address of the peer
    const u8* data = nullptr;  // Received: valid until the next poll() on the same transport
    u32 size = 0;

    std::span<const u8> payload() const { return std::span<const u8>(data, size); }
};

// ---------------------------------------------------------------------------
// Per-peer transport statistics
// ---------------------------------------------------------------------------

// Counters a transport keeps for each connection. Byte and packet counts are
// application messages (payload bytes), not datagrams on the wire. RTT and loss
// come from the transport itself (ENet's reliable-command estimates; zero for
// loopback); NetConnection keeps its own, finer statistics (NetStats).
struct NetPeerStats {
    f32 rtt_ms = 0.0f;
    f32 rtt_variance_ms = 0.0f;
    f32 packet_loss = 0.0f;  // 0..1
    u32 mtu = 0;             // datagram size limit of the link (0 = not applicable)
    u64 bytes_in = 0;
    u64 bytes_out = 0;
    u64 packets_in = 0;
    u64 packets_out = 0;
};

// ---------------------------------------------------------------------------
// Time source
// ---------------------------------------------------------------------------

// Monotonic seconds. The network layer never reads the OS clock directly, so
// tests drive conditioning, keepalives, timeouts and rates with a manual clock.
class NetClock {
public:
    virtual ~NetClock() = default;
    virtual f64 now() const = 0;
};

// grim::time_seconds().
const NetClock& net_real_clock();

// A clock that only moves when told to (tests, simulations, replays).
class ManualNetClock final : public NetClock {
public:
    explicit ManualNetClock(f64 start = 0.0) : now_(start) {}
    f64 now() const override { return now_; }
    void set(f64 seconds) { now_ = seconds; }
    void advance(f64 seconds) { now_ += seconds; }

private:
    f64 now_;
};

}  // namespace grim

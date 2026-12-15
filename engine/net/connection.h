// NetConnection: one connection's protocol state on top of a Transport.
//
// Responsibilities (docs/design/net.md has the wire format):
//   * Handshake. The client sends Hello{protocol_version, client_name}; the
//     server answers Welcome{client id, tick rate, server info} or
//     Reject{reason, text}. A protocol version mismatch is rejected
//     automatically; otherwise the server application decides (accept() or
//     reject()) after seeing the Hello.
//   * Unreliable framing: every unreliable packet carries a 16-bit sequence
//     number, the newest sequence received from the peer (ack), 32 ack bits for
//     the sequences before it and the ack delay. The application learns which
//     of its packets arrived through a delivery callback (acked or lost) or by
//     querying ack_state(sequence). Packets older than the newest one received
//     (reordered or duplicated) are dropped and never acknowledged, so "acked"
//     always means "delivered to the peer's application".
//   * Reliable messages pass through the transport's reliable channel.
//   * Keepalive (an empty unreliable packet when nothing was sent for
//     keepalive_seconds) and timeout (nothing received for `net_timeout`
//     seconds, default 10).
//   * Clean disconnect with a reason code and text.
//   * NetStats: RTT, jitter, loss, rates, choke.
//
// Game payloads are opaque bytes. The connection never allocates: outgoing
// messages are framed on the stack (unreliable, small reliable) or in the
// thread's scratch arena (large reliable messages).
//
// Usage, client:
//   PeerId server;
//   transport.connect(address, &server);
//   connection.init_client(transport, server, config, "player");
//   loop: while (transport.poll(&ev)) if (connection.process(ev, &msg)) handle(msg);
//         if (connection.update(&msg)) handle(msg);      // keepalive, timeout
//         connection.send_unreliable(cmd_bytes, n);
//         transport.flush();
//
// Usage, server (one NetConnection per peer, routed by PeerId):
//   Connected event   -> connection.init_server(transport, ev.peer, ev.address, config)
//   other events      -> connection.process(ev, &msg)
//   msg ClientHello   -> connection.accept(client_id, tick_rate, info) or reject(...)
//   msg Disconnected  -> free the connection
//
// NetConnection objects are neither copyable nor movable (they are linked
// into the net_status registry while initialised); keep them in a Pool or a
// fixed array. Single-threaded, like transports.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/types.h"
#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"
#include "engine/net/transport.h"

namespace grim {

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

inline constexpr u32 kNetHandshakeMagic = 0x4D495247u;  // "GRIM" (little-endian bytes)
inline constexpr u32 kNetUnreliableHeaderSize = 10;      // type, seq, ack, ack bits, ack delay
inline constexpr u32 kNetMaxUnreliablePayload = kNetMaxUnreliableSize - kNetUnreliableHeaderSize;
inline constexpr u32 kNetMaxReliablePayload = kNetMaxMessageSize - 1;
inline constexpr u32 kNetAckBitCount = 32;               // sequences covered by ack bits
inline constexpr u32 kNetSentHistory = 256;              // sent-packet records kept for ack_state()
inline constexpr usize kNetMaxNameLength = 31;
inline constexpr usize kNetMaxServerInfoLength = 255;
inline constexpr usize kNetMaxReasonLength = 127;

// Sequence-number order with wraparound: true when `a` is newer than `b`
// (a is within 32767 steps after b).
constexpr bool net_sequence_newer(u16 a, u16 b) { return a != b && static_cast<u16>(a - b) < 0x8000u; }
// Signed distance a - b in [-32768, 32767].
constexpr i32 net_sequence_diff(u16 a, u16 b) { return static_cast<i16>(static_cast<u16>(a - b)); }

// `net_timeout` (seconds, default 10): a connection that hears nothing from its
// peer for this long is closed with kNetDisconnectTimeout.
f32 net_timeout_seconds();

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

enum class NetConnectionState : u8 {
    Disconnected,   // not initialised, closed, rejected or timed out
    Connecting,     // client: waiting for the transport connection
    Handshaking,    // client: Hello sent, waiting for Welcome; server: waiting for Hello
    PendingAccept,  // server: Hello received, the application must accept() or reject()
    Connected,      // handshake complete; unreliable traffic flows
};
const char* net_connection_state_name(NetConnectionState state);

enum class NetMessageType : u8 {
    None,
    ClientHello,   // server: a compatible client introduced itself (text = name); accept() or reject()
    Connected,     // client: the server welcomed us (text = server info, see welcome())
    Rejected,      // client: the server refused us (reason, text)
    Unreliable,    // payload on the unreliable channel (sequence = its number)
    Reliable,      // payload on the reliable channel
    Disconnected,  // the connection is closed (reason, text); stop using it
};
const char* net_message_type_name(NetMessageType type);

// A message for the application, produced by process() or update().
struct NetMessage {
    NetMessageType type = NetMessageType::None;
    u16 sequence = 0;             // Unreliable
    u32 reason = 0;               // Rejected / Disconnected
    const char* text = "";        // ClientHello: name; Connected: server info; Rejected/Disconnected: reason text
    const u8* data = nullptr;     // Unreliable / Reliable: valid until the next transport poll()
    u32 size = 0;
};

// What the client said in its Hello (server side).
struct NetHello {
    u32 protocol_version = 0;
    FixedString<kNetMaxNameLength + 1> client_name;
};

// What the server said in its Welcome (client side; also kept by the server).
struct NetWelcome {
    u32 client_id = 0;      // the server's id for this client (e.g. its PeerId)
    u16 tick_rate = 0;      // server simulation rate (64 or 128)
    FixedString<kNetMaxServerInfoLength + 1> server_info;
};

enum class NetAckState : u8 {
    Unknown,  // never sent, or too old to remember (more than kNetSentHistory packets ago)
    Pending,  // sent, fate not known yet
    Acked,    // the peer's application received it
    Lost,     // fell out of the ack window without being acknowledged
};

struct NetConnectionConfig {
    u32 protocol_version = 1;        // must match on both ends
    f32 timeout_seconds = 0.0f;      // 0 = the net_timeout cvar (read every update)
    f32 keepalive_seconds = 0.25f;   // empty unreliable packet after this much send silence
    u16 initial_sequence = 0;        // first unreliable sequence number we send
    const NetClock* clock = nullptr; // nullptr = net_real_clock()
};

// Called for every unreliable packet we sent once its fate is known:
// delivered == true when acknowledged, false when it fell out of the ack window.
using NetDeliveryFn = void (*)(void* user, u16 sequence, bool delivered);

// ---------------------------------------------------------------------------
// NetConnection
// ---------------------------------------------------------------------------

class NetConnection {
public:
    NetConnection();
    ~NetConnection();
    NetConnection(const NetConnection&) = delete;
    NetConnection& operator=(const NetConnection&) = delete;

    // Client: `server` is the PeerId returned by transport.connect(). The Hello
    // is sent when the transport reports Connected for that peer (pass the
    // event to process()), or immediately if already_connected is true.
    void init_client(Transport& transport, PeerId server, const NetConnectionConfig& config,
                     std::string_view client_name, bool already_connected = false);
    // Server: call on the transport's Connected event for `client`.
    void init_server(Transport& transport, PeerId client, const NetAddress& address,
                     const NetConnectionConfig& config);
    // Forgets everything without sending (use disconnect() first to be polite).
    void reset();

    // Feeds a transport event of this connection's peer. Returns true when
    // *out holds a message for the application. Events of other peers are
    // ignored (false).
    bool process(const NetEvent& event, NetMessage* out);
    // Keepalive, timeout and statistics; call once per frame/tick. Returns true
    // with a Disconnected message when the connection timed out.
    bool update(NetMessage* out);

    // Server: answers a ClientHello. accept() sends the Welcome and enters
    // Connected; reject() sends Reject{reason, text} and closes.
    bool accept(u32 client_id, u16 tick_rate, std::string_view server_info);
    void reject(u32 reason, std::string_view text);

    // Sends Disconnect{reason, text} (reliable), closes the transport peer
    // gracefully and enters Disconnected. No message is produced locally.
    void disconnect(u32 reason, std::string_view text);

    // Unreliable payload (1..kNetMaxUnreliablePayload bytes) in Connected
    // state. *out_sequence receives its sequence number (for ack tracking).
    bool send_unreliable(const void* data, u32 size, u16* out_sequence = nullptr);
    // Reliable payload (1..kNetMaxReliablePayload bytes) in Connected state.
    bool send_reliable(const void* data, u32 size);

    // Delivery notifications for unreliable packets (keepalives included).
    void set_delivery_callback(NetDeliveryFn fn, void* user) {
        delivery_fn_ = fn;
        delivery_user_ = user;
    }
    NetAckState ack_state(u16 sequence) const;
    bool is_acked(u16 sequence) const { return ack_state(sequence) == NetAckState::Acked; }

    // Rate-limiting hook for the snapshot sender (feeds NetStats::choke_pct).
    void note_choked(u32 count = 1);

    // -- State ----------------------------------------------------------------
    NetConnectionState state() const { return state_; }
    bool is_connected() const { return state_ == NetConnectionState::Connected; }
    bool is_client() const { return is_client_; }
    PeerId peer() const { return peer_; }
    Transport* transport() const { return transport_; }
    const NetAddress& address() const { return address_; }
    const NetHello& hello() const { return hello_; }
    const NetWelcome& welcome() const { return welcome_; }
    u32 disconnect_reason() const { return disconnect_reason_; }
    const char* disconnect_text() const { return disconnect_text_.c_str(); }
    const NetStats& stats() const { return stats_.stats(); }
    // Sequence number the next unreliable packet will carry.
    u16 next_sequence() const { return next_sequence_; }
    // Newest sequence delivered from the peer (valid when has_received()).
    u16 remote_sequence() const { return remote_sequence_; }
    bool has_received() const { return have_remote_; }
    // Seconds since anything was received from the peer.
    f64 time_since_receive() const;

    // Next initialised connection in the net_status registry.
    NetConnection* next_registered() const { return next_registered_; }

private:
    enum PacketType : u8 {
        kPacketUnreliable = 1,
        kPacketHello = 2,
        kPacketWelcome = 3,
        kPacketReject = 4,
        kPacketData = 5,
        kPacketDisconnect = 6,
    };

    struct SentRecord {
        f64 send_time = 0.0;
        u16 sequence = 0;
        bool valid = false;
        bool acked = false;
        bool resolved = false;
    };

    void init_common(Transport& transport, PeerId peer, const NetConnectionConfig& config);
    f64 now() const;
    bool send_raw(NetChannel channel, const u8* data, u32 size);
    bool send_unreliable_packet(const void* payload, u32 size, u16* out_sequence);
    bool send_reason_message(u8 type, u32 reason, std::string_view text);
    void send_hello();
    bool handle_reliable(const u8* data, u32 size, NetMessage* out);
    bool handle_unreliable(const u8* data, u32 size, NetMessage* out);
    void process_acks(u16 ack, u32 ack_bits, u8 ack_delay_quarter_ms, f64 now);
    void resolve_record(SentRecord& record, bool acked);
    // Closes locally: optionally tells the peer, closes the transport peer,
    // records the reason and fills *out with a Disconnected message.
    bool close(u32 reason, std::string_view text, bool notify_peer, NetMessage* out);
    void fill_disconnected(NetMessage* out) const;
    void register_self();
    void unregister_self();

    Transport* transport_ = nullptr;
    PeerId peer_ = kInvalidPeerId;
    NetAddress address_;
    NetConnectionConfig config_;
    NetConnectionState state_ = NetConnectionState::Disconnected;
    bool is_client_ = false;

    NetHello hello_;
    NetWelcome welcome_;
    u32 disconnect_reason_ = 0;
    FixedString<kNetMaxReasonLength + 1> disconnect_text_;

    // Unreliable sequencing.
    u16 next_sequence_ = 0;
    u16 remote_sequence_ = 0;
    u32 received_bits_ = 0;      // bit i: remote_sequence_ - 1 - i was delivered
    bool have_remote_ = false;
    f64 remote_receive_time_ = 0.0;  // when remote_sequence_ arrived (ack delay)
    SentRecord sent_[kNetSentHistory];
    u16 oldest_unresolved_ = 0;  // first sequence that may still be pending
    bool any_sent_ = false;

    f64 last_receive_time_ = 0.0;
    f64 last_unreliable_send_time_ = 0.0;
    NetStatsTracker stats_;

    NetDeliveryFn delivery_fn_ = nullptr;
    void* delivery_user_ = nullptr;

    bool registered_ = false;
    NetConnection* next_registered_ = nullptr;
    NetConnection* prev_registered_ = nullptr;
    friend struct NetRegistry;
};

// Invokes fn for every initialised connection (main thread; used by net_status).
void net_for_each_connection(void (*fn)(NetConnection& connection, void* user), void* user);

}  // namespace grim

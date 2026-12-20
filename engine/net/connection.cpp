// NetConnection: handshake, unreliable sequencing/acks, keepalive, timeout.
#include "engine/net/connection.h"

#include <cstring>

#include "engine/core/bitstream.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/net/net_registry.h"

namespace grim {

namespace {

Cvar net_timeout("net_timeout", "10", CVAR_NONE,
                 "Seconds without any packet from the peer before a connection is closed", 0.5f, 3600.0f);

constexpr u8 kUnreliableHasAck = 0x80;  // flag in the first byte of an unreliable packet
constexpr u8 kPacketTypeMask = 0x0F;
constexpr f64 kAckDelayUnit = 0.00025;  // ack delay is sent in quarter milliseconds
constexpr u32 kSmallFrame = 2048;       // reliable messages up to this size are framed on the stack

void put_u16(u8* p, u16 v) { std::memcpy(p, &v, sizeof(v)); }  // hosts are little-endian (bitstream.h)
void put_u32(u8* p, u32 v) { std::memcpy(p, &v, sizeof(v)); }
u16 get_u16(const u8* p) {
    u16 v;
    std::memcpy(&v, p, sizeof(v));
    return v;
}
u32 get_u32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

// Copies network text into a fixed string, replacing control characters so a
// hostile name cannot inject escape sequences or new lines into logs/console.
template <usize N>
void assign_sanitized(FixedString<N>& out, std::string_view text) {
    out.clear();
    for (char c : text) {
        const u8 b = static_cast<u8>(c);
        if (!out.append_char((b < 0x20 || b == 0x7F) ? '?' : c)) break;
    }
}

// Reads a u8-length-prefixed string (at most max_length bytes).
bool read_short_string(ByteReader& reader, usize max_length, std::string_view* out) {
    const u8 length = reader.read<u8>();
    if (reader.has_error() || length > max_length || reader.remaining() < length) return false;
    *out = std::string_view(reinterpret_cast<const char*>(reader.current()), length);
    reader.skip(length);
    return true;
}

}  // namespace

f32 net_timeout_seconds() { return net_timeout.f(); }

const char* net_connection_state_name(NetConnectionState state) {
    switch (state) {
        case NetConnectionState::Disconnected: return "disconnected";
        case NetConnectionState::Connecting: return "connecting";
        case NetConnectionState::Handshaking: return "handshaking";
        case NetConnectionState::PendingAccept: return "pending accept";
        case NetConnectionState::Connected: return "connected";
    }
    return "invalid";
}

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

NetConnection::NetConnection() = default;

NetConnection::~NetConnection() { unregister_self(); }

void NetConnection::register_self() {
    if (registered_) return;
    NetRegistry::add(this);
    registered_ = true;
}

void NetConnection::unregister_self() {
    if (!registered_) return;
    NetRegistry::remove(this);
    registered_ = false;
}

void NetConnection::reset() {
    unregister_self();
    transport_ = nullptr;
    peer_ = kInvalidPeerId;
    address_ = NetAddress{};
    config_ = NetConnectionConfig{};
    state_ = NetConnectionState::Disconnected;
    is_client_ = false;
    hello_ = NetHello{};
    welcome_ = NetWelcome{};
    disconnect_reason_ = 0;
    disconnect_text_.clear();
    next_sequence_ = 0;
    remote_sequence_ = 0;
    received_bits_ = 0;
    have_remote_ = false;
    remote_receive_time_ = 0.0;
    for (SentRecord& r : sent_) r = SentRecord{};
    oldest_unresolved_ = 0;
    any_sent_ = false;
    last_receive_time_ = 0.0;
    last_unreliable_send_time_ = 0.0;
    stats_.reset(0.0);
}

void NetConnection::init_common(Transport& transport, PeerId peer, const NetConnectionConfig& config) {
    const NetDeliveryFn fn = delivery_fn_;
    void* user = delivery_user_;
    reset();
    delivery_fn_ = fn;  // the callback survives re-initialisation
    delivery_user_ = user;
    transport_ = &transport;
    peer_ = peer;
    config_ = config;
    next_sequence_ = config.initial_sequence;
    oldest_unresolved_ = config.initial_sequence;
    const f64 t = now();
    last_receive_time_ = t;
    last_unreliable_send_time_ = t;
    stats_.reset(t);
    transport.peer_address(peer, &address_);
    register_self();
}

void NetConnection::init_client(Transport& transport, PeerId server, const NetConnectionConfig& config,
                                std::string_view client_name, bool already_connected, std::string_view connect_data) {
    init_common(transport, server, config);
    is_client_ = true;
    hello_.protocol_version = config.protocol_version;
    assign_sanitized(hello_.client_name, client_name);
    state_ = NetConnectionState::Connecting;
    if (!hello_.connect_data.assign(connect_data)) {
        close(kNetDisconnectProtocolError, "connect data too long", false, nullptr);
        return;
    }
    if (already_connected) send_hello();
}

void NetConnection::init_server(Transport& transport, PeerId client, const NetAddress& address,
                                const NetConnectionConfig& config) {
    init_common(transport, client, config);
    is_client_ = false;
    if (address.is_valid()) address_ = address;
    state_ = NetConnectionState::Handshaking;  // waiting for the client's Hello
}

f64 NetConnection::now() const { return (config_.clock ? config_.clock : &net_real_clock())->now(); }

f64 NetConnection::time_since_receive() const { return now() - last_receive_time_; }

// ---------------------------------------------------------------------------
// Sending
// ---------------------------------------------------------------------------

bool NetConnection::send_raw(NetChannel channel, const u8* data, u32 size) {
    if (!transport_) return false;
    if (!transport_->send(peer_, channel, data, size)) return false;
    stats_.on_send(size, now());
    return true;
}

void NetConnection::send_hello() {
    u8 buffer[1 + 4 + 4 + 1 + kNetMaxNameLength + 64];
    ByteWriter w(buffer, sizeof(buffer));
    w.write<u8>(kPacketHello);
    w.write<u32>(kNetHandshakeMagic);
    w.write<u32>(hello_.protocol_version);
    w.write<u8>(static_cast<u8>(hello_.client_name.size()));
    w.write_bytes(hello_.client_name.c_str(), hello_.client_name.size());
    w.write<u8>(static_cast<u8>(hello_.connect_data.size()));
    w.write_bytes(hello_.connect_data.c_str(), hello_.connect_data.size());
    if (send_raw(NetChannel::Reliable, buffer, static_cast<u32>(w.size()))) {
        state_ = NetConnectionState::Handshaking;
    } else {
        log_warn("net: could not send the handshake to %s", address_.to_string().c_str());
    }
}

bool NetConnection::send_reason_message(u8 type, u32 reason, std::string_view text) {
    u8 buffer[1 + 4 + 1 + kNetMaxReasonLength];
    if (text.size() > kNetMaxReasonLength) text = text.substr(0, kNetMaxReasonLength);
    ByteWriter w(buffer, sizeof(buffer));
    w.write<u8>(type);
    w.write<u32>(reason);
    w.write<u8>(static_cast<u8>(text.size()));
    w.write_bytes(text.data(), text.size());
    return send_raw(NetChannel::Reliable, buffer, static_cast<u32>(w.size()));
}

bool NetConnection::send_unreliable_packet(const void* payload, u32 size, u16* out_sequence) {
    u8 buffer[kNetMaxUnreliableSize];
    const f64 t = now();
    const u16 sequence = next_sequence_;
    buffer[0] = static_cast<u8>(kPacketUnreliable | (have_remote_ ? kUnreliableHasAck : 0));
    put_u16(buffer + 1, sequence);
    put_u16(buffer + 3, have_remote_ ? remote_sequence_ : 0);
    put_u32(buffer + 5, have_remote_ ? received_bits_ : 0);
    u8 ack_delay = 0;
    if (have_remote_) {
        const f64 units = (t - remote_receive_time_) / kAckDelayUnit;
        ack_delay = units <= 0.0 ? 0 : (units >= 255.0 ? 255 : static_cast<u8>(units + 0.5));
    }
    buffer[9] = ack_delay;
    if (size) std::memcpy(buffer + kNetUnreliableHeaderSize, payload, size);

    if (!send_raw(NetChannel::Unreliable, buffer, kNetUnreliableHeaderSize + size)) return false;

    SentRecord& record = sent_[sequence % kNetSentHistory];
    if (record.valid && !record.resolved) resolve_record(record, false);  // 256 packets without an ack
    record.send_time = t;
    record.sequence = sequence;
    record.valid = true;
    record.acked = false;
    record.resolved = false;
    if (!any_sent_) {
        oldest_unresolved_ = sequence;
        any_sent_ = true;
    } else if (net_sequence_diff(sequence, oldest_unresolved_) >= static_cast<i32>(kNetSentHistory)) {
        oldest_unresolved_ = static_cast<u16>(sequence - kNetSentHistory + 1u);
    }
    next_sequence_ = static_cast<u16>(sequence + 1u);
    last_unreliable_send_time_ = t;
    if (out_sequence) *out_sequence = sequence;
    return true;
}

bool NetConnection::send_unreliable(const void* data, u32 size, u16* out_sequence) {
    if (state_ != NetConnectionState::Connected || data == nullptr || size == 0) return false;
    if (size > kNetMaxUnreliablePayload) {
        log_error("net: unreliable payload of %u bytes exceeds %u bytes", size, kNetMaxUnreliablePayload);
        return false;
    }
    return send_unreliable_packet(data, size, out_sequence);
}

bool NetConnection::send_reliable(const void* data, u32 size) {
    if (state_ != NetConnectionState::Connected || data == nullptr || size == 0) return false;
    if (size > kNetMaxReliablePayload) {
        log_error("net: reliable payload of %u bytes exceeds %u bytes", size, kNetMaxReliablePayload);
        return false;
    }
    const u32 total = size + 1u;
    if (total <= kSmallFrame) {
        u8 buffer[kSmallFrame];
        buffer[0] = kPacketData;
        std::memcpy(buffer + 1, data, size);
        return send_raw(NetChannel::Reliable, buffer, total);
    }
    ScratchScope scratch;
    u8* buffer = static_cast<u8*>(scratch.alloc(total, 16));
    if (!buffer) {
        log_error("net: no scratch memory to frame a %u-byte reliable message", size);
        return false;
    }
    buffer[0] = kPacketData;
    std::memcpy(buffer + 1, data, size);
    return send_raw(NetChannel::Reliable, buffer, total);
}

bool NetConnection::accept(u32 client_id, u16 tick_rate, std::string_view server_info) {
    if (is_client_ || state_ != NetConnectionState::PendingAccept) return false;
    welcome_.client_id = client_id;
    welcome_.tick_rate = tick_rate;
    assign_sanitized(welcome_.server_info, server_info);

    u8 buffer[1 + 4 + 4 + 4 + 2 + 2 + kNetMaxServerInfoLength];
    ByteWriter w(buffer, sizeof(buffer));
    w.write<u8>(kPacketWelcome);
    w.write<u32>(kNetHandshakeMagic);
    w.write<u32>(config_.protocol_version);
    w.write<u32>(client_id);
    w.write<u16>(tick_rate);
    w.write<u16>(static_cast<u16>(welcome_.server_info.size()));
    w.write_bytes(welcome_.server_info.c_str(), welcome_.server_info.size());
    if (!send_raw(NetChannel::Reliable, buffer, static_cast<u32>(w.size()))) return false;

    state_ = NetConnectionState::Connected;
    have_remote_ = false;
    last_unreliable_send_time_ = now();
    log_info("net: client '%s' (%s) connected", hello_.client_name.c_str(), address_.to_string().c_str());
    return true;
}

void NetConnection::reject(u32 reason, std::string_view text) {
    if (is_client_ || state_ == NetConnectionState::Disconnected) return;
    send_reason_message(kPacketReject, reason, text);
    log_info("net: rejected %s: %.*s", address_.to_string().c_str(), static_cast<int>(text.size()), text.data());
    close(reason, text, false, nullptr);
}

void NetConnection::disconnect(u32 reason, std::string_view text) {
    if (state_ == NetConnectionState::Disconnected) return;
    close(reason, text, true, nullptr);
}

void NetConnection::note_choked(u32 count) { stats_.on_choked(count, now()); }

bool NetConnection::close(u32 reason, std::string_view text, bool notify_peer, NetMessage* out) {
    if (notify_peer && state_ != NetConnectionState::Connecting && state_ != NetConnectionState::Disconnected) {
        send_reason_message(kPacketDisconnect, reason, text);
    }
    if (transport_ && state_ != NetConnectionState::Disconnected) transport_->disconnect(peer_, reason);
    state_ = NetConnectionState::Disconnected;
    disconnect_reason_ = reason;
    assign_sanitized(disconnect_text_, text);
    if (!out) return false;
    fill_disconnected(out);
    return true;
}

void NetConnection::fill_disconnected(NetMessage* out) const {
    *out = NetMessage{};
    out->type = NetMessageType::Disconnected;
    out->reason = disconnect_reason_;
    out->text = disconnect_text_.c_str();
}

// ---------------------------------------------------------------------------
// Receiving
// ---------------------------------------------------------------------------

bool NetConnection::process(const NetEvent& event, NetMessage* out) {
    if (out == nullptr) return false;
    *out = NetMessage{};
    if (state_ == NetConnectionState::Disconnected || transport_ == nullptr || event.peer != peer_) return false;

    switch (event.type) {
        case NetEventType::None: return false;
        case NetEventType::Connected:
            if (event.address.is_valid()) address_ = event.address;
            if (is_client_ && state_ == NetConnectionState::Connecting) send_hello();
            return false;
        case NetEventType::Disconnected:
            // The transport connection is already gone: nothing to send or close.
            state_ = NetConnectionState::Disconnected;
            disconnect_reason_ = event.reason;
            assign_sanitized(disconnect_text_, net_disconnect_reason_name(event.reason));
            log_info("net: connection to %s lost (%s)", address_.to_string().c_str(),
                     net_disconnect_reason_name(event.reason));
            fill_disconnected(out);
            return true;
        case NetEventType::Received:
            if (event.data == nullptr || event.size == 0) {
                stats_.on_malformed();
                return false;
            }
            stats_.on_receive(event.size, now());
            if (event.channel == NetChannel::Reliable) return handle_reliable(event.data, event.size, out);
            return handle_unreliable(event.data, event.size, out);
    }
    return false;
}

bool NetConnection::handle_reliable(const u8* data, u32 size, NetMessage* out) {
    const u8 type = data[0];
    ByteReader reader(data + 1, size - 1u);
    const f64 t = now();

    switch (type) {
        case kPacketHello: {
            if (is_client_ || state_ != NetConnectionState::Handshaking) break;
            const u32 magic = reader.read<u32>();
            const u32 version = reader.read<u32>();
            std::string_view name;
            if (reader.has_error() || magic != kNetHandshakeMagic) {
                stats_.on_malformed();
                send_reason_message(kPacketReject, kNetDisconnectProtocolMismatch, "not a Grimoire client");
                return close(kNetDisconnectProtocolMismatch, "not a Grimoire client", false, out);
            }
            std::string_view connect_data;
            if (!read_short_string(reader, kNetMaxNameLength, &name) || !read_short_string(reader, 63, &connect_data) ||
                !reader.at_end())
                break;
            if (connect_data.find_first_of("\x7f") != std::string_view::npos) break;
            bool valid = true;
            for (char ch : connect_data)
                if (static_cast<unsigned char>(ch) < 32) valid = false;
            if (!valid) break;
            hello_.connect_data.assign(connect_data);
            last_receive_time_ = t;
            hello_.protocol_version = version;
            assign_sanitized(hello_.client_name, name);
            if (version != config_.protocol_version) {
                char text[96];
                str_format(text, sizeof(text), "protocol version mismatch (server %u, client %u)",
                           config_.protocol_version, version);
                send_reason_message(kPacketReject, kNetDisconnectProtocolMismatch, text);
                log_info("net: rejected %s: %s", address_.to_string().c_str(), text);
                return close(kNetDisconnectProtocolMismatch, text, false, out);
            }
            state_ = NetConnectionState::PendingAccept;
            out->type = NetMessageType::ClientHello;
            out->text = hello_.client_name.c_str();
            return true;
        }
        case kPacketWelcome: {
            if (!is_client_ || state_ != NetConnectionState::Handshaking) break;
            const u32 magic = reader.read<u32>();
            const u32 version = reader.read<u32>();
            const u32 client_id = reader.read<u32>();
            const u16 tick_rate = reader.read<u16>();
            const u16 info_length = reader.read<u16>();
            if (reader.has_error() || magic != kNetHandshakeMagic || info_length > kNetMaxServerInfoLength ||
                reader.remaining() != info_length) {
                break;
            }
            if (version != config_.protocol_version) {
                return close(kNetDisconnectProtocolMismatch, "server protocol version differs", true, out);
            }
            last_receive_time_ = t;
            welcome_.client_id = client_id;
            welcome_.tick_rate = tick_rate;
            assign_sanitized(welcome_.server_info,
                             std::string_view(reinterpret_cast<const char*>(reader.current()), info_length));
            state_ = NetConnectionState::Connected;
            have_remote_ = false;
            last_unreliable_send_time_ = t;
            log_info("net: connected to %s (client id %u, %u Hz)", address_.to_string().c_str(), client_id,
                     static_cast<unsigned>(tick_rate));
            out->type = NetMessageType::Connected;
            out->text = welcome_.server_info.c_str();
            return true;
        }
        case kPacketReject: {
            if (!is_client_ || state_ != NetConnectionState::Handshaking) break;
            const u32 reason = reader.read<u32>();
            std::string_view text;
            if (!read_short_string(reader, kNetMaxReasonLength, &text)) text = "rejected";
            close(reason, text, false, nullptr);
            log_info("net: %s rejected the connection: %s", address_.to_string().c_str(), disconnect_text_.c_str());
            out->type = NetMessageType::Rejected;
            out->reason = disconnect_reason_;
            out->text = disconnect_text_.c_str();
            return true;
        }
        case kPacketData: {
            if (state_ != NetConnectionState::Connected || size < 2) break;
            last_receive_time_ = t;
            out->type = NetMessageType::Reliable;
            out->data = data + 1;
            out->size = size - 1u;
            return true;
        }
        case kPacketDisconnect: {
            u32 reason = reader.read<u32>();
            std::string_view text;
            if (reader.has_error()) reason = kNetDisconnectClosed;
            if (!read_short_string(reader, kNetMaxReasonLength, &text)) text = net_disconnect_reason_name(reason);
            // Release our side of the transport connection without answering.
            close(reason, text, false, nullptr);
            log_info("net: %s disconnected: %s", address_.to_string().c_str(), disconnect_text_.c_str());
            fill_disconnected(out);
            return true;
        }
        default: break;
    }

    // Malformed or unexpected for the current state: the peer is broken or hostile.
    stats_.on_malformed();
    log_warn("net: protocol error from %s (message %u in state %s); closing", address_.to_string().c_str(),
             static_cast<unsigned>(type), net_connection_state_name(state_));
    return close(kNetDisconnectProtocolError, "protocol error", true, out);
}

bool NetConnection::handle_unreliable(const u8* data, u32 size, NetMessage* out) {
    // Unreliable packets before the handshake completes (or after) are ignored.
    if (state_ != NetConnectionState::Connected) return false;
    if (size < kNetUnreliableHeaderSize || (data[0] & kPacketTypeMask) != kPacketUnreliable) {
        stats_.on_malformed();
        return false;
    }
    const bool has_ack = (data[0] & kUnreliableHasAck) != 0;
    const u16 sequence = get_u16(data + 1);
    const f64 t = now();
    last_receive_time_ = t;
    if (has_ack) process_acks(get_u16(data + 3), get_u32(data + 5), data[9], t);
    if (state_ != NetConnectionState::Connected) return false;  // a delivery callback closed us

    if (have_remote_) {
        if (!net_sequence_newer(sequence, remote_sequence_)) {
            stats_.on_stale();  // reordered or duplicated: older than what we already delivered
            return false;
        }
        const u32 shift = static_cast<u16>(sequence - remote_sequence_);  // 1..32767
        if (shift > 1) stats_.on_sequence_gap(shift - 1u, t);
        u32 bits = shift < 32u ? (received_bits_ << shift) : 0u;
        if (shift <= 32u) bits |= 1u << (shift - 1u);  // the previous newest moves into the bit field
        received_bits_ = bits;
    } else {
        received_bits_ = 0;
        have_remote_ = true;
    }
    remote_sequence_ = sequence;
    remote_receive_time_ = t;

    const u32 payload = size - kNetUnreliableHeaderSize;
    if (payload == 0) return false;  // keepalive
    out->type = NetMessageType::Unreliable;
    out->sequence = sequence;
    out->data = data + kNetUnreliableHeaderSize;
    out->size = payload;
    return true;
}

void NetConnection::process_acks(u16 ack, u32 ack_bits, u8 ack_delay_quarter_ms, f64 now) {
    if (!any_sent_) return;
    const u16 last_sent = static_cast<u16>(next_sequence_ - 1u);
    if (net_sequence_newer(ack, last_sent)) {
        stats_.on_malformed();  // acknowledges something we never sent
        return;
    }
    for (i32 i = -1; i < static_cast<i32>(kNetAckBitCount); ++i) {
        if (i >= 0 && (ack_bits & (1u << i)) == 0) continue;
        const u16 sequence = static_cast<u16>(ack - 1 - i);  // i == -1 -> ack itself
        SentRecord& record = sent_[sequence % kNetSentHistory];
        if (!record.valid || record.sequence != sequence || record.resolved) continue;
        if (i < 0) {
            f64 rtt = (now - record.send_time) - static_cast<f64>(ack_delay_quarter_ms) * kAckDelayUnit;
            if (rtt < 0.0) rtt = 0.0;
            stats_.on_rtt_sample(rtt);
        }
        resolve_record(record, true);
    }
    // Everything older than the ack window can no longer be acknowledged.
    while (oldest_unresolved_ != next_sequence_ &&
           net_sequence_diff(ack, oldest_unresolved_) > static_cast<i32>(kNetAckBitCount)) {
        SentRecord& record = sent_[oldest_unresolved_ % kNetSentHistory];
        if (record.valid && record.sequence == oldest_unresolved_ && !record.resolved) resolve_record(record, false);
        oldest_unresolved_ = static_cast<u16>(oldest_unresolved_ + 1u);
    }
}

void NetConnection::resolve_record(SentRecord& record, bool acked) {
    record.resolved = true;
    record.acked = acked;
    stats_.on_packet_resolved(acked);
    if (delivery_fn_) delivery_fn_(delivery_user_, record.sequence, acked);
}

NetAckState NetConnection::ack_state(u16 sequence) const {
    const SentRecord& record = sent_[sequence % kNetSentHistory];
    if (!record.valid || record.sequence != sequence) return NetAckState::Unknown;
    if (!record.resolved) return NetAckState::Pending;
    return record.acked ? NetAckState::Acked : NetAckState::Lost;
}

// ---------------------------------------------------------------------------
// Periodic work
// ---------------------------------------------------------------------------

bool NetConnection::update(NetMessage* out) {
    if (out) *out = NetMessage{};
    if (state_ == NetConnectionState::Disconnected || transport_ == nullptr) return false;
    const f64 t = now();
    stats_.update(t);

    const f64 timeout = config_.timeout_seconds > 0.0f ? config_.timeout_seconds : net_timeout.f();
    if (t - last_receive_time_ > timeout) {
        log_info("net: connection to %s timed out after %.1f s", address_.to_string().c_str(), t - last_receive_time_);
        NetMessage local;
        close(kNetDisconnectTimeout, "timed out", true, &local);
        if (!out) return false;
        *out = local;
        return true;
    }
    if (state_ == NetConnectionState::Connected && config_.keepalive_seconds > 0.0f &&
        t - last_unreliable_send_time_ >= config_.keepalive_seconds) {
        send_unreliable_packet(nullptr, 0, nullptr);
    }
    return false;
}

}  // namespace grim

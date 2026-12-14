// NetAddress parsing/formatting, enum names and the real clock.
#include "engine/net/net_types.h"

#include "engine/core/string_util.h"
#include "engine/core/time.h"

namespace grim {

const char* net_channel_name(NetChannel channel) {
    switch (channel) {
        case NetChannel::Unreliable: return "unreliable";
        case NetChannel::Reliable: return "reliable";
    }
    return "invalid";
}

const char* net_disconnect_reason_name(u32 reason) {
    switch (reason) {
        case kNetDisconnectNone: return "none";
        case kNetDisconnectTimeout: return "timeout";
        case kNetDisconnectClosed: return "closed";
        case kNetDisconnectProtocolMismatch: return "protocol mismatch";
        case kNetDisconnectServerFull: return "server full";
        case kNetDisconnectRejected: return "rejected";
        case kNetDisconnectKicked: return "kicked";
        case kNetDisconnectShutdown: return "shutdown";
        case kNetDisconnectProtocolError: return "protocol error";
        case kNetDisconnectUnreachable: return "unreachable";
        default: break;
    }
    return reason >= kNetDisconnectUser ? "user" : "unknown";
}

const char* net_event_type_name(NetEventType type) {
    switch (type) {
        case NetEventType::None: return "none";
        case NetEventType::Connected: return "connected";
        case NetEventType::Disconnected: return "disconnected";
        case NetEventType::Received: return "received";
    }
    return "invalid";
}

// ---------------------------------------------------------------------------
// NetAddress
// ---------------------------------------------------------------------------

namespace {

// Strict decimal: 1..max_digits digits, value <= max_value.
bool parse_decimal(std::string_view s, u32 max_digits, u32 max_value, u32* out) {
    if (s.empty() || s.size() > max_digits) return false;
    u32 value = 0;
    for (char c : s) {
        if (!is_digit_ascii(c)) return false;
        value = value * 10u + static_cast<u32>(c - '0');
    }
    if (value > max_value) return false;
    *out = value;
    return true;
}

bool parse_port(std::string_view s, u16* out) {
    u32 v = 0;
    if (!parse_decimal(s, 5, 65535u, &v)) return false;
    *out = static_cast<u16>(v);
    return true;
}

bool parse_ipv4(std::string_view s, u32* out) {
    u32 ip = 0;
    for (u32 i = 0; i < 4; ++i) {
        const usize dot = s.find('.');
        const bool last = (i == 3);
        if (last != (dot == std::string_view::npos)) return false;  // exactly three dots
        const std::string_view part = last ? s : s.substr(0, dot);
        u32 octet = 0;
        if (!parse_decimal(part, 3, 255u, &octet)) return false;
        ip = (ip << 8) | octet;
        if (!last) s.remove_prefix(dot + 1);
    }
    *out = ip;
    return true;
}

}  // namespace

bool NetAddress::parse(std::string_view text, NetAddress* out, u16 default_port) {
    text = trim(text);
    if (text.empty() || out == nullptr) return false;

    std::string_view host = text;
    std::string_view port_text;
    bool has_port = false;
    const usize colon = text.rfind(':');
    if (colon != std::string_view::npos) {
        host = text.substr(0, colon);
        port_text = text.substr(colon + 1);
        has_port = true;
        if (host.find(':') != std::string_view::npos) return false;  // IPv6 is not supported
    }

    u16 port = default_port;
    if (has_port && !parse_port(port_text, &port)) return false;

    if (str_iequal(host, "loopback")) {
        *out = NetAddress::loopback(has_port ? port : 0);
        return true;
    }
    if (str_iequal(host, "localhost")) {
        *out = NetAddress::localhost(port);
        return true;
    }
    u32 ip = 0;
    if (!parse_ipv4(host, &ip)) return false;
    *out = NetAddress::from_ipv4(ip, port);
    return true;
}

usize NetAddress::format(char* out, usize cap) const {
    if (out == nullptr || cap == 0) return 0;
    switch (kind) {
        case Kind::None: return str_copy(out, cap, "none");
        case Kind::Loopback:
            if (port == 0) return str_copy(out, cap, "loopback");
            return str_format(out, cap, "loopback:%u", static_cast<unsigned>(port));
        case Kind::Ipv4:
            return str_format(out, cap, "%u.%u.%u.%u:%u", static_cast<unsigned>((ipv4 >> 24) & 0xFFu),
                              static_cast<unsigned>((ipv4 >> 16) & 0xFFu), static_cast<unsigned>((ipv4 >> 8) & 0xFFu),
                              static_cast<unsigned>(ipv4 & 0xFFu), static_cast<unsigned>(port));
    }
    return str_copy(out, cap, "invalid");
}

FixedString<32> NetAddress::to_string() const {
    char buffer[32];
    format(buffer, sizeof(buffer));
    return FixedString<32>(buffer);
}

// ---------------------------------------------------------------------------
// Clocks
// ---------------------------------------------------------------------------

namespace {

class RealNetClock final : public NetClock {
public:
    f64 now() const override { return time_seconds(); }
};

}  // namespace

const NetClock& net_real_clock() {
    static const RealNetClock clock;
    return clock;
}

}  // namespace grim

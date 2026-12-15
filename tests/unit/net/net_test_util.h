// Helpers shared by the engine/net unit tests.
#pragma once

#include <cstring>
#include <string>
#include <vector>

#include "engine/core/log.h"
#include "engine/core/time.h"
#include "engine/net/connection.h"
#include "engine/net/transport.h"

namespace net_test {

using grim::kInvalidPeerId;
using grim::log_set_stdout_enabled;
using grim::NetAddress;
using grim::NetChannel;
using grim::NetConnection;
using grim::NetEvent;
using grim::NetEventType;
using grim::NetMessage;
using grim::NetPeerStats;
using grim::PeerId;
using grim::Status;
using grim::Transport;
using grim::u16;
using grim::u32;
using grim::u8;

// Silences stdout logging while alive (warnings/errors still reach stderr).
struct QuietLog {
    QuietLog(const QuietLog&) = delete;
    QuietLog& operator=(const QuietLog&) = delete;
    QuietLog() { log_set_stdout_enabled(false); }
    ~QuietLog() { log_set_stdout_enabled(true); }
};

// A NetEvent with its payload copied (the original data is only valid until
// the next poll()).
struct Recorded {
    NetEventType type = NetEventType::None;
    NetChannel channel = NetChannel::Unreliable;
    PeerId peer = kInvalidPeerId;
    u32 reason = 0;
    NetAddress address;
    std::vector<u8> data;
    double time = 0.0;

    std::string text() const { return std::string(data.begin(), data.end()); }
};

inline Recorded record(const NetEvent& ev, double time = 0.0) {
    Recorded r;
    r.type = ev.type;
    r.channel = ev.channel;
    r.peer = ev.peer;
    r.reason = ev.reason;
    r.address = ev.address;
    r.time = time;
    if (ev.data && ev.size) r.data.assign(ev.data, ev.data + ev.size);
    return r;
}

// Polls a transport until it has nothing more; returns the events.
inline std::vector<Recorded> drain(Transport& t, double time = 0.0) {
    std::vector<Recorded> out;
    NetEvent ev;
    while (t.poll(&ev)) out.push_back(record(ev, time));
    return out;
}

inline size_t count_type(const std::vector<Recorded>& events, NetEventType type) {
    size_t n = 0;
    for (const auto& e : events) n += e.type == type ? 1 : 0;
    return n;
}

inline bool send_text(Transport& t, PeerId peer, NetChannel channel, const std::string& s) {
    return t.send(peer, channel, s.data(), static_cast<u32>(s.size()));
}

// A transport that records what is sent and lets the test hand-deliver it,
// in any order, to a NetConnection (for sequencing/ack tests).
class CaptureTransport final : public Transport {
public:
    struct Packet {
        NetChannel channel;
        std::vector<u8> bytes;
    };

    explicit CaptureTransport(PeerId peer = 0x1001) : peer_id(peer) {}

    const char* name() const override { return "capture"; }
    Status listen(u16, u32) override { return {}; }
    Status connect(const NetAddress&, PeerId* out) override {
        if (out) *out = peer_id;
        return {};
    }
    bool send(PeerId p, NetChannel ch, const void* d, u32 n) override {
        if (p != peer_id || !link_up) return false;
        const u8* b = static_cast<const u8*>(d);
        sent.push_back(Packet{ch, std::vector<u8>(b, b + n)});
        return true;
    }
    void disconnect(PeerId p, u32 reason) override {
        if (p != peer_id) return;
        disconnects += 1;
        last_reason = reason;
    }
    bool poll(NetEvent*) override { return false; }
    void flush() override {}
    void shutdown() override {}
    bool peer_stats(PeerId, NetPeerStats*) const override { return false; }
    bool peer_address(PeerId p, NetAddress* out) const override {
        if (p != peer_id) return false;
        if (out) *out = NetAddress::loopback(7);
        return true;
    }
    u32 peers(PeerId*, u32) const override { return 0; }
    bool is_server() const override { return false; }
    bool is_active() const override { return true; }
    NetAddress local_address() const override { return NetAddress{}; }

    // Takes everything sent so far.
    std::vector<Packet> take() {
        std::vector<Packet> out;
        out.swap(sent);
        return out;
    }

    PeerId peer_id;
    bool link_up = true;
    std::vector<Packet> sent;
    int disconnects = 0;
    u32 last_reason = 0;
};

inline NetEvent as_event(const CaptureTransport::Packet& p, PeerId peer) {
    NetEvent ev;
    ev.type = NetEventType::Received;
    ev.channel = p.channel;
    ev.peer = peer;
    ev.address = NetAddress::loopback(7);
    ev.data = p.bytes.data();
    ev.size = static_cast<u32>(p.bytes.size());
    return ev;
}

// Delivers a captured packet to `to`; returns the message (type None if none).
inline NetMessage deliver(NetConnection& to, const CaptureTransport::Packet& p) {
    NetMessage msg;
    to.process(as_event(p, to.peer()), &msg);
    return msg;
}

}  // namespace net_test

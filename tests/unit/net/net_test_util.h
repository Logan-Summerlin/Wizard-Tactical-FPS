// Helpers shared by the engine/net unit tests.
#pragma once

#include <string>
#include <vector>

#include "engine/net/connection.h"
#include "engine/net/transport.h"
#include "unit/core/core_test_util.h"

namespace net_test {

using namespace grim;
using grim_test::LogCapture;

// A NetEvent with its payload copied (the original data is only valid until the next poll()).
struct Recorded {
    NetEvent event;
    std::string text;
    double time = 0.0;

    Recorded(const NetEvent& ev, double at)
        : event(ev), text(reinterpret_cast<const char*>(ev.data), ev.data ? ev.size : 0), time(at) {}
};

// Polls a transport until it has nothing more; returns the events.
inline std::vector<Recorded> drain(Transport& t, double time = 0.0) {
    std::vector<Recorded> out;
    NetEvent ev;
    while (t.poll(&ev)) out.emplace_back(ev, time);
    return out;
}

// True if the events are exactly one of `type`.
inline bool is_single(const std::vector<Recorded>& events, NetEventType type) {
    return events.size() == 1 && events[0].event.type == type;
}

inline bool is_disconnect(const Recorded& r, u32 reason) {
    return r.event.type == NetEventType::Disconnected && r.event.reason == reason;
}

inline bool send_text(Transport& t, PeerId peer, NetChannel channel, const std::string& s) {
    return t.send(peer, channel, s.data(), static_cast<u32>(s.size()));
}

inline std::string text_of(const NetMessage& m) { return std::string(reinterpret_cast<const char*>(m.data), m.size); }

}  // namespace net_test

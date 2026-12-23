// Real-time pacing of a fixed 64 Hz simulation loop, used by the dedicated server (apps/spellstrike_ds) and available
// to any fixed-step loop. Pure arithmetic: the caller passes the clock, so the pacing is testable without sleeping
// (tests/unit/game/game_loop_property_test.cpp).
#pragma once

#include "engine/core/types.h"

namespace grim {

struct TickPacer {
    f64 step = kTickSeconds;    // seconds per tick
    f64 max_behind = 0.25;      // skip ahead when later than this
    f64 next = 0.0;             // deadline of the next tick
    u64 skips = 0;              // times the loop skipped ahead
    f64 skipped_seconds = 0.0;  // wall time given up by skipping

    void start(f64 now) { next = now; }

    // Call after each tick with the current time. Returns how long to sleep
    // before the next tick (0 = it is due or overdue: run it now).
    f64 after_tick(f64 now) {
        next += step;
        if (next > now) return next - now;
        if (now - next > max_behind) {
            ++skips;
            skipped_seconds += now - next;
            next = now;
        }
        return 0.0;
    }
};

}  // namespace grim

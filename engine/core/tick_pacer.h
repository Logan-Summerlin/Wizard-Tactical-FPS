// Real-time pacing of a fixed 64 Hz simulation loop (ADR-0006), used by the
// dedicated server (apps/spellstrike_ds) and available to any fixed-step loop.
//
// Pure arithmetic: the caller passes the clock, so the pacing is testable
// without sleeping (tests/unit/game/game_loop_property_test.cpp).
//
//   TickPacer pacer;
//   pacer.start(time_seconds());
//   for (;;) {
//       run_one_tick();
//       const f64 wait = pacer.after_tick(time_seconds());
//       if (wait > 0.0) sleep_precise(wait);   // else: late, run the next tick now
//   }
//
// Tick n is due at start + n * step. A loop that is late runs the following
// ticks back to back until it has caught up (no ticks are lost and the long
// run tick count never drifts). When it is more than `max_behind` late (a
// hitch, a debugger, a suspended VM) it skips ahead instead, so a long stall
// is not followed by a long burst of catch-up ticks (no spiral of death):
// the lateness never exceeds max_behind plus one tick's cost, and a catch-up
// burst lasts at most lateness / (step - tick cost) + 1 ticks.
#pragma once

#include "engine/core/types.h"

namespace grim {

struct TickPacer {
    f64 step = kTickSeconds;  // seconds per tick
    f64 max_behind = 0.25;          // skip ahead when later than this
    f64 next = 0.0;                 // deadline of the next tick
    u64 skips = 0;                  // times the loop skipped ahead
    f64 skipped_seconds = 0.0;      // wall time given up by skipping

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

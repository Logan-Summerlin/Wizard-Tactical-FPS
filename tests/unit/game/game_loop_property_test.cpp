// Game loop timing (QA principles section 6, "Game loop: timing, simulation
// consistency, frame pacing"; ADR-0006), with simulated clocks only:
//
// Client accumulator (grim::FixedTimestep, engine/core/time.h, used by the
// client main loop):
//   * under random frame durations the number of ticks is exactly
//     floor(total_time * 64) (dyadic durations: exact arithmetic), the
//     leftover is the fractional part (alpha) and nothing drifts over an
//     hour of frames;
//   * one frame never runs more than 16 ticks (0.25 s clamp: no spiral of
//     death), hostile durations (negative, NaN, huge) are harmless.
//
// Dedicated server pacing (grim::TickPacer, engine/core/tick_pacer.h):
//   * a tick never starts before its deadline and, when every tick fits its
//     budget, never later than the OS oversleep: no drift over an hour;
//   * after a hitch of less than 0.25 s (plus a tick) the server catches up
//     and has lost no ticks, in a burst of back-to-back ticks no longer than
//     lateness / (tick - tick cost) + 1; after a longer hitch it skips ahead
//     once and does not burst;
//   * sustained overload never builds up unbounded lateness, and the loop
//     recovers once the load is gone.
#include <doctest.h>

#include <cmath>
#include <limits>
#include <vector>

#include "engine/core/rng.h"
#include "engine/core/tick_pacer.h"
#include "engine/core/time.h"

using grim::f64;
using grim::u32;
using grim::u64;

TEST_CASE("game loop: FixedTimestep runs exactly floor(total * 64) ticks for dyadic frame times") {
    for (u64 seed : {1ull, 2ull, 3ull, 4ull}) {
        CAPTURE(seed);
        grim::Rng rng(seed, 1);
        grim::FixedTimestep ts;
        // Frame times are multiples of 2^-20 s, so every sum below is exact in f64.
        const f64 unit = 1.0 / 1048576.0;
        u64 total_units = 0;  // clamped frame time, in units
        u64 ticks = 0;
        u32 failures = 0;
        u32 max_per_frame = 0;
        for (int frame = 0; frame < 400000; ++frame) {
            u64 k;
            switch (rng.next_below(20)) {
                case 0:
                    k = rng.next_below(1048576u);  // a hitch of up to 1 s
                    break;
                case 1:
                    k = rng.next_below(64);  // a tiny frame (or zero)
                    break;
                default:
                    k = 1000 + rng.next_below(30000);  // ~1-30 ms
                    break;
            }
            const f64 dt = static_cast<f64>(k) * unit;
            ts.accumulate(dt);
            const u64 clamped = k > 262144u ? 262144u : k;  // 0.25 s = 2^18 units
            total_units += clamped;
            u32 n = 0;
            while (ts.step()) ++n;
            ticks += n;
            if (n > max_per_frame) max_per_frame = n;
            // ticks == floor(total * 64): one tick = 2^14 units.
            failures += ticks == total_units / 16384u ? 0u : 1u;
            failures += ts.tick() == ticks ? 0u : 1u;
            const f64 leftover = static_cast<f64>(total_units % 16384u) * unit;
            failures += ts.accumulator() == leftover ? 0u : 1u;
            failures += ts.alpha() >= 0.0f && ts.alpha() < 1.0f ? 0u : 1u;
        }
        CHECK(failures == 0);
        CHECK(max_per_frame <= 16u);  // the 0.25 s clamp: never more than 16 catch-up ticks per frame
        MESSAGE("seed " << seed << ": " << ticks << " ticks, max " << max_per_frame << " per frame");
    }
}

TEST_CASE("game loop: FixedTimestep does not drift with arbitrary frame times and ignores hostile ones") {
    grim::Rng rng(77, 2);
    grim::FixedTimestep ts;
    f64 total = 0.0;  // compensated (Kahan) sum of the clamped frame times
    f64 comp = 0.0;
    u64 ticks = 0;
    u32 off_by_one = 0, worse = 0;
    for (int frame = 0; frame < 3600 * 144; ++frame) {  // one hour at 144 fps
        f64 dt = 1.0 / 144.0 + (rng.next_f64() - 0.5) * 0.004;
        if (rng.next_below(5000) == 0) dt = 0.1 + rng.next_f64();  // hitch
        ts.accumulate(dt);
        const f64 c = (dt > 0.25 ? 0.25 : dt) - comp;
        const f64 t = total + c;
        comp = (t - total) - c;
        total = t;
        while (ts.step()) ++ticks;
        // Hostile input in between: must change nothing.
        ts.accumulate(-1.0);
        ts.accumulate(std::numeric_limits<f64>::quiet_NaN());
        ts.accumulate(-std::numeric_limits<f64>::infinity());
        const f64 ideal = total * 64.0;
        const f64 diff = static_cast<f64>(ticks) - std::floor(ideal);
        if (diff != 0.0) {
            // Only allowed at an exact tick boundary (rounding of the running sum).
            const f64 frac = ideal - std::floor(ideal);
            if (std::fabs(diff) == 1.0 && (frac < 1e-6 || frac > 1.0 - 1e-6)) {
                ++off_by_one;
            } else {
                ++worse;
            }
        }
    }
    MESSAGE("one hour at 144 fps: " << ticks << " ticks for " << total << " s (" << total * 64.0
                                    << " ideal), boundary rounding cases " << off_by_one);
    CHECK(worse == 0);
    CHECK(std::fabs(static_cast<f64>(ticks) * grim::kTickSeconds + ts.accumulator() - total) < 1e-6);
    // An infinite frame is clamped like any hitch.
    grim::FixedTimestep h;
    h.accumulate(std::numeric_limits<f64>::infinity());
    u32 n = 0;
    while (h.step()) ++n;
    CHECK(n == 16u);
}

namespace {

struct PacerRun {
    std::vector<f64> starts;    // start time of every tick
    std::vector<f64> waits;     // what after_tick returned after each tick
    std::vector<f64> lateness;  // after each tick: how far past the next tick's deadline the clock is
    grim::TickPacer pacer;
};

// Runs `ticks` ticks on a simulated clock: tick i costs cost(i) seconds, a
// sleep of w seconds lasts w + oversleep(i).
template <typename CostFn, typename OverFn>
PacerRun run_pacer(u32 ticks, f64 t0, CostFn cost, OverFn oversleep) {
    PacerRun r;
    f64 now = t0;
    r.pacer.start(now);
    for (u32 i = 0; i < ticks; ++i) {
        r.starts.push_back(now);
        now += cost(i);
        r.lateness.push_back(now - (r.pacer.next + r.pacer.step));
        const f64 w = r.pacer.after_tick(now);
        r.waits.push_back(w);
        if (w > 0.0) now += w + oversleep(i);
    }
    return r;
}

}  // namespace

TEST_CASE("game loop: the dedicated server pacer never starts early and never drifts") {
    for (u64 seed : {1ull, 2ull, 3ull}) {
        CAPTURE(seed);
        grim::Rng rng(seed, 4);
        const f64 t0 = 1000.0 + rng.next_f64();
        const f64 max_over = 0.002;  // OS sleep overshoot up to 2 ms
        const u32 n = 64 * 3600;     // one hour
        const PacerRun r = run_pacer(
            n, t0, [&](u32) { return rng.next_f64() * 0.010; },  // ticks of 0..10 ms
            [&](u32) { return rng.next_f64() * max_over; });
        u32 early = 0, late = 0;
        f64 max_late = 0.0;
        for (u32 i = 0; i < n; ++i) {
            const f64 deadline = t0 + static_cast<f64>(i) * grim::kTickSeconds;
            const f64 lateness = r.starts[i] - deadline;
            early += lateness < -1e-9 ? 1u : 0u;
            late += lateness > max_over + 1e-9 ? 1u : 0u;
            if (lateness > max_late) max_late = lateness;
        }
        MESSAGE("one hour: max lateness " << max_late * 1000.0 << " ms, skips " << r.pacer.skips);
        CHECK(early == 0);
        CHECK(late == 0);
        CHECK(r.pacer.skips == 0);
        // Ticks started by the end == floor(elapsed * 64) + 1: no drift.
        const f64 end = r.starts.back();
        CHECK(static_cast<u64>(std::floor((end - t0) / grim::kTickSeconds + 1e-9)) + 1 == n);
    }
}

TEST_CASE("game loop: the pacer catches up after short hitches and skips after long ones") {
    // A single hitch of h seconds at tick 1000, otherwise 1 ms ticks and exact sleeps.
    for (f64 hitch : {0.05, 0.2, 0.249, 0.26, 0.3, 0.5, 3.0}) {
        CAPTURE(hitch);
        const f64 t0 = 10.0;
        const PacerRun r =
            run_pacer(4000, t0, [&](u32 i) { return i == 1000 ? hitch : 0.001; }, [](u32) { return 0.0; });
        // The longest run of zero waits (back-to-back catch-up ticks).
        u32 burst = 0, longest = 0;
        for (f64 w : r.waits) {
            burst = w == 0.0 ? burst + 1 : 0;
            if (burst > longest) longest = burst;
        }
        const f64 last_deadline_shift = r.starts.back() - (t0 + 3999.0 * grim::kTickSeconds);
        // Late by more than 0.25 s after the hitch tick -> skip; otherwise catch up.
        const f64 lateness = hitch + 0.001 - grim::kTickSeconds;
        if (lateness <= 0.25) {
            // Caught up: the ticks after the hitch are back on the original schedule.
            CHECK(r.pacer.skips == 0);
            CHECK(last_deadline_shift == doctest::Approx(0.0).epsilon(1e-9));
            CHECK(longest <= static_cast<u32>(std::ceil(lateness / (grim::kTickSeconds - 0.001))) + 1u);
        } else {
            // Skipped ahead once; the schedule moved by the skipped time; no long burst.
            CHECK(r.pacer.skips == 1);
            CHECK(longest <= 1u);  // only the skipping tick itself runs without a sleep
            CHECK(last_deadline_shift > 0.0);
            CHECK(last_deadline_shift < hitch);
            CHECK(r.pacer.skipped_seconds == doctest::Approx(last_deadline_shift).epsilon(1e-6));
        }
    }
}

TEST_CASE("game loop: sustained overload never builds unbounded lateness, and the pacer recovers") {
    grim::Rng rng(11, 3);
    const f64 t0 = 5.0;
    // Ticks 2000..5999 cost 20-30 ms (the server cannot keep 64 Hz), then 1 ms again.
    const PacerRun r = run_pacer(
        10000, t0, [&](u32 i) { return (i >= 2000 && i < 6000) ? 0.020 + rng.next_f64() * 0.010 : 0.001; },
        [](u32) { return 0.0005; });
    f64 max_late = 0.0;
    for (f64 l : r.lateness) max_late = l > max_late ? l : max_late;
    MESSAGE("overload: " << r.pacer.skips << " skips, max lateness " << max_late * 1000.0 << " ms");
    CHECK(r.pacer.skips > 0);                // it skipped instead of queueing an ever longer backlog
    CHECK(max_late <= 0.25 + 0.030 + 1e-9);  // bounded by max_behind + one tick's cost
    // After the overload: back to a steady 64 Hz with sleeps between ticks.
    u32 slept = 0;
    for (u32 i = 6100; i < 10000; ++i) slept += r.waits[i] > 0.0 ? 1u : 0u;
    CHECK(slept == 10000u - 6100u);
    const f64 interval = (r.starts[9999] - r.starts[6100]) / (9999.0 - 6100.0);
    CHECK(interval == doctest::Approx(grim::kTickSeconds).epsilon(1e-9));
}

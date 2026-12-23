// The game loop's clocks with simulated time: the client's accumulator (grim::FixedTimestep) and the dedicated server's
// tick pacer.
#include <doctest.h>

#include <limits>

#include "engine/core/rng.h"
#include "engine/core/tick_pacer.h"
#include "engine/core/time.h"

using grim::f64;
using grim::kTickSeconds;
using grim::u32;
using grim::u64;

TEST_CASE("game loop: FixedTimestep runs floor(total * 64) ticks, at most 16 a frame, whatever the frame times") {
    grim::Rng rng(1, 1);
    grim::FixedTimestep ts;
    // Frame times are multiples of 2^-20 s, so the sums are exact; one tick is 2^14 units, the 0.25 s clamp 2^18.
    u64 total_units = 0, ticks = 0;
    for (int frame = 0; frame < 100000; ++frame) {
        const u32 kind = rng.next_below(20);
        const u32 units = kind == 0 ? rng.next_below(1u << 20) : kind == 1 ? rng.next_below(64) : 1000 + 30 * kind;
        ts.accumulate(static_cast<f64>(units) / 1048576.0);
        total_units += units > (1u << 18) ? (1u << 18) : units;
        u32 n = 0;
        while (ts.step()) ++n;
        ticks += n;
        REQUIRE(n <= 16u);
        REQUIRE(ticks == total_units >> 14);
        REQUIRE(ts.tick() == ticks);
        REQUIRE(ts.alpha() >= 0.0f);
        REQUIRE(ts.alpha() < 1.0f);
    }
    for (const f64 hostile : {-1.0, std::numeric_limits<f64>::quiet_NaN()}) {
        ts.accumulate(hostile);
        CHECK_FALSE(ts.step());
    }
    ts.accumulate(std::numeric_limits<f64>::infinity());
    u32 n = 0;
    while (ts.step()) ++n;
    CHECK(n == 16u);
}

namespace {

// What one tick of a paced loop looked like, in seconds.
struct PacedTick {
    u32 index;
    f64 shift;  // its start after the original 64 Hz schedule
    f64 late;   // its start after the pacer's own deadline
    f64 sleep;  // what after_tick returned
};

// Runs `ticks` ticks on a simulated clock: tick i costs cost(i) seconds, a sleep lasts `oversleep` too long.
template <typename Cost, typename Each>
grim::TickPacer run_pacer(u32 ticks, f64 oversleep, Cost cost, Each each) {
    grim::TickPacer pacer;
    f64 now = 1000.0;
    pacer.start(now);
    for (u32 i = 0; i < ticks; ++i) {
        PacedTick t{i, now - (1000.0 + i * kTickSeconds), now - pacer.next, 0.0};
        now += cost(i);
        t.sleep = pacer.after_tick(now);
        each(t);
        if (t.sleep > 0.0) now += t.sleep + oversleep;
    }
    return pacer;
}

}  // namespace

TEST_CASE("game loop: the server pacer never starts a tick early and does not drift over an hour") {
    grim::Rng rng(1, 4);
    const grim::TickPacer pacer = run_pacer(
        64 * 3600, 0.002, [&](u32) { return rng.next_f64() * 0.010; },
        [](const PacedTick& t) {
            REQUIRE(t.shift >= -1e-9);
            REQUIRE(t.shift <= 0.002 + 1e-9);
        });
    CHECK(pacer.skips == 0);
}

TEST_CASE("game loop: the server pacer catches up after hitches up to 0.25 s and skips longer ones") {
    for (const f64 hitch : {0.05, 0.249, 0.3, 3.0}) {
        CAPTURE(hitch);
        const bool skip = hitch - kTickSeconds > 0.25;
        f64 shift = 0.0;
        u32 burst = 0, longest = 0;
        const grim::TickPacer pacer = run_pacer(
            4000, 0.0, [&](u32 i) { return i == 1000 ? hitch : 0.001; },
            [&](const PacedTick& t) {
                burst = t.sleep == 0.0 ? burst + 1 : 0;
                longest = burst > longest ? burst : longest;
                shift = t.shift;
            });
        CHECK(pacer.skips == (skip ? 1u : 0u));
        CHECK(shift == doctest::Approx(pacer.skipped_seconds));  // without a skip back on the schedule
        CHECK((shift > 0.01) == skip);
        CHECK(longest <= (skip ? 1u : 18u));  // no burst after a skip
    }
}

TEST_CASE("game loop: sustained overload never builds unbounded lateness, and the pacer recovers") {
    f64 latest = 0.0;
    u32 slept = 0;
    const grim::TickPacer pacer = run_pacer(
        10000, 0.0005, [](u32 i) { return i >= 2000 && i < 6000 ? 0.025 : 0.001; },
        [&](const PacedTick& t) {
            latest = t.late > latest ? t.late : latest;
            if (t.index >= 6100 && t.sleep > 0.0) ++slept;
        });
    CHECK(pacer.skips > 0);
    CHECK(latest <= 0.25 + 0.025);
    CHECK(slept == 10000u - 6100u);  // sleeps between all ticks again
}

// Time.
#pragma once

#include <cmath>

#include "engine/core/types.h"

namespace grim {

f64 time_seconds();
u64 time_nanoseconds();
void sleep_ms(u32 milliseconds);
// Sleeps for `seconds`, never less: the system's sleep for all but the last `spin_seconds`, then a busy wait. A sleep may
// end late (Linux: about 0.1 ms, Windows: about 0.5 ms), which a frame limiter hides behind 2 ms of spinning; a server
// needs no such accuracy and would keep a core busy for an eighth of the time.
void sleep_precise(f64 seconds, f64 spin_seconds);

struct Stopwatch {
    u64 start_ns = 0;

    Stopwatch() : start_ns(time_nanoseconds()) {}
    void start() { start_ns = time_nanoseconds(); }
    f64 elapsed_seconds() const { return static_cast<f64>(time_nanoseconds() - start_ns) * 1e-9; }
    f64 elapsed_ms() const { return static_cast<f64>(time_nanoseconds() - start_ns) * 1e-6; }
    // Returns the elapsed seconds and restarts.
    f64 restart() {
        const u64 now = time_nanoseconds();
        const f64 elapsed = static_cast<f64>(now - start_ns) * 1e-9;
        start_ns = now;
        return elapsed;
    }
};

// Fixed-step accumulator.
class FixedTimestep {
public:
    static constexpr f64 kMaxFrameSeconds = 0.25;  // clamp for long hitches

    explicit FixedTimestep(f64 seconds = kTickSeconds) : step_(seconds) {}

    // Adds frame time (negative values are ignored, values above 0.25 s are
    // clamped so a hitch cannot trigger a spiral of catch-up ticks).
    void accumulate(f64 dt) {
        if (!(dt > 0.0)) return;
        accumulator_ += dt > kMaxFrameSeconds ? kMaxFrameSeconds : dt;
    }

    // Consumes one step if enough time accumulated.
    bool step() {
        if (accumulator_ < step_) return false;
        accumulator_ -= step_;
        ++tick_;
        return true;
    }

    // Fraction of the next step already accumulated, in [0, 1).
    f32 alpha() const {
        const f64 a = accumulator_ / step_;
        return static_cast<f32>(a < 0.0 ? 0.0 : (a >= 1.0 ? 0.99999994 : a));
    }

    // Drops the whole steps still accumulated (keeps the fraction of the next one): for a caller that caps its ticks
    // per frame, so a slow stretch is skipped instead of being fast-forwarded later. Returns the steps dropped.
    u64 drop_whole_steps() {
        if (!(accumulator_ >= step_)) return 0;
        const f64 whole = std::floor(accumulator_ / step_);
        accumulator_ -= whole * step_;
        if (accumulator_ < 0.0) accumulator_ = 0.0;
        return static_cast<u64>(whole);
    }

    void reset() {
        accumulator_ = 0.0;
        tick_ = 0;
    }
    f64 step_seconds() const { return step_; }
    f64 accumulator() const { return accumulator_; }
    u64 tick() const { return tick_; }

private:
    f64 step_;
    f64 accumulator_ = 0.0;
    u64 tick_ = 0;
};

}  // namespace grim

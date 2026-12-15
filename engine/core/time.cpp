// Monotonic time and sleeping (see time.h).
#include "engine/core/time.h"

#include <chrono>
#include <thread>

namespace grim {
namespace {

using Clock = std::chrono::steady_clock;

Clock::time_point start_time() {
    static const Clock::time_point start = Clock::now();
    return start;
}

// Capture the process start during static initialisation as well, so the
// first explicit call does not define "zero".
[[maybe_unused]] const Clock::time_point g_force_start = start_time();

}  // namespace

u64 time_nanoseconds() {
    const auto elapsed = Clock::now() - start_time();
    return static_cast<u64>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
}

f64 time_seconds() { return static_cast<f64>(time_nanoseconds()) * 1e-9; }

void sleep_ms(u32 milliseconds) { std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }

void sleep_precise(f64 seconds) {
    if (!(seconds > 0.0)) return;
    const u64 deadline = time_nanoseconds() + static_cast<u64>(seconds * 1e9);
    // OS sleeps can overshoot by a scheduler quantum; stop ~2 ms early and
    // yield-spin for the remainder.
    constexpr u64 kSpinWindowNs = 2'000'000;
    for (;;) {
        const u64 now = time_nanoseconds();
        if (now >= deadline) return;
        const u64 remaining = deadline - now;
        if (remaining > kSpinWindowNs) {
            std::this_thread::sleep_for(std::chrono::nanoseconds(remaining - kSpinWindowNs));
        } else {
            std::this_thread::yield();
        }
    }
}

}  // namespace grim

// Monotonic time and sleeping (see time.h).
#include "engine/core/time.h"

#include <chrono>
#include <thread>

#include "engine/core/os.h"

namespace grim {
namespace {

using Clock = std::chrono::steady_clock;

Clock::time_point start_time() {
    static const Clock::time_point start = Clock::now();
    return start;
}

// Capture the process start during static initialisation as well, so the
// first explicit call does not define "zero".
[[maybe_unused]] const Clock::time_point kProcessStart = start_time();

}  // namespace

u64 time_nanoseconds() {
    const auto elapsed = Clock::now() - start_time();
    return static_cast<u64>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
}

f64 time_seconds() { return static_cast<f64>(time_nanoseconds()) * 1e-9; }

void sleep_ms(u32 milliseconds) { detail::os_sleep(static_cast<f64>(milliseconds) * 1e-3); }

void sleep_precise(f64 seconds, f64 spin_seconds) {
    if (!(seconds > 0.0)) return;
    const u64 deadline = time_nanoseconds() + static_cast<u64>(seconds * 1e9);
    const u64 spin_ns = static_cast<u64>(spin_seconds * 1e9);
    for (;;) {
        const u64 now = time_nanoseconds();
        if (now >= deadline) return;
        const u64 remaining = deadline - now;
        if (remaining > spin_ns) {
            detail::os_sleep(static_cast<f64>(remaining - spin_ns) * 1e-9);
        } else {
            std::this_thread::yield();
        }
    }
}

}  // namespace grim

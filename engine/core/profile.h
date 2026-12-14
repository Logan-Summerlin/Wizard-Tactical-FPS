// Profiling hooks.
//
// Tracy (dev builds, -DGRIM_TRACY=ON defines TRACY_ENABLE):
//   GRIM_PROFILE_SCOPE("name")   zone for the enclosing scope (string literal)
//   GRIM_PROFILE_FUNCTION()      zone named after the function
//   GRIM_PROFILE_FRAME_MARK()    end of a frame
//   GRIM_PROFILE_THREAD("name")  names the calling thread
// Without Tracy all four compile to nothing. Use at most ONE scope/function
// zone per C++ scope (Tracy declares fixed-name locals); open a nested block
// for a second zone.
//
// Built-in counters for r_speeds-style overlays (always available):
//
//   static grim::ProfileCounter g_world_draw("world");   // registers itself
//   void draw_world() {
//       GRIM_PROFILE_COUNTER(g_world_draw);              // times this scope
//       ...
//   }
//   // once per frame, from the main loop:
//   grim::profile_counters_end_frame();
//   // overlay: counter.last_ms(), counter.average_ms(), counter.last_calls()
//
// Counters accumulate atomically, so scopes may run on worker threads;
// end_frame and the readers belong to the main thread.
#pragma once

#include <atomic>

#include "engine/core/types.h"

#if defined(TRACY_ENABLE)
#include <tracy/Tracy.hpp>
#define GRIM_PROFILE_SCOPE(name) ZoneScopedN(name)
#define GRIM_PROFILE_FUNCTION() ZoneScoped
#define GRIM_PROFILE_FRAME_MARK() FrameMark
#define GRIM_PROFILE_THREAD(name) tracy::SetThreadName(name)
#else
#define GRIM_PROFILE_SCOPE(name) \
    do {                         \
    } while (0)
#define GRIM_PROFILE_FUNCTION() \
    do {                        \
    } while (0)
#define GRIM_PROFILE_FRAME_MARK() \
    do {                          \
    } while (0)
#define GRIM_PROFILE_THREAD(name) \
    do {                          \
    } while (0)
#endif

namespace grim {

class ProfileCounter {
public:
    // `name` must have static storage duration. Counters register themselves
    // in an intrusive list (static-initialisation safe, no allocation).
    explicit ProfileCounter(const char* name);
    ~ProfileCounter();
    ProfileCounter(const ProfileCounter&) = delete;
    ProfileCounter& operator=(const ProfileCounter&) = delete;

    // Main-thread convenience pair (not reentrant).
    void begin();
    void end();
    // Thread-safe accumulation.
    void add_nanoseconds(u64 ns) {
        accum_ns_.fetch_add(ns, std::memory_order_relaxed);
        accum_calls_.fetch_add(1, std::memory_order_relaxed);
    }

    const char* name() const { return name_; }
    f64 last_ms() const { return last_ms_; }        // total of the last frame
    f64 average_ms() const { return average_ms_; }  // exponential moving average
    f64 peak_ms() const { return peak_ms_; }        // max since reset_peaks
    u32 last_calls() const { return last_calls_; }

    // Latches the accumulated time into last/average/peak and clears it.
    void end_frame();
    void reset_peak() { peak_ms_ = 0.0; }

    ProfileCounter* next() const { return next_; }

private:
    const char* name_;
    std::atomic<u64> accum_ns_{0};
    std::atomic<u32> accum_calls_{0};
    u64 begin_ns_ = 0;
    f64 last_ms_ = 0.0;
    f64 average_ms_ = 0.0;
    f64 peak_ms_ = 0.0;
    u32 last_calls_ = 0;
    ProfileCounter* next_ = nullptr;
    ProfileCounter* prev_ = nullptr;
};

// RAII timing of a scope into a counter (thread-safe).
class ProfileCounterScope {
public:
    explicit ProfileCounterScope(ProfileCounter& counter);
    ~ProfileCounterScope();
    ProfileCounterScope(const ProfileCounterScope&) = delete;
    ProfileCounterScope& operator=(const ProfileCounterScope&) = delete;

private:
    ProfileCounter& counter_;
    u64 start_ns_;
};

#define GRIM_PROFILE_COUNTER(counter) ::grim::ProfileCounterScope GRIM_UNIQUE_NAME(grim_profile_counter_)(counter)

// Latches every registered counter (call once per frame on the main thread).
void profile_counters_end_frame();
ProfileCounter* profile_counter_find(const char* name);
ProfileCounter* profile_counter_first();  // iterate with ->next()

}  // namespace grim

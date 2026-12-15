// Built-in profile counters (see profile.h).
#include "engine/core/profile.h"

#include <cstring>

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/time.h"

namespace grim {
namespace {

// Zero-initialised: safe for counters constructed during static init.
struct CounterList {
    ProfileCounter* head;
    ProfileCounter* tail;
};
CounterList g_counters;

constexpr f64 kAverageWeight = 0.05;  // EMA weight of the newest frame

void cmd_profile_counters(const CmdArgs& args) {
    GRIM_UNUSED(args);
    log_info("counter                      last ms    avg ms   peak ms  calls");
    for (ProfileCounter* c = profile_counter_first(); c; c = c->next()) {
        log_info("%-26s %9.3f %9.3f %9.3f %6u", c->name(), c->last_ms(), c->average_ms(), c->peak_ms(),
                 c->last_calls());
    }
}

ConCommand profile_counters_cmd("profile_counters", cmd_profile_counters,
                                "Prints the built-in CPU profile counters (last frame, average, peak)");

}  // namespace

ProfileCounter::ProfileCounter(const char* name) : name_(name ? name : "") {
    prev_ = g_counters.tail;
    if (g_counters.tail) {
        g_counters.tail->next_ = this;
    } else {
        g_counters.head = this;
    }
    g_counters.tail = this;
}

ProfileCounter::~ProfileCounter() {
    if (prev_) {
        prev_->next_ = next_;
    } else if (g_counters.head == this) {
        g_counters.head = next_;
    }
    if (next_) {
        next_->prev_ = prev_;
    } else if (g_counters.tail == this) {
        g_counters.tail = prev_;
    }
}

void ProfileCounter::begin() { begin_ns_ = time_nanoseconds(); }

void ProfileCounter::end() {
    if (begin_ns_ == 0) return;
    add_nanoseconds(time_nanoseconds() - begin_ns_);
    begin_ns_ = 0;
}

void ProfileCounter::end_frame() {
    const u64 ns = accum_ns_.exchange(0, std::memory_order_relaxed);
    last_calls_ = accum_calls_.exchange(0, std::memory_order_relaxed);
    last_ms_ = static_cast<f64>(ns) * 1e-6;
    average_ms_ = average_ms_ == 0.0 ? last_ms_ : average_ms_ + (last_ms_ - average_ms_) * kAverageWeight;
    if (last_ms_ > peak_ms_) peak_ms_ = last_ms_;
}

ProfileCounterScope::ProfileCounterScope(ProfileCounter& counter) : counter_(counter), start_ns_(time_nanoseconds()) {}

ProfileCounterScope::~ProfileCounterScope() { counter_.add_nanoseconds(time_nanoseconds() - start_ns_); }

void profile_counters_end_frame() {
    for (ProfileCounter* c = g_counters.head; c; c = c->next()) c->end_frame();
}

ProfileCounter* profile_counter_find(const char* name) {
    if (!name) return nullptr;
    for (ProfileCounter* c = g_counters.head; c; c = c->next()) {
        if (std::strcmp(c->name(), name) == 0) return c;
    }
    return nullptr;
}

ProfileCounter* profile_counter_first() { return g_counters.head; }

}  // namespace grim

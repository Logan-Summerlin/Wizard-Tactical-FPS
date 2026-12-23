// Concurrency tests for engine/core (run by the TSan build): logging while sinks, files and levels change, allocation
// statistics, profile counters and local time.
#include <doctest.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/memory.h"
#include "engine/core/os.h"
#include "engine/core/profile.h"
#include "engine/core/time.h"

using namespace grim;

namespace {

constexpr int kThreads = 4;

// Runs work(t) on kThreads threads and meanwhile() on this one until they are done.
void run_threads(const std::function<void(int)>& work, const std::function<void()>& meanwhile = {}) {
    std::atomic<int> running{kThreads};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t, &work, &running] {
            work(t);
            running.fetch_sub(1);
        });
    }
    while (meanwhile && running.load() > 0) meanwhile();
    for (std::thread& th : threads) th.join();
}

// Checks that the lines of each thread arrive whole and in order.
struct OrderSink {
    int next[kThreads] = {};  // only touched under the log mutex (sinks are serialised)
    int bad = 0;

    static void fn(LogLevel level, const char* line, void* user) {
        auto& s = *static_cast<OrderSink*>(user);
        if (level != LogLevel::Warn) return;
        int t = -1, i = -1;
        char tail[8] = {};
        const bool whole = std::sscanf(line, "stress t=%d i=%d %7s", &t, &i, tail) == 3 && t >= 0 && t < kThreads &&
                           std::strcmp(tail, "end") == 0;
        if (!whole || i != s.next[t]++) ++s.bad;
    }
};

}  // namespace

TEST_CASE("log stress: concurrent writers while sinks, file and levels change") {
    grim_test::LogCapture quiet;
    OrderSink order;
    REQUIRE(log_add_sink(&OrderSink::fn, &order));
    constexpr int kPerThread = 1500;
    const std::string path =
        (std::filesystem::temp_directory_path() / ("grim_log_stress_" + std::to_string(time_nanoseconds()) + ".txt"))
            .string();
    auto churn = [](LogLevel, const char*, void*) {};
    int k = 0;
    run_threads(
        [](int t) {
            for (int i = 0; i < kPerThread; ++i) {
                log_warn("stress t=%d i=%d end", t, i);
                if (i % 100 == 0) log_debug("debug line t=%d i=%d", t, i);
            }
        },
        [&] {
            ++k;
            if (k % 2 == 0) {
                REQUIRE(log_open_file(path.c_str()));
            } else {
                log_close_file();
            }
            log_set_min_level(k % 3 == 0 ? LogLevel::Debug : LogLevel::Info);
            cmd_execute_string(k % 4 == 0 ? "developer 1" : "developer 0");
            CHECK(log_add_sink(churn, &order));
            log_remove_sink(churn, &order);
            log_flush();
            std::this_thread::yield();
        });
    log_close_file();
    log_set_min_level(LogLevel::Info);
    cmd_execute_string("developer 0");
    log_remove_sink(&OrderSink::fn, &order);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    CHECK(order.bad == 0);
    for (const int n : order.next) CHECK(n == kPerThread);
}

TEST_CASE("memory stress: concurrent allocations keep the per-tag statistics exact") {
    const MemStats before = mem_stats(MemTag::Temp);
    std::atomic<int> bad{0};
    run_threads([&bad](int t) {
        unsigned char* live[32] = {};
        for (int i = 0; i < 4000; ++i) {
            unsigned char*& slot = live[(i * 7 + t) % 32];
            if (slot) {
                if (slot[0] != t + 1) bad.fetch_add(1);  // the pattern this thread wrote
                mem_free(slot);
                slot = nullptr;
            } else {
                const usize size = 16 + static_cast<usize>((i * 13 + t * 5) % 2000);
                slot = static_cast<unsigned char*>(mem_alloc(size, (i % 3 == 0) ? 64 : 16, MemTag::Temp));
                std::memset(slot, t + 1, size);
            }
        }
        for (void* p : live) mem_free(p);
    });
    CHECK(bad.load() == 0);
    CHECK(mem_stats(MemTag::Temp).current == before.current);
    CHECK(mem_stats(MemTag::Temp).count == before.count);
}

TEST_CASE("profile counters: accumulation on workers is never lost across end_frame") {
    static ProfileCounter counter("stress_counter");
    profile_counters_end_frame();  // start from an empty frame
    constexpr int kAdds = 20000;
    u64 calls = 0;
    const auto latch = [&calls] {
        profile_counters_end_frame();
        calls += counter.last_calls();
    };
    run_threads(
        [](int) {
            for (int i = 0; i < kAdds; ++i) {
                GRIM_PROFILE_COUNTER(counter);
            }
        },
        latch);
    latch();
    CHECK(calls == static_cast<u64>(kThreads) * kAdds);
}

TEST_CASE("os_local_time converts into the caller's storage, also from several threads") {
    std::tm epoch{};
    REQUIRE(detail::os_local_time(std::time_t{0}, &epoch));
    CHECK((epoch.tm_year == 69 || epoch.tm_year == 70));  // 1969-12-31 or 1970-01-01, by time zone
    CHECK_FALSE(detail::os_local_time(std::time_t{0}, nullptr));

    std::atomic<int> mismatches{0};
    run_threads([&mismatches](int t) {
        const std::time_t when = 86400 * (10 + 100 * t) + 43200;  // noon UTC
        std::tm first{};
        if (!detail::os_local_time(when, &first)) mismatches.fetch_add(1);
        for (int i = 0; i < 2000; ++i) {
            std::tm tm{};
            if (!detail::os_local_time(when, &tm) || tm.tm_yday != first.tm_yday) mismatches.fetch_add(1);
        }
    });
    CHECK(mismatches.load() == 0);
}

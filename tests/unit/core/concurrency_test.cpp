// Concurrency stress tests for engine/core: the job system (several
// submitting threads, waits, dependencies, parallel_for, queue overflow,
// restarts), logging from many threads while sinks/files/levels change,
// allocation statistics, profile counters and the StringId registry.
//
// They check results in every build and are written for ThreadSanitizer
// (linux-tsan preset): every cross-thread hand-off goes through the API under
// test, so a missing happens-before edge shows up as a TSan data race on the
// plain (non-atomic) payload arrays. Sizes keep a TSan run in seconds.
#include <doctest.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/jobs.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_id.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

using namespace grim;

namespace {

// --- job system ---------------------------------------------------------------

// One element range of a two-stage pipeline. Stage 1 writes `values`
// (plain ints); stage 2, submitted only after jobs_wait on stage 1, reads
// every value. The only synchronisation is the JobCounter + job queue.
struct Pipeline {
    std::vector<int> values;
    std::vector<long long> partial;  // one per stage-2 job
    int seed = 0;
};

struct RangeJob {
    Pipeline* p;
    u32 begin;
    u32 end;
    u32 slot;
};

void stage1(void* user) {
    const RangeJob& j = *static_cast<RangeJob*>(user);
    for (u32 i = j.begin; i < j.end; ++i) j.p->values[i] = j.p->seed + static_cast<int>(i);
}

void stage2(void* user) {
    const RangeJob& j = *static_cast<RangeJob*>(user);
    long long sum = 0;
    // Reads the whole array: elements written by other stage-1 jobs.
    for (u32 i = 0; i < j.p->values.size(); ++i) sum += j.p->values[(i + j.begin) % j.p->values.size()];
    j.p->partial[j.slot] = sum;
}

// Runs one dependent pipeline from the calling thread; returns false on a wrong result.
bool run_pipeline(int seed, u32 count, u32 jobs) {
    Pipeline p;
    p.seed = seed;
    p.values.assign(count, -1);
    p.partial.assign(jobs, 0);
    std::vector<RangeJob> descs(jobs);
    const u32 per = (count + jobs - 1) / jobs;
    JobCounter first;
    for (u32 k = 0; k < jobs; ++k) {
        const u32 b = k * per < count ? k * per : count;
        const u32 e = b + per < count ? b + per : count;
        descs[k] = RangeJob{&p, b, e, k};
        jobs_submit(stage1, &descs[k], &first);
    }
    jobs_wait(&first);
    JobCounter second;
    for (u32 k = 0; k < jobs; ++k) jobs_submit(stage2, &descs[k], &second);
    jobs_wait(&second);
    const long long n = count;
    const long long expected = n * seed + n * (n - 1) / 2;
    for (u32 k = 0; k < jobs; ++k) {
        if (p.partial[k] != expected) return false;
    }
    return true;
}

struct ForState {
    std::vector<int> data;  // plain ints, written by disjoint batches
};

void double_range(u32 begin, u32 end, void* user) {
    auto& s = *static_cast<ForState*>(user);
    for (u32 i = begin; i < end; ++i) s.data[i] *= 2;
}

}  // namespace

TEST_CASE("jobs stress: submitters on several threads with dependent stages and parallel_for") {
    jobs_init(3);
    REQUIRE(jobs_worker_count() == 3);
    constexpr int kThreads = 4;
    constexpr int kRounds = 40;
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t, &failures] {
            for (int round = 0; round < kRounds; ++round) {
                if (!run_pipeline(t * 1000 + round, 997, 13)) failures.fetch_add(1);
                ForState s;
                s.data.assign(1000 + static_cast<size_t>(round), 1);
                jobs_parallel_for(static_cast<u32>(s.data.size()), 0, double_range, &s);
                for (int v : s.data) {
                    if (v != 2) {
                        failures.fetch_add(1);
                        break;
                    }
                }
            }
        });
    }
    // The main thread competes too (nested submission from inside a job).
    for (int round = 0; round < kRounds; ++round) {
        struct Nested {
            std::atomic<bool> ok{false};
        } nested;
        JobCounter outer;
        jobs_submit(
            [](void* user) {
                static_cast<Nested*>(user)->ok.store(run_pipeline(7, 257, 5), std::memory_order_relaxed);
            },
            &nested, &outer);
        jobs_wait(&outer);
        if (!nested.ok.load(std::memory_order_relaxed)) failures.fetch_add(1);
    }
    for (std::thread& th : threads) th.join();
    CHECK(failures.load() == 0);
    jobs_shutdown();
}

TEST_CASE("jobs stress: a full queue runs jobs inline while every worker is busy") {
    constexpr i32 kWorkers = 2;
    jobs_init(kWorkers);
    // Gate jobs occupy every worker until the main thread has overfilled the
    // queue (jobs.h: 4096 entries, then jobs run inline on the submitter).
    struct Gate {
        std::atomic<int> started{0};
        std::atomic<bool> open{false};
    } gate;
    JobCounter gate_counter;
    for (i32 i = 0; i < kWorkers; ++i) {
        jobs_submit(
            [](void* user) {
                auto& g = *static_cast<Gate*>(user);
                g.started.fetch_add(1);
                while (!g.open.load(std::memory_order_acquire)) std::this_thread::yield();
            },
            &gate, &gate_counter);
    }
    while (gate.started.load() < kWorkers) std::this_thread::yield();

    constexpr u32 kJobs = 4096 + 300;
    struct Item {
        int value = 0;       // plain: written by the job, read after jobs_wait
        i32 thread = -1;
    };
    std::vector<Item> items(kJobs);
    JobCounter counter;
    for (u32 i = 0; i < kJobs; ++i) {
        jobs_submit(
            [](void* user) {
                auto& it = *static_cast<Item*>(user);
                it.value += 1;
                it.thread = jobs_thread_index();
            },
            &items[i], &counter);
    }
    gate.open.store(true, std::memory_order_release);
    jobs_wait(&counter);
    jobs_wait(&gate_counter);
    u32 inline_runs = 0;
    bool all_once = true;
    for (const Item& it : items) {
        all_once &= it.value == 1;
        inline_runs += it.thread == 0 ? 1u : 0u;  // the main thread (inline or helping in jobs_wait)
    }
    CHECK(all_once);
    CHECK(inline_runs >= 300);  // at least the overflow ran on the submitting thread
    jobs_shutdown();
}

TEST_CASE("jobs stress: restarting the pool with queued and running work") {
    constexpr int kCycles = 12;
    std::atomic<int> total{0};
    // Counters outlive every job that references them (jobs.h contract):
    // some cycles never wait, and the next restart drains their jobs.
    JobCounter counters[kCycles];
    int expected = 0;
    for (int cycle = 0; cycle < kCycles; ++cycle) {
        jobs_init(cycle % 4);  // 0 (inline), 1, 2, 3 workers; restarts join the old pool
        for (int i = 0; i < 200; ++i) {
            jobs_submit([](void* user) { static_cast<std::atomic<int>*>(user)->fetch_add(1); }, &total,
                        &counters[cycle]);
        }
        expected += 200;
        if (cycle % 3 != 0) jobs_wait(&counters[cycle]);
        // cycle % 3 == 0: the next jobs_init (shutdown) must drain the queue.
    }
    jobs_shutdown();
    CHECK(total.load() == expected);
    CHECK(jobs_worker_count() == 0);
    bool all_done = true;
    for (const JobCounter& c : counters) all_done &= c.done();
    CHECK(all_done);
}

// --- logging -------------------------------------------------------------------

namespace {

struct OrderSink {
    static constexpr int kThreads = 4;
    int next[kThreads] = {};  // only touched under the log mutex (sinks are serialised)
    int out_of_order = 0;
    int malformed = 0;
    std::atomic<int> received{0};

    static void fn(LogLevel level, const char* line, void* user) {
        auto& s = *static_cast<OrderSink*>(user);
        if (level != LogLevel::Warn || std::strncmp(line, "stress ", 7) != 0) return;
        int t = -1, i = -1;
        char tail[8] = {};
        if (std::sscanf(line, "stress t=%d i=%d %7s", &t, &i, tail) != 3 || t < 0 || t >= kThreads ||
            std::strcmp(tail, "end") != 0) {
            ++s.malformed;
            return;
        }
        if (i != s.next[t]) ++s.out_of_order;
        s.next[t] = i + 1;
        s.received.fetch_add(1, std::memory_order_relaxed);
    }
};

}  // namespace

TEST_CASE("log stress: concurrent writers while sinks, file and levels change") {
    grim_test::LogCapture quiet;  // stdout off; captures the main-thread lines only by content
    OrderSink order;
    REQUIRE(log_add_sink(&OrderSink::fn, &order));
    constexpr int kPerThread = 1500;
    std::atomic<bool> go{false};
    std::vector<std::thread> threads;
    for (int t = 0; t < OrderSink::kThreads; ++t) {
        threads.emplace_back([t, &go] {
            while (!go.load(std::memory_order_acquire)) std::this_thread::yield();
            for (int i = 0; i < kPerThread; ++i) {
                log_warn("stress t=%d i=%d end", t, i);
                if (i % 100 == 0) log_debug("debug line t=%d i=%d", t, i);  // developer-gated
            }
        });
    }
    const std::filesystem::path path = std::filesystem::temp_directory_path() /
                                       ("grim_log_stress_" + std::to_string(time_nanoseconds()) + ".txt");
    auto churn = [](LogLevel, const char*, void*) {};
    go.store(true, std::memory_order_release);
    for (int k = 0; k < 60; ++k) {
        // Main-thread reconfiguration racing with the writers.
        if (k % 2 == 0) {
            REQUIRE(log_open_file(path.string().c_str()));
        } else {
            log_close_file();
        }
        log_set_min_level(k % 3 == 0 ? LogLevel::Debug : LogLevel::Info);
        cmd_execute_string(k % 4 == 0 ? "developer 1" : "developer 0");
        CHECK(log_add_sink(churn, &order));
        log_remove_sink(churn, &order);
        log_flush();
        std::this_thread::yield();
    }
    for (std::thread& th : threads) th.join();
    log_close_file();
    log_set_min_level(LogLevel::Info);
    cmd_execute_string("developer 0");
    log_remove_sink(&OrderSink::fn, &order);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    CHECK(order.malformed == 0);
    CHECK(order.out_of_order == 0);
    CHECK(order.received.load() == OrderSink::kThreads * kPerThread);
}

// --- memory, profile counters, StringId ---------------------------------------

TEST_CASE("memory stress: concurrent allocations keep the per-tag statistics exact") {
    const MemStats before = mem_stats(MemTag::Temp);
    constexpr int kThreads = 4;
    std::atomic<int> bad{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t, &bad] {
            void* live[32] = {};
            for (int i = 0; i < 4000; ++i) {
                const int slot = (i * 7 + t) % 32;
                if (live[slot]) {
                    // The block must still hold the pattern this thread wrote.
                    if (static_cast<unsigned char*>(live[slot])[0] != static_cast<unsigned char>(t + 1)) {
                        bad.fetch_add(1);
                    }
                    mem_free(live[slot]);
                    live[slot] = nullptr;
                } else {
                    const usize size = 16 + static_cast<usize>((i * 13 + t * 5) % 2000);
                    live[slot] = mem_alloc(size, (i % 3 == 0) ? 64 : 16, MemTag::Temp);
                    if (!live[slot]) {
                        bad.fetch_add(1);
                        continue;
                    }
                    std::memset(live[slot], t + 1, size);
                }
                // Per-thread scratch arenas are independent.
                ScratchScope scratch;
                void* s = scratch.arena().alloc(256, 16);
                if (s) std::memset(s, t, 256);
            }
            for (void* p : live) mem_free(p);
        });
    }
    for (std::thread& th : threads) th.join();
    const MemStats after = mem_stats(MemTag::Temp);
    CHECK(bad.load() == 0);
    CHECK(after.current == before.current);
    CHECK(after.count == before.count);
}

TEST_CASE("profile counters: accumulation on workers is never lost across end_frame") {
    static ProfileCounter counter("stress_counter");
    profile_counters_end_frame();  // start from an empty frame
    constexpr int kThreads = 3;
    constexpr int kAdds = 20000;
    std::atomic<int> running{kThreads};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&running] {
            for (int i = 0; i < kAdds; ++i) {
                if (i % 2 == 0) {
                    counter.add_nanoseconds(1);
                } else {
                    GRIM_PROFILE_COUNTER(counter);
                }
            }
            running.fetch_sub(1);
        });
    }
    u64 calls = 0;
    while (running.load() > 0) {
        profile_counters_end_frame();  // main thread latches while workers add
        calls += counter.last_calls();
    }
    for (std::thread& th : threads) th.join();
    profile_counters_end_frame();
    calls += counter.last_calls();
    CHECK(calls == static_cast<u64>(kThreads) * kAdds);
}

TEST_CASE("string_id stress: concurrent registration and lookup") {
    constexpr int kThreads = 4;
    constexpr int kNames = 300;
    std::atomic<int> wrong{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t, &wrong] {
            char name[48];
            for (int i = 0; i < kNames; ++i) {
                // Overlapping ranges: the same names are registered by several threads.
                const int n = (i + t * (kNames / 2)) % (kNames * 2);
                str_format(name, sizeof(name), "stress/name_%d", n);
                const StringId id = string_id(name);
                if (id.value == 0) wrong.fetch_add(1);
#if GRIM_STRING_ID_NAMES
                if (std::strcmp(string_id_name(id), name) != 0) wrong.fetch_add(1);
#endif
            }
        });
    }
    for (std::thread& th : threads) th.join();
    CHECK(wrong.load() == 0);
}

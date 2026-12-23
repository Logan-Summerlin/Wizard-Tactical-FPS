// Tests for engine/core/memory.h.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#endif

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

// A block filled with a pattern, to notice writes by others.
struct Block {
    u8* p = nullptr;
    usize size = 0;
    usize align = 0;
    u8 pattern = 0;

    void fill() const {
        if (size) std::memset(p, pattern, size);
    }
    bool intact() const {
        return std::all_of(p, p + size, [this](u8 b) { return b == pattern; });
    }
    bool aligned(usize to) const { return reinterpret_cast<uintptr_t>(p) % to == 0; }
};

Block random_block(Rng& rng) {
    const u32 limits[] = {17, 256, 4096, 70000};
    Block b;
    b.size = rng.next_below(limits[rng.next_below(4)]);
    b.align = usize{1} << rng.next_below(13);  // 1 .. 4096
    b.pattern = static_cast<u8>(1 + rng.next_below(255));
    return b;
}

}  // namespace

TEST_CASE("memory property: tracked heap alignment, isolation and counters match a model") {
    const MemTag tag = MemTag::Game;
    const MemStats base = mem_stats(tag);
    Rng rng(8080);
    std::vector<Block> live;
    i64 bytes = 0, allocs = 0;
    mem_begin_frame();
    for (int step = 0; step < 6000; ++step) {
        CAPTURE(step);
        const u32 op = rng.next_below(10);
        Block b = random_block(rng);
        const usize k = live.empty() ? 0 : rng.next_below(static_cast<u32>(live.size()));
        if (op < 5 || live.empty()) {
            b.p = static_cast<u8*>(mem_alloc(b.size, b.align, tag));
            REQUIRE(b.p != nullptr);  // also for a size of 0
            CHECK(b.aligned(std::max(b.align, kMemMinAlign)));
            b.fill();
            live.push_back(b);
            bytes += static_cast<i64>(b.size);
            ++allocs;
        } else {
            REQUIRE(live[k].intact());  // nobody wrote into this block
            bytes -= static_cast<i64>(live[k].size);
            if (op < 8) {
                mem_free(live[k].p);
                live[k] = live.back();
                live.pop_back();
            } else {  // realloc: contents, tag and the larger alignment are preserved
                const Block old = live[k];
                b.p = static_cast<u8*>(mem_realloc(old.p, b.size, b.align, MemTag::UI));
                REQUIRE(b.p != nullptr);
                CHECK(Block{b.p, std::min(old.size, b.size), 0, old.pattern}.intact());
                b.align = std::max({old.align, b.align, kMemMinAlign});
                CHECK(b.aligned(b.align));
                b.fill();
                live[k] = b;
                bytes += static_cast<i64>(b.size);
                ++allocs;
            }
        }
        const MemStats s = mem_stats(tag);
        REQUIRE(s.current - base.current == bytes);
        REQUIRE(s.count - base.count == static_cast<i64>(live.size()));
        REQUIRE(s.total_allocs - base.total_allocs == allocs);
        REQUIRE(s.peak >= s.current);
    }
    CHECK(mem_frame_alloc_count() == static_cast<u32>(allocs));
    for (const Block& b : live) mem_free(b.p);
    mem_free(nullptr);
    CHECK(mem_stats(tag).current == base.current);
    void* fresh = mem_realloc(nullptr, 10, 16, tag);
    CHECK(fresh);
    mem_free(fresh);
}

TEST_CASE("memory property: Arena matches an offset model under random alloc, mark and reset") {
    grim_test::LogCapture log;
    for (u64 seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 21);
        const usize capacity = 4096 + rng.next_below(60000);
        Arena arena;
        REQUIRE(arena.init(capacity, MemTag::Temp, "property"));
        const uintptr_t base = reinterpret_cast<uintptr_t>(arena.alloc(0, 1));
        usize used = 0;
        std::vector<Block> live;
        std::vector<std::pair<ArenaMark, usize>> marks;  // mark, live.size() at the mark
        bool exhausted = false;
        mem_begin_frame();
        for (int step = 0; step < 4000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(10);
            if (op < 7) {
                Block b = random_block(rng);
                const usize start = align_up(base + used, b.align) - base;
                const bool fits = start <= capacity && b.size <= capacity - start;
                log.clear();
                b.p = static_cast<u8*>(arena.alloc(b.size, b.align));
                REQUIRE((b.p != nullptr) == fits);
                if (fits) {
                    CHECK(reinterpret_cast<uintptr_t>(b.p) == base + start);
                    used = start + b.size;
                    b.fill();
                    live.push_back(b);
                } else {  // one error per exhaustion until the next reset
                    CHECK(log.count_level(LogLevel::Error) == (exhausted ? 0 : 1));
                    exhausted = true;
                }
            } else if (op < 8) {
                marks.emplace_back(arena.mark(), live.size());
            } else if (!marks.empty()) {
                const usize k = rng.next_below(static_cast<u32>(marks.size()));
                arena.reset_to(marks[k].first);
                used = marks[k].first.offset;
                live.resize(marks[k].second);
                marks.resize(k);  // later marks are invalid now
                exhausted = false;
            }
            REQUIRE(arena.used() == used);
            for (const Block& b : live) REQUIRE(b.intact());
        }
        CHECK(mem_frame_alloc_count() == 0);  // an arena never touches the heap
        arena.reset();
        CHECK(arena.alloc(capacity, 1) != nullptr);                      // the whole block is reusable
        CHECK(arena.alloc<u64>(static_cast<usize>(-1) / 4) == nullptr);  // byte size wraps
        arena.shutdown();
        CHECK_FALSE(arena.initialized());
    }
}

TEST_CASE("BlockArena aligns, isolates and handles oversized requests") {
    Rng rng(6060);
    const MemStats base = mem_stats(MemTag::Temp);
    BlockArena arena;
    arena.init(1024, MemTag::Temp);
    std::vector<Block> blocks;
    for (int i = 0; i < 1000; ++i) {
        Block b = random_block(rng);
        b.p = static_cast<u8*>(arena.alloc(b.size, b.align));
        REQUIRE(b.p != nullptr);
        CHECK(b.aligned(b.align));
        b.fill();
        blocks.push_back(b);
    }
    for (const Block& b : blocks) CHECK(b.intact());
    arena.reset();
    CHECK(mem_stats(MemTag::Temp).current == base.current);
}

TEST_CASE("size overflow is an error, not a wrapped allocation") {
    grim_test::LogCapture log;
    // Only sizes whose padded size wraps: anything smaller would reach malloc (sanitizer allocators abort on it).
    for (const usize delta : {usize{0}, usize{16}, usize{30}}) {
        CHECK(mem_alloc(static_cast<usize>(-1) - delta, 16, MemTag::Temp) == nullptr);
        CHECK(mem_alloc(static_cast<usize>(-1) - delta, 4096, MemTag::Temp) == nullptr);
    }
    CHECK(log.count_level(LogLevel::Error) == 6);
#if !defined(_WIN32)
    // BlockArena is fatal instead (mem_out_of_memory aborts): run in a child process so the abort can be observed.
    std::fflush(nullptr);  // nothing buffered may be written twice
    const pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);  // not the test framework's crash handler
        BlockArena arena;
        arena.init(1024, MemTag::Temp);
        void* p = arena.alloc(static_cast<usize>(-1) - 40, 16);
        _exit(p ? 3 : 4);  // reaching this line is the bug
    }
    int status = 0;
    REQUIRE(waitpid(pid, &status, 0) == pid);
    REQUIRE(WIFSIGNALED(status));
    CHECK(WTERMSIG(status) == SIGABRT);
#endif
}

TEST_CASE("mem_track_external and budgets") {
    grim_test::LogCapture log;
    const MemTag tag = MemTag::RenderLightmaps;
    const MemStats before = mem_stats(tag);
    CHECK(before.budget == 32 * kMiB);
    const usize demo_budget = mem_stats(MemTag::Demo).budget;
    mem_set_budget(MemTag::Demo, 3 * kMiB);
    CHECK(mem_stats(MemTag::Demo).budget == 3 * kMiB);
    mem_set_budget(MemTag::Demo, demo_budget);
    mem_track_external(tag, 10 * kMiB);
    CHECK(mem_stats(tag).current == before.current + static_cast<i64>(10 * kMiB));
    CHECK(log.count_level(LogLevel::Warn) == 0);
    // Crossing the budget warns once, not on every allocation.
    mem_track_external(tag, 40 * kMiB);
    mem_track_external(tag, 1 * kMiB);
    CHECK(log.count_level(LogLevel::Warn) == 1);
    CHECK(log.contains("render.lightmaps"));
    mem_track_external(tag, -51 * static_cast<i64>(kMiB));

    grim_test::AssertCapture asserts;
    REQUIRE(cvar_set("mem_assert_budgets", "1", CvarSource::Code));
    mem_track_external(tag, 40 * kMiB);
    CHECK(asserts.failures() == 1);
    mem_track_external(tag, -40 * static_cast<i64>(kMiB));
    cvar_set("mem_assert_budgets", "0", CvarSource::Code);
    CHECK(mem_stats(tag).current == before.current);
}

TEST_CASE("steady-state guard counts and reports frame allocations") {
    grim_test::LogCapture log;
    grim_test::AssertCapture asserts;
    mem_begin_frame();
    mem_free(mem_alloc(16, 16, MemTag::Core));
    CHECK(mem_frame_alloc_count() == 1);
    CHECK(log.count_level(LogLevel::Warn) == 0);  // not in steady state yet

    mem_set_steady_state(true);
    mem_free(mem_alloc(32, 16, MemTag::Effects));
    CHECK(log.count_level(LogLevel::Warn) == 1);
    CHECK(log.contains("effects"));
    CHECK(asserts.failures() == 0);
    cvar_set("mem_strict", "1", CvarSource::Code);
    mem_free(mem_alloc(32, 16, MemTag::Effects));
    CHECK(asserts.failures() == 1);
    cvar_set("mem_strict", "0", CvarSource::Code);
    mem_set_steady_state(false);
    mem_begin_frame();
    CHECK(mem_frame_alloc_count() == 0);
}

TEST_CASE("ScratchScope nests and releases per thread") {
    Arena& scratch = scratch_arena();
    const usize base = scratch.used();
    {
        ScratchScope outer;
        CHECK(outer.alloc(100) != nullptr);
        {
            ScratchScope inner;
            inner.alloc(200);
            CHECK(scratch.used() >= base + 300);
        }
        CHECK(scratch.used() >= base + 100);
        CHECK(scratch.used() < base + 300);
    }
    CHECK(scratch.used() == base);

    Arena* other = nullptr;
    std::thread t([&other] { other = &scratch_arena(); });
    t.join();
    CHECK(other != &scratch);
}

TEST_CASE("the mem_report command prints every tag") {
    grim_test::LogCapture log;
    cmd_execute_string("mem_report");
    CHECK(log.contains("render.textures"));
    CHECK(log.contains("audio.sfx"));
    CHECK(log.contains("total tracked"));
}

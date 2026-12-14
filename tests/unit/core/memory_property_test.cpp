// Property tests for engine/core/memory on random allocation sequences:
//   * tracked heap: every supported alignment honoured, blocks never overlap
//     (each block is filled with its own pattern and verified when freed),
//     realloc keeps the prefix and the stronger alignment, and the per-tag
//     counters (current bytes, live count, total allocations) equal a model;
//   * Arena: random alloc / mark / reset_to sequences against an offset
//     model (alignment, bounds, exhaustion exactly when the model says so,
//     one error log per exhaustion, high-water mark, reuse after reset);
//   * BlockArena and FrameArena: alignment, no overlap, lifetime rules;
//   * steady-state counter: mem_frame_alloc_count counts exactly the heap
//     allocations since mem_begin_frame (arenas are not counted);
//   * overflow paths return errors instead of corrupting memory
//     (mem_alloc, Arena::alloc<T>, and BlockArena on POSIX via a child
//     process that must abort through mem_out_of_memory).
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#endif

#include "core_test_util.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

struct Block {
    u8* p = nullptr;
    usize size = 0;
    usize align = 0;
    u8 pattern = 0;
};

void fill(const Block& b) {
    if (b.size) std::memset(b.p, b.pattern, b.size);
}

bool intact(const Block& b) {
    for (usize i = 0; i < b.size; ++i) {
        if (b.p[i] != b.pattern) return false;
    }
    return true;
}

usize random_align(Rng& rng) { return usize{1} << rng.next_below(13); }  // 1 .. 4096

usize random_size(Rng& rng) {
    switch (rng.next_below(4)) {
        case 0: return rng.next_below(17);
        case 1: return rng.next_below(256);
        case 2: return rng.next_below(4096);
        default: return rng.next_below(70000);
    }
}

}  // namespace

TEST_CASE("memory property: tracked heap alignment, isolation and counters match a model") {
    const MemTag tag = MemTag::Game;
    const MemStats base = mem_stats(tag);
    Rng rng(8080);
    std::vector<Block> live;
    i64 model_bytes = 0, allocs = 0;
    for (int step = 0; step < 6000; ++step) {
        CAPTURE(step);
        const u32 op = rng.next_below(10);
        if (op < 5 || live.empty()) {
            Block b;
            b.size = random_size(rng);
            b.align = random_align(rng);
            b.pattern = static_cast<u8>(1 + rng.next_below(255));
            b.p = static_cast<u8*>(mem_alloc(b.size, b.align, tag));
            REQUIRE(b.p != nullptr);
            CHECK(reinterpret_cast<uintptr_t>(b.p) % (b.align < kMemMinAlign ? kMemMinAlign : b.align) == 0);
            CHECK(mem_alloc_size(b.p) == b.size);
            fill(b);
            live.push_back(b);
            model_bytes += static_cast<i64>(b.size);
            ++allocs;
        } else if (op < 8) {
            const usize k = rng.next_below(static_cast<u32>(live.size()));
            REQUIRE(intact(live[k]));  // nobody wrote into this block
            mem_free(live[k].p);
            model_bytes -= static_cast<i64>(live[k].size);
            live[k] = live.back();
            live.pop_back();
        } else {
            // realloc: prefix preserved, alignment = max(old, requested).
            const usize k = rng.next_below(static_cast<u32>(live.size()));
            Block& b = live[k];
            REQUIRE(intact(b));
            const usize new_size = random_size(rng);
            const usize new_align = random_align(rng);
            u8* q = static_cast<u8*>(mem_realloc(b.p, new_size, new_align, MemTag::UI /* ignored: block tag wins */));
            REQUIRE(q != nullptr);
            const usize keep = b.size < new_size ? b.size : new_size;
            for (usize i = 0; i < keep; ++i) REQUIRE(q[i] == b.pattern);
            const usize want = std::max({b.align, new_align, kMemMinAlign});
            CHECK(reinterpret_cast<uintptr_t>(q) % want == 0);
            model_bytes += static_cast<i64>(new_size) - static_cast<i64>(b.size);
            ++allocs;
            b.p = q;
            b.size = new_size;
            b.align = want;
            fill(b);
        }
        const MemStats s = mem_stats(tag);
        REQUIRE(s.current - base.current == model_bytes);
        REQUIRE(s.count - base.count == static_cast<i64>(live.size()));
        REQUIRE(s.total_allocs - base.total_allocs == allocs);
        REQUIRE(s.peak >= s.current);
    }
    for (const Block& b : live) {
        CHECK(intact(b));
        mem_free(b.p);
    }
    CHECK(mem_stats(tag).current == base.current);
    CHECK(mem_stats(tag).count == base.count);
}

TEST_CASE("memory property: Arena matches an offset model under random alloc, mark and reset") {
    grim_test::LogCapture log;
    for (u64 seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 21);
        const usize capacity = 4096 + rng.next_below(60000);
        Arena arena;
        REQUIRE(arena.init(capacity, MemTag::Temp, "property"));
        const uintptr_t base = reinterpret_cast<uintptr_t>(arena.alloc(0, 1));  // used stays 0
        arena.reset();
        usize used = 0, high = 0;
        std::vector<Block> live;
        std::vector<std::pair<ArenaMark, usize>> marks;  // mark, live.size() at the mark
        bool exhausted_logged = false;
        log.clear();
        for (int step = 0; step < 4000; ++step) {
            CAPTURE(step);
            const u32 op = rng.next_below(10);
            if (op < 7) {
                const usize size = rng.next_below(op == 0 ? 20000 : 600);
                const usize align = random_align(rng);
                const usize start = ((base + used + align - 1) & ~(align - 1)) - base;
                const bool fits = start <= capacity && size <= capacity - start;
                const int errors_before = log.count_level(LogLevel::Error);
                u8* p = static_cast<u8*>(arena.alloc(size, align));
                REQUIRE((p != nullptr) == fits);
                if (p) {
                    CHECK(reinterpret_cast<uintptr_t>(p) == base + start);
                    CHECK(reinterpret_cast<uintptr_t>(p) % align == 0);
                    CHECK(arena.owns(p) == (start < capacity));
                    used = start + size;
                    high = std::max(high, used);
                    Block b{p, size, align, static_cast<u8>(1 + rng.next_below(255))};
                    fill(b);
                    live.push_back(b);
                } else {
                    // One error per exhaustion until the next reset.
                    CHECK(log.count_level(LogLevel::Error) - errors_before == (exhausted_logged ? 0 : 1));
                    exhausted_logged = true;
                }
            } else if (op < 8) {
                marks.emplace_back(arena.mark(), live.size());
                CHECK(arena.mark().offset == used);
            } else if (!marks.empty()) {
                const usize k = rng.next_below(static_cast<u32>(marks.size()));
                const auto [mark, count] = marks[k];
                arena.reset_to(mark);
                used = mark.offset;
                live.resize(count);
                marks.resize(k);  // later marks are invalid now
                exhausted_logged = false;
            }
            REQUIRE(arena.used() == used);
            REQUIRE(arena.remaining() == capacity - used);
            REQUIRE(arena.high_water() == high);
            for (const Block& b : live) REQUIRE(intact(b));
        }
        arena.reset();
        CHECK(arena.used() == 0);
        CHECK(arena.alloc(capacity, 1) != nullptr);  // the whole block is reusable
        // Typed allocation overflow returns nullptr instead of wrapping.
        CHECK(arena.alloc<u64>(static_cast<usize>(-1) / 4) == nullptr);
    }
}

TEST_CASE("memory property: BlockArena and FrameArena alignment, isolation and lifetimes") {
    Rng rng(6060);
    const MemStats base = mem_stats(MemTag::Temp);
    {
        BlockArena arena;
        arena.init(1024, MemTag::Temp);
        std::vector<Block> blocks;
        usize last_reserved = 0;
        for (int i = 0; i < 3000; ++i) {
            CAPTURE(i);
            Block b;
            b.size = rng.next_below(i % 50 == 0 ? 5000 : 300);
            b.align = random_align(rng);
            b.pattern = static_cast<u8>(1 + rng.next_below(255));
            b.p = static_cast<u8*>(arena.alloc(b.size, b.align));
            REQUIRE(b.p != nullptr);
            CHECK(reinterpret_cast<uintptr_t>(b.p) % b.align == 0);
            fill(b);
            blocks.push_back(b);
            CHECK(arena.bytes_reserved() >= last_reserved);
            last_reserved = arena.bytes_reserved();
            if (i % 97 == 0) {
                for (const Block& o : blocks) REQUIRE(intact(o));
            }
        }
        for (const Block& o : blocks) CHECK(intact(o));
        arena.reset();
        CHECK(arena.bytes_reserved() == 0);
    }
    CHECK(mem_stats(MemTag::Temp).current == base.current);

    FrameArena frames;
    REQUIRE(frames.init(8192, MemTag::Temp));
    std::vector<Block> previous, current;
    for (int frame = 0; frame < 200; ++frame) {
        CAPTURE(frame);
        frames.begin_frame();
        previous.swap(current);
        current.clear();
        const u32 n = rng.next_below(20);
        for (u32 k = 0; k < n; ++k) {
            Block b;
            b.size = rng.next_below(300);
            b.align = usize{1} << rng.next_below(8);
            b.pattern = static_cast<u8>(1 + rng.next_below(255));
            b.p = static_cast<u8*>(frames.alloc(b.size, b.align));
            if (!b.p) break;  // frame budget exhausted: fine, nothing returned
            CHECK(reinterpret_cast<uintptr_t>(b.p) % b.align == 0);
            fill(b);
            current.push_back(b);
        }
        // Last frame's memory is still intact while this frame allocates.
        for (const Block& b : previous) REQUIRE(intact(b));
        for (const Block& b : current) REQUIRE(intact(b));
    }
    frames.shutdown();
    CHECK(mem_stats(MemTag::Temp).current == base.current);
}

TEST_CASE("memory property: the frame allocation counter counts heap allocations only") {
    Rng rng(4040);
    Arena arena;
    REQUIRE(arena.init(1 << 16, MemTag::Temp));
    for (int frame = 0; frame < 50; ++frame) {
        mem_begin_frame();
        u32 expected = 0;
        std::vector<void*> ptrs;
        for (u32 k = 0, n = rng.next_below(30); k < n; ++k) {
            if (rng.next_bool()) {
                ptrs.push_back(mem_alloc(rng.next_below(100), 16, MemTag::Temp));
                ++expected;
            } else {
                (void)arena.alloc(rng.next_below(64));  // arenas never touch the heap
            }
        }
        for (void* p : ptrs) mem_free(p);  // frees are not allocations
        CHECK(mem_frame_alloc_count() == expected);
        arena.reset();
    }
}

TEST_CASE("memory property: size overflow is an error, not a wrapped allocation") {
    grim_test::LogCapture log;
    const MemStats base = mem_stats(MemTag::Temp);
    // Only sizes whose padded size wraps: anything smaller would reach malloc
    // (and a sanitizer's allocator aborts on impossible sizes by design).
    for (usize delta : {usize{0}, usize{1}, usize{15}, usize{16}, usize{30}}) {
        CHECK(mem_alloc(static_cast<usize>(-1) - delta, 16, MemTag::Temp) == nullptr);
        CHECK(mem_alloc(static_cast<usize>(-1) - delta, 4096, MemTag::Temp) == nullptr);
    }
    CHECK(log.count_level(LogLevel::Error) >= 10);
    CHECK(mem_stats(MemTag::Temp).current == base.current);
    CHECK(mem_stats(MemTag::Temp).count == base.count);

#if !defined(_WIN32)
    // BlockArena reports an impossible request through mem_out_of_memory
    // (fatal: abort) instead of handing out a block whose size wrapped. Run
    // in a child process so the abort can be observed.
    for (usize delta : {usize{0}, usize{40}}) {
        CAPTURE(delta);
        std::fflush(nullptr);  // nothing buffered may be written twice
        const pid_t pid = fork();
        REQUIRE(pid >= 0);
        if (pid == 0) {
            // The child must die by the default SIGABRT action, not by the
            // test framework's crash handler (which would report a crash).
            std::signal(SIGABRT, SIG_DFL);
            log_set_stdout_enabled(false);
            BlockArena arena;
            arena.init(1024, MemTag::Temp);
            void* p = arena.alloc(static_cast<usize>(-1) - delta, 16);
            _exit(p ? 3 : 4);  // reaching this line is the bug
        }
        int status = 0;
        REQUIRE(waitpid(pid, &status, 0) == pid);
        CHECK(WIFSIGNALED(status));
        if (WIFSIGNALED(status)) CHECK(WTERMSIG(status) == SIGABRT);
        if (WIFEXITED(status)) CHECK(WEXITSTATUS(status) == -1);  // shows the exit code on failure
    }
#else
    MESSAGE("BlockArena overflow death test needs fork(): skipped on Windows");
#endif
}

// Tests for engine/core/memory.h.
#include <doctest.h>

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <string>
#include <thread>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/memory.h"

using namespace grim;

TEST_CASE("mem_alloc tracks size, count and peak per tag") {
    const MemStats before = mem_stats(MemTag::Demo);
    void* a = mem_alloc(1000, 16, MemTag::Demo);
    void* b = mem_alloc(24, 64, MemTag::Demo);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(reinterpret_cast<usize>(a) % 16 == 0);
    CHECK(reinterpret_cast<usize>(b) % 64 == 0);
    CHECK(mem_alloc_size(a) == 1000);
    MemStats during = mem_stats(MemTag::Demo);
    CHECK(during.current == before.current + 1024);
    CHECK(during.count == before.count + 2);
    CHECK(during.peak >= before.current + 1024);
    CHECK(during.total_allocs == before.total_allocs + 2);
    std::memset(a, 0xAB, 1000);
    mem_free(a);
    mem_free(b);
    mem_free(nullptr);
    const MemStats after = mem_stats(MemTag::Demo);
    CHECK(after.current == before.current);
    CHECK(after.count == before.count);
    CHECK(after.peak >= before.current + 1024);
}

TEST_CASE("mem_alloc honours large alignments and zero sizes") {
    for (usize align : {16u, 32u, 128u, 4096u}) {
        void* p = mem_alloc(3, align, MemTag::Temp);
        REQUIRE(p);
        CHECK(reinterpret_cast<usize>(p) % align == 0);
        mem_free(p);
    }
    void* z = mem_alloc(0, 16, MemTag::Temp);
    CHECK(z != nullptr);
    mem_free(z);
}

TEST_CASE("mem_realloc preserves contents and tag") {
    const MemStats before = mem_stats(MemTag::UI);
    char* p = static_cast<char*>(mem_alloc(8, 16, MemTag::UI));
    std::copy_n("grimoire", 8, p);                                 // 8 raw bytes, no terminator (the block is 8 bytes)
    p = static_cast<char*>(mem_realloc(p, 64, 16, MemTag::Core));  // tag of the block wins
    REQUIRE(p);
    CHECK(std::memcmp(p, "grimoire", 8) == 0);
    CHECK(mem_stats(MemTag::UI).current == before.current + 64);
    p = static_cast<char*>(mem_realloc(p, 4, 16, MemTag::UI));
    CHECK(std::memcmp(p, "grim", 4) == 0);
    mem_free(p);
    CHECK(mem_stats(MemTag::UI).current == before.current);
    void* fresh = mem_realloc(nullptr, 10, 16, MemTag::UI);
    CHECK(fresh);
    mem_free(fresh);
}

TEST_CASE("mem_track_external and budgets") {
    grim_test::LogCapture log;
    const MemStats before = mem_stats(MemTag::RenderLightmaps);
    CHECK(before.budget == 32 * kMiB);
    CHECK(mem_default_budget(MemTag::Tools) == 0);
    CHECK(std::string(mem_tag_name(MemTag::RenderTextures)) == "render.textures");

    mem_track_external(MemTag::RenderLightmaps, 10 * kMiB);
    CHECK(mem_stats(MemTag::RenderLightmaps).current == before.current + static_cast<i64>(10 * kMiB));
    CHECK(log.count_level(LogLevel::Warn) == 0);

    // Crossing the budget warns once, not on every allocation.
    mem_track_external(MemTag::RenderLightmaps, 40 * kMiB);
    mem_track_external(MemTag::RenderLightmaps, 1 * kMiB);
    CHECK(log.count_level(LogLevel::Warn) == 1);
    CHECK(log.contains("render.lightmaps"));
    mem_track_external(MemTag::RenderLightmaps, -51 * static_cast<i64>(kMiB));
    CHECK(mem_stats(MemTag::RenderLightmaps).current == before.current);

    // Budgets can be overridden.
    mem_set_budget(MemTag::RenderLightmaps, 1 * kMiB);
    CHECK(mem_stats(MemTag::RenderLightmaps).budget == 1 * kMiB);
    mem_set_budget(MemTag::RenderLightmaps, 32 * kMiB);
}

TEST_CASE("mem_assert_budgets turns budget overflow into an assertion") {
    grim_test::LogCapture log;
    grim_test::AssertCapture asserts;
    REQUIRE(cvar_set("mem_assert_budgets", "1", CvarSource::Code));
    mem_set_budget(MemTag::Network, 1024);
    void* p = mem_alloc(2048, 16, MemTag::Network);
    CHECK(asserts.failures() == 1);
    mem_free(p);
    mem_set_budget(MemTag::Network, mem_default_budget(MemTag::Network));
    cvar_set("mem_assert_budgets", "0", CvarSource::Code);
}

TEST_CASE("steady-state guard counts and reports frame allocations") {
    grim_test::LogCapture log;
    mem_begin_frame();
    CHECK(mem_frame_alloc_count() == 0);
    void* p = mem_alloc(16, 16, MemTag::Core);
    CHECK(mem_frame_alloc_count() == 1);
    CHECK(log.count_level(LogLevel::Warn) == 0);  // not in steady state yet
    mem_free(p);

    mem_set_steady_state(true);
    CHECK(mem_steady_state());
    p = mem_alloc(32, 16, MemTag::Effects);
    CHECK(log.count_level(LogLevel::Warn) == 1);
    CHECK(log.contains("effects"));
    mem_free(p);
    {
        grim_test::AssertCapture asserts;
        cvar_set("mem_strict", "1", CvarSource::Code);
        p = mem_alloc(32, 16, MemTag::Effects);
        CHECK(asserts.failures() == 1);
        mem_free(p);
        cvar_set("mem_strict", "0", CvarSource::Code);
    }
    mem_set_steady_state(false);
    mem_begin_frame();
    CHECK(mem_frame_alloc_count() == 0);
}

TEST_CASE("heap_allocator forwards to the tagged heap") {
    Allocator& alloc = heap_allocator(MemTag::Models);
    const MemStats before = mem_stats(MemTag::Models);
    void* p = alloc.alloc(100, 32);
    CHECK(reinterpret_cast<usize>(p) % 32 == 0);
    CHECK(mem_stats(MemTag::Models).current == before.current + 100);
    alloc.free(p);
    CHECK(mem_stats(MemTag::Models).current == before.current);
    CHECK(&heap_allocator(MemTag::Models) == &alloc);
}

TEST_CASE("Arena allocation, alignment, marks and exhaustion") {
    grim_test::LogCapture log;
    Arena arena;
    REQUIRE(arena.init(1024, MemTag::Temp, "test"));
    CHECK(arena.capacity() == 1024);
    void* a = arena.alloc(10, 1);
    void* b = arena.alloc(16, 64);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(reinterpret_cast<usize>(b) % 64 == 0);
    CHECK(arena.owns(a));
    const ArenaMark mark = arena.mark();
    u32* ints = arena.alloc<u32>(8);
    REQUIRE(ints);
    for (int i = 0; i < 8; ++i) ints[i] = static_cast<u32>(i);
    struct Pair {
        int x;
        float y;
        Pair(int x_, float y_) : x(x_), y(y_) {}
    };
    Pair* pair = arena.make<Pair>(3, 4.5f);
    CHECK(pair->x == 3);
    const usize used = arena.used();
    arena.reset_to(mark);
    CHECK(arena.used() < used);
    CHECK(arena.alloc<u32>(8) == ints);  // same memory handed out again

    CHECK(arena.alloc(4096) == nullptr);  // exhaustion: nullptr + one log line
    CHECK(arena.alloc(4096) == nullptr);
    CHECK(log.count_level(LogLevel::Error) == 1);
    CHECK(arena.high_water() <= arena.capacity());
    arena.reset();
    CHECK(arena.used() == 0);
    CHECK(arena.alloc(1000) != nullptr);  // reset re-arms the exhaustion log
    arena.shutdown();
    CHECK_FALSE(arena.initialized());
}

TEST_CASE("Arena over a caller buffer and zeroed allocation") {
    alignas(64) unsigned char buffer[256];
    std::memset(buffer, 0xFF, sizeof(buffer));
    Arena arena;
    arena.init_from_buffer(buffer, sizeof(buffer), "stack");
    unsigned char* p = static_cast<unsigned char*>(arena.alloc_zeroed(32, 16));
    REQUIRE(p);
    for (int i = 0; i < 32; ++i) CHECK(p[i] == 0);
    Arena moved = std::move(arena);
    CHECK(moved.used() >= 32);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK_FALSE(arena.initialized());
}

TEST_CASE("FrameArena keeps the previous frame alive") {
    FrameArena frames;
    REQUIRE(frames.init(256, MemTag::Temp));
    int* frame0 = frames.alloc<int>(4);
    REQUIRE(frame0);
    frame0[0] = 1234;
    frames.begin_frame();
    int* frame1 = frames.alloc<int>(4);
    REQUIRE(frame1);
    CHECK(frame1 != frame0);
    CHECK(frame0[0] == 1234);  // still valid one frame later
    frames.begin_frame();
    CHECK(frames.alloc<int>(4) == frame0);  // buffer 0 recycled
    frames.shutdown();
}

TEST_CASE("BlockArena grows and handles oversized requests") {
    BlockArena arena;
    arena.init(256, MemTag::Temp);
    void* small = arena.alloc(64);
    void* big = arena.alloc(10000);  // dedicated block
    void* small2 = arena.alloc(64);  // continues in the regular block
    REQUIRE(small);
    REQUIRE(big);
    REQUIRE(small2);
    std::memset(big, 1, 10000);
    CHECK(static_cast<unsigned char*>(small2) - static_cast<unsigned char*>(small) < 256);
    for (int i = 0; i < 100; ++i) CHECK(arena.alloc(100) != nullptr);
    CHECK(arena.bytes_reserved() > 10000);
    arena.reset();
    CHECK(arena.bytes_reserved() == 0);
}

TEST_CASE("ScratchScope nests and releases per thread") {
    Arena& scratch = scratch_arena();
    const usize base = scratch.used();
    {
        ScratchScope outer;
        void* a = outer.alloc(100);
        CHECK(a != nullptr);
        {
            ScratchScope inner;
            inner.alloc(200);
            CHECK(scratch.used() >= base + 300);
        }
        CHECK(scratch.used() >= base + 100);
        CHECK(scratch.used() < base + 300);
    }
    CHECK(scratch.used() == base);

    // Each thread has its own scratch arena.
    Arena* other = nullptr;
    std::thread t([&other] {
        ScratchScope s;
        s.alloc(64);
        other = &s.arena();
    });
    t.join();
    CHECK(other != &scratch);
}

TEST_CASE("memory_init creates the process arenas") {
    MemoryConfig config;
    config.permanent_arena_bytes = 64 * kKiB;
    config.level_arena_bytes = 128 * kKiB;
    config.frame_arena_bytes = 16 * kKiB;
    REQUIRE(memory_init(config));
    CHECK(permanent_arena().capacity() == 64 * kKiB);
    CHECK(level_arena().capacity() == 128 * kKiB);
    void* p = frame_arena().alloc(100);
    CHECK(p != nullptr);
    mem_begin_frame();  // flips the frame arena
    CHECK(frame_arena().current().used() == 0);
    memory_shutdown();
    CHECK_FALSE(permanent_arena().initialized());
}

TEST_CASE("mem_report writes a table and is a console command") {
    std::string text;
    mem_write_report([](const char* line, void* user) { *static_cast<std::string*>(user) += std::string(line) + "\n"; },
                     &text);
    CHECK(text.find("render.textures") != std::string::npos);
    CHECK(text.find("total tracked") != std::string::npos);
    CHECK(process_resident_bytes() > 0);

    grim_test::LogCapture log;
    cmd_execute_string("mem_report");
    CHECK(log.contains("audio.sfx"));
}

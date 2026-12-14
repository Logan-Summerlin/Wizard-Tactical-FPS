// Micro-benchmark: 100k traces in a ~2000-brush CollisionBuilder world
// (PROJECT_PLAN 3.4: a player box sweep should cost a few microseconds).
// Reports timings with MESSAGE; asserts only very loose bounds (so sanitizer
// builds pass) plus "no allocation during queries".
#include <doctest.h>

#include <cstdio>

#include "collision_test_util.h"
#include "engine/core/memory.h"
#include "engine/core/time.h"

using namespace grim;
using namespace coltest;

namespace {

// A 4096 x 4096 "city": floor tiles, walls, crates, ramps, stairs, diagonal
// walls, pillars, clip and water volumes, and a few door models.
void build_city(CollisionBuilder& b, Rng& rng) {
    // Floor tiles (64 brushes).
    for (int x = 0; x < 8; ++x) {
        for (int y = 0; y < 8; ++y) {
            const f32 x0 = -2048.0f + x * 512.0f, y0 = -2048.0f + y * 512.0f;
            b.add_box(Vec3(x0, y0, -32), Vec3(x0 + 512, y0 + 512, 0));
        }
    }
    int brushes = 64;
    while (brushes < 1980) {
        const Vec3 c = random_point(rng, 1900, 0, 64);
        switch (rng.range_i32(0, 9)) {
            case 0:
            case 1:
            case 2: {  // crates and wall segments
                const Vec3 h{rng.range_f32(8, 128), rng.range_f32(8, 128), rng.range_f32(16, 128)};
                b.add_box(Vec3(c.x - h.x, c.y - h.y, 0), Vec3(c.x + h.x, c.y + h.y, 2 * h.z));
                ++brushes;
                break;
            }
            case 3: {
                // (RNG draws are sequenced: argument evaluation order is unspecified.)
                const f32 len = rng.range_f32(16, 160);
                const f32 yaw = rng.range_f32(0, 180);
                b.add_yawed_box(Vec3(c.x, c.y, 64), Vec3(len, 8, 64), yaw);
                ++brushes;
                break;
            }
            case 4: {
                const Vec2 footprint{rng.range_f32(64, 256), rng.range_f32(64, 128)};
                const RampDir dir = static_cast<RampDir>(rng.range_i32(0, 3));
                const f32 angle = rng.range_f32(10, 50);
                b.add_ramp(Vec3(c.x, c.y, 0), footprint, dir, angle);
                ++brushes;
                break;
            }
            case 5:
                b.add_stairs(Vec3(c.x, c.y, 0), static_cast<RampDir>(rng.range_i32(0, 3)), 6, 16, 16, 96);
                brushes += 6;
                break;
            case 6:
                add_octahedron(b, Vec3(c.x, c.y, 32), rng.range_f32(16, 64));
                ++brushes;
                break;
            case 7:
                b.add_box(Vec3(c.x, c.y, 0), Vec3(c.x + 64, c.y + 64, 256), gbsp::kContentsPlayerClip);
                ++brushes;
                break;
            case 8:
                b.add_box(Vec3(c.x, c.y, 0), Vec3(c.x + 256, c.y + 256, 48), gbsp::kContentsWater);
                ++brushes;
                break;
            default:
                add_random_convex(b, rng, Vec3(c.x, c.y, 48), rng.range_f32(16, 64));
                ++brushes;
                break;
        }
    }
    for (int i = 0; i < 16; ++i) {
        const Vec3 c = random_point(rng, 1800, 0, 0);
        b.begin_model(c);
        b.add_box(c, c + Vec3(8, 96, 128));
        b.end_model();
    }
}

i64 total_heap_allocs() {
    i64 n = 0;
    for (usize t = 0; t < kMemTagCount; ++t) n += mem_stats(static_cast<MemTag>(t)).total_allocs;
    return n;
}

}  // namespace

TEST_CASE("benchmark: 100k traces in a 2000-brush world") {
    Rng rng(20261214);
    CollisionBuilder b;
    build_city(b, rng);
    const CollisionData& data = b.data();
    CollisionWorld w;
    Stopwatch build_watch;
    REQUIRE(w.build(data).ok());
    const f64 build_ms = build_watch.elapsed_ms();
    const CollisionStats st = w.stats();
    CHECK(st.brushes >= 1900);
    // Some doors move.
    for (u32 m = 1; m < w.model_count(); m += 3) w.set_model_origin(m, Vec3(0, 0, 64));
    w.set_model_transform(2, Vec3(), 37.0f);

    constexpr int kTraces = 100000;
    struct Query {
        Vec3 s, e;
    };
    std::vector<Query> short_moves(kTraces), long_rays(kTraces), positions(kTraces);
    for (int i = 0; i < kTraces; ++i) {
        // pmove-like: one tick at up to ~1000 u/s, or a step/ground probe.
        const Vec3 s = random_point(rng, 2000, 1, 200);
        const Vec3 d{rng.range_f32(-16, 16), rng.range_f32(-16, 16), rng.range_f32(-20, 8)};
        short_moves[static_cast<usize>(i)] = Query{s, s + d};
        // Hitscan: up to 4096 units in a random direction.
        const Vec3 dir = normalize(Vec3{rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-0.4f, 0.2f)});
        long_rays[static_cast<usize>(i)] = Query{s + Vec3(0, 0, 64), s + Vec3(0, 0, 64) + dir * rng.range_f32(256, 4096)};
        positions[static_cast<usize>(i)] = Query{s, s};
    }

    const i64 allocs_before = total_heap_allocs();
    u32 sink = 0;
    f64 sum = 0.0;

    Stopwatch sw;
    for (const Query& q : short_moves) {
        const TraceResult tr = w.trace(q.s, q.e, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        sum += tr.fraction;
        sink += tr.start_solid ? 1u : 0u;
    }
    const f64 short_ns = sw.elapsed_ms() * 1e6 / kTraces;

    sw.start();
    for (const Query& q : long_rays) {
        const TraceResult tr = w.trace(q.s, q.e, kZero, kZero, gbsp::kMaskShot);
        sum += tr.fraction;
    }
    const f64 ray_ns = sw.elapsed_ms() * 1e6 / kTraces;

    sw.start();
    for (const Query& q : long_rays) {
        const TraceResult tr = w.trace(q.s, lerp(q.s, q.e, 0.25f), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        sum += tr.fraction;
    }
    const f64 long_box_ns = sw.elapsed_ms() * 1e6 / kTraces;

    sw.start();
    for (const Query& q : positions) {
        const TraceResult tr = w.trace(q.s, q.e, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        sink += tr.all_solid ? 1u : 0u;
    }
    const f64 pos_ns = sw.elapsed_ms() * 1e6 / kTraces;

    sw.start();
    for (const Query& q : positions) sink += w.point_contents(q.s);
    const f64 point_ns = sw.elapsed_ms() * 1e6 / kTraces;

    sw.start();
    for (const Query& q : positions) sink += w.box_contents(q.s + kPlayerMins, q.s + kPlayerMaxs);
    const f64 box_ns = sw.elapsed_ms() * 1e6 / kTraces;

    const i64 allocs_after = total_heap_allocs();
    CHECK(allocs_after == allocs_before);  // queries never allocate

    char line[512];
    std::snprintf(line, sizeof(line),
                  "collision bench: %u brushes, %u planes, %u nodes (depth %u), build %.1f ms\n"
                  "  player box, short move:   %7.0f ns/trace\n"
                  "  ray, up to 4096 units:    %7.0f ns/trace\n"
                  "  player box, up to 1024:   %7.0f ns/trace\n"
                  "  player box, position:     %7.0f ns/trace\n"
                  "  point_contents:           %7.0f ns\n"
                  "  box_contents (hull):      %7.0f ns   (checksum %.1f/%u)",
                  st.brushes, st.planes, st.nodes, st.max_depth, build_ms, short_ns, ray_ns, long_box_ns, pos_ns,
                  point_ns, box_ns, sum, sink);
    MESSAGE(line);
    // Very loose sanity bounds (sanitizer/debug builds are much slower).
    CHECK(short_ns < 100000.0);
    CHECK(ray_ns < 200000.0);
}

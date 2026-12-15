// engine/collision micro-benchmarks on the ~2000-brush "city"
// (bench_worlds.h; same world as tests/unit/collision/bench_test.cpp, whose
// timings are informational MESSAGEs). Each operation is one query from a
// pre-generated, seeded list of 4096 queries.
#include <vector>

#include "bench.h"
#include "bench_worlds.h"

using namespace grim;

namespace {

constexpr u32 kQueries = 4096;
const Vec3 kPlayerMins(-16.0f, -16.0f, 0.0f);
const Vec3 kPlayerMaxs(16.0f, 16.0f, 72.0f);
const Vec3 kZero(0.0f, 0.0f, 0.0f);

struct Query {
    Vec3 s, e;
};

struct CityFixture {
    CollisionWorld world;
    bool ok = false;
    std::vector<Query> short_moves, long_rays, long_boxes, positions;
};

const CityFixture& city() {
    static CityFixture c;
    static const bool built = [] {
        Rng rng(20261214);
        CollisionBuilder b;
        bench_worlds::build_city(b, rng);
        c.ok = c.world.build(b.data()).ok();
        if (!c.ok) return false;
        // Some doors are open, one is rotated.
        for (u32 m = 1; m < c.world.model_count(); m += 3) c.world.set_model_origin(m, Vec3(0, 0, 64));
        c.world.set_model_transform(2, Vec3(), 37.0f);
        for (u32 i = 0; i < kQueries; ++i) {
            const Vec3 s = bench_worlds::random_point(rng, 2000, 1, 200);
            const Vec3 d{rng.range_f32(-16, 16), rng.range_f32(-16, 16), rng.range_f32(-20, 8)};
            c.short_moves.push_back(Query{s, s + d});
            const Vec3 dir = normalize(Vec3{rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-0.4f, 0.2f)});
            const f32 len = rng.range_f32(256, 4096);
            const Vec3 eye = s + Vec3(0, 0, 64);
            c.long_rays.push_back(Query{eye, eye + dir * len});
            c.long_boxes.push_back(Query{eye, lerp(eye, eye + dir * len, 0.25f)});
            c.positions.push_back(Query{s, s});
        }
        return true;
    }();
    (void)built;
    return c;
}

// Shared body: one trace per operation over the query list.
void bench_trace(grim_bench::State& state, const std::vector<Query>& qs, Vec3 mins, Vec3 maxs, u32 mask) {
    const CityFixture& f = city();
    if (!f.ok) {
        state.error("collision world build failed");
        return;
    }
    u32 i = 0;
    f32 acc = 0.0f;
    for (auto _ : state) {
        const Query& q = qs[i];
        const TraceResult tr = f.world.trace(q.s, q.e, mins, maxs, mask);
        acc += tr.fraction;
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_trace_ray, "collision/trace_ray_4096",
               "hitscan ray up to 4096 units from eye height through the 2000-brush city (spell traces)") {
    bench_trace(state, city().long_rays, kZero, kZero, gbsp::kMaskShot);
}

GRIM_BENCHMARK(bm_trace_box_short, "collision/trace_box_short",
               "player box sweep of one tick (<= 16 u horizontal, -20..8 u vertical): pmove FlyMove trace") {
    bench_trace(state, city().short_moves, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
}

GRIM_BENCHMARK(bm_trace_box_long, "collision/trace_box_long",
               "player box sweep up to 1024 u: projectile hulls, teleport and spawn checks") {
    bench_trace(state, city().long_boxes, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
}

GRIM_BENCHMARK(bm_trace_box_position, "collision/trace_box_position",
               "player box position test (start == end): pmove stuck / unduck room checks") {
    bench_trace(state, city().positions, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
}

GRIM_BENCHMARK(bm_point_contents, "collision/point_contents",
               "point_contents at a random point: water level and liquid checks (3 per pmove tick)") {
    const CityFixture& f = city();
    if (!f.ok) {
        state.error("collision world build failed");
        return;
    }
    u32 i = 0, acc = 0;
    for (auto _ : state) {
        acc += f.world.point_contents(f.positions[i].s);
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_box_contents, "collision/box_contents",
               "box_contents of a player hull: trigger / ladder / liquid volume overlap per tick") {
    const CityFixture& f = city();
    if (!f.ok) {
        state.error("collision world build failed");
        return;
    }
    u32 i = 0, acc = 0;
    for (auto _ : state) {
        const Vec3 p = f.positions[i].s;
        acc += f.world.box_contents(p + kPlayerMins, p + kPlayerMaxs);
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

}  // namespace

// Properties of traces and contents queries on random worlds, checked against references that share no code with the
// implementation, and the cross-compiler determinism of the results.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "collision_test_util.h"
#include "engine/core/hash.h"
#include "engine/core/memory.h"

using namespace grim;
using namespace coltest;

namespace {

struct Hull {
    Vec3 mins, maxs;
};

// A ray, the player's hulls or a random box.
Hull random_hull(Rng& rng, int i) {
    if (i % 4 == 0) return Hull{};
    if (i % 4 == 1) return Hull{kPlayerMins, kPlayerMaxs};
    if (i % 4 == 2) return Hull{kPlayerMins, Vec3(16, 16, 36)};
    const Vec3 h{rng.range_f32(0.1f, 24), rng.range_f32(0.1f, 24), rng.range_f32(0.1f, 24)};
    return Hull{-h, h * rng.range_f32(0.5f, 1.5f)};
}

// Distance of the hull at `pos` from the plane it hit.
f32 gap(const TraceResult& tr, Vec3 pos, const Hull& hull) {
    const Vec3 e = (hull.maxs - hull.mins) * 0.5f;
    return dot(pos + (hull.mins + hull.maxs) * 0.5f, tr.normal) - dot(abs(tr.normal), e) - tr.plane_dist;
}

}  // namespace

TEST_CASE("property: trace results are well-formed and never end inside a brush") {
    for (u64 seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        Rng rng(seed * 7919);
        CollisionBuilder b;
        build_random_world(b, rng, 50, 256.0f);
        CollisionWorld w;
        build(w, b);
        const auto refs = reference_brushes(b.data());
        int blocked = 0;
        for (int i = 0; i < 1500; ++i) {
            CAPTURE(i);
            const Vec3 s = random_point(rng, 320, -40, 220);
            Vec3 e = random_point(rng, 320, -40, 220);
            if (i % 5 == 0) e = s + (e - s) * 0.05f;  // short moves
            const Hull hull = random_hull(rng, i);
            const TraceResult tr = w.trace(s, e, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid);
            REQUIRE(tr.fraction >= 0.0f);
            REQUIRE(tr.fraction <= 1.0f);
            if (tr.fraction == 0.0f) CHECK(tr.end_pos == s);
            if (tr.fraction == 1.0f) CHECK(tr.end_pos == e);
            if (tr.start_solid) continue;
            CHECK(max_penetration(refs, tr.end_pos, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid) <= 1e-3);
            if (!tr.hit()) continue;
            ++blocked;
            CHECK(approx(length(tr.normal), 1.0f));
            CHECK(gap(tr, tr.end_pos, hull) >= -1e-3f);
            CHECK(gap(tr, tr.end_pos, hull) <= kEps + 1e-3f);
        }
        CHECK(blocked > 200);
    }
}

TEST_CASE("property: traces equal a brute-force reference in axial worlds") {
    Rng rng(2024);
    CollisionBuilder b;
    build_random_world(b, rng, 300, 600.0f, /*axial_only=*/true);
    for (int i = 0; i < 20; ++i) {  // adjacent boxes and thin slabs
        const f32 x = static_cast<f32>(i * 32 - 320);
        b.add_box(Vec3(x, 700, 0), Vec3(x + 32, 732, 16));
        b.add_box(Vec3(x, 750, 0), Vec3(x + 32, 751, 200));
    }
    CollisionWorld w;
    build(w, b);
    mem_begin_frame();
    int hits = 0;
    u32 allocations = 0;
    for (int i = 0; i < 6000; ++i) {
        CAPTURE(i);
        const Vec3 s = random_point(rng, 800, -50, 400);
        Vec3 e = random_point(rng, 800, -50, 400);
        if (i % 3 == 0) e = s + (e - s) * 0.02f;
        if (i % 17 == 0) e = s;
        const Hull hull = random_hull(rng, i);
        const u32 before = mem_frame_alloc_count();
        const TraceResult tr = w.trace(s, e, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid);
        allocations += mem_frame_alloc_count() - before;
        const RefTrace ref = reference_trace(b.data(), s, e, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid);
        CHECK(tr.fraction == ref.fraction);
        CHECK(tr.start_solid == ref.start_solid);
        CHECK(tr.all_solid == ref.all_solid);
        hits += tr.hit() ? 1 : 0;
    }
    CHECK(hits > 1000);
    CHECK(allocations == 0);
}

TEST_CASE("many brushes with the same centre: the outermost is hit") {
    CollisionBuilder b;
    for (int i = 1; i <= 200; ++i) b.add_box(Vec3(static_cast<f32>(-i)), Vec3(static_cast<f32>(i)));
    CollisionWorld w;
    build(w, b);
    const TraceResult tr = w.trace(Vec3(-300, 5, 5), Vec3(300, 5, 5), kZero, kZero, ~0u);
    CHECK(tr.brush == 199);
    CHECK(approx(tr.end_pos.x, -200.0f - kEps));
}

TEST_CASE("property: results do not depend on the brush order") {
    Rng rng(99);
    struct Shape {
        int kind;
        Vec3 c, h;
        f32 a;
    };
    std::vector<Shape> shapes;
    for (int i = 0; i < 400; ++i) {
        shapes.push_back(Shape{rng.range_i32(0, 3), random_point(rng, 500, 0, 200),
                               Vec3{rng.range_f32(2, 60), rng.range_f32(2, 60), rng.range_f32(2, 60)},
                               rng.range_f32(5, 80)});
    }
    CollisionWorld worlds[2];
    for (CollisionWorld& w : worlds) {
        CollisionBuilder b;
        for (const Shape& s : shapes) {
            switch (s.kind) {
                case 0: b.add_box(s.c - s.h, s.c + s.h); break;
                case 1: b.add_yawed_box(s.c, s.h, s.a * 4.0f); break;
                case 2: b.add_ramp(s.c, Vec2(s.h.x * 2, s.h.y * 2), RampDir::NegY, s.a, 2.0f); break;
                default: add_octahedron(b, s.c, s.h.x); break;
            }
        }
        build(w, b);
        std::reverse(shapes.begin(), shapes.end());
    }
    for (int i = 0; i < 5000; ++i) {
        CAPTURE(i);
        const Vec3 s = random_point(rng, 600, -20, 260);
        const Vec3 e = (i % 2) ? random_point(rng, 600, -20, 260) : s + random_point(rng, 64, -64, 64);
        const Hull hull = random_hull(rng, i);
        const TraceResult a = worlds[0].trace(s, e, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid);
        const TraceResult b = worlds[1].trace(s, e, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid);
        CHECK(a.fraction == b.fraction);
        CHECK(a.end_pos == b.end_pos);
        CHECK(a.start_solid == b.start_solid);
        CHECK(a.all_solid == b.all_solid);
        CHECK(worlds[0].box_contents(s + kPlayerMins, s + kPlayerMaxs) ==
              worlds[1].box_contents(s + kPlayerMins, s + kPlayerMaxs));
    }
}

TEST_CASE("property: contents queries agree with exact containment") {
    Rng rng(5150);
    CollisionBuilder b;
    build_random_world(b, rng, 80, 200.0f);
    CollisionWorld w;
    build(w, b);
    const auto refs = reference_brushes(b.data());
    for (int i = 0; i < 4000; ++i) {
        const Vec3 p = random_point(rng, 260, -20, 160);
        bool inside = false, near_surface = false;
        for (const RefBrush& rb : refs) {
            double worst = -1e30;
            for (usize k = 0; k < rb.normals.size(); ++k) {
                worst = std::max(worst, ddot(rb.normals[k], d3(p)) - rb.dists[k]);
            }
            inside |= worst < -1e-3;
            near_surface |= std::fabs(worst) <= 1e-3;
        }
        if (near_surface && !inside) continue;
        CHECK((w.point_contents(p) != 0u) == inside);
        CHECK(w.box_contents(p, p) == w.point_contents(p));
        CHECK(w.trace(p, p, kZero, kZero, ~0u).all_solid == inside);
    }
}

TEST_CASE("property: fast moves never pass through thin slabs of any orientation") {
    const f32 thicknesses[] = {1.0f / 64.0f, 1.0f / 32.0f, 0.1f, 0.5f, 1.0f, 2.0f};
    int moves = 0;
    for (u64 seed = 1; seed <= 60; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 404);
        // An axial, a slightly tilted or any normal.
        Vec3 n = random_point(rng, 1.0f, -1.0f, 1.0f) * (seed % 3 == 0 ? 0.0f : seed % 3 == 1 ? 0.02f : 1.0f);
        if (seed % 3 != 2) n[rng.next_below(3)] = rng.next_bool() ? 1.0f : -1.0f;
        n = normalize(n);
        const f32 front = rng.range_f32(-200.0f, 200.0f);
        const f32 back = front - thicknesses[seed % 6];
        CollisionBuilder b;
        const auto add_slab = [&](f32 slab_front, f32 slab_back) {
            std::vector<Plane> planes = {Plane(n, slab_front), Plane(-n, -slab_back)};
            for (const Vec3& axis : {Vec3(1, 0, 0), Vec3(0, 1, 0), Vec3(0, 0, 1)}) {
                planes.push_back(Plane(axis, 8192.0f));
                planes.push_back(Plane(-axis, 8192.0f));
            }
            REQUIRE(b.add_convex(Span<const Plane>(planes.data(), planes.size())) >= 0);
        };
        // More slabs behind it, some of them touching: the front one is hit.
        f32 next = back;
        for (u64 k = 0; k < seed % 4; ++k) {
            const f32 thickness = rng.range_f32(1.0f / 64.0f, 1.0f);
            next -= rng.next_bool() ? 0.0f : rng.range_f32(0.0f, 4.0f);
            add_slab(next, next - thickness);
            next -= thickness;
        }
        add_slab(front, back);
        CollisionWorld w;
        build(w, b);
        Vec3 t1, t2;
        perpendicular_basis(n, &t1, &t2);
        for (int i = 0; i < 300; ++i) {
            CAPTURE(i);
            const Hull hull = random_hull(rng, i);
            const Vec3 centre = (hull.mins + hull.maxs) * 0.5f;
            const f32 support = dot(abs(n), (hull.maxs - hull.mins) * 0.5f);
            const f32 ahead = i % 7 == 0 ? rng.range_f32(0.001f, kEps) : rng.range_f32(kEps, 300.0f);
            const f32 behind = rng.range_f32(0.5f, 2500.0f);
            const f32 grazing = rng.range_f32(-1.0f, 1.0f) * (i % 4 == 0 ? 3000.0f : 300.0f);
            const f32 u1 = rng.range_f32(-1500.0f, 1500.0f);
            const f32 u2 = rng.range_f32(-1500.0f, 1500.0f);
            const Vec3 base = t1 * u1 + t2 * u2 - centre;
            const Vec3 start = base + n * (front + support + ahead);
            const Vec3 end = base + t1 * grazing + n * (back - support - behind);
            const f32 start_gap = dot(n, start + centre) - support - front;
            if (start_gap <= 1e-3f) continue;  // the positions were rounded into the slab
            ++moves;
            const TraceResult tr = w.trace(start, end, hull.mins, hull.maxs, gbsp::kMaskPlayerSolid);
            CHECK_FALSE(tr.start_solid);
            REQUIRE(tr.hit());
            CHECK(dot(tr.normal, n) > 0.999f);
            const f32 tolerance = 1e-3f * (1.0f + (length(start) + length(end)) / 1000.0f);
            const f32 rest = dot(n, tr.end_pos + centre) - support - front;
            CHECK(rest >= -tolerance);
            CHECK(rest <= std::fmax(kEps, start_gap) + tolerance);
        }
    }
    CHECK(moves > 15000);
}

// Client prediction runs the same traces as the server, whatever compiler built them: a fixed world and query set must
// give bit-identical results.
TEST_CASE("determinism: fixed world and queries hash to a known value") {
    Rng rng(0xC0111DE);
    CollisionBuilder b;
    build_random_world(b, rng, 150, 400.0f);
    b.add_stairs(Vec3(-64, -500, 0), RampDir::PosY, 10, 16, 12, 128);
    const u32 door = b.begin_model(Vec3(0, 0, 0));
    b.add_box(Vec3(0, -4, 0), Vec3(96, 4, 112));
    b.end_model();
    CollisionWorld w;
    build(w, b);
    w.set_model_transform(door, Vec3(10, 20, 0), 33.0f);

    u64 h = 0x9E3779B97F4A7C15ull;
    const auto add = [&h](const void* p, usize n) { h = hash_bytes(p, n, h); };
    const auto add_f32 = [&add](f32 v) { add(&v, sizeof(v)); };
    add(b.planes().data(), b.planes().size() * sizeof(gbsp::Plane));
    add(b.brushes().data(), b.brushes().size() * sizeof(gbsp::Brush));
    CHECK(h == 0x2cccd378afd07322ull);
    for (int i = 0; i < 4000; ++i) {
        const Vec3 s = random_point(rng, 450, -20, 250);
        const Vec3 e = (i % 3 == 0) ? s : random_point(rng, 450, -20, 250);
        const Vec3 mins = (i % 2) ? kPlayerMins : Vec3();
        const Vec3 maxs = (i % 2) ? kPlayerMaxs : Vec3();
        const TraceResult tr = w.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        for (const f32 v : {tr.fraction, tr.end_pos.x, tr.end_pos.y, tr.end_pos.z, tr.normal.x, tr.normal.y,
                            tr.normal.z, tr.plane_dist}) {
            add_f32(v);
        }
        const i32 ints[5] = {static_cast<i32>(tr.contents), tr.model, tr.brush, tr.start_solid ? 1 : 0,
                             tr.all_solid ? 1 : 0};
        add(ints, sizeof(ints));
        const u32 c = w.point_contents(s) ^ (w.box_contents(s + kPlayerMins, s + kPlayerMaxs) << 16);
        add(&c, sizeof(c));
    }
    CHECK(h == 0x6151c9e5e5683b7dull);
}

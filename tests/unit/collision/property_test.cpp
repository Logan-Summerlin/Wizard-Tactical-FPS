// Randomized property tests:
//   * a trace that does not start solid never ends inside any brush (exact
//     separating-axis check, independent of the implementation);
//   * blocked boxes rest within kDistEpsilon (+ rounding) of the hit plane;
//   * the BVH result equals a brute-force reference trace for axial worlds;
//   * results do not depend on brush order (BVH shape) or on rebuilding.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

TEST_CASE("property: trace end positions are never inside solid brushes") {
    for (u64 seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        Rng rng(seed * 7919);
        CollisionBuilder b;
        build_random_world(b, rng, 50, 256.0f);
        CollisionWorld w;
        REQUIRE(w.build(b.data()).ok());
        const auto refs = reference_brushes(b.data());
        int checked = 0, blocked = 0;
        for (int i = 0; i < 1500; ++i) {
            const Vec3 s = random_point(rng, 320, -40, 220);
            Vec3 e = random_point(rng, 320, -40, 220);
            if (i % 5 == 0) e = s + (e - s) * 0.05f;  // short moves
            Vec3 mins, maxs;
            switch (i % 4) {
                case 0: mins = maxs = Vec3(); break;  // ray
                case 1:
                    mins = kPlayerMins;
                    maxs = kPlayerMaxs;
                    break;  // player
                case 2:
                    mins = Vec3(-16, -16, 0);
                    maxs = Vec3(16, 16, 36);
                    break;  // crouched
                default: {
                    const Vec3 h{rng.range_f32(0.5f, 12), rng.range_f32(0.5f, 12), rng.range_f32(0.5f, 12)};
                    mins = -h;
                    maxs = h * rng.range_f32(0.5f, 1.5f);
                    break;
                }
            }
            const TraceResult tr = w.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
            if (tr.start_solid) continue;
            ++checked;
            const RefBrush* worst = nullptr;
            const double pen = max_penetration(refs, tr.end_pos, mins, maxs, gbsp::kMaskPlayerSolid, &worst);
            if (pen > 1e-3) {
                CAPTURE(i);
                CAPTURE(tr.fraction);
                CAPTURE(pen);
                CAPTURE(worst->index);
                CHECK(pen <= 1e-3);
            }
            if (tr.hit()) {
                ++blocked;
                // Distance of the box from the hit plane (support-expanded).
                const Vec3 c = tr.end_pos + (mins + maxs) * 0.5f;
                const Vec3 ext = (maxs - mins) * 0.5f;
                const f32 support =
                    std::fabs(tr.normal.x) * ext.x + std::fabs(tr.normal.y) * ext.y + std::fabs(tr.normal.z) * ext.z;
                const f32 gap = dot(c, tr.normal) - support - tr.plane_dist;
                CHECK(gap >= -1e-3f);
                CHECK(gap <= kEps + 1e-3f);
                // The start was at least as far as the end (the trace never
                // moves the box closer than it started, beyond epsilon).
                if (tr.fraction == 0.0f) {
                    CHECK(tr.end_pos == s);
                }
            }
        }
        CHECK(checked > 800);
        CHECK(blocked > 200);
    }
}

TEST_CASE("property: BVH trace equals a brute-force reference for axial worlds") {
    Rng rng(2024);
    CollisionBuilder b;
    build_random_world(b, rng, 300, 600.0f, /*axial_only=*/true);
    // Some exactly adjacent boxes (shared faces) and thin slabs.
    for (int i = 0; i < 20; ++i) {
        const f32 x = static_cast<f32>(i * 32 - 320);
        b.add_box(Vec3(x, 700, 0), Vec3(x + 32, 732, 16));
        b.add_box(Vec3(x, 750, 0), Vec3(x + 32, 751, 200));
    }
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const CollisionData& data = b.data();
    int hits = 0;
    for (int i = 0; i < 6000; ++i) {
        const Vec3 s = random_point(rng, 800, -50, 400);
        Vec3 e = random_point(rng, 800, -50, 400);
        if (i % 3 == 0) e = s + (e - s) * 0.02f;
        if (i % 17 == 0) e = s;
        const f32 h = (i % 4 == 0) ? 0.0f : rng.range_f32(1.0f, 24.0f);
        const Vec3 mins(-h, -h, 0.0f), maxs(h, h, 2.0f * h);
        const TraceResult tr = w.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        const RefTrace ref = reference_trace(data, s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        CAPTURE(i);
        CHECK(tr.fraction == ref.fraction);
        CHECK(tr.start_solid == ref.start_solid);
        CHECK(tr.all_solid == ref.all_solid);
        hits += tr.hit() ? 1 : 0;
    }
    CHECK(hits > 1000);
}

TEST_CASE("property: results do not depend on brush order or rebuilds") {
    Rng rng(99);
    // Build a list of shapes, then emit them in two different orders.
    struct Shape {
        int kind;
        Vec3 c;
        Vec3 h;
        f32 a;
    };
    std::vector<Shape> shapes;
    for (int i = 0; i < 400; ++i) {
        shapes.push_back(Shape{rng.range_i32(0, 3), random_point(rng, 500, 0, 200),
                               Vec3{rng.range_f32(2, 60), rng.range_f32(2, 60), rng.range_f32(2, 60)},
                               rng.range_f32(5, 80)});
    }
    auto emit = [](CollisionBuilder& b, const Shape& s) {
        switch (s.kind) {
            case 0: b.add_box(s.c - s.h, s.c + s.h); break;
            case 1: b.add_yawed_box(s.c, s.h, s.a * 4.0f); break;
            case 2: b.add_ramp(s.c, Vec2(s.h.x * 2, s.h.y * 2), RampDir::NegY, s.a, 2.0f); break;
            default: add_octahedron(b, s.c, s.h.x); break;
        }
    };
    CollisionBuilder b1, b2;
    for (const Shape& s : shapes) emit(b1, s);
    for (usize i = shapes.size(); i-- > 0;) emit(b2, shapes[i]);
    CollisionWorld w1, w2, w3;
    REQUIRE(w1.build(b1.data()).ok());
    REQUIRE(w2.build(b2.data()).ok());
    REQUIRE(w3.build(b1.data()).ok());
    const i32 n = static_cast<i32>(shapes.size());
    for (int i = 0; i < 5000; ++i) {
        const Vec3 s = random_point(rng, 600, -20, 260);
        const Vec3 e = (i % 2) ? random_point(rng, 600, -20, 260)
                               : s + Vec3{rng.range_f32(-64, 64), rng.range_f32(-64, 64), rng.range_f32(-64, 64)};
        const Vec3 mins = (i % 3 == 0) ? Vec3() : kPlayerMins;
        const Vec3 maxs = (i % 3 == 0) ? Vec3() : kPlayerMaxs;
        const TraceResult a = w1.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        const TraceResult b = w2.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        const TraceResult c = w3.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        CAPTURE(i);
        CHECK(a.fraction == b.fraction);
        CHECK(a.start_solid == b.start_solid);
        CHECK(a.all_solid == b.all_solid);
        CHECK(a.end_pos == b.end_pos);
        if (a.hit() && !a.all_solid && a.brush == n - 1 - b.brush) {
            // Same brush (reversed index): identical plane.
            CHECK(a.normal == b.normal);
        }
        // Rebuilding the same data gives bit-identical results.
        CHECK(a.fraction == c.fraction);
        CHECK(a.brush == c.brush);
        CHECK(a.normal == c.normal);
        CHECK(a.plane_dist == c.plane_dist);
        // Same question as contents queries.
        CHECK(w1.point_contents(s) == w2.point_contents(s));
        CHECK(w1.box_contents(s + kPlayerMins, s + kPlayerMaxs) == w2.box_contents(s + kPlayerMins, s + kPlayerMaxs));
    }
}

TEST_CASE("property: point_contents agrees with exact containment") {
    Rng rng(5150);
    CollisionBuilder b;
    build_random_world(b, rng, 80, 200.0f);
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const auto refs = reference_brushes(b.data());
    for (int i = 0; i < 4000; ++i) {
        const Vec3 p = random_point(rng, 260, -20, 160);
        // Points well inside (> 1e-3) or well outside a brush must agree.
        bool inside = false, near_surface = false;
        for (const RefBrush& rb : refs) {
            double worst = -1e30;
            for (usize k = 0; k < rb.normals.size(); ++k) {
                worst = std::max(worst, ddot(rb.normals[k], d3(p)) - rb.dists[k]);
            }
            if (worst < -1e-3) inside = true;
            if (std::fabs(worst) <= 1e-3) near_surface = true;
        }
        if (near_surface && !inside) continue;
        CHECK((w.point_contents(p) != 0u) == inside);
        // A zero-size box_contents is a point test.
        CHECK(w.box_contents(p, p) == w.point_contents(p));
        // A position trace agrees (strict inside).
        CHECK(w.trace(p, p, Vec3(), Vec3(), ~0u).all_solid == inside);
    }
}

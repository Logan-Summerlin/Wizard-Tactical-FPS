// CollisionWorld::trace basics: rays and boxes against a cube from every
// side and corner, the kDistEpsilon stop distance, touching/grazing moves,
// start_solid/all_solid, slopes, content masks and degenerate input.
#include <doctest.h>

#include <cmath>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

// Cube [0, 64]^3 as the only brush of the world.
struct CubeWorld {
    CollisionBuilder builder;
    CollisionWorld world;
    CubeWorld() {
        builder.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
        REQUIRE(world.build(builder.data()).ok());
    }
};

const Vec3 kAxes[6] = {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)};

}  // namespace

TEST_CASE("rays hit a cube from all six sides and stop kDistEpsilon short") {
    CubeWorld cw;
    const Vec3 center(32, 32, 32);
    for (const Vec3& n : kAxes) {
        // Start 100 units outside the face with normal n and fire inward.
        const Vec3 start = center + n * 132.0f;
        const Vec3 end = center - n * 132.0f;
        const TraceResult tr = cw.world.trace(start, end, kZero, kZero, gbsp::kMaskShot);
        CAPTURE(n.x);
        CAPTURE(n.y);
        CAPTURE(n.z);
        CHECK(tr.hit());
        CHECK_FALSE(tr.start_solid);
        CHECK_FALSE(tr.all_solid);
        CHECK(approx(tr.normal, n));
        // Face plane: dot(n, p) == plane_dist on the face.
        CHECK(approx(tr.plane_dist, dot(n, center) + 32.0f));
        // The ray stops kDistEpsilon in front of the face.
        CHECK(approx(dot(tr.end_pos, n) - tr.plane_dist, kEps, 1e-4f));
        CHECK(approx(tr.fraction, (100.0f - kEps) / 264.0f, 1e-6f));
        CHECK(tr.contents == gbsp::kContentsSolid);
        CHECK(tr.model == 0);
        CHECK(tr.brush == 0);
        // end_pos lies on the segment.
        CHECK(approx(tr.end_pos, start + (end - start) * tr.fraction, 1e-4f));
    }
}

TEST_CASE("boxes hit a cube from all six sides and rest kDistEpsilon off the face") {
    CubeWorld cw;
    const Vec3 center(32, 32, 32);
    const Vec3 mins(-4, -6, -8), maxs(4, 6, 8);  // asymmetric extents
    for (const Vec3& n : kAxes) {
        const Vec3 start = center + n * 150.0f;
        const Vec3 end = center - n * 150.0f;
        const TraceResult tr = cw.world.trace(start, end, mins, maxs, gbsp::kMaskPlayerSolid);
        CAPTURE(n.x);
        CAPTURE(n.y);
        CAPTURE(n.z);
        REQUIRE(tr.hit());
        CHECK(approx(tr.normal, n));
        // Box support distance toward -n: the face of the box nearest the cube.
        const f32 support = std::fabs(n.x) * 4 + std::fabs(n.y) * 6 + std::fabs(n.z) * 8;
        const f32 gap = dot(tr.end_pos, n) - support - tr.plane_dist;
        CHECK(approx(gap, kEps, 1e-4f));
        CHECK(gap > 0.0f);
    }
}

TEST_CASE("player box at eye height hits walls and floors") {
    CollisionBuilder b;
    b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));  // floor
    b.add_box(Vec3(256, -512, 0), Vec3(272, 512, 256));   // wall at x = 256
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());

    // Falling onto the floor: feet stop 1/32 above z = 0.
    TraceResult tr = w.trace(Vec3(0, 0, 100), Vec3(0, 0, -100), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.z, kEps, 1e-4f));
    CHECK(approx(tr.normal, Vec3(0, 0, 1)));
    CHECK(tr.plane_dist == 0.0f);

    // Running into the wall: the box's +x face stops 1/32 before x = 256.
    tr = w.trace(Vec3(0, 0, 1), Vec3(1000, 0, 1), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.x + 16.0f, 256.0f - kEps, 1e-4f));
    CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
    CHECK(tr.plane_dist == -256.0f);
}

TEST_CASE("ray toward a cube corner stops kDistEpsilon off each face") {
    CubeWorld cw;
    const TraceResult tr = cw.world.trace(Vec3(-10, -10, -10), Vec3(10, 10, 10), kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos, Vec3(-kEps, -kEps, -kEps), 1e-4f));
    // The normal is one of the three faces meeting at the corner.
    const bool corner_normal = approx(tr.normal, Vec3(-1, 0, 0)) || approx(tr.normal, Vec3(0, -1, 0)) ||
                               approx(tr.normal, Vec3(0, 0, -1));
    CHECK(corner_normal);
}

TEST_CASE("boxes sweeping past cube edges and corners") {
    CubeWorld cw;
    const Vec3 mins(-4, -4, -4), maxs(4, 4, 4);
    SUBCASE("passing beside an edge misses, overlapping hits") {
        // Box centre at y = -4.1: its +y face is 0.1 below the cube's y = 0 face.
        TraceResult tr = cw.world.trace(Vec3(-50, -4.1f, 32), Vec3(150, -4.1f, 32), mins, maxs, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
        CHECK(tr.end_pos == Vec3(150, -4.1f, 32));
        tr = cw.world.trace(Vec3(-50, -3.9f, 32), Vec3(150, -3.9f, 32), mins, maxs, gbsp::kMaskShot);
        CHECK(tr.hit());
        CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
    }
    SUBCASE("diagonal sweep past the vertical edge at the origin") {
        // Centre path x - y = c. The Minkowski sum is [-4, 68]^3: the corner
        // (-4, -4) lies on x - y = 0. A path with x - y = 8.5 crosses the
        // corner region (-4 + 8.5 = 4.5 > -4 inside y range?) -> hits.
        // Paths through x = y + 72.5 clear the far corner (68, -4) by 0.5.
        TraceResult tr =
            cw.world.trace(Vec3(72.5f - 100.0f, -100.0f, 32), Vec3(72.5f + 100.0f, 100.0f, 32), mins, maxs,
                           gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
        tr = cw.world.trace(Vec3(71.5f - 100.0f, -100.0f, 32), Vec3(71.5f + 100.0f, 100.0f, 32), mins, maxs,
                            gbsp::kMaskShot);
        CHECK(tr.hit());
        // Approaching (68, -4) from below-right: blocked by the -y face.
        CHECK(approx(tr.normal, Vec3(0, -1, 0)));
    }
    SUBCASE("diagonal sweep at a 3D corner") {
        const TraceResult tr =
            cw.world.trace(Vec3(-50, -50, -50), Vec3(10, 10, 10), mins, maxs, gbsp::kMaskShot);
        REQUIRE(tr.hit());
        // Box corner stops 1/32 off the cube corner on every axis.
        CHECK(approx(tr.end_pos + maxs, Vec3(-kEps, -kEps, -kEps), 1e-4f));
    }
}

TEST_CASE("grazing and parallel moves along a face") {
    CubeWorld cw;
    const Vec3 mins(-4, -4, -4), maxs(4, 4, 4);
    SUBCASE("exactly touching, moving along the face: no hit") {
        // Box bottom exactly on the cube top (z = 64).
        const TraceResult tr = cw.world.trace(Vec3(10, 10, 68), Vec3(50, 50, 68), mins, maxs, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
        CHECK_FALSE(tr.start_solid);
        CHECK(tr.end_pos == Vec3(50, 50, 68));
    }
    SUBCASE("exactly touching, moving into the face: blocked at fraction 0") {
        const TraceResult tr = cw.world.trace(Vec3(10, 10, 68), Vec3(10, 10, 60), mins, maxs, gbsp::kMaskShot);
        CHECK(tr.hit());
        CHECK(tr.fraction == 0.0f);
        CHECK_FALSE(tr.start_solid);
        CHECK(tr.end_pos == Vec3(10, 10, 68));
        CHECK(approx(tr.normal, Vec3(0, 0, 1)));
    }
    SUBCASE("exactly touching, moving away: free") {
        const TraceResult tr = cw.world.trace(Vec3(10, 10, 68), Vec3(10, 10, 90), mins, maxs, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
        CHECK(tr.end_pos == Vec3(10, 10, 90));
    }
    SUBCASE("inside the epsilon shell, moving parallel: free") {
        const TraceResult tr =
            cw.world.trace(Vec3(10, 10, 68.01f), Vec3(60, -30, 68.01f), mins, maxs, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
    }
    SUBCASE("inside the epsilon shell, moving closer: does not move") {
        const TraceResult tr =
            cw.world.trace(Vec3(10, 10, 68.01f), Vec3(10, 10, 67.0f), mins, maxs, gbsp::kMaskShot);
        CHECK(tr.hit());
        CHECK(tr.fraction == 0.0f);
        CHECK(tr.end_pos == Vec3(10, 10, 68.01f));
    }
    SUBCASE("ray along a face plane") {
        // Rays exactly in the plane of a face do not hit it.
        const TraceResult tr = cw.world.trace(Vec3(-10, 32, 64), Vec3(100, 32, 64), kZero, kZero, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
    }
    SUBCASE("ending within epsilon of a face is pulled back") {
        // The move would end 0.01 above the top: it is clipped to 1/32.
        const TraceResult tr = cw.world.trace(Vec3(10, 10, 100), Vec3(10, 10, 68.01f), mins, maxs, gbsp::kMaskShot);
        CHECK(tr.hit());
        CHECK(approx(tr.end_pos.z - 4.0f, 64.0f + kEps, 1e-4f));
    }
}

TEST_CASE("start_solid and all_solid") {
    CubeWorld cw;
    const Vec3 mins(-4, -4, -4), maxs(4, 4, 4);
    SUBCASE("start inside, end outside") {
        const Vec3 end(32, 32, 200);
        const TraceResult tr = cw.world.trace(Vec3(32, 32, 32), end, mins, maxs, gbsp::kMaskShot);
        CHECK(tr.start_solid);
        CHECK_FALSE(tr.all_solid);
        CHECK(tr.fraction == 1.0f);
        CHECK(tr.end_pos == end);
        CHECK(tr.contents == gbsp::kContentsSolid);
        CHECK(tr.model == 0);
        CHECK(tr.brush == 0);
    }
    SUBCASE("start and end inside") {
        const TraceResult tr = cw.world.trace(Vec3(30, 30, 30), Vec3(34, 34, 34), mins, maxs, gbsp::kMaskShot);
        CHECK(tr.start_solid);
        CHECK(tr.all_solid);
        CHECK(tr.fraction == 0.0f);
        CHECK(tr.end_pos == Vec3(30, 30, 30));
        CHECK(tr.contents == gbsp::kContentsSolid);
    }
    SUBCASE("partially overlapping box counts as inside") {
        // Box centre outside the cube, but the box overlaps it by 1 unit.
        const TraceResult tr = cw.world.trace(Vec3(-3, 32, 32), Vec3(-3, 32, 32), mins, maxs, gbsp::kMaskShot);
        CHECK(tr.all_solid);
    }
    SUBCASE("position tests") {
        CHECK(cw.world.trace(Vec3(32, 32, 32), Vec3(32, 32, 32), kZero, kZero, gbsp::kMaskShot).all_solid);
        CHECK_FALSE(cw.world.trace(Vec3(-1, 32, 32), Vec3(-1, 32, 32), kZero, kZero, gbsp::kMaskShot).start_solid);
        // Exactly touching is outside.
        const TraceResult touch = cw.world.trace(Vec3(-4, 32, 32), Vec3(-4, 32, 32), mins, maxs, gbsp::kMaskShot);
        CHECK_FALSE(touch.start_solid);
        CHECK(touch.fraction == 1.0f);
        // A point exactly on a face is outside for traces.
        CHECK_FALSE(cw.world.trace(Vec3(0, 32, 32), Vec3(0, 32, 32), kZero, kZero, gbsp::kMaskShot).start_solid);
        // Just inside.
        CHECK(cw.world.trace(Vec3(0.001f, 32, 32), Vec3(0.001f, 32, 32), kZero, kZero, gbsp::kMaskShot).all_solid);
    }
    SUBCASE("start inside one brush, hit another") {
        CollisionBuilder b;
        b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
        b.add_box(Vec3(100, 0, 0), Vec3(164, 64, 64));
        CollisionWorld w;
        REQUIRE(w.build(b.data()).ok());
        const TraceResult tr = w.trace(Vec3(32, 32, 32), Vec3(200, 32, 32), kZero, kZero, gbsp::kMaskShot);
        CHECK(tr.start_solid);
        CHECK_FALSE(tr.all_solid);
        REQUIRE(tr.hit());
        CHECK(tr.brush == 1);
        CHECK(approx(tr.end_pos.x, 100.0f - kEps, 1e-4f));
    }
}

TEST_CASE("slopes: normal and fraction") {
    for (f32 angle : {10.0f, 30.0f, 45.0f, 60.0f}) {
        CAPTURE(angle);
        CollisionBuilder b;
        // Ramp rising toward +x over x in [0, 256], y in [-128, 128].
        REQUIRE(b.add_ramp(Vec3(0, -128, 0), Vec2(256, 256), RampDir::PosX, angle) == 0);
        CollisionWorld w;
        REQUIRE(w.build(b.data()).ok());
        const f32 rad = angle * kDegToRad;
        const Vec3 expected_n(-std::sin(rad), 0.0f, std::cos(rad));

        // Ray straight down onto the slope at x = 128.
        TraceResult tr = w.trace(Vec3(128, 0, 500), Vec3(128, 0, -10), kZero, kZero, gbsp::kMaskShot);
        REQUIRE(tr.hit());
        CHECK(approx(tr.normal, expected_n, 1e-5f));
        const f32 surface_z = 128.0f * std::tan(rad);
        // Stops kDistEpsilon off the plane (measured along the normal).
        CHECK(approx(dot(tr.end_pos, tr.normal) - tr.plane_dist, kEps, 2e-4f));
        CHECK(approx(tr.end_pos.z, surface_z + kEps / std::cos(rad), 2e-3f));

        // Player box dropping onto the slope: rests 1/32 off the expanded plane.
        tr = w.trace(Vec3(128, 0, 600), Vec3(128, 0, -10), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        REQUIRE(tr.hit());
        CHECK(approx(tr.normal, expected_n, 1e-5f));
        const Vec3 center = tr.end_pos + Vec3(0, 0, 36);
        const f32 support = std::fabs(tr.normal.x) * 16 + std::fabs(tr.normal.y) * 16 + std::fabs(tr.normal.z) * 36;
        CHECK(approx(dot(center, tr.normal) - support - tr.plane_dist, kEps, 2e-4f));
        // Standable per PROJECT_PLAN 7.2 when normal.z >= 0.7.
        CHECK((tr.normal.z >= 0.7f) == (angle < 45.57f));
    }
}

TEST_CASE("content masks") {
    CollisionBuilder b;
    b.add_box(Vec3(0, -64, 0), Vec3(8, 64, 128), gbsp::kContentsPlayerClip);    // clip at x = 0
    b.add_box(Vec3(100, -64, 0), Vec3(108, 64, 128), gbsp::kContentsWater);     // water at x = 100
    b.add_box(Vec3(200, -64, 0), Vec3(208, 64, 128), gbsp::kContentsSolid);     // wall at x = 200
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const Vec3 s(-50, 0, 64), e(300, 0, 64);

    // Player clip blocks players but not shots.
    TraceResult tr = w.trace(s, e, kPlayerMins - Vec3(0, 0, 36), kPlayerMaxs - Vec3(0, 0, 36), gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(tr.contents == gbsp::kContentsPlayerClip);
    CHECK(approx(tr.end_pos.x + 16.0f, -kEps, 1e-4f));

    tr = w.trace(s, e, kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(tr.contents == gbsp::kContentsSolid);
    CHECK(approx(tr.end_pos.x, 200.0f - kEps, 1e-4f));

    // Liquids only with a liquid mask.
    tr = w.trace(s, e, kZero, kZero, gbsp::kMaskLiquid);
    REQUIRE(tr.hit());
    CHECK(tr.contents == gbsp::kContentsWater);
    CHECK(approx(tr.end_pos.x, 100.0f - kEps, 1e-4f));

    // Empty mask hits nothing.
    tr = w.trace(s, e, kZero, kZero, 0u);
    CHECK_FALSE(tr.hit());
    // Starting inside clip with MASK_SHOT is not start_solid.
    tr = w.trace(Vec3(4, 0, 64), e, kZero, kZero, gbsp::kMaskShot);
    CHECK_FALSE(tr.start_solid);
    tr = w.trace(Vec3(4, 0, 64), Vec3(50, 0, 64), kZero, kZero, gbsp::kMaskPlayerSolid);
    CHECK(tr.start_solid);
    CHECK_FALSE(tr.hit());
    CHECK(tr.contents == gbsp::kContentsPlayerClip);  // no hit: contents of the start-solid brush
    tr = w.trace(Vec3(4, 0, 64), e, kZero, kZero, gbsp::kMaskPlayerSolid);
    CHECK(tr.start_solid);
    REQUIRE(tr.hit());
    CHECK(tr.contents == gbsp::kContentsSolid);  // hit: contents of the hit brush
}

TEST_CASE("earliest hit wins and ties resolve to the lowest brush") {
    CollisionBuilder b;
    b.add_box(Vec3(200, -10, -10), Vec3(210, 10, 10));  // brush 0: far
    b.add_box(Vec3(100, -10, -10), Vec3(110, 10, 10));  // brush 1: near
    b.add_box(Vec3(100, 10, -10), Vec3(110, 30, 10));   // brush 2: same face plane as 1, adjacent
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    TraceResult tr = w.trace(Vec3(0, 0, 0), Vec3(300, 0, 0), kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(tr.brush == 1);
    // A box straddling the seam between brushes 1 and 2 hits both at the
    // same fraction: brush 1 (lower index) is reported.
    tr = w.trace(Vec3(0, 10, 0), Vec3(300, 10, 0), Vec3(-4, -4, -4), Vec3(4, 4, 4), gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(tr.brush == 1);
    CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
}

TEST_CASE("fraction is always within [0, 1] and end_pos consistent") {
    CollisionBuilder b;
    Rng rng(1234);
    build_random_world(b, rng, 60, 300.0f);
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    for (int i = 0; i < 3000; ++i) {
        const Vec3 s = random_point(rng, 400, -50, 250);
        const Vec3 e = rng.next_bool() ? random_point(rng, 400, -50, 250) : s + Vec3(rng.range_f32(-4, 4), 0, 0);
        const f32 h = rng.range_f32(0.0f, 24.0f);
        const Vec3 mins(-h, -h, -h * 2), maxs(h, h, h);
        const TraceResult tr = w.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        CHECK(tr.fraction >= 0.0f);
        CHECK(tr.fraction <= 1.0f);
        if (tr.fraction == 1.0f) CHECK(tr.end_pos == e);
        if (tr.all_solid) {
            CHECK(tr.fraction == 0.0f);
            CHECK(tr.end_pos == s);
            CHECK(tr.start_solid);
        }
        if (tr.hit() && !tr.all_solid) {
            CHECK(approx(length(tr.normal), 1.0f, 1e-4f));
            CHECK(tr.model == 0);
            CHECK(tr.brush >= 0);
            CHECK(tr.contents != 0u);
        }
    }
}

TEST_CASE("degenerate and hostile input") {
    CubeWorld cw;
    const f32 nan = std::nanf("");
    const f32 inf = INFINITY;
    TraceResult tr = cw.world.trace(Vec3(nan, 0, 0), Vec3(100, 0, 0), kZero, kZero, gbsp::kMaskShot);
    CHECK(tr.all_solid);
    CHECK(tr.fraction == 0.0f);
    CHECK(is_finite(tr.end_pos));
    tr = cw.world.trace(Vec3(0, 0, 0), Vec3(inf, 0, 0), kZero, kZero, gbsp::kMaskShot);
    CHECK(tr.all_solid);
    tr = cw.world.trace(Vec3(0, 0, 0), Vec3(1e20f, 0, 0), kZero, kZero, gbsp::kMaskShot);
    CHECK(tr.all_solid);
    // Inverted mins/maxs are normalised.
    const TraceResult a = cw.world.trace(Vec3(-50, 32, 32), Vec3(150, 32, 32), Vec3(4, 4, 4), Vec3(-4, -4, -4),
                                         gbsp::kMaskShot);
    const TraceResult b2 = cw.world.trace(Vec3(-50, 32, 32), Vec3(150, 32, 32), Vec3(-4, -4, -4), Vec3(4, 4, 4),
                                          gbsp::kMaskShot);
    CHECK(a.fraction == b2.fraction);
    // mins == maxs != 0 is a ray offset from the origin.
    const TraceResult off = cw.world.trace(Vec3(-50, 0, 0), Vec3(150, 0, 0), Vec3(0, 32, 32), Vec3(0, 32, 32),
                                           gbsp::kMaskShot);
    REQUIRE(off.hit());
    CHECK(approx(off.end_pos.x, -kEps, 1e-4f));
    // Queries on an empty world miss.
    CollisionWorld empty;
    tr = empty.trace(Vec3(0, 0, 0), Vec3(10, 0, 0), kZero, kZero, ~0u);
    CHECK_FALSE(tr.hit());
    CHECK(tr.end_pos == Vec3(10, 0, 0));
    CHECK(empty.point_contents(Vec3()) == 0u);
}

TEST_CASE("skimming a brush corner and being stopped mid-skim never leaves the trace inside") {
    // Brush B's corner at the origin; the ray enters B's -x face slowly
    // and leaves through its -y face even more slowly, so it is inside B for
    // t in (0.5, 0.8). Brush A stops the ray at t ~ 0.65, inside that
    // interval. With Quake III's exit rule (exit pushed in by epsilon) B
    // reports no hit and the ray would stop inside B; exact exits make B
    // block the ray first.
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, -100), Vec3(100, 100, 100));         // B
    b.add_box(Vec3(0.18125f, -10, -100), Vec3(10, 10, 100));  // A (overlaps B)
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const Vec3 s(-0.5f, 0.04f, 0.0f), e(0.5f, -0.01f, 0.0f);
    const TraceResult tr = w.trace(s, e, kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK_FALSE(tr.start_solid);
    CHECK(tr.brush == 0);
    CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
    CHECK(tr.end_pos.x < 0.0f);
    // The end position is outside every brush.
    CHECK_FALSE(w.trace(tr.end_pos, tr.end_pos, kZero, kZero, gbsp::kMaskShot).start_solid);
    // The same holds for a box: shift the geometry by the box's extents.
    const Vec3 h(4, 4, 4);
    const TraceResult bt = w.trace(s - h, e - h, -h, h, gbsp::kMaskShot);
    REQUIRE(bt.hit());
    CHECK_FALSE(w.trace(bt.end_pos, bt.end_pos, -h, h, gbsp::kMaskShot).start_solid);
}

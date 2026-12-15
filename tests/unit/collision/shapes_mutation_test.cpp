// Tests added from mutation testing of engine/collision/collision_shapes.cpp
// (tools/ci/mutate.py; QA-1 report d2-perf). Each case names the mutants it
// kills; the behaviour pinned here is the documented contract of
// trace_box_vs_aabb / ray_vs_aabb (engine/collision/collision.h: "exact slab
// test, no epsilon, boundary inclusive"; docs/design/collision.md 3: unusable
// input is blocked), not an implementation detail.
#include <doctest.h>

#include <cmath>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

// Kills: the coords_ok guard of trace_box_vs_aabb with one "||" turned into
// "&&" (only a combination of bad arguments was rejected), and the blocked
// result without "r.fraction = 0.0f" or without "r.end_pos = start".
TEST_CASE("mutation: trace_box_vs_aabb blocks each unusable argument on its own") {
    const Vec3 s(5, 6, 7), e(200, 6, 7);
    const Vec3 bm(100, -16, 0), bx(132, 16, 72);
    const f32 nan = std::nanf("");
    const Vec3 bad[] = {Vec3(nan, 0, 0), Vec3(0, INFINITY, 0), Vec3(0, 0, 2e7f)};
    for (const Vec3& v : bad) {
        CAPTURE(v.x);
        CAPTURE(v.y);
        CAPTURE(v.z);
        for (int arg = 0; arg < 6; ++arg) {
            CAPTURE(arg);
            Vec3 a[6] = {s, e, kZero, kZero, bm, bx};
            a[arg] = v;
            const TraceResult tr = trace_box_vs_aabb(a[0], a[1], a[2], a[3], a[4], a[5]);
            CHECK(tr.all_solid);
            CHECK(tr.start_solid);
            CHECK(tr.fraction == 0.0f);
            // Blocked in place: a finite start stays the end position.
            const bool finite = std::isfinite(a[0].x) && std::isfinite(a[0].y) && std::isfinite(a[0].z);
            CHECK(tr.end_pos == (finite ? a[0] : Vec3()));
        }
    }
}

// Kills: StartSolid / AllSolid results of trace_box_vs_aabb without
// "r.contents = contents" (CollisionWorld::trace reports the contents of the
// brushes it starts in; trace_box_vs_aabb follows the same rules).
TEST_CASE("mutation: trace_box_vs_aabb reports contents when starting inside") {
    const Vec3 bm(100, -16, 0), bx(132, 16, 72);
    TraceResult tr =
        trace_box_vs_aabb(Vec3(110, 0, 10), Vec3(300, 0, 10), kZero, kZero, bm, bx, gbsp::kContentsMonsterClip);
    REQUIRE(tr.start_solid);
    CHECK_FALSE(tr.all_solid);
    CHECK(tr.contents == gbsp::kContentsMonsterClip);
    tr = trace_box_vs_aabb(Vec3(110, 0, 10), Vec3(120, 0, 10), kZero, kZero, bm, bx, gbsp::kContentsMonsterClip);
    REQUIRE(tr.all_solid);
    CHECK(tr.contents == gbsp::kContentsMonsterClip);
    CHECK(tr.end_pos == Vec3(110, 0, 10));
    // A box inverted on one axis only is empty as well ("||" -> "&&" in the
    // inverted-box test).
    const Vec3 inverted_x_min(132, -16, 0), inverted_x_max(100, 16, 72);
    CHECK_FALSE(
        trace_box_vs_aabb(Vec3(0, 0, 10), Vec3(200, 0, 10), kZero, kZero, inverted_x_min, inverted_x_max).hit());
    const Vec3 inverted_y_min(100, 16, 0), inverted_y_max(132, -16, 72);
    CHECK_FALSE(
        trace_box_vs_aabb(Vec3(0, 0, 10), Vec3(200, 0, 10), kZero, kZero, inverted_y_min, inverted_y_max).hit());
    const Vec3 inverted_z_min(100, -16, 72), inverted_z_max(132, 16, 0);
    CHECK_FALSE(
        trace_box_vs_aabb(Vec3(0, 0, 10), Vec3(200, 0, 10), kZero, kZero, inverted_z_min, inverted_z_max).hit());
}

// Kills: the finiteness guard of ray_vs_aabb with "||" -> "&&" and
// "max_dist >= 0" -> "> 0".
TEST_CASE("mutation: ray_vs_aabb rejects each non-finite argument and accepts max_dist 0") {
    const Vec3 mins(-1, -2, -3), maxs(1, 2, 3);
    const f32 nan = std::nanf("");
    f32 t = -1.0f;
    Vec3 n;
    CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(nan, 0, 0), 100.0f, mins, maxs, &t, &n));
    CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), 100.0f, Vec3(-1, nan, -3), maxs, &t, &n));
    CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), 100.0f, mins, Vec3(1, 2, INFINITY), &t, &n));
    CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), nan, mins, maxs, &t, &n));
    // max_dist 0 is a point test: inside hits at t = 0, outside misses.
    REQUIRE(ray_vs_aabb(Vec3(0, 0, 0), Vec3(1, 0, 0), 0.0f, mins, maxs, &t, &n));
    CHECK(t == 0.0f);
    CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), 0.0f, mins, maxs, &t, &n));
}

// Kills: boundary-inclusive slab tests turned exclusive: a flat (zero
// thickness) box ("lo > hi" -> ">="), a parallel ray in the plane of the min
// face ("o < lo" -> "<="), a ray grazing an edge ("t_enter > t_exit" ->
// ">="), and a ray starting on the far face moving out ("t_exit < 0" ->
// "<=").
TEST_CASE("mutation: ray_vs_aabb boundaries are inclusive") {
    f32 t = -1.0f;
    Vec3 n;
    // Flat box: x in [5, 5].
    REQUIRE(ray_vs_aabb(Vec3(0, 0, 0), Vec3(1, 0, 0), 100.0f, Vec3(5, -1, -1), Vec3(5, 1, 1), &t, &n));
    CHECK(t == 5.0f);
    CHECK(n == Vec3(-1, 0, 0));
    // In the plane of the -y face, moving along x.
    const Vec3 mins(0, 0, 0), maxs(1, 1, 1);
    REQUIRE(ray_vs_aabb(Vec3(-1, 0, 0.5f), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
    CHECK(t == 1.0f);
    CHECK(n == Vec3(-1, 0, 0));
    // Grazing the vertical edge x = 0, y = 1: the x slab is entered at t = 1
    // exactly when the y slab is left.
    REQUIRE(ray_vs_aabb(Vec3(-1, 0, 0.5f), Vec3(1, 1, 0), 100.0f, mins, maxs, &t, &n));
    CHECK(t == 1.0f);
    // Starting on the +x face, moving away: the origin is on the box.
    REQUIRE(ray_vs_aabb(Vec3(1, 0.5f, 0.5f), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
    CHECK(t == 0.0f);
}

// Kills: the slab swap without "t1 = t" (a ray moving -x from inside the box
// saw the box "behind" it), and "t_enter >= 0" -> "> 0" (a ray starting on a
// face and moving in obliquely reports that face's normal, not
// -normalize(dir)).
TEST_CASE("mutation: ray_vs_aabb from inside moving -x and from a face moving in obliquely") {
    const Vec3 mins(0, 0, 0), maxs(1, 1, 1);
    f32 t = -1.0f;
    Vec3 n;
    REQUIRE(ray_vs_aabb(Vec3(0.5f, 0.5f, 0.5f), Vec3(-1, 0, 0), 100.0f, mins, maxs, &t, &n));
    CHECK(t == 0.0f);
    CHECK(n == Vec3(1, 0, 0));
    REQUIRE(ray_vs_aabb(Vec3(0, 0.5f, 0.5f), Vec3(1, 1, 0), 100.0f, mins, maxs, &t, &n));
    CHECK(t == 0.0f);
    CHECK(n == Vec3(-1, 0, 0));
}

// Regression (bug found by the "t0 > t1" -> ">=" survivor): a flat box hit
// from its + side reported the normal of the - face (pointing away from the
// ray), because the slab swap that selects the face was skipped when both
// slab parameters are equal. The entered face is the one facing the ray.
TEST_CASE("mutation: ray_vs_aabb flat box normals face the ray from both sides") {
    f32 t = -1.0f;
    Vec3 n;
    for (int axis = 0; axis < 3; ++axis) {
        CAPTURE(axis);
        const usize a = static_cast<usize>(axis);
        Vec3 lo(-1, -1, -1), hi(1, 1, 1);
        lo[a] = 5.0f;
        hi[a] = 5.0f;
        Vec3 dir;
        dir[a] = 1.0f;
        REQUIRE(ray_vs_aabb(Vec3(), dir, 100.0f, lo, hi, &t, &n));
        CHECK(t == 5.0f);
        CHECK(n == -dir);
        Vec3 origin;
        origin[a] = 10.0f;
        REQUIRE(ray_vs_aabb(origin, -dir, 100.0f, lo, hi, &t, &n));
        CHECK(t == 5.0f);
        CHECK(n == dir);
    }
}

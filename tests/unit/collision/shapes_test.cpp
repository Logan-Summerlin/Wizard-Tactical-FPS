// Dynamic boxes and hitboxes: trace_box_vs_aabb (must match brush traces
// exactly), ray_vs_aabb and ray_vs_obb.
#include <doctest.h>

#include <cmath>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

TEST_CASE("trace_box_vs_aabb matches a world trace against the same box bit for bit") {
    const Vec3 box_mins(-16, -16, 0), box_maxs(16, 16, 72);  // another player's hull at the origin
    CollisionBuilder b;
    b.add_box(box_mins, box_maxs, gbsp::kContentsSolid);
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    Rng rng(31337);
    int hits = 0;
    for (int i = 0; i < 20000; ++i) {
        const Vec3 s = random_point(rng, 120, -60, 140);
        const Vec3 e = (i % 4 == 0) ? s : random_point(rng, 120, -60, 140);
        const f32 h = (i % 3 == 0) ? 0.0f : rng.range_f32(1.0f, 20.0f);
        const Vec3 mins(-h, -h, -2.0f * h), maxs(h, h, h * 0.5f);
        const TraceResult a = trace_box_vs_aabb(s, e, mins, maxs, box_mins, box_maxs);
        const TraceResult c = w.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid);
        CHECK(a.fraction == c.fraction);
        CHECK(a.end_pos == c.end_pos);
        CHECK(a.start_solid == c.start_solid);
        CHECK(a.all_solid == c.all_solid);
        if (c.hit() && !c.all_solid) {
            CHECK(a.normal == c.normal);
            CHECK(a.plane_dist == c.plane_dist);
            CHECK(a.contents == gbsp::kContentsSolid);
            CHECK(a.model == -1);
            CHECK(a.brush == -1);
            ++hits;
        }
    }
    CHECK(hits > 1000);
}

TEST_CASE("trace_box_vs_aabb basics") {
    const Vec3 bm(100, -16, 0), bx(132, 16, 72);
    // Player running into another player: stops 1/32 short.
    TraceResult tr = trace_box_vs_aabb(Vec3(0, 0, 0), Vec3(200, 0, 0), kPlayerMins, kPlayerMaxs, bm, bx);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.x + 16.0f, 100.0f - kEps, 1e-4f));
    CHECK(tr.normal == Vec3(-1, 0, 0));
    // Standing on another player's head (boosting).
    tr = trace_box_vs_aabb(Vec3(116, 0, 200), Vec3(116, 0, 0), kPlayerMins, kPlayerMaxs, bm, bx);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.z, 72.0f + kEps, 1e-4f));
    CHECK(tr.normal == Vec3(0, 0, 1));
    // Overlapping start.
    tr = trace_box_vs_aabb(Vec3(110, 0, 0), Vec3(300, 0, 0), kPlayerMins, kPlayerMaxs, bm, bx);
    CHECK(tr.start_solid);
    CHECK_FALSE(tr.all_solid);
    CHECK(tr.fraction == 1.0f);
    // Custom contents and an empty (inverted) static box.
    tr = trace_box_vs_aabb(Vec3(0, 0, 10), Vec3(200, 0, 10), kZero, kZero, bm, bx, gbsp::kContentsMonsterClip);
    CHECK(tr.contents == gbsp::kContentsMonsterClip);
    // A ray exactly in the plane of the bottom face only touches: no hit.
    CHECK_FALSE(trace_box_vs_aabb(Vec3(0, 0, 0), Vec3(200, 0, 0), kZero, kZero, bm, bx).hit());
    tr = trace_box_vs_aabb(Vec3(0, 0, 0), Vec3(200, 0, 0), kZero, kZero, bx, bm);
    CHECK_FALSE(tr.hit());
    // Hostile input.
    tr = trace_box_vs_aabb(Vec3(std::nanf(""), 0, 0), Vec3(200, 0, 0), kZero, kZero, bm, bx);
    CHECK(tr.all_solid);
}

TEST_CASE("ray_vs_aabb") {
    const Vec3 mins(-1, -2, -3), maxs(1, 2, 3);
    f32 t = -1.0f;
    Vec3 n;
    SUBCASE("hits from all six sides") {
        const Vec3 dirs[6] = {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)};
        const f32 half[3] = {1, 2, 3};
        for (int i = 0; i < 6; ++i) {
            const Vec3 d = dirs[i];
            const Vec3 origin = d * -10.0f;
            REQUIRE(ray_vs_aabb(origin, d, 100.0f, mins, maxs, &t, &n));
            CHECK(approx(t, 10.0f - half[i / 2]));
            CHECK(n == -d);
        }
    }
    SUBCASE("misses, range limit and behind") {
        CHECK_FALSE(ray_vs_aabb(Vec3(-10, 2.5f, 0), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
        CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), 8.5f, mins, maxs, &t, &n));
        CHECK(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), 9.0f, mins, maxs, &t, &n));
        CHECK_FALSE(ray_vs_aabb(Vec3(10, 0, 0), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
        CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), 100.0f, Vec3(1, 1, 1), Vec3(-1, -1, -1), &t, &n));
    }
    SUBCASE("parallel rays on and off the slabs") {
        CHECK(ray_vs_aabb(Vec3(-10, 2, 0), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));  // grazing the +y face
        CHECK(approx(t, 9.0f));
        CHECK_FALSE(ray_vs_aabb(Vec3(-10, 2.001f, 0), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
    }
    SUBCASE("origin inside") {
        REQUIRE(ray_vs_aabb(Vec3(0, 0, 0), Vec3(0, 1, 0), 100.0f, mins, maxs, &t, &n));
        CHECK(t == 0.0f);
        CHECK(n == Vec3(0, -1, 0));
        // On the surface, moving in: t = 0 with the face normal.
        REQUIRE(ray_vs_aabb(Vec3(-1, 0, 0), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
        CHECK(t == 0.0f);
        CHECK(n == Vec3(-1, 0, 0));
        // Null outputs are allowed.
        CHECK(ray_vs_aabb(Vec3(0, 0, 0), Vec3(0, 1, 0), 100.0f, mins, maxs, nullptr, nullptr));
    }
    SUBCASE("diagonal and unnormalised directions") {
        REQUIRE(ray_vs_aabb(Vec3(-5, -5, 0), Vec3(2, 2, 0), 100.0f, mins, maxs, &t, &n));
        // Enters x = -1 at parameter 2 (dir length 2*sqrt2 per unit t).
        CHECK(approx(t, 2.0f));
        CHECK(n == Vec3(-1, 0, 0));
    }
    SUBCASE("hostile input") {
        CHECK_FALSE(ray_vs_aabb(Vec3(std::nanf(""), 0, 0), Vec3(1, 0, 0), 100.0f, mins, maxs, &t, &n));
        CHECK_FALSE(ray_vs_aabb(Vec3(-10, 0, 0), Vec3(1, 0, 0), -1.0f, mins, maxs, &t, &n));
    }
}

TEST_CASE("ray_vs_obb with rotated boxes") {
    Obb box;
    box.center = Vec3(100, 50, 40);
    box.half_extents = Vec3(10, 4, 30);
    SUBCASE("identity axes match ray_vs_aabb") {
        f32 t1 = 0, t2 = 0;
        Vec3 n1, n2;
        Rng rng(5);
        for (int i = 0; i < 2000; ++i) {
            const Vec3 o = random_point(rng, 200, -100, 200);
            const Vec3 d = normalize(Vec3{rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)});
            const bool a = ray_vs_obb(o, d, 500.0f, box, &t1, &n1);
            const bool b = ray_vs_aabb(o, d, 500.0f, box.center - box.half_extents, box.center + box.half_extents, &t2,
                                       &n2);
            CHECK(a == b);
            if (a && b) {
                CHECK(approx(t1, t2, 1e-3f));
                CHECK(approx(n1, n2, 1e-5f));
            }
        }
    }
    SUBCASE("yawed 30 degrees: hit point on the rotated face") {
        const f32 yaw = 30.0f * kDegToRad;
        box.axes[0] = Vec3(std::cos(yaw), std::sin(yaw), 0);
        box.axes[1] = Vec3(-std::sin(yaw), std::cos(yaw), 0);
        box.axes[2] = Vec3(0, 0, 1);
        // Fire along -axes[0] at the centre of the +axes[0] face.
        const Vec3 origin = box.center + box.axes[0] * 100.0f;
        f32 t = 0;
        Vec3 n;
        REQUIRE(ray_vs_obb(origin, -box.axes[0], 1000.0f, box, &t, &n));
        CHECK(approx(t, 90.0f, 1e-3f));
        CHECK(approx(n, box.axes[0], 1e-5f));
        // The rotated box reaches 10 sin30 + 4 cos30 = 8.46 from its centre in
        // y, the unrotated one only 4: a ray 6 units off-centre hits only the
        // rotated box, a ray 9 units off misses both.
        const Vec3 aabb_lo = box.center - box.half_extents, aabb_hi = box.center + box.half_extents;
        const Vec3 o6 = box.center + Vec3(-100, 6, 0);
        CHECK_FALSE(ray_vs_aabb(o6, Vec3(1, 0, 0), 1000.0f, aabb_lo, aabb_hi, nullptr, nullptr));
        CHECK(ray_vs_obb(o6, Vec3(1, 0, 0), 1000.0f, box, &t, &n));
        // It enters through the rotated +y' face (normal +axes[1]).
        CHECK(approx(n, box.axes[1], 1e-5f));
        const Vec3 o9 = box.center + Vec3(-100, 9, 0);
        CHECK_FALSE(ray_vs_obb(o9, Vec3(1, 0, 0), 1000.0f, box, &t, &n));
    }
    SUBCASE("random rotations agree with an inverse-rotated AABB test") {
        Rng rng(77);
        for (int i = 0; i < 2000; ++i) {
            const Vec3 axis = normalize(Vec3{rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)} +
                                        Vec3(0, 0, 0.01f));
            const f32 angle = rng.range_f32(-3.0f, 3.0f);
            const Quat q = Quat::from_axis_angle(axis, angle);
            const Mat3 r = to_mat3(q);
            Obb ob;
            ob.center = random_point(rng, 50, -50, 50);
            ob.half_extents = Vec3{rng.range_f32(1, 20), rng.range_f32(1, 20), rng.range_f32(1, 20)};
            ob.axes[0] = r.col(0);
            ob.axes[1] = r.col(1);
            ob.axes[2] = r.col(2);
            const Vec3 o = random_point(rng, 100, -100, 100);
            const Vec3 d = normalize(ob.center + Vec3{rng.range_f32(-15, 15), rng.range_f32(-15, 15),
                                                      rng.range_f32(-15, 15)} - o);
            f32 t = 0;
            Vec3 n;
            const bool hit = ray_vs_obb(o, d, 1000.0f, ob, &t, &n);
            // Reference: transform into box space manually.
            const Vec3 lo(dot(o - ob.center, ob.axes[0]), dot(o - ob.center, ob.axes[1]),
                          dot(o - ob.center, ob.axes[2]));
            const Vec3 ld(dot(d, ob.axes[0]), dot(d, ob.axes[1]), dot(d, ob.axes[2]));
            f32 rt = 0;
            Vec3 rn;
            const bool rhit = ray_vs_aabb(lo, ld, 1000.0f, -ob.half_extents, ob.half_extents, &rt, &rn);
            CHECK(hit == rhit);
            if (hit && rhit && t > 0.0f) {
                CHECK(approx(t, rt, 1e-3f));
                // The hit point lies on the box surface and the normal is unit.
                const Vec3 p = o + d * t;
                const Vec3 lp(dot(p - ob.center, ob.axes[0]), dot(p - ob.center, ob.axes[1]),
                              dot(p - ob.center, ob.axes[2]));
                const f32 face = std::max({std::fabs(lp.x) - ob.half_extents.x, std::fabs(lp.y) - ob.half_extents.y,
                                           std::fabs(lp.z) - ob.half_extents.z});
                CHECK(std::fabs(face) < 1e-2f);
                CHECK(approx(length(n), 1.0f, 1e-4f));
                CHECK(dot(n, d) < 0.0f);
            }
        }
    }
}

// Dynamic boxes and hitboxes: trace_box_vs_aabb, ray_vs_aabb and ray_vs_obb.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

struct RayHit {
    bool hit = false;
    f32 t = -1.0f;
    Vec3 n;
};

RayHit cast(Vec3 o, Vec3 d, Vec3 mins, Vec3 maxs, f32 max_dist = 100.0f) {
    RayHit r;
    r.hit = ray_vs_aabb(o, d, max_dist, mins, maxs, &r.t, &r.n);
    return r;
}

}  // namespace

TEST_CASE("trace_box_vs_aabb matches a world trace against the same box bit for bit") {
    const Vec3 box_mins(-16, -16, 0), box_maxs(16, 16, 72);
    CollisionBuilder b;
    b.add_box(box_mins, box_maxs, gbsp::kContentsMonsterClip);
    CollisionWorld w;
    build(w, b);
    Rng rng(31337);
    int hits = 0;
    for (int i = 0; i < 20000; ++i) {
        const Vec3 s = random_point(rng, 120, -60, 140);
        const Vec3 e = (i % 4 == 0) ? s : random_point(rng, 120, -60, 140);
        const f32 h = (i % 3 == 0) ? 0.0f : rng.range_f32(1.0f, 20.0f);
        const Vec3 mins(-h, -h, -2.0f * h), maxs(h, h, h * 0.5f);
        const TraceResult a = trace_box_vs_aabb(s, e, mins, maxs, box_mins, box_maxs, gbsp::kContentsMonsterClip);
        const TraceResult c = w.trace(s, e, mins, maxs, ~0u);
        CHECK(a.fraction == c.fraction);
        CHECK(a.end_pos == c.end_pos);
        CHECK(a.start_solid == c.start_solid);
        CHECK(a.all_solid == c.all_solid);
        CHECK(a.contents == c.contents);
        if (!c.hit() || c.all_solid) continue;
        CHECK(a.normal == c.normal);
        CHECK(a.plane_dist == c.plane_dist);
        CHECK(a.model == -1);
        ++hits;
    }
    CHECK(hits > 1000);
}

TEST_CASE("trace_box_vs_aabb with empty boxes and unusable input") {
    const Vec3 s(5, 6, 7), e(200, 6, 7), box_mins(100, -16, 0), box_maxs(132, 16, 72);
    CHECK(trace_box_vs_aabb(s, e, kZero, kZero, box_mins, box_maxs).contents == gbsp::kContentsSolid);
    for (usize axis = 0; axis < 3; ++axis) {  // a box inverted on one axis is empty
        Vec3 lo = box_mins, hi = box_maxs;
        std::swap(lo[axis], hi[axis]);
        CHECK_FALSE(trace_box_vs_aabb(s, e, kZero, kZero, lo, hi).hit());
    }
    for (const Vec3& bad : {Vec3(std::nanf(""), 0, 0), Vec3(0, INFINITY, 0), Vec3(0, 0, 2e7f)}) {
        for (int arg = 0; arg < 6; ++arg) {
            CAPTURE(arg);
            Vec3 a[6] = {s, e, kZero, kZero, box_mins, box_maxs};
            a[arg] = bad;
            const TraceResult tr = trace_box_vs_aabb(a[0], a[1], a[2], a[3], a[4], a[5]);
            CHECK(tr.all_solid);
            CHECK(tr.start_solid);
            CHECK(tr.fraction == 0.0f);
            CHECK(tr.end_pos == (is_finite(a[0]) ? a[0] : Vec3()));  // blocked in place
        }
    }
}

TEST_CASE("ray_vs_aabb: the box is closed, the normal faces the ray") {
    const Vec3 mins(-1, -2, -3), maxs(1, 2, 3);
    for (usize axis = 0; axis < 3; ++axis) {
        for (const f32 sign : {1.0f, -1.0f}) {
            CAPTURE(axis);
            Vec3 d;
            d[axis] = sign;
            RayHit r = cast(d * -10.0f, d, mins, maxs);
            REQUIRE(r.hit);
            CHECK(r.t == 10.0f - maxs[axis]);
            CHECK(r.n == -d);
            CHECK(cast(d * -10.0f, d, mins, maxs, 10.0f - maxs[axis]).hit);  // range limit
            CHECK_FALSE(cast(d * -10.0f, d, mins, maxs, 9.5f - maxs[axis]).hit);
            CHECK_FALSE(cast(d * 10.0f, d, mins, maxs).hit);  // behind
            // Regression: a flat box hit from its + side reported the normal of the - face.
            Vec3 flat_lo = mins, flat_hi = maxs;
            flat_lo[axis] = flat_hi[axis] = 0.0f;
            r = cast(d * -10.0f, d, flat_lo, flat_hi);
            CHECK(r.t == 10.0f);
            CHECK(r.n == -d);
        }
    }
    const struct {
        const char* what;
        Vec3 origin, dir;
        f32 t;  // < 0: miss
        Vec3 normal;
    } cases[] = {
        {"grazing the +y face", Vec3(-10, 2, 0), Vec3(1, 0, 0), 9.0f, Vec3(-1, 0, 0)},
        {"just beside it", Vec3(-10, 2.001f, 0), Vec3(1, 0, 0), -1.0f, Vec3()},
        {"grazing an edge", Vec3(-2, 1, 0), Vec3(1, 1, 0), 1.0f, Vec3(-1, 0, 0)},
        {"unnormalised", Vec3(-5, -5, 0), Vec3(2, 2, 0), 2.0f, Vec3(-1, 0, 0)},
        {"from inside", Vec3(0, 0, 0), Vec3(0, 1, 0), 0.0f, Vec3(0, -1, 0)},
        {"from inside, backwards", Vec3(0, 0, 0), Vec3(-1, 0, 0), 0.0f, Vec3(1, 0, 0)},
        {"from a face inwards", Vec3(-1, 0, 0), Vec3(1, 1, 0), 0.0f, Vec3(-1, 0, 0)},
        {"from a face outwards", Vec3(1, 0, 0), Vec3(1, 0, 0), 0.0f, Vec3(-1, 0, 0)},
    };
    for (const auto& c : cases) {
        CAPTURE(c.what);
        const RayHit r = cast(c.origin, c.dir, mins, maxs);
        CHECK(r.hit == (c.t >= 0.0f));
        if (r.hit) CHECK(r.t == c.t);
        if (r.hit) CHECK(r.n == c.normal);
    }
    CHECK(cast(Vec3(0, 0, 0), Vec3(1, 0, 0), mins, maxs, 0.0f).hit);  // max_dist 0 is a point test
    CHECK(ray_vs_aabb(Vec3(0, 0, 0), Vec3(0, 1, 0), 100.0f, mins, maxs, nullptr, nullptr));

    const Vec3 o(-10, 0, 0), d(1, 0, 0);
    const f32 nan = std::nanf("");
    CHECK_FALSE(cast(o, d, -mins, -maxs).hit);  // an empty box
    CHECK_FALSE(cast(Vec3(nan, 0, 0), d, mins, maxs).hit);
    CHECK_FALSE(cast(o, Vec3(nan, 0, 0), mins, maxs).hit);
    CHECK_FALSE(cast(o, d, Vec3(-1, nan, -3), maxs).hit);
    CHECK_FALSE(cast(o, d, mins, Vec3(1, 2, INFINITY)).hit);
    CHECK_FALSE(cast(o, d, mins, maxs, nan).hit);
    CHECK_FALSE(cast(o, d, mins, maxs, -1.0f).hit);
}

TEST_CASE("property: ray_vs_obb equals ray_vs_aabb in the space of the box") {
    Rng rng(77);
    int hits = 0;
    for (int i = 0; i < 3000; ++i) {
        CAPTURE(i);
        const Vec3 axis = normalize(random_point(rng, 1, -1, 1) + Vec3(0, 0, 0.01f));
        const Mat3 m = to_mat3(Quat::from_axis_angle(axis, rng.range_f32(-3.0f, 3.0f)));
        Obb box;
        box.center = random_point(rng, 50, -50, 50);
        box.half_extents = random_point(rng, 9.5f, -9.5f, 9.5f) + Vec3(10.5f);
        for (int k = 0; k < 3; ++k) box.axes[k] = m.col(k);
        const auto to_box = [&box](Vec3 v) {
            return Vec3(dot(v, box.axes[0]), dot(v, box.axes[1]), dot(v, box.axes[2]));
        };
        const Vec3 o = random_point(rng, 100, -100, 100);
        const Vec3 d = normalize(box.center + random_point(rng, 15, -15, 15) - o);
        RayHit r;
        r.hit = ray_vs_obb(o, d, 1000.0f, box, &r.t, &r.n);
        const RayHit ref = cast(to_box(o - box.center), to_box(d), -box.half_extents, box.half_extents, 1000.0f);
        CHECK(r.hit == ref.hit);
        if (!r.hit || !ref.hit) continue;
        ++hits;
        CHECK(approx(r.t, ref.t, 1e-3f));
        CHECK(approx(to_box(r.n), ref.n, 1e-3f));
        CHECK(dot(r.n, d) < 0.0f);
    }
    CHECK(hits > 1000);
}

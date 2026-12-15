// Property tests: fast boxes and rays never tunnel through thin brushes of
// any orientation.
//
// slide_test.cpp covers axial walls; here every world is one or more thin
// slabs (thickness 1/64 .. 2 units) with an axial, slightly tilted or random
// normal, built with CollisionBuilder::add_convex and bounded far away. A
// move starts on the front side and ends behind the slab, up to thousands
// of units away and at grazing angles; checked with an independent
// double-precision plane test:
//   * the move is blocked (fraction < 1), never by start_solid;
//   * the final box is in front of the slab's front face (support-expanded),
//     resting no farther than kDistEpsilon from it (unless it started closer);
//   * the hit normal is the slab's front normal.
// Hull sizes: ray, tiny box, standing and crouched player, random boxes.
#include <doctest.h>

#include <cmath>
#include <ostream>
#include <vector>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace grim {
// Readable CAPTURE output (internal linkage: test-only printer).
// NOLINTNEXTLINE(misc-use-anonymous-namespace): argument-dependent lookup must find it in namespace grim itself
static std::ostream& operator<<(std::ostream& os, const Vec3& v) {
    return os << '(' << v.x << ' ' << v.y << ' ' << v.z << ')';
}
}  // namespace grim

namespace {

struct Slab {
    Vec3 n;            // unit front normal
    f32 front = 0.0f;  // dot(n, x) <= front ...
    f32 back = 0.0f;   // ... and dot(n, x) >= back: the solid
};

Vec3 slab_normal(Rng& rng, int kind) {
    if (kind == 0) {
        const u32 axis = rng.next_below(3);
        Vec3 n;
        n[axis] = rng.next_bool() ? 1.0f : -1.0f;
        return n;
    }
    // Slightly tilted axial normals (kind 1) or anything (kind 2).
    for (;;) {
        Vec3 v{rng.range_f32(-1.0f, 1.0f), rng.range_f32(-1.0f, 1.0f), rng.range_f32(-1.0f, 1.0f)};
        if (kind == 1) {
            const u32 axis = rng.next_below(3);
            v *= 0.02f;
            v[axis] = rng.next_bool() ? 1.0f : -1.0f;
        }
        const f32 l = length(v);
        if (l > 0.2f) return v * (1.0f / l);
    }
}

i32 add_slab(CollisionBuilder& b, const Slab& s, f32 bound) {
    const Plane planes[8] = {
        Plane(s.n, s.front),          Plane(-s.n, -s.back),         Plane(Vec3(1, 0, 0), bound),
        Plane(Vec3(-1, 0, 0), bound), Plane(Vec3(0, 1, 0), bound),  Plane(Vec3(0, -1, 0), bound),
        Plane(Vec3(0, 0, 1), bound),  Plane(Vec3(0, 0, -1), bound),
    };
    return b.add_convex(Span<const Plane>(planes, 8));
}

// Support distance of the box [mins, maxs] along n, measured from its centre.
f64 support(Vec3 n, Vec3 mins, Vec3 maxs) {
    const Vec3 e = (maxs - mins) * 0.5f;
    return std::fabs(static_cast<f64>(n.x)) * e.x + std::fabs(static_cast<f64>(n.y)) * e.y +
           std::fabs(static_cast<f64>(n.z)) * e.z;
}

f64 ddist(Vec3 n, Vec3 p) {
    return static_cast<f64>(n.x) * p.x + static_cast<f64>(n.y) * p.y + static_cast<f64>(n.z) * p.z;
}

void random_hull(Rng& rng, int i, Vec3* mins, Vec3* maxs) {
    switch (i % 5) {
        case 0: *mins = *maxs = Vec3(); break;
        case 1:
            *mins = Vec3(-0.25f, -0.25f, -0.25f);
            *maxs = Vec3(0.25f, 0.25f, 0.25f);
            break;
        case 2:
            *mins = kPlayerMins;
            *maxs = kPlayerMaxs;
            break;
        case 3:
            *mins = Vec3(-16, -16, 0);
            *maxs = Vec3(16, 16, 36);
            break;
        default: {
            const Vec3 h{rng.range_f32(0.1f, 40.0f), rng.range_f32(0.1f, 40.0f), rng.range_f32(0.1f, 40.0f)};
            *mins = -h;
            *maxs = h * rng.range_f32(0.5f, 1.5f);
            break;
        }
    }
}

}  // namespace

TEST_CASE("tunnel property: fast moves never pass through thin slabs of any orientation") {
    const f32 thicknesses[] = {1.0f / 64.0f, 1.0f / 32.0f, 0.1f, 0.5f, 1.0f, 2.0f};
    int moves = 0, grazing = 0;
    for (u64 seed = 1; seed <= 60; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 404);
        Slab s;
        s.n = slab_normal(rng, static_cast<int>(seed % 3));
        const f32 t = thicknesses[seed % 6];
        const f32 mid = rng.range_f32(-200.0f, 200.0f);
        s.front = mid + t * 0.5f;
        s.back = mid - t * 0.5f;
        CAPTURE(s.n);
        CAPTURE(t);
        CollisionBuilder b;
        REQUIRE(add_slab(b, s, 8192.0f) >= 0);
        CollisionWorld w;
        REQUIRE(w.build(b.data()).ok());
        // Two tangent directions of the slab.
        const Vec3 helper = std::fabs(s.n.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(1, 0, 0);
        const Vec3 t1 = normalize(cross(s.n, helper));
        const Vec3 t2 = cross(s.n, t1);
        for (int i = 0; i < 300; ++i) {
            CAPTURE(i);
            Vec3 mins, maxs;
            random_hull(rng, i, &mins, &maxs);
            const Vec3 centre_off = (mins + maxs) * 0.5f;
            const f64 sup = support(s.n, mins, maxs);
            // Start: centre `gap0` in front of the expanded front face.
            const f32 gap0 = (i % 7 == 0) ? rng.range_f32(0.001f, kEps) : rng.range_f32(kEps, 300.0f);
            const f32 gap1 = rng.range_f32(0.5f, 2500.0f);  // end: this far behind the expanded back face
            const f32 slide = (i % 4 == 0) ? rng.range_f32(-3000.0f, 3000.0f) : rng.range_f32(-300.0f, 300.0f);
            if (i % 4 == 0) ++grazing;
            const f32 u1 = rng.range_f32(-1500.0f, 1500.0f);
            const f32 u2 = rng.range_f32(-1500.0f, 1500.0f);
            const Vec3 base = t1 * u1 + t2 * u2;
            const Vec3 c0 = base + s.n * static_cast<f32>(s.front + sup + gap0);
            const Vec3 c1 = base + t1 * slide + s.n * static_cast<f32>(s.back - sup - gap1);
            const Vec3 start = c0 - centre_off;
            const Vec3 end = c1 - centre_off;
            // The float positions may round: measure the real start gap.
            const f64 start_gap = ddist(s.n, start + centre_off) - sup - s.front;
            if (start_gap <= 1e-4) continue;
            ++moves;
            const TraceResult tr = w.trace(start, end, mins, maxs, gbsp::kMaskPlayerSolid);
            CAPTURE(start);
            CAPTURE(end);
            CAPTURE(tr.fraction);
            CHECK_FALSE(tr.start_solid);
            REQUIRE(tr.hit());
            CHECK(dot(tr.normal, s.n) > 0.999f);
            const f64 tol = 1e-3 * (1.0 + (std::fabs(ddist(s.n, start)) + std::fabs(ddist(s.n, end))) / 1000.0);
            const f64 end_gap = ddist(s.n, tr.end_pos + centre_off) - sup - s.front;
            CHECK(end_gap >= -tol);                                                // not inside
            CHECK(end_gap <= std::fmax(static_cast<f64>(kEps), start_gap) + tol);  // stopped at the face
        }
    }
    MESSAGE(moves, " fast moves, ", grazing, " grazing");
    CHECK(moves > 15000);
}

TEST_CASE("tunnel property: stacks of parallel thin slabs stop at the first one") {
    int moves = 0;
    for (u64 seed = 1; seed <= 20; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 505);
        const Vec3 n = slab_normal(rng, static_cast<int>(seed % 3));
        CollisionBuilder b;
        std::vector<Slab> slabs;
        f32 at = 0.0f;
        for (int k = 0; k < 6; ++k) {
            Slab s;
            s.n = n;
            const f32 t = rng.range_f32(1.0f / 64.0f, 1.0f);
            s.back = at;
            s.front = at + t;
            at = s.front + rng.range_f32(0.0f, 4.0f);  // gaps may be zero: touching slabs
            slabs.push_back(s);
            REQUIRE(add_slab(b, s, 8192.0f) >= 0);
        }
        CollisionWorld w;
        REQUIRE(w.build(b.data()).ok());
        const Vec3 helper = std::fabs(n.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(1, 0, 0);
        const Vec3 t1 = normalize(cross(n, helper));
        const f32 top = slabs.back().front;
        for (int i = 0; i < 300; ++i) {
            Vec3 mins, maxs;
            random_hull(rng, i, &mins, &maxs);
            const Vec3 centre_off = (mins + maxs) * 0.5f;
            const f64 sup = support(n, mins, maxs);
            const Vec3 base = t1 * rng.range_f32(-1000.0f, 1000.0f);
            const f32 above = rng.range_f32(0.1f, 200.0f);
            const f32 slide = rng.range_f32(-500.0f, 500.0f);
            const f32 below = rng.range_f32(1.0f, 3000.0f);
            const Vec3 start = base + n * static_cast<f32>(top + sup + above) - centre_off;
            const Vec3 end = base + t1 * slide + n * static_cast<f32>(-sup - below) - centre_off;
            const f64 start_gap = ddist(n, start + centre_off) - sup - top;
            if (start_gap <= 1e-4) continue;
            ++moves;
            const TraceResult tr = w.trace(start, end, mins, maxs, gbsp::kMaskPlayerSolid);
            CAPTURE(i);
            CAPTURE(tr.fraction);
            REQUIRE(tr.hit());
            CHECK_FALSE(tr.start_solid);
            const f64 end_gap = ddist(n, tr.end_pos + centre_off) - sup - top;
            CHECK(end_gap >= -2e-3);
            CHECK(end_gap <= std::fmax(static_cast<f64>(kEps), start_gap) + 2e-3);
        }
    }
    CHECK(moves > 5000);
}

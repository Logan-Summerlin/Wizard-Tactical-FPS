// CollisionWorld::trace by example: faces, edges and corners of a cube, the kDistEpsilon stop distance, touching and
// solid starts, slopes, bevels, seams, content masks and degenerate input. property_test.cpp covers random worlds.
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
        build(world, builder);
    }
};

const Vec3 kBoxMins(-4, -4, -4);
const Vec3 kBoxMaxs(4, 4, 4);

}  // namespace

TEST_CASE("rays and boxes hit a cube from all six sides and stop kDistEpsilon short") {
    CubeWorld cw;
    const Vec3 center(32, 32, 32);
    const Vec3 axes[6] = {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)};
    for (const Vec3& n : axes) {
        for (const Vec3& half : {Vec3(0, 0, 0), Vec3(4, 6, 8)}) {
            CAPTURE(n.x);
            CAPTURE(n.y);
            CAPTURE(half.x);
            const Vec3 start = center + n * 132.0f;
            const Vec3 end = center - n * 132.0f;
            const TraceResult tr = cw.world.trace(start, end, -half, half, gbsp::kMaskShot);
            REQUIRE(tr.hit());
            CHECK_FALSE(tr.start_solid);
            CHECK(approx(tr.normal, n));
            CHECK(approx(tr.plane_dist, dot(n, center) + 32.0f));  // dot(n, p) on the face
            const f32 support = std::fabs(dot(n, half));
            CHECK(approx(dot(tr.end_pos, n) - support - tr.plane_dist, kEps));
            CHECK(approx(tr.fraction, (100.0f - support - kEps) / 264.0f, 1e-6f));
            CHECK(approx(tr.end_pos, start + (end - start) * tr.fraction));
            CHECK(tr.contents == gbsp::kContentsSolid);
            CHECK(tr.model == 0);
            CHECK(tr.brush == 0);
        }
    }
}

TEST_CASE("boxes passing, touching and grazing a cube") {
    CubeWorld cw;
    const struct {
        const char* what;
        Vec3 start, target, end;  // end == target: no hit
    } cases[] = {
        {"beside an edge", Vec3(-50, -4.1f, 32), Vec3(150, -4.1f, 32), Vec3(150, -4.1f, 32)},
        {"overlapping an edge", Vec3(-50, -3.9f, 32), Vec3(150, -3.9f, 32), Vec3(-4 - kEps, -3.9f, 32)},
        {"diagonally past an edge", Vec3(-27.5f, -100, 32), Vec3(172.5f, 100, 32), Vec3(172.5f, 100, 32)},
        {"into an edge diagonally", Vec3(-28.5f, -100, 32), Vec3(171.5f, 100, 32), Vec3(67.5f - kEps, -4 - kEps, 32)},
        {"at a corner", Vec3(-50, -50, -50), Vec3(10, 10, 10), Vec3(-4 - kEps, -4 - kEps, -4 - kEps)},
        {"touching, along the face", Vec3(10, 10, 68), Vec3(50, 50, 68), Vec3(50, 50, 68)},
        {"touching, into the face", Vec3(10, 10, 68), Vec3(10, 10, 60), Vec3(10, 10, 68)},
        {"touching, away", Vec3(10, 10, 68), Vec3(10, 10, 90), Vec3(10, 10, 90)},
        {"in the epsilon shell, along the face", Vec3(10, 10, 68.01f), Vec3(60, -30, 68.01f), Vec3(60, -30, 68.01f)},
        {"in the epsilon shell, closer", Vec3(10, 10, 68.01f), Vec3(10, 10, 67), Vec3(10, 10, 68.01f)},
        {"ending within epsilon of the face", Vec3(10, 10, 100), Vec3(10, 10, 68.01f), Vec3(10, 10, 68 + kEps)},
    };
    for (const auto& c : cases) {
        CAPTURE(c.what);
        const TraceResult tr = cw.world.trace(c.start, c.target, kBoxMins, kBoxMaxs, gbsp::kMaskShot);
        CHECK_FALSE(tr.start_solid);
        CHECK(tr.hit() == !(c.end == c.target));
        CHECK(approx(tr.end_pos, c.end));
        if (c.end == c.start) CHECK(tr.fraction == 0.0f);
    }
    // A ray exactly in the plane of a face does not hit it.
    CHECK_FALSE(cw.world.trace(Vec3(-10, 32, 64), Vec3(100, 32, 64), kZero, kZero, gbsp::kMaskShot).hit());
}

TEST_CASE("start_solid and all_solid") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    b.add_box(Vec3(100, 0, 0), Vec3(164, 64, 64));
    CollisionWorld w;
    build(w, b);
    // Inside to outside: the whole move is free, the start brush is reported.
    TraceResult tr = w.trace(Vec3(32, 32, 32), Vec3(32, 32, 200), kBoxMins, kBoxMaxs, gbsp::kMaskShot);
    CHECK(tr.start_solid);
    CHECK_FALSE(tr.all_solid);
    CHECK(tr.fraction == 1.0f);
    CHECK(tr.end_pos == Vec3(32, 32, 200));
    CHECK(tr.contents == gbsp::kContentsSolid);
    CHECK(tr.brush == 0);
    // Inside to inside: blocked in place.
    tr = w.trace(Vec3(30, 30, 30), Vec3(34, 34, 34), kBoxMins, kBoxMaxs, gbsp::kMaskShot);
    CHECK(tr.start_solid);
    CHECK(tr.all_solid);
    CHECK(tr.fraction == 0.0f);
    CHECK(tr.end_pos == Vec3(30, 30, 30));
    // Out of one brush and into the next.
    tr = w.trace(Vec3(32, 32, 32), Vec3(200, 32, 32), kZero, kZero, gbsp::kMaskShot);
    CHECK(tr.start_solid);
    REQUIRE(tr.hit());
    CHECK(tr.brush == 1);
    CHECK(approx(tr.end_pos.x, 100.0f - kEps));
    // Position tests: touching is outside.
    const auto solid_at = [&w](f32 x, Vec3 mins, Vec3 maxs) {
        return w.trace(Vec3(x, 32, 32), Vec3(x, 32, 32), mins, maxs, gbsp::kMaskShot).all_solid;
    };
    CHECK_FALSE(solid_at(0.0f, kZero, kZero));
    CHECK(solid_at(0.001f, kZero, kZero));
    CHECK_FALSE(solid_at(-4.0f, kBoxMins, kBoxMaxs));
    CHECK(solid_at(-3.0f, kBoxMins, kBoxMaxs));
}

TEST_CASE("slopes: normal and rest distance") {
    for (const f32 angle : {10.0f, 30.0f, 45.0f, 60.0f}) {
        CAPTURE(angle);
        CollisionBuilder b;
        REQUIRE(b.add_ramp(Vec3(0, -128, 0), Vec2(256, 256), RampDir::PosX, angle) == 0);
        CollisionWorld w;
        build(w, b);
        const f32 rad = angle * kDegToRad;
        const TraceResult ray = w.trace(Vec3(128, 0, 500), Vec3(128, 0, -10), kZero, kZero, gbsp::kMaskShot);
        REQUIRE(ray.hit());
        CHECK(approx(ray.normal, Vec3(-std::sin(rad), 0.0f, std::cos(rad)), 1e-5f));
        CHECK(approx(ray.end_pos.z, 128.0f * std::tan(rad) + kEps / std::cos(rad), 2e-3f));
        const TraceResult box =
            w.trace(Vec3(128, 0, 600), Vec3(128, 0, -10), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        REQUIRE(box.hit());
        CHECK(box.normal == ray.normal);
        const f32 support = std::fabs(box.normal.x) * 16 + box.normal.z * 36;
        CHECK(approx(dot(box.end_pos + Vec3(0, 0, 36), box.normal) - support - box.plane_dist, kEps, 2e-4f));
    }
}

TEST_CASE("content masks") {
    CollisionBuilder b;
    b.add_box(Vec3(0, -64, 0), Vec3(8, 64, 128), gbsp::kContentsPlayerClip);
    b.add_box(Vec3(100, -64, 0), Vec3(108, 64, 128), gbsp::kContentsWater);
    b.add_box(Vec3(200, -64, 0), Vec3(208, 64, 128), gbsp::kContentsSolid);
    CollisionWorld w;
    build(w, b);
    const struct {
        u32 mask;
        f32 stop;  // x
        u32 contents;
    } cases[] = {{gbsp::kMaskPlayerSolid, 0.0f, gbsp::kContentsPlayerClip},
                 {gbsp::kMaskShot, 200.0f, gbsp::kContentsSolid},
                 {gbsp::kMaskLiquid, 100.0f, gbsp::kContentsWater}};
    for (const auto& c : cases) {
        const TraceResult tr = w.trace(Vec3(-50, 0, 64), Vec3(300, 0, 64), kZero, kZero, c.mask);
        CHECK(tr.contents == c.contents);
        CHECK(approx(tr.end_pos.x, c.stop - kEps));
    }
    CHECK_FALSE(w.trace(Vec3(-50, 0, 64), Vec3(300, 0, 64), kZero, kZero, 0u).hit());
    // The contents of a start-solid brush are reported only without a hit.
    CHECK_FALSE(w.trace(Vec3(4, 0, 64), Vec3(300, 0, 64), kZero, kZero, gbsp::kMaskShot).start_solid);
    TraceResult tr = w.trace(Vec3(4, 0, 64), Vec3(50, 0, 64), kZero, kZero, gbsp::kMaskPlayerSolid);
    CHECK(tr.start_solid);
    CHECK(tr.contents == gbsp::kContentsPlayerClip);
    tr = w.trace(Vec3(4, 0, 64), Vec3(300, 0, 64), kZero, kZero, gbsp::kMaskPlayerSolid);
    CHECK(tr.start_solid);
    CHECK(tr.contents == gbsp::kContentsSolid);
}

TEST_CASE("the earliest hit wins and ties resolve to the lowest brush") {
    CollisionBuilder b;
    b.add_box(Vec3(200, -10, -10), Vec3(210, 10, 10));
    b.add_box(Vec3(100, -10, -10), Vec3(110, 10, 10));
    b.add_box(Vec3(100, 10, -10), Vec3(110, 30, 10));  // the same face plane as brush 1, adjacent
    CollisionWorld w;
    build(w, b);
    CHECK(w.trace(Vec3(0, 0, 0), Vec3(300, 0, 0), kZero, kZero, gbsp::kMaskShot).brush == 1);
    CHECK(w.trace(Vec3(0, 10, 0), Vec3(300, 10, 0), kBoxMins, kBoxMaxs, gbsp::kMaskShot).brush == 1);
}

TEST_CASE("moving along a floor made of adjacent boxes never snags on a seam") {
    CollisionBuilder b;
    b.add_box(Vec3(-256, -256, -16), Vec3(0, 256, 0));
    b.add_box(Vec3(0, -256, -16), Vec3(256, 256, 0));
    b.add_box(Vec3(-256, 256, -16), Vec3(256, 512, 0));  // a T junction at (0, 256)
    CollisionWorld w;
    build(w, b);
    for (const f32 z : {kEps, 0.0f, 0.01f, kEps * 0.5f, 1.0f}) {
        CAPTURE(z);
        for (const Vec3& end : {Vec3(100, 100, z), Vec3(100, 400, z)}) {
            const Vec3 start(-100, 100, z);
            CHECK_FALSE(w.trace(start, end, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid).hit());
            CHECK_FALSE(w.trace(start, end, kZero, kZero, gbsp::kMaskShot).hit());
        }
    }
}

TEST_CASE("bevels: boxes slide past non-axial corners and edges exactly") {
    // A 45-degree yawed box: without axial bevels the expanded side planes would reach r + 16 * sqrt(2), not r + 16.
    CollisionBuilder pillar;
    pillar.add_yawed_box(Vec3(0, 0, 64), Vec3(32, 32, 64), 45.0f);
    CollisionWorld w;
    build(w, pillar);
    const f32 r = 32.0f * std::sqrt(2.0f);
    const auto passes = [&w](Vec3 s, Vec3 e, Vec3 mins, Vec3 maxs) { return !w.trace(s, e, mins, maxs, ~0u).hit(); };
    CHECK(passes(Vec3(r + 16.5f, -200, 10), Vec3(r + 16.5f, 200, 10), kPlayerMins, kPlayerMaxs));
    CHECK_FALSE(passes(Vec3(r + 15.5f, -200, 10), Vec3(r + 15.5f, 200, 10), kPlayerMins, kPlayerMaxs));

    // An octahedron's edge from (64, 0, 0) to (0, 64, 0): its sum with a +-4 cube has the face x + y = 72, which only
    // an edge bevel provides (the octahedron planes alone reach 76).
    CollisionBuilder octahedron;
    REQUIRE(add_octahedron(octahedron, Vec3(0, 0, 0), 64.0f) == 0);
    build(w, octahedron);
    for (const f32 c : {71.5f, 72.7f, 75.5f}) {
        CAPTURE(c);
        const Vec3 s(c * 0.5f + 100.0f, c * 0.5f - 100.0f, 0.0f);
        const Vec3 e(c * 0.5f - 100.0f, c * 0.5f + 100.0f, 0.0f);
        CHECK(passes(s, e, kBoxMins, kBoxMaxs) == (c > 72.0f));
    }
    const Vec3 dir = normalize(Vec3(1, 1, 0));
    const TraceResult head_on = w.trace(dir * 200.0f, Vec3(), kBoxMins, kBoxMaxs, gbsp::kMaskShot);
    REQUIRE(head_on.hit());
    CHECK(approx(head_on.normal, dir, 1e-5f));
    CHECK(approx(dot(head_on.end_pos, dir), 72.0f / std::sqrt(2.0f) + kEps, 1e-3f));
}

TEST_CASE("degenerate and hostile input") {
    CubeWorld cw;
    const CollisionWorld& w = cw.world;
    const f32 nan = std::nanf("");
    const Vec3 fine(5, 6, 70), target(100, 6, 70);
    for (const Vec3& bad : {Vec3(nan, 0, 0), Vec3(0, INFINITY, 0), Vec3(0, 0, 2e7f)}) {
        CAPTURE(bad.x);
        CAPTURE(bad.y);
        CAPTURE(bad.z);
        // Blocked in place: a finite start stays the end position.
        for (const TraceResult& tr :
             {w.trace(bad, target, kZero, kZero, ~0u), w.trace(fine, bad, kZero, kZero, ~0u),
              w.trace(fine, target, bad, kZero, ~0u), w.trace_model(0, bad, target, kZero, kZero, ~0u)}) {
            CHECK(tr.start_solid);
            CHECK(tr.all_solid);
            CHECK(tr.fraction == 0.0f);
            CHECK(is_finite(tr.end_pos));
        }
        CHECK(w.trace(fine, bad, kZero, kZero, ~0u).end_pos == fine);
        CHECK(w.point_contents(bad) == 0u);
        CHECK(w.box_contents(bad, target) == 0u);
        CHECK(w.box_contents(fine, bad) == 0u);
    }
    // Inverted mins/maxs are normalised; mins == maxs is a ray offset from the origin.
    const Vec3 s(-50, 32, 32), e(150, 32, 32);
    CHECK(w.trace(s, e, -kBoxMins, -kBoxMaxs, ~0u).fraction == w.trace(s, e, kBoxMins, kBoxMaxs, ~0u).fraction);
    const Vec3 off(0, 32, 32);
    CHECK(approx(w.trace(Vec3(-50, 0, 0), Vec3(150, 0, 0), off, off, ~0u).end_pos.x, -kEps));
    const CollisionWorld empty;
    CHECK(empty.trace(s, e, kZero, kZero, ~0u).end_pos == e);
    CHECK(empty.point_contents(Vec3()) == 0u);
}

// Regression: the ray is inside brush 0 for t in (0.5, 0.8), entering through a face it approaches slowly; brush 1 stops
// it in that interval.
TEST_CASE("skimming a brush corner and being stopped mid-skim never leaves the trace inside") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, -100), Vec3(100, 100, 100));
    b.add_box(Vec3(0.18125f, -10, -100), Vec3(10, 10, 100));
    CollisionWorld w;
    build(w, b);
    for (const Vec3& h : {Vec3(0, 0, 0), Vec3(4, 4, 4)}) {
        const TraceResult tr = w.trace(Vec3(-0.5f, 0.04f, 0) - h, Vec3(0.5f, -0.01f, 0) - h, -h, h, gbsp::kMaskShot);
        REQUIRE(tr.hit());
        CHECK_FALSE(tr.start_solid);
        CHECK(tr.brush == 0);
        CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
        CHECK_FALSE(w.trace(tr.end_pos, tr.end_pos, -h, h, gbsp::kMaskShot).start_solid);
    }
}

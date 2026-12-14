// Sliding sequences (velocity clipping), seams between brushes, thin
// brushes, inner corners, and bevel correctness at non-axial edges.
#include <doctest.h>

#include <cmath>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

TEST_CASE("moving along a floor made of adjacent boxes never snags on the seam") {
    CollisionBuilder b;
    b.add_box(Vec3(-256, -256, -16), Vec3(0, 256, 0));
    b.add_box(Vec3(0, -256, -16), Vec3(256, 256, 0));
    b.add_box(Vec3(-256, 256, -16), Vec3(256, 512, 0));  // a third box meeting both along y = 256
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const auto refs = reference_brushes(b.data());

    for (f32 z : {kEps, 0.0f, 0.01f, kEps * 0.5f, 1.0f}) {
        CAPTURE(z);
        // Straight across the x = 0 seam.
        TraceResult tr = w.trace(Vec3(-100, 0, z), Vec3(100, 0, z), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        CHECK_FALSE(tr.hit());
        CHECK_FALSE(tr.start_solid);
        // Diagonally across both seams and the T junction at (0, 256).
        tr = w.trace(Vec3(-100, 100, z), Vec3(100, 400, z), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        CHECK_FALSE(tr.hit());
        // Rays skimming the surface.
        tr = w.trace(Vec3(-100, 0, z), Vec3(100, 300, z), kZero, kZero, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
    }

    // A whole run: gravity pulls the box down, each tick slides along the floor.
    Vec3 pos(-200, -100, 50);
    Vec3 vel(320, 90, 0);
    for (int tick = 0; tick < 64; ++tick) {
        vel.z -= 800.0f * kTickSecondsF;
        bool stuck = false;
        pos = slide_move(w, pos, vel, kTickSecondsF, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid, &stuck);
        CHECK_FALSE(stuck);
        CHECK(max_penetration(refs, pos, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid) <= 1e-4);
    }
    // Landed and slid across both seams without losing horizontal speed.
    CHECK(pos.z >= 0.0f);
    CHECK(pos.z <= 2.0f * kEps);
    CHECK(pos.x > 100.0f);
    CHECK(approx(vel.x, 320.0f, 1e-3f));
}

TEST_CASE("walls made of adjacent boxes: sliding along them is smooth") {
    CollisionBuilder b;
    b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));  // floor
    // Wall at x = 100 built from three stacked/adjacent boxes.
    b.add_box(Vec3(100, -300, 0), Vec3(116, -50, 128));
    b.add_box(Vec3(100, -50, 0), Vec3(116, 200, 64));
    b.add_box(Vec3(100, -50, 64), Vec3(116, 200, 128));
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());

    // Run into the wall at an angle, then keep sliding along it.
    Vec3 pos(0, -250, kEps);
    Vec3 vel(200, 250, 0);
    f32 last_y = pos.y;
    for (int tick = 0; tick < 96; ++tick) {
        pos = slide_move(w, pos, vel, kTickSecondsF, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        CHECK(pos.x + 16.0f <= 100.0f);
        CHECK(pos.y >= last_y);  // never stopped by a seam
        last_y = pos.y;
        vel.x = 200.0f;  // keep pushing into the wall
        vel.y = 250.0f;
    }
    CHECK(pos.y > 100.0f);
    // Rests 1/32 off the wall (plus the tiny 1.001 overbounce push-off).
    CHECK(approx(pos.x + 16.0f, 100.0f - kEps, 1e-2f));
}

TEST_CASE("thin brushes are never tunnelled through") {
    CollisionBuilder b;
    b.add_box(Vec3(100, -50000, -50000), Vec3(101, 50000, 50000));  // 1-unit wall
    b.add_box(Vec3(-50000, -50000, 300), Vec3(50000, 50000, 300.5f));  // half-unit ceiling
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    Rng rng(99);
    for (int i = 0; i < 2000; ++i) {
        // Fast moves (up to 20000 u/s for one tick) from the near side.
        const Vec3 start{rng.range_f32(-200.0f, 84.0f - kEps), rng.range_f32(-200, 200), rng.range_f32(-200, 200)};
        const Vec3 vel{rng.range_f32(0.0f, 20000.0f), rng.range_f32(-5000, 5000), rng.range_f32(-5000, 5000)};
        Vec3 v = vel;
        const Vec3 end = slide_move(w, start, v, kTickSecondsF, Vec3(-16, -16, -36), Vec3(16, 16, 36),
                                    gbsp::kMaskPlayerSolid);
        CHECK(end.x + 16.0f < 100.0f);
        CHECK(end.z + 36.0f < 300.0f);
        // Rays too.
        const TraceResult tr = w.trace(start, start + vel, kZero, kZero, gbsp::kMaskShot);
        CHECK(tr.end_pos.x < 100.0f);
        CHECK(tr.end_pos.z < 300.0f);
    }
}

TEST_CASE("inner corners and creases hold the box out") {
    CollisionBuilder b;
    b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));
    b.add_box(Vec3(200, -512, 0), Vec3(232, 512, 256));    // wall +x
    b.add_box(Vec3(-512, 200, 0), Vec3(200, 232, 256));    // wall +y meeting it
    b.add_yawed_box(Vec3(-150, 100, 64), Vec3(100, 8, 64), 45.0f);  // diagonal wall
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const auto refs = reference_brushes(b.data());
    Rng rng(7);
    const Vec3 steer[3] = {Vec3(300, 300, 0), Vec3(-300, 300, 0), Vec3(-300, -50, 0)};
    for (int run = 0; run < 64; ++run) {
        Vec3 pos{rng.range_f32(0, 150), rng.range_f32(-100, 150), kEps};
        Vec3 vel{rng.range_f32(-400, 400), rng.range_f32(-400, 400), 0};
        const Vec3 target_vel = steer[run % 3];
        for (int tick = 0; tick < 64; ++tick) {
            bool stuck = false;
            pos = slide_move(w, pos, vel, kTickSecondsF, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid, &stuck);
            CHECK_FALSE(stuck);
            const double pen = max_penetration(refs, pos, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
            CHECK(pen <= 1e-3);
            // Steer back into the corner / along the walls every tick.
            vel = target_vel;
        }
        CHECK(pos.x + 16.0f <= 200.0f);
        CHECK(pos.y + 16.0f <= 200.0f);
    }
}

TEST_CASE("axial bevels: boxes slide past a diamond pillar's corners exactly") {
    // A 45-degree yawed box: its corners point along +-x and +-y. Without
    // axial bevels the expanded side planes would stick out to
    // r + 16 * sqrt(2) instead of r + 16 at those corners.
    CollisionBuilder b;
    const f32 half = 32.0f;
    b.add_yawed_box(Vec3(0, 0, 64), Vec3(half, half, 64), 45.0f);
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const f32 r = half * std::sqrt(2.0f);  // corner distance from the centre

    // Box sliding along +y with its +x face... at x such that its -x face
    // passes 0.5 beyond the diamond's +x corner.
    const Vec3 mins(-16, -16, 0), maxs(16, 16, 72);
    TraceResult tr = w.trace(Vec3(r + 16.5f, -200, 10), Vec3(r + 16.5f, 200, 10), mins, maxs, gbsp::kMaskPlayerSolid);
    CHECK_FALSE(tr.hit());
    // 0.5 inside the corner: blocked.
    tr = w.trace(Vec3(r + 15.5f, -200, 10), Vec3(r + 15.5f, 200, 10), mins, maxs, gbsp::kMaskPlayerSolid);
    CHECK(tr.hit());
    // The trace data contains flagged axial bevels for the four corners.
    const auto refs = reference_brushes(b.data());
    REQUIRE(refs.size() == 1);
    int bevels = 0;
    for (bool f : refs[0].bevel) bevels += f ? 1 : 0;
    CHECK(bevels == 4);
}

TEST_CASE("edge bevels: boxes slide past an octahedron's slanted edges exactly") {
    CollisionBuilder b;
    const f32 radius = 64.0f;
    REQUIRE(add_octahedron(b, Vec3(0, 0, 0), radius) == 0);
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    CHECK(w.stats().edge_bevels_added > 0);
    const auto refs = reference_brushes(b.data());

    // Edge from (R, 0, 0) to (0, R, 0); the Minkowski sum with a +-4 cube has
    // the face x + y = R + 8 there (normal (1, 1, 0) / sqrt 2). Without edge
    // bevels the expanded octahedron planes would reach x + y = R + 12 at z = 0.
    const Vec3 mins(-4, -4, -4), maxs(4, 4, 4);
    for (f32 offset : {0.7f, 2.0f, 3.5f}) {
        CAPTURE(offset);
        const f32 c = radius + 8.0f + offset;  // centre path x + y = c
        const Vec3 s(c * 0.5f + 100.0f, c * 0.5f - 100.0f, 0.0f);
        const Vec3 e(c * 0.5f - 100.0f, c * 0.5f + 100.0f, 0.0f);
        const TraceResult tr = w.trace(s, e, mins, maxs, gbsp::kMaskShot);
        CHECK_FALSE(tr.hit());
        // Cross-check with the exact separating-axis test along the path.
        for (int k = 0; k <= 20; ++k) {
            const Vec3 p = lerp(s, e, static_cast<f32>(k) / 20.0f);
            CHECK(penetration(refs[0], p, mins, maxs) <= 0.0);
        }
    }
    // Slightly inside the true Minkowski sum: blocked, by the edge bevel.
    const f32 c = radius + 8.0f - 0.5f;
    const TraceResult tr = w.trace(Vec3(c * 0.5f + 100.0f, c * 0.5f - 100.0f, 0.0f),
                                   Vec3(c * 0.5f - 100.0f, c * 0.5f + 100.0f, 0.0f), mins, maxs, gbsp::kMaskShot);
    CHECK(tr.hit());
    // Approaching the edge head-on along -(1, 1, 0): stops 1/32 off the bevel.
    const Vec3 dir = normalize(Vec3(1, 1, 0));
    const TraceResult head = w.trace(dir * 200.0f, Vec3(), mins, maxs, gbsp::kMaskShot);
    REQUIRE(head.hit());
    CHECK(approx(head.normal, dir, 1e-5f));
    CHECK(approx(dot(head.end_pos, dir), (radius + 8.0f) / std::sqrt(2.0f) + kEps, 1e-3f));
}

TEST_CASE("stairs: stepping traces find each tread") {
    CollisionBuilder b;
    b.add_box(Vec3(-256, -256, -16), Vec3(512, 256, 0));
    REQUIRE(b.add_stairs(Vec3(0, -64, 0), RampDir::PosX, 8, 16.0f, 16.0f, 128.0f) == 1);
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    for (int i = 0; i < 8; ++i) {
        // Trace a narrow box down onto the middle of step i.
        const f32 x = 16.0f * static_cast<f32>(i) + 8.0f;
        const TraceResult tr = w.trace(Vec3(x, 0, 300), Vec3(x, 0, -10), Vec3(-2, -2, 0), Vec3(2, 2, 8),
                                       gbsp::kMaskPlayerSolid);
        REQUIRE(tr.hit());
        CHECK(approx(tr.end_pos.z, 16.0f * static_cast<f32>(i + 1) + kEps, 1e-4f));
        CHECK(tr.brush == static_cast<i32>(b.global_brush_index(0, static_cast<u32>(i + 1))));
    }
    // Walking into the first step's riser is blocked by an 16-unit face.
    const TraceResult tr = w.trace(Vec3(-50, 0, kEps), Vec3(50, 0, kEps), kPlayerMins, kPlayerMaxs,
                                   gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
    // Stepped up by 18 (sv_stepsize) the same move clears the first step.
    const TraceResult up = w.trace(Vec3(-50, 0, 18.0f + kEps), Vec3(-1, 0, 18.0f + kEps), kPlayerMins, kPlayerMaxs,
                                   gbsp::kMaskPlayerSolid);
    CHECK_FALSE(up.hit());
}

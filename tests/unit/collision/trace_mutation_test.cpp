// Tests added from mutation testing of engine/collision/collision_trace.cpp
// (tools/ci/mutate.py; QA-1 report d2-perf). Each case names the mutants it
// kills; the behaviour pinned here is the documented contract
// (docs/design/collision.md 3, engine/collision/collision.h), not an
// implementation detail.
#include <doctest.h>

#include <cmath>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

// A solid 512-unit block around the origin and a thin wall as brush model *1
// (x in [0, 8], y in [-64, 64], z in [0, 128]) rotating about (0, 0, 0).
struct BlockAndWall {
    CollisionBuilder b;
    CollisionWorld w;
    u32 wall = 0;
    BlockAndWall() {
        b.add_box(Vec3(-256, -256, -512), Vec3(256, 256, -256));
        wall = b.begin_model(Vec3(0, 0, 0));
        b.add_box(Vec3(0, -64, 0), Vec3(8, 64, 128));
        b.end_model();
        REQUIRE(w.build(b.data()).ok());
    }
};

}  // namespace

// Kills: invalid_trace() without `r.start_solid = true` (collision_trace.cpp,
// "r.start_solid = true;" deleted). all_solid means the start AND the end
// are inside, so it always implies start_solid, also for the blocked result
// of unusable input.
TEST_CASE("mutation: all_solid implies start_solid, also for unusable input") {
    BlockAndWall bw;
    const f32 nan = std::nanf("");
    const f32 inf = INFINITY;
    const Vec3 bad_starts[] = {Vec3(nan, 0, 0), Vec3(0, inf, 0), Vec3(0, 0, 2e7f)};
    for (const Vec3& s : bad_starts) {
        CAPTURE(s.x);
        CAPTURE(s.y);
        CAPTURE(s.z);
        const TraceResult tr = bw.w.trace(s, Vec3(10, 0, 0), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        CHECK(tr.all_solid);
        CHECK(tr.start_solid);
        CHECK(tr.fraction == 0.0f);
        const TraceResult tm = bw.w.trace_model(bw.wall, s, Vec3(10, 0, 0), kZero, kZero, gbsp::kMaskShot);
        CHECK(tm.all_solid);
        CHECK(tm.start_solid);
    }
    // "Blocked in place": a finite start stays the end position
    // (kills "r.end_pos = is_finite(start) ? start : Vec3();" deleted).
    const TraceResult tf = bw.w.trace(Vec3(5, 6, 7), Vec3(nan, 0, 0), kZero, kZero, gbsp::kMaskShot);
    CHECK(tf.all_solid);
    CHECK(tf.fraction == 0.0f);
    CHECK(tf.end_pos == Vec3(5, 6, 7));
    // Unusable box extents are blocked the same way.
    const TraceResult tb = bw.w.trace(Vec3(0, 0, 0), Vec3(10, 0, 0), Vec3(nan, 0, 0), kPlayerMaxs, ~0u);
    CHECK(tb.all_solid);
    CHECK(tb.start_solid);
    // A real all-solid result (inside the block, moving inside it).
    const TraceResult in = bw.w.trace(Vec3(0, 0, -400), Vec3(10, 0, -400), kZero, kZero, gbsp::kMaskShot);
    CHECK(in.all_solid);
    CHECK(in.start_solid);
}

// Kills: point_contents returning non-zero for unusable points
// ("if (!coords_ok(p)) return 0;" -> "return 1;") and box_contents
// accepting a box with only one unusable corner ("||" -> "&&" in its
// coords_ok guard). Contents queries on unusable input report nothing
// (they never treat NaN or out-of-range coordinates as a location).
TEST_CASE("mutation: contents queries of unusable coordinates are empty") {
    BlockAndWall bw;
    const f32 nan = std::nanf("");
    CHECK(bw.w.point_contents(Vec3(nan, 0, -400)) == 0u);
    CHECK(bw.w.point_contents(Vec3(0, INFINITY, -400)) == 0u);
    CHECK(bw.w.point_contents(Vec3(3e7f, 0, -400)) == 0u);
    CHECK(bw.w.point_contents(Vec3(0, 0, -400)) == gbsp::kContentsSolid);  // control: inside the block

    // One corner inside the block, the other finite but beyond the +-1e7
    // query range: the box would overlap the block, but it is unusable.
    CHECK(bw.w.box_contents(Vec3(-10, -10, -300), Vec3(10, 10, 1e30f)) == 0u);
    CHECK(bw.w.box_contents(Vec3(-1e30f, -10, -300), Vec3(10, 10, -290)) == 0u);
    CHECK(bw.w.box_contents(Vec3(nan, -10, -300), Vec3(10, 10, -290)) == 0u);
    CHECK(bw.w.box_contents(Vec3(-10, -10, -300), Vec3(10, 10, -290)) == gbsp::kContentsSolid);  // control
    // models_touching_box applies the same rule to either corner ("||" ->
    // "&&" in its guard), and an empty (inverted) box touches nothing.
    CHECK(bw.w.models_touching_box(Bounds(Vec3(-10, -70, 10), Vec3(10, 1e30f, 20)), ~0u, [](u32) {}) == 0u);
    CHECK(bw.w.models_touching_box(Bounds(Vec3(-1e30f, -70, 10), Vec3(10, 70, 20)), ~0u, [](u32) {}) == 0u);
    CHECK(bw.w.models_touching_box(Bounds(Vec3(10, 70, 20), Vec3(-10, -70, 10)), ~0u, [](u32) {}) == 0u);
    CHECK(bw.w.models_touching_box(Bounds(Vec3(-10, -70, 10), Vec3(10, 70, 20)), ~0u, [](u32) {}) == 1u);
}

// Kills: the rotated-model branch of box_contents_model computing the query's
// model-space extents wrongly ("as * extents.x" -> "as / extents.x"). At
// multiples of 90 degrees the rotated box is exact (collision.h), so the
// touching / separated boundary is sharp.
TEST_CASE("mutation: box_contents against a model rotated by 90 degrees uses swapped extents") {
    BlockAndWall bw;
    // Yaw 90 about the origin: the wall spans x in [-64, 64], y in [0, 8].
    bw.w.set_model_transform(bw.wall, Vec3(), 90.0f);
    const Bounds wb = bw.w.model_world_bounds(bw.wall);
    REQUIRE(approx(wb.mins, Vec3(-64, 0, 0), 0.01f));
    REQUIRE(approx(wb.maxs, Vec3(64, 8, 128), 0.01f));

    // A box 16 wide in x and 4 deep in y overlapping the wall's -x end by
    // 2 units: x in [-78, -62], y in [2, 6].
    CHECK(bw.w.box_contents(Vec3(-78, 2, 60), Vec3(-62, 6, 68)) == gbsp::kContentsSolid);
    // The same box 4 units further out (x in [-82, -66]) is separated.
    CHECK(bw.w.box_contents(Vec3(-82, 2, 60), Vec3(-66, 6, 68)) == 0u);
    // Long in y, thin in x, beside the wall's +y face: y in [10, 50] misses,
    // y in [6, 50] overlaps.
    CHECK(bw.w.box_contents(Vec3(-4, 10, 60), Vec3(4, 50, 68)) == 0u);
    CHECK(bw.w.box_contents(Vec3(-4, 6, 60), Vec3(4, 50, 68)) == gbsp::kContentsSolid);
    // models_touching_box goes through the same code.
    u32 seen = 0;
    CHECK(bw.w.models_touching_box(Bounds(Vec3(-78, 2, 60), Vec3(-62, 6, 68)), ~0u, [&](u32 m) { seen = m; }) == 1u);
    CHECK(seen == bw.wall);
    CHECK(bw.w.models_touching_box(Bounds(Vec3(-82, 2, 60), Vec3(-66, 6, 68)), ~0u, [](u32) {}) == 0u);
}

// Kills: trace_model accepting model == model_count() ("model <
// models_.size()" -> "<="; reads past the model array). collision.h: "An
// unknown model returns a miss."
TEST_CASE("mutation: trace_model of an unknown model is a miss") {
    BlockAndWall bw;
    const u32 unknown[] = {bw.w.model_count(), bw.w.model_count() + 1, ~0u};
    for (u32 m : unknown) {
        CAPTURE(m);
        const TraceResult tr = bw.w.trace_model(m, Vec3(0, 0, -400), Vec3(0, 0, -300), kZero, kZero, ~0u);
        CHECK(tr.fraction == 1.0f);
        CHECK_FALSE(tr.start_solid);
        CHECK(tr.model == -1);
        CHECK(tr.end_pos == Vec3(0, 0, -300));
    }
}

// Kills: point_contents_model / box_contents_model returning a non-zero
// value for a model whose contents do not match the mask ("return 0;" ->
// "return 1;" after the "!(m.contents & mask)" test). The result only ever
// holds bits of the mask.
TEST_CASE("mutation: contents queries with a mask the model does not have are empty") {
    BlockAndWall bw;
    const Vec3 inside(0, 0, -400);
    REQUIRE(bw.w.point_contents(inside) == gbsp::kContentsSolid);
    CHECK(bw.w.point_contents(inside, gbsp::kContentsWater) == 0u);
    CHECK(bw.w.point_contents(inside, gbsp::kMaskLiquid) == 0u);
    CHECK(bw.w.box_contents(inside - Vec3(8, 8, 8), inside + Vec3(8, 8, 8), gbsp::kContentsWater) == 0u);
    CHECK(bw.w.box_contents(inside - Vec3(8, 8, 8), inside + Vec3(8, 8, 8), gbsp::kMaskLiquid) == 0u);
    // Inside the wall model *1 as well.
    CHECK(bw.w.point_contents(Vec3(4, 0, 64), gbsp::kContentsWater) == 0u);
    CHECK(bw.w.box_contents(Vec3(2, -2, 60), Vec3(6, 2, 68), gbsp::kContentsWater) == 0u);
    CHECK(bw.w.box_contents(Vec3(2, -2, 60), Vec3(6, 2, 68)) == gbsp::kContentsSolid);  // control
}

// Kills: the rotated-model branch of box_contents_model at a yaw that is not
// a multiple of 90 degrees, about a rotation origin that is not (0, 0, 0):
// "center - m.rotation_origin" -> "+", "c * r.x" -> "c / r.x",
// "+ m.rotation_origin" -> "-", each "|cos| e.x + |sin| e.y" product -> "/",
// and the extents left unrotated. collision.md 6: the box is replaced by the
// AABB of the rotated box (conservative). The query boxes below are chosen so
// that the exact answer and the conservative one agree with at least 1 unit
// of margin (penetration or gap), so they do not depend on float details.
TEST_CASE("mutation: box_contents against a model yawed 30 degrees about its origin") {
    CollisionBuilder b;
    CollisionWorld w;
    b.add_box(Vec3(-256, -256, -512), Vec3(256, 256, -256));
    // 8x8 pillar centred on its rotation origin (100, 50).
    const u32 pillar = b.begin_model(Vec3(100, 50, 0));
    b.add_box(Vec3(96, 46, 0), Vec3(104, 54, 128));
    b.end_model();
    REQUIRE(w.build(b.data()).ok());
    w.set_model_yaw(pillar, 30.0f);

    // 16 x 6 boxes (half extents 8, 3), z in [60, 68].
    auto box_at = [&](f32 x, f32 y) { return w.box_contents(Vec3(x - 8, y - 3, 60), Vec3(x + 8, y + 3, 68)); };
    CHECK(box_at(88, 53) == gbsp::kContentsSolid);  // penetrates the pillar by >= 1.46
    CHECK(box_at(88, 48) == gbsp::kContentsSolid);  // penetrates by >= 1.03
    CHECK(box_at(80, 30) == 0u);                    // >= 6.5 units away
    // Controls on the far sides, mirrored through the origin.
    CHECK(box_at(112, 47) == gbsp::kContentsSolid);
    CHECK(box_at(120, 70) == 0u);
    // models_touching_box goes through the same code.
    CHECK(w.models_touching_box(Bounds(Vec3(80, 50, 60), Vec3(96, 56, 68)), ~0u, [](u32) {}) == 1u);
    CHECK(w.models_touching_box(Bounds(Vec3(72, 27, 60), Vec3(88, 33, 68)), ~0u, [](u32) {}) == 0u);
}

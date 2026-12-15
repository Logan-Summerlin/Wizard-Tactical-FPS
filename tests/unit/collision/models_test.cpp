// Brush models as movers: translated and rotated doors, disabled models,
// skip_model, trace_model and world bounds.
#include <doctest.h>

#include <cmath>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

// World floor + a door slab (model 1) across a corridor at x in [200, 208],
// hinged at (200, -64): the slab spans y in [-64, 64].
struct DoorWorld {
    CollisionBuilder b;
    CollisionWorld w;
    u32 door = 0;
    DoorWorld() {
        b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));
        door = b.begin_model(Vec3(200, -64, 0));
        b.add_box(Vec3(200, -64, 0), Vec3(208, 64, 128));
        b.end_model();
        REQUIRE(w.build(b.data()).ok());
    }
};

const Vec3 kStart(0, 0, kEps);
const Vec3 kEnd(400, 0, kEps);

}  // namespace

TEST_CASE("a closed door blocks, an opened (translated) door does not") {
    DoorWorld d;
    TraceResult tr = d.w.trace(kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(tr.model == static_cast<i32>(d.door));
    CHECK(tr.brush == static_cast<i32>(d.b.global_brush_index(d.door, 0)));
    CHECK(approx(tr.end_pos.x + 16.0f, 200.0f - kEps, 1e-4f));
    CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
    CHECK(tr.plane_dist == -200.0f);

    // Slide the door up by 120: a 72-tall player now passes underneath? No,
    // the door bottom is at z = 120 > 72.
    d.w.set_model_origin(d.door, Vec3(0, 0, 120));
    CHECK(d.w.model_offset(d.door) == Vec3(0, 0, 120));
    CHECK(d.w.model_world_bounds(d.door) == Bounds(Vec3(200, -64, 120), Vec3(208, 64, 248)));
    tr = d.w.trace(kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    CHECK_FALSE(tr.hit());

    // Half open (bottom at z = 60): the player's head hits the door's bottom face... from the side.
    d.w.set_model_origin(d.door, Vec3(0, 0, 60));
    tr = d.w.trace(kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.x + 16.0f, 200.0f - kEps, 1e-4f));
    // Ray below the door passes, ray at head height hits.
    CHECK_FALSE(d.w.trace(Vec3(0, 0, 30), Vec3(400, 0, 30), kZero, kZero, gbsp::kMaskShot).hit());
    CHECK(d.w.trace(Vec3(0, 0, 100), Vec3(400, 0, 100), kZero, kZero, gbsp::kMaskShot).hit());
    // Trace up into the door's bottom face: plane_dist accounts for the offset.
    tr = d.w.trace(Vec3(204, 0, 10), Vec3(204, 0, 100), kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(approx(tr.normal, Vec3(0, 0, -1)));
    CHECK(approx(tr.plane_dist, -60.0f));
    CHECK(approx(tr.end_pos.z, 60.0f - kEps, 1e-4f));

    // Back to closed.
    d.w.set_model_origin(d.door, Vec3());
    CHECK(d.w.trace(kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid).hit());
}

TEST_CASE("sideways-sliding door: hit position and normal follow the offset") {
    DoorWorld d;
    // Slide the door along -x by 50: its face is now at x = 150.
    d.w.set_model_origin(d.door, Vec3(-50, 0, 0));
    const TraceResult tr = d.w.trace(kStart, kEnd, kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.x, 150.0f - kEps, 1e-4f));
    CHECK(approx(tr.normal, Vec3(-1, 0, 0)));
    CHECK(approx(tr.plane_dist, -150.0f));
    CHECK(approx(dot(tr.normal, tr.end_pos) - tr.plane_dist, kEps, 1e-4f));
}

TEST_CASE("disabled models and skip_model") {
    DoorWorld d;
    d.w.set_model_solid(d.door, false);
    CHECK_FALSE(d.w.model_solid(d.door));
    CHECK_FALSE(d.w.trace(kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid).hit());
    // trace_model still sees it.
    const TraceResult tm = d.w.trace_model(d.door, kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    CHECK(tm.hit());
    CHECK(tm.model == static_cast<i32>(d.door));
    CHECK(d.w.point_contents(Vec3(204, 0, 50)) == 0u);
    d.w.set_model_solid(d.door, true);
    CHECK(d.w.point_contents(Vec3(204, 0, 50)) == gbsp::kContentsSolid);

    // skip_model ignores the door (e.g. the door's own pushing trace).
    CHECK_FALSE(
        d.w.trace(kStart, kEnd, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid, static_cast<i32>(d.door)).hit());
    // skip_model 0 ignores the world: a trace into the floor passes.
    CHECK_FALSE(d.w.trace(Vec3(0, 0, 50), Vec3(0, 0, -50), kZero, kZero, gbsp::kMaskShot, 0).hit());
    // trace_model on the world, and on unknown models.
    CHECK(d.w.trace_model(0, Vec3(0, 0, 50), Vec3(0, 0, -50), kZero, kZero, gbsp::kMaskShot).hit());
    const TraceResult unknown = d.w.trace_model(99, kStart, kEnd, kZero, kZero, gbsp::kMaskShot);
    CHECK_FALSE(unknown.hit());
    CHECK(unknown.end_pos == kEnd);
    // Out-of-range model setters are ignored.
    d.w.set_model_origin(99, Vec3(1, 2, 3));
    d.w.set_model_solid(99, false);
    CHECK(d.w.model_world_bounds(99).empty());
}

TEST_CASE("player standing inside a door's path: position test against the mover") {
    DoorWorld d;
    // A player standing in the doorway when the door is moved onto them.
    const Vec3 player(204, 100, kEps);
    CHECK_FALSE(d.w.trace_model(d.door, player, player, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid).start_solid);
    d.w.set_model_origin(d.door, Vec3(0, 80, 0));
    const TraceResult tr = d.w.trace_model(d.door, player, player, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    CHECK(tr.start_solid);
    CHECK(tr.all_solid);
}

TEST_CASE("rotating door: yaw about the model's origin") {
    DoorWorld d;
    // Swing the door 90 degrees about the hinge at (200, -64): the slab now
    // spans x in [72, 200] (behind the hinge) and y in [-64, -56].
    d.w.set_model_transform(d.door, Vec3(), 90.0f);
    CHECK(d.w.model_yaw(d.door) == 90.0f);
    const Bounds wb = d.w.model_world_bounds(d.door);
    CHECK(approx(wb.mins, Vec3(72, -64, 0), 0.01f));
    CHECK(approx(wb.maxs, Vec3(200, -56, 128), 0.01f));

    // The corridor along y = 0 is open now.
    CHECK_FALSE(d.w.trace(kStart, kEnd, kZero, Vec3(0, 0, 1), gbsp::kMaskShot).hit());
    // A ray along y from the +y side hits the rotated slab's +y face.
    TraceResult tr = d.w.trace(Vec3(150, 50, 64), Vec3(150, -200, 64), kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(tr.model == static_cast<i32>(d.door));
    CHECK(approx(tr.normal, Vec3(0, 1, 0), 1e-5f));
    CHECK(approx(tr.plane_dist, -56.0f, 1e-3f));
    CHECK(approx(tr.end_pos.y, -56.0f + kEps, 1e-3f));
    CHECK(approx(dot(tr.normal, tr.end_pos) - tr.plane_dist, kEps, 1e-3f));

    // Rotation and translation combined: rotated door slid by +32 in y.
    d.w.set_model_transform(d.door, Vec3(0, 32, 0), 90.0f);
    tr = d.w.trace(Vec3(150, 50, 64), Vec3(150, -200, 64), kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.y, -24.0f + kEps, 1e-3f));
    CHECK(approx(tr.plane_dist, -24.0f, 1e-3f));

    // Box traces against the 90-degree door are exact (square-on extents).
    d.w.set_model_transform(d.door, Vec3(), 90.0f);
    tr = d.w.trace(Vec3(150, 100, 10), Vec3(150, -200, 10), kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos.y - 16.0f, -56.0f + kEps, 1e-3f));

    // 45 degrees: normals rotate with the door.
    d.w.set_model_transform(d.door, Vec3(), 45.0f);
    const f32 c45 = std::cos(45.0f * kDegToRad), s45 = std::sin(45.0f * kDegToRad);
    const Vec3 face_n(-c45, -s45, 0.0f);  // the door's -x face (through the hinge)
    const Vec3 left45(-s45, c45, 0.0f);   // along the slab
    const Vec3 face_mid = Vec3(200, -64, 64) + left45 * 64.0f;
    // The ray travels against the face normal into the slab's -x face.
    tr = d.w.trace(face_mid + face_n * 100.0f, face_mid - face_n * 100.0f, kZero, kZero, gbsp::kMaskShot);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos, face_mid + face_n * kEps, 1e-3f));
    CHECK(approx(tr.normal, face_n, 1e-4f));
    CHECK(approx(dot(tr.normal, tr.end_pos) - tr.plane_dist, kEps, 1e-3f));
    // Contents and overlap follow the rotation too.
    const Vec3 inside = Vec3(200, -64, 64) + Vec3(std::cos(45.0f * kDegToRad), std::sin(45.0f * kDegToRad), 0) * 4.0f +
                        Vec3(-std::sin(45.0f * kDegToRad), std::cos(45.0f * kDegToRad), 0) * 60.0f;
    CHECK(d.w.point_contents(inside) == gbsp::kContentsSolid);
    CHECK(d.w.point_contents(Vec3(204, 0, 64)) == 0u);  // the old position is empty
}

TEST_CASE("rotated door never lets a box end inside it") {
    DoorWorld d;
    Rng rng(4242);
    for (int i = 0; i < 400; ++i) {
        const f32 yaw = rng.range_f32(-180.0f, 180.0f);
        const Vec3 offset{rng.range_f32(-20, 20), rng.range_f32(-20, 20), 0};
        d.w.set_model_transform(d.door, offset, yaw);
        // Build the reference brush of the door at this transform: a slab
        // [0, 8] x [0, 128] x [0, 128] around the hinge, rotated by yaw.
        f32 s = 0.0f, c = 1.0f;
        det_sincos(yaw * kDegToRad, &s, &c);
        const Vec3 fwd(c, s, 0), left(-s, c, 0);
        const Vec3 hinge = Vec3(200, -64, 0) + offset;
        const Plane planes[6] = {
            Plane(fwd, dot(fwd, hinge) + 8.0f), Plane(-fwd, -dot(fwd, hinge)),
            Plane(left, dot(left, hinge) + 128.0f), Plane(-left, -dot(left, hinge)),
            Plane(Vec3(0, 0, 1), 128.0f), Plane(Vec3(0, 0, -1), 0.0f),
        };
        CollisionBuilder rb;
        rb.add_convex(Span<const Plane>(planes, 6));
        const auto ref = reference_brushes(rb.data());
        REQUIRE(ref.size() == 1);
        const Vec3 start = Vec3(200, -64, 20) + Vec3{rng.range_f32(-200, 200), rng.range_f32(-200, 200), 0};
        const Vec3 end = Vec3(200, -64, 20) + Vec3{rng.range_f32(-200, 200), rng.range_f32(-200, 200), 0};
        const Vec3 mins(-16, -16, 0), maxs(16, 16, 72);
        const TraceResult tr = d.w.trace_model(d.door, start, end, mins, maxs, gbsp::kMaskPlayerSolid);
        if (tr.start_solid) continue;
        CHECK(penetration(ref[0], tr.end_pos, mins, maxs) <= 1e-3);
    }
}

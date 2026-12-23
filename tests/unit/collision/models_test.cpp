// Contents queries, and brush models as movers: offsets, rotation, disabled models, skip_model and trace_model.
#include <doctest.h>

#include <cmath>
#include <vector>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

// A floor and a door slab (model 1) across a corridor, hinged at (200, -64): x in [200, 208], y in [-64, 64].
struct DoorWorld {
    CollisionBuilder b;
    CollisionWorld w;
    u32 door = 0;
    DoorWorld() {
        b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));
        door = b.begin_model(Vec3(200, -64, 0));
        b.add_box(Vec3(200, -64, 0), Vec3(208, 64, 128));
        b.end_model();
        build(w, b);
    }
    TraceResult walk(i32 skip_model = -1) const {
        return w.trace(Vec3(0, 0, kEps), Vec3(400, 0, kEps), kPlayerMins, kPlayerMaxs, ~0u, skip_model);
    }
    TraceResult ray(Vec3 s, Vec3 e) const { return w.trace(s, e, kZero, kZero, gbsp::kMaskShot); }
};

}  // namespace

TEST_CASE("contents queries: nested volumes, inclusive boundaries and masks") {
    constexpr u32 kWater = gbsp::kContentsWater, kLava = gbsp::kContentsLava, kSolid = gbsp::kContentsSolid;
    CollisionBuilder b;
    b.add_box(Vec3(-256, -256, -16), Vec3(256, 256, 0));      // floor
    b.add_box(Vec3(0, -256, 0), Vec3(256, 256, 96), kWater);  // pool
    b.add_box(Vec3(100, -50, 0), Vec3(150, 50, 40), kLava);   // inside the pool
    b.add_yawed_box(Vec3(-150, 0, 50), Vec3(32, 32, 32), 45.0f, gbsp::kContentsTrigger);
    CollisionWorld w;
    build(w, b);
    CHECK(w.point_contents(Vec3(-50, 0, 50)) == 0u);
    CHECK(w.point_contents(Vec3(0, 0, -8)) == kSolid);
    CHECK(w.point_contents(Vec3(120, 0, 20)) == (kWater | kLava));
    CHECK(w.point_contents(Vec3(120, 0, 20), kLava) == kLava);
    CHECK(w.point_contents(Vec3(120, 0, 20), gbsp::kMaskShot) == 0u);
    CHECK(w.point_contents(Vec3(50, 0, 96)) == kWater);  // on the surface
    CHECK(w.point_contents(Vec3(50, 0, 96.01f)) == 0u);
    CHECK(w.point_contents(Vec3(50, 0, 0)) == (kWater | kSolid));

    CHECK(w.box_contents(Vec3(-66, -16, kEps), Vec3(-34, 16, 72)) == 0u);
    CHECK(w.box_contents(Vec3(-16, -16, kEps), Vec3(16, 16, 72)) == kWater);  // straddles the pool's edge
    CHECK(w.box_contents(Vec3(16, -16, 0), Vec3(48, 16, 72)) == (kWater | kSolid));
    CHECK(w.box_contents(Vec3(84, -16, 30), Vec3(116, 16, 102), kLava) == kLava);
    CHECK(w.box_contents(Vec3(116, 16, 102), Vec3(84, -16, 30)) == (kWater | kLava));  // inverted corners
    // Within the bounds of the diamond, beside its slanted face and across it.
    const f32 r = 32.0f * std::sqrt(2.0f);
    const Vec3 corner(-150 + r, r, 54);
    CHECK(w.box_contents(Vec3(-150 + r * 0.5f + 1, r * 0.5f + 1, 46), corner) == 0u);
    CHECK(w.box_contents(Vec3(-150 + r * 0.5f - 1, r * 0.5f - 1, 46), corner) == gbsp::kContentsTrigger);
}

TEST_CASE("models_touching_box reports trigger and zone models") {
    CollisionBuilder b;
    b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));
    const auto model = [&b](std::initializer_list<f32> xs, u32 contents) {
        const u32 m = b.begin_model();
        for (const f32 x : xs) b.add_box(Vec3(x, 0, 0), Vec3(x + 64, 64, 64), contents);
        b.end_model();
        return m;
    };
    const u32 trigger_a = model({0}, gbsp::kContentsTrigger);
    const u32 trigger_b = model({100, 200}, gbsp::kContentsTrigger);
    const u32 door = model({300}, gbsp::kContentsSolid);
    CollisionWorld w;
    build(w, b);
    const auto touching = [&w](f32 x0, f32 x1, u32 mask, f32 z = 0) {
        std::vector<u32> hits;
        const Bounds box(Vec3(x0, 10, z), Vec3(x1, 20, z + 40));
        const u32 touched = w.models_touching_box(box, mask, [&](u32 m) { hits.push_back(m); });
        CHECK(touched == hits.size());
        return hits;
    };
    using Models = std::vector<u32>;
    CHECK(touching(50, 110, gbsp::kContentsTrigger) == Models{trigger_a, trigger_b});
    CHECK(touching(170, 200, gbsp::kContentsTrigger) == Models{trigger_b});  // touching counts
    CHECK(touching(250, 310, ~0u, -8) == Models{trigger_b, door});           // never the world (model 0)
    CHECK(touching(250, 310, gbsp::kContentsSolid) == Models{door});
    CHECK(touching(110, 50, ~0u).empty());  // an empty box
    CHECK(touching(50, INFINITY, ~0u).empty());

    w.set_model_solid(trigger_a, false);
    CHECK(touching(10, 20, ~0u).empty());
    w.set_model_origin(door, Vec3(0, 0, 200));
    CHECK(touching(301, 302, ~0u).empty());
    CHECK(touching(301, 302, ~0u, 210) == Models{door});
    CHECK(w.box_contents(Vec3(301, 10, 210), Vec3(302, 20, 220)) == gbsp::kContentsSolid);
}

TEST_CASE("a closed door blocks, a translated one does not") {
    DoorWorld d;
    TraceResult tr = d.walk();
    REQUIRE(tr.hit());
    CHECK(tr.model == static_cast<i32>(d.door));
    CHECK(tr.brush == 1);
    CHECK(approx(tr.end_pos.x + 16.0f, 200.0f - kEps));
    CHECK(tr.plane_dist == -200.0f);

    d.w.set_model_origin(d.door, Vec3(0, 0, 120));  // a 72-tall player passes underneath
    CHECK(d.w.model_offset(d.door) == Vec3(0, 0, 120));
    CHECK(d.w.model_world_bounds(d.door) == Bounds(Vec3(200, -64, 120), Vec3(208, 64, 248)));
    CHECK_FALSE(d.walk().hit());
    d.w.set_model_origin(d.door, Vec3(-50, 0, 60));  // half open: the head hits it
    CHECK(approx(d.walk().end_pos.x + 16.0f, 150.0f - kEps));
    CHECK(d.walk().plane_dist == -150.0f);
    CHECK_FALSE(d.ray(Vec3(0, 0, 30), Vec3(400, 0, 30)).hit());
    tr = d.ray(Vec3(154, 0, 10), Vec3(154, 0, 100));  // up into the bottom face
    CHECK(approx(tr.normal, Vec3(0, 0, -1)));
    CHECK(approx(tr.plane_dist, -60.0f));
    CHECK(approx(tr.end_pos.z, 60.0f - kEps));

    // A player beside the door is inside it once it moves onto them.
    const Vec3 player(204, 100, kEps);
    for (const f32 y : {0.0f, 80.0f}) {
        d.w.set_model_origin(d.door, Vec3(0, y, 0));
        tr = d.w.trace_model(d.door, player, player, kPlayerMins, kPlayerMaxs, gbsp::kMaskPlayerSolid);
        CHECK(tr.start_solid == (y > 0.0f));
        CHECK(tr.all_solid == (y > 0.0f));
    }
}

TEST_CASE("disabled models, skip_model and trace_model") {
    DoorWorld d;
    const Vec3 in_door(204, 0, 50);
    CHECK_FALSE(d.walk(static_cast<i32>(d.door)).hit());
    CHECK_FALSE(d.w.trace(Vec3(0, 0, 50), Vec3(0, 0, -50), kZero, kZero, ~0u, 0).hit());  // skips the world
    CHECK(d.w.trace_model(0, Vec3(0, 0, 50), Vec3(0, 0, -50), kZero, kZero, ~0u).hit());
    d.w.set_model_solid(d.door, false);
    CHECK_FALSE(d.w.model_solid(d.door));
    CHECK_FALSE(d.walk().hit());
    CHECK(d.w.point_contents(in_door) == 0u);
    CHECK(d.w.trace_model(d.door, in_door, in_door, kZero, kZero, ~0u).all_solid);  // still sees it
    CHECK_FALSE(d.w.trace_model(d.door, in_door, in_door, kZero, kZero, gbsp::kContentsWater).start_solid);

    // Unknown models: a miss, and setters do nothing.
    for (const u32 unknown : {d.w.model_count(), ~0u}) {
        const TraceResult tr = d.w.trace_model(unknown, Vec3(0, 0, -8), Vec3(0, 0, 50), kZero, kZero, ~0u);
        CHECK_FALSE(tr.start_solid);
        CHECK(tr.model == -1);
        CHECK(tr.end_pos == Vec3(0, 0, 50));
        d.w.set_model_origin(unknown, Vec3(1, 2, 3));
        d.w.set_model_solid(unknown, false);
        CHECK(d.w.model_world_bounds(unknown).empty());
    }
}

TEST_CASE("rotating door: yaw about the model's origin") {
    DoorWorld d;
    // Swung 90 degrees and slid by +32 in y: x in [72, 200], y in [-32, -24].
    d.w.set_model_transform(d.door, Vec3(0, 32, 0), 90.0f);
    CHECK(approx(d.w.model_world_bounds(d.door).mins, Vec3(72, -32, 0), 0.01f));
    CHECK(approx(d.w.model_world_bounds(d.door).maxs, Vec3(200, -24, 128), 0.01f));
    TraceResult tr = d.ray(Vec3(150, 50, 64), Vec3(150, -200, 64));
    REQUIRE(tr.hit());
    CHECK(tr.model == static_cast<i32>(d.door));
    CHECK(approx(tr.normal, Vec3(0, 1, 0), 1e-5f));
    CHECK(approx(tr.plane_dist, -24.0f, 1e-3f));
    CHECK(approx(tr.end_pos.y, -24.0f + kEps, 1e-3f));
    // Box queries swap the extents: 16 wide in x, 4 deep in y, 2 units inside the slab's end and 2 units outside.
    CHECK(d.w.box_contents(Vec3(58, -30, 60), Vec3(74, -26, 68)) == gbsp::kContentsSolid);
    CHECK(d.w.box_contents(Vec3(54, -30, 60), Vec3(70, -26, 68)) == 0u);

    d.w.set_model_transform(d.door, Vec3(), 45.0f);
    const f32 c = std::sqrt(0.5f);
    const Vec3 n(-c, -c, 0), along(-c, c, 0);
    const Vec3 on_face = Vec3(200, -64, 64) + along * 64.0f;
    tr = d.ray(on_face + n * 100.0f, on_face - n * 100.0f);
    REQUIRE(tr.hit());
    CHECK(approx(tr.end_pos, on_face + n * kEps, 1e-3f));
    CHECK(approx(tr.normal, n));
    CHECK(d.w.point_contents(on_face - n * 4.0f) == gbsp::kContentsSolid);
    CHECK(d.w.point_contents(Vec3(204, 0, 64)) == 0u);  // the old place is empty
}

TEST_CASE("property: a rotated door never lets a box end inside it and contents queries never miss it") {
    DoorWorld d;
    Rng rng(4242);
    int overlaps = 0;
    for (int i = 0; i < 1000; ++i) {
        CAPTURE(i);
        const f32 yaw = rng.range_f32(-180.0f, 180.0f);
        const Vec3 offset{rng.range_f32(-20, 20), rng.range_f32(-20, 20), 0};
        d.w.set_model_transform(d.door, offset, yaw);
        // The door as a brush of its own: [0, 8] x [0, 128] x [0, 128] rotated around the hinge.
        const Vec3 hinge = Vec3(200, -64, 0) + offset;
        const Vec3 x = angles_forward(Angles(0, yaw, 0)), y = angles_forward(Angles(0, yaw + 90.0f, 0));
        const Plane planes[6] = {Plane(x, dot(x, hinge) + 8.0f),   Plane(-x, -dot(x, hinge)),
                                 Plane(y, dot(y, hinge) + 128.0f), Plane(-y, -dot(y, hinge)),
                                 Plane(Vec3(0, 0, 1), 128.0f),     Plane(Vec3(0, 0, -1), 0.0f)};
        CollisionBuilder reference;
        reference.add_convex(Span<const Plane>(planes, 6));
        const auto ref = reference_brushes(reference.data());
        const Vec3 start = Vec3(200, -64, 20) + random_point(rng, 200, 0, 1);
        const Vec3 end = Vec3(200, -64, 20) + random_point(rng, 200, 0, 1);
        const TraceResult tr = d.w.trace_model(d.door, start, end, kPlayerMins, kPlayerMaxs, ~0u);
        if (!tr.start_solid) CHECK(penetration(ref[0], tr.end_pos, kPlayerMins, kPlayerMaxs) <= 1e-3);
        const double depth = penetration(ref[0], start, kPlayerMins, kPlayerMaxs);
        const bool found = d.w.box_contents(start + kPlayerMins, start + kPlayerMaxs) != 0u;
        if (depth > 1e-3) CHECK(found);
        if (depth < -32.0) CHECK_FALSE(found);  // the query box grows to the bounds of its rotation
        overlaps += depth > 1e-3;
    }
    CHECK(overlaps > 20);
}

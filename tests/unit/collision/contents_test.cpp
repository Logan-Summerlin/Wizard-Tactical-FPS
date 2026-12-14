// point_contents / box_contents / models_touching_box: nested contents,
// masks, triggers and zones.
#include <doctest.h>

#include <vector>

#include "collision_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

// A closed room [-256, 256]^2 x [0, 256] (16-unit walls) with a water pool in
// one half, a lava pocket inside the water and a ladder volume on a wall.
struct RoomWorld {
    CollisionBuilder b;
    CollisionWorld w;
    RoomWorld() {
        b.add_box(Vec3(-272, -272, -16), Vec3(272, 272, 0));    // floor
        b.add_box(Vec3(-272, -272, 256), Vec3(272, 272, 272));  // ceiling
        b.add_box(Vec3(-272, -272, 0), Vec3(-256, 272, 256));   // walls
        b.add_box(Vec3(256, -272, 0), Vec3(272, 272, 256));
        b.add_box(Vec3(-256, -272, 0), Vec3(256, -256, 256));
        b.add_box(Vec3(-256, 256, 0), Vec3(256, 272, 256));
        b.add_box(Vec3(0, -256, 0), Vec3(256, 256, 96), gbsp::kContentsWater);            // pool
        b.add_box(Vec3(100, -50, 0), Vec3(150, 50, 40), gbsp::kContentsLava);              // inside the pool
        b.add_box(Vec3(-256, -32, 0), Vec3(-248, 32, 200), gbsp::kContentsLadder);         // ladder volume
        b.add_box(Vec3(-200, 100, 0), Vec3(-100, 200, 128), gbsp::kContentsBuyZone);
        REQUIRE(w.build(b.data()).ok());
    }
};

}  // namespace

TEST_CASE("point_contents with nested volumes") {
    RoomWorld r;
    const CollisionWorld& w = r.w;
    CHECK(w.point_contents(Vec3(-100, 0, 50)) == 0u);  // air
    CHECK(w.point_contents(Vec3(50, 0, 50)) == gbsp::kContentsWater);
    CHECK(w.point_contents(Vec3(120, 0, 20)) == (gbsp::kContentsWater | gbsp::kContentsLava));
    CHECK(w.point_contents(Vec3(120, 0, 60)) == gbsp::kContentsWater);
    CHECK(w.point_contents(Vec3(0, 0, -8)) == gbsp::kContentsSolid);
    CHECK(w.point_contents(Vec3(-252, 0, 100)) == gbsp::kContentsLadder);
    CHECK(w.point_contents(Vec3(-150, 150, 10)) == gbsp::kContentsBuyZone);
    // Boundaries are inclusive: the water surface counts as water.
    CHECK(w.point_contents(Vec3(50, 0, 96)) == gbsp::kContentsWater);
    CHECK(w.point_contents(Vec3(50, 0, 96.01f)) == 0u);
    // A point on the floor surface inside the pool: floor + water.
    CHECK(w.point_contents(Vec3(50, 0, 0)) == (gbsp::kContentsWater | gbsp::kContentsSolid));
    // Masks filter.
    CHECK(w.point_contents(Vec3(120, 0, 20), gbsp::kContentsLava) == gbsp::kContentsLava);
    CHECK(w.point_contents(Vec3(120, 0, 20), gbsp::kMaskShot) == 0u);
    CHECK(w.point_contents(Vec3(0, 0, -8), gbsp::kMaskLiquid) == 0u);
    // Outside the map.
    CHECK(w.point_contents(Vec3(5000, 0, 0)) == 0u);
}

TEST_CASE("water depth sampling (feet, waist, eyes)") {
    RoomWorld r;
    // Player standing in the pool at x = 50: feet+1, waist (36), eyes (64).
    const Vec3 origin(50, 0, kEps);
    int level = 0;
    if (r.w.point_contents(origin + Vec3(0, 0, 1), gbsp::kMaskLiquid)) level = 1;
    if (level && r.w.point_contents(origin + Vec3(0, 0, 36), gbsp::kMaskLiquid)) level = 2;
    if (level == 2 && r.w.point_contents(origin + Vec3(0, 0, 64), gbsp::kMaskLiquid)) level = 3;
    CHECK(level == 3);  // the pool is 96 deep
    level = 0;
    const Vec3 dry(-50, 0, kEps);
    if (r.w.point_contents(dry + Vec3(0, 0, 1), gbsp::kMaskLiquid)) level = 1;
    CHECK(level == 0);
}

TEST_CASE("box_contents ORs every overlapping brush") {
    RoomWorld r;
    const CollisionWorld& w = r.w;
    // Player hull resting on the floor in the air half: nothing.
    CHECK(w.box_contents(Vec3(-116, -16, kEps), Vec3(-84, 16, 72 + kEps)) == 0u);
    // Straddling the pool edge (x = 0).
    CHECK(w.box_contents(Vec3(-16, -16, kEps), Vec3(16, 16, 72)) == gbsp::kContentsWater);
    // Touching the floor (inclusive): floor + water.
    CHECK(w.box_contents(Vec3(16, -16, 0), Vec3(48, 16, 72)) == (gbsp::kContentsWater | gbsp::kContentsSolid));
    // Lava pocket reached by the hull's feet.
    CHECK(w.box_contents(Vec3(84, -16, 30), Vec3(116, 16, 102)) == (gbsp::kContentsWater | gbsp::kContentsLava));
    // Ladder detection box in front of the player.
    CHECK((w.box_contents(Vec3(-250, -8, 10), Vec3(-230, 8, 80)) & gbsp::kContentsLadder) != 0u);
    // Mask.
    CHECK(w.box_contents(Vec3(84, -16, 30), Vec3(116, 16, 102), gbsp::kContentsLava) == gbsp::kContentsLava);
    // Inverted corners are normalised.
    CHECK(w.box_contents(Vec3(116, 16, 102), Vec3(84, -16, 30)) == (gbsp::kContentsWater | gbsp::kContentsLava));
    // A box overlapping a yawed (diamond) brush's bounds but not the brush itself.
    CollisionBuilder b;
    b.add_yawed_box(Vec3(0, 0, 0), Vec3(32, 32, 32), 45.0f, gbsp::kContentsTrigger);
    CollisionWorld w2;
    REQUIRE(w2.build(b.data()).ok());
    const f32 r45 = 32.0f * std::sqrt(2.0f);
    CHECK(w2.box_contents(Vec3(r45 * 0.5f + 1.0f, r45 * 0.5f + 1.0f, -4), Vec3(r45, r45, 4)) == 0u);
    CHECK(w2.box_contents(Vec3(r45 * 0.5f - 1.0f, r45 * 0.5f - 1.0f, -4), Vec3(r45, r45, 4)) ==
          gbsp::kContentsTrigger);
}

TEST_CASE("models_touching_box reports trigger and zone models") {
    CollisionBuilder b;
    b.add_box(Vec3(-512, -512, -16), Vec3(512, 512, 0));
    const u32 trig_a = b.begin_model();
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64), gbsp::kContentsTrigger);
    b.end_model();
    const u32 trig_b = b.begin_model();
    b.add_box(Vec3(100, 0, 0), Vec3(164, 64, 64), gbsp::kContentsTrigger);
    b.add_box(Vec3(200, 0, 0), Vec3(264, 64, 64), gbsp::kContentsTrigger);  // two brushes, one model
    b.end_model();
    const u32 nexus = b.begin_model();
    b.add_box(Vec3(-200, -200, 0), Vec3(-100, -100, 128), gbsp::kContentsNexus);
    b.end_model();
    const u32 door = b.begin_model();
    b.add_box(Vec3(300, 0, 0), Vec3(308, 64, 128), gbsp::kContentsSolid);
    b.end_model();
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    REQUIRE(w.model_count() == 5);

    std::vector<u32> hits;
    auto collect = [&](u32 m) { hits.push_back(m); };

    hits.clear();
    CHECK(w.models_touching_box(Bounds(Vec3(50, 10, 0), Vec3(110, 20, 72)), gbsp::kContentsTrigger, collect) == 2);
    CHECK(hits == std::vector<u32>{trig_a, trig_b});

    hits.clear();
    // Touching counts (box max x == trigger min x).
    CHECK(w.models_touching_box(Bounds(Vec3(170, 10, 0), Vec3(200, 20, 72)), gbsp::kContentsTrigger, collect) == 1);
    CHECK(hits == std::vector<u32>{trig_b});

    hits.clear();
    // Mask selects zones; the world (model 0) is never reported.
    CHECK(w.models_touching_box(Bounds(Vec3(-150, -150, 0), Vec3(-140, -140, 10)), ~0u, collect) == 1);
    CHECK(hits == std::vector<u32>{nexus});
    hits.clear();
    CHECK(w.models_touching_box(Bounds(Vec3(-150, -150, 0), Vec3(-140, -140, 10)), gbsp::kContentsTrigger,
                                collect) == 0);

    // Disabled models are skipped; moved models are found at their new place.
    w.set_model_solid(trig_a, false);
    hits.clear();
    CHECK(w.models_touching_box(Bounds(Vec3(10, 10, 0), Vec3(20, 20, 10)), gbsp::kContentsTrigger, collect) == 0);
    w.set_model_solid(trig_a, true);
    w.set_model_origin(door, Vec3(0, 0, 200));
    hits.clear();
    CHECK(w.models_touching_box(Bounds(Vec3(301, 10, 210), Vec3(302, 20, 220)), gbsp::kContentsSolid, collect) == 1);
    CHECK(hits == std::vector<u32>{door});
    CHECK(w.box_contents(Vec3(301, 10, 10), Vec3(302, 20, 20)) == 0u);
    CHECK(w.box_contents(Vec3(301, 10, 210), Vec3(302, 20, 220)) == gbsp::kContentsSolid);

    // The plain function-pointer form.
    u32 count = 0;
    w.models_touching_box(
        Bounds(Vec3(50, 10, 0), Vec3(110, 20, 72)), gbsp::kContentsTrigger,
        [](u32, void* user) { ++*static_cast<u32*>(user); }, &count);
    CHECK(count == 2);
    // Empty bounds report nothing.
    CHECK(w.models_touching_box(Bounds(), ~0u, collect) == 0);
}

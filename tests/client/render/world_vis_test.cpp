// World visibility and batch building (engine/render/world_vis.h) on the
// synthetic three-room map of world_test_map.h: PVS + frustum + back-face
// culling give the expected face sets; batches group by (material, page),
// sorted, within the index buffer; sky / liquid lists; brush entities;
// dynamic light assignment, with and without a line-of-sight test.
#include <doctest.h>

#include <algorithm>
#include <bit>
#include <set>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/render/view.h"
#include "engine/render/world_vis.h"
#include "world_test_map.h"

using namespace grim;

namespace {

struct Fixture {
    world_test::MapData data;
    world_test::Rooms rooms;
    BspMap map;
    WorldVis vis;
    std::vector<u32> indices;

    Fixture() {
        rooms = world_test::build_rooms(data);
        REQUIRE(world_test::load(data, map));
        std::vector<u32> flags;
        for (const gbsp::Material& m : map.materials()) flags.push_back(m.flags);
        REQUIRE(static_cast<bool>(vis.init(map, Span<const u32>(flags.data(), flags.size()), MemTag::Temp)));
        indices.assign(vis.max_indices() + 16, 0xDEADBEEFu);
    }

    WorldVisInput input(Vec3 eye, f32 yaw, f32 pitch = 0.0f, f32 fov = 90.0f) {
        RenderView v;
        v.origin = eye;
        v.angles = Angles(pitch, yaw, 0.0f);
        v.fov_x_deg = fov;
        v.znear = 4.0f;
        v.zfar = 8192.0f;
        render_view_compute(&v, 1000, 1000, false);
        WorldVisInput in;
        in.eye = eye;
        in.frustum = v.frustum;
        return in;
    }

    u32 run(const WorldVisInput& in) { return vis.update(in, indices.data(), vis.max_indices()); }

    std::set<u32> visible() const {
        std::set<u32> s;
        for (u32 f : vis.visible_faces()) s.insert(f);
        return s;
    }

    // The opaque batch whose index range holds `face` (null: not drawn in one).
    const WorldBatch* batch_of(u32 face) const {
        const gbsp::Face& f = map.faces()[face];
        const u32* want = map.indices().data() + f.first_index;
        for (const WorldBatch& b : vis.opaque_batches()) {
            const u32* first = indices.data() + b.first_index;
            const u32* last = first + b.index_count;
            if (std::search(first, last, want, want + f.num_indices) != last) return &b;
        }
        return nullptr;
    }
};

// WorldVisInput::light_reaches for a wall along x = 0, between rooms A and B (a point on the
// plane is in the wall).
bool wall_between_a_and_b(Vec3 from, Vec3 to) { return from.x * to.x > 0.0f; }
// ... and for a light inside something solid: it does not even reach its own position.
bool reaches_nothing(Vec3, Vec3) { return false; }

// Something low stands on the floor and hides all of it but the strip y > 100; the air above is clear.
bool floor_hidden_but_a_strip(Vec3, Vec3 to) { return to.y > 100.0f || to.z > 32.0f; }

}  // namespace

TEST_CASE("world vis: face kinds, slots and static data") {
    Fixture fx;
    const auto& r = fx.rooms;
    CHECK(fx.vis.face_kind(r.a_floor_0) == WorldFaceKind::Opaque);
    CHECK(fx.vis.face_kind(r.a_grate) == WorldFaceKind::AlphaTest);
    CHECK(fx.vis.face_kind(r.b_sky) == WorldFaceKind::Sky);
    CHECK(fx.vis.face_kind(r.c_water_near) == WorldFaceKind::Liquid);
    CHECK(fx.vis.face_model(r.door_face) == 1);
    CHECK(fx.vis.face_model(r.a_floor_0) == 0);
    // Single water surfaces (no opposite twin) are drawn from both sides.
    CHECK(fx.vis.face_two_sided(r.c_water_near));
    CHECK_FALSE(fx.vis.face_two_sided(r.a_floor_0));
    // Slots are sorted: opaque before alpha-tested, then material, then page.
    for (u32 s = 1; s < fx.vis.slot_count(); ++s) {
        const u32 ka = fx.vis.slot_kind(s - 1) == WorldFaceKind::Opaque ? 0u : 1u;
        const u32 kb = fx.vis.slot_kind(s) == WorldFaceKind::Opaque ? 0u : 1u;
        CHECK((ka < kb || (ka == kb && (fx.vis.slot_material(s - 1) < fx.vis.slot_material(s) ||
                                        (fx.vis.slot_material(s - 1) == fx.vis.slot_material(s) &&
                                         fx.vis.slot_page(s - 1) < fx.vis.slot_page(s))))));
    }
    // Same (material, page) -> same slot.
    CHECK(fx.vis.face_slot(r.a_floor_0) == fx.vis.face_slot(r.b_floor));
    CHECK(fx.vis.face_slot(r.a_floor_0) != fx.vis.face_slot(r.a_floor_1));  // page 0 vs page 1
    CHECK(fx.vis.face_slot(r.b_sky) == kWorldNoSlot);
    // max_indices covers every drawable face (all 6 indices each).
    CHECK(fx.vis.max_indices() == 6u * static_cast<u32>(fx.map.faces().size()));
}

TEST_CASE("world vis: PVS + frustum culling give the expected faces") {
    Fixture fx;
    const auto& r = fx.rooms;

    SUBCASE("room A looking -X sees A and B, never C") {
        const u32 n = fx.run(fx.input(Vec3(450, 0, 64), 180.0f, 0.0f, 120.0f));
        const auto v = fx.visible();
        const auto& st = fx.vis.stats();
        CHECK(st.camera_cluster == 0);
        CHECK_FALSE(st.draw_all);
        CHECK(st.pvs_leafs == 2);  // A and B
        CHECK(v.count(r.a_floor_0));
        CHECK(v.count(r.b_floor));
        CHECK(v.count(r.b_sky));
        CHECK(v.count(r.a_ceiling));
        CHECK_FALSE(v.count(r.c_floor));  // not in A's PVS
        CHECK_FALSE(v.count(r.c_water_near));
        CHECK_FALSE(v.count(r.a_wall_east));  // behind the camera (frustum)
        CHECK_FALSE(v.count(r.a_wall_back));  // back-facing
        CHECK_FALSE(v.count(r.door_face));    // brush entity faces never come from leafs
        CHECK(n > 0);
        CHECK(n <= fx.vis.max_indices());
    }
    SUBCASE("room A looking +X sees the east wall but not its back side") {
        fx.run(fx.input(Vec3(100, 0, 64), 0.0f));
        const auto v = fx.visible();
        CHECK(v.count(r.a_wall_east));
        CHECK(v.count(r.a_grate));
        CHECK_FALSE(v.count(r.a_wall_back));
        CHECK_FALSE(v.count(r.b_floor));  // behind
    }
    SUBCASE("room C sees B and C, not A") {
        fx.run(fx.input(Vec3(-800, 0, 64), 0.0f, 0.0f, 120.0f));
        const auto v = fx.visible();
        CHECK(fx.vis.stats().camera_cluster == 2);
        CHECK(fx.vis.stats().camera_contents == gbsp::kContentsWater);
        CHECK(v.count(r.b_floor));
        CHECK_FALSE(v.count(r.a_floor_0));
        // A's east wall faces -X and is also listed by B's leaf: visible from C.
        CHECK(v.count(r.a_wall_east));
    }
    SUBCASE("a face listed by two leafs is collected once") {
        fx.run(fx.input(Vec3(-200, 0, 64), 0.0f, 0.0f, 120.0f));  // in B looking +X: A's east wall ahead
        u32 count = 0;
        for (u32 f : fx.vis.visible_faces()) count += f == r.a_wall_east ? 1u : 0u;
        CHECK(count == 1);
    }
    SUBCASE("camera in solid / outside or r_novis draws everything (frustum still applies)") {
        // Eye outside the world tree region is still inside a leaf here, so use novis.
        WorldVisInput in = fx.input(Vec3(450, 0, 64), 180.0f, 0.0f, 170.0f);
        in.novis = true;
        fx.run(in);
        CHECK(fx.vis.stats().draw_all);
        CHECK(fx.vis.stats().pvs_leafs == 3);
        CHECK(fx.visible().count(r.c_floor));
    }
    SUBCASE("r_lockpvs keeps the face set while the camera moves") {
        fx.run(fx.input(Vec3(450, 0, 64), 180.0f, 0.0f, 120.0f));
        const auto before = fx.visible();
        WorldVisInput in = fx.input(Vec3(-800, 0, 64), 0.0f);
        in.lock = true;
        fx.run(in);
        CHECK(fx.visible() == before);
    }
}

TEST_CASE("world vis: batches by (material, page), sorted, indices copied") {
    Fixture fx;
    const auto& r = fx.rooms;
    const u32 n = fx.run(fx.input(Vec3(256, -100, 200), 0.0f, 80.0f, 170.0f));  // look down at A's floor
    REQUIRE(n > 0);
    const auto opaque = fx.vis.opaque_batches();
    const auto alpha = fx.vis.alpha_batches();
    REQUIRE(!opaque.empty());
    // Sorted by slot, contiguous, non-overlapping, in [0, n).
    u32 expected_first = 0;
    for (u32 i = 0; i < opaque.size(); ++i) {
        if (i > 0) CHECK(opaque[i - 1].slot < opaque[i].slot);
        CHECK(opaque[i].first_index == expected_first);
        expected_first += opaque[i].index_count;
        CHECK(opaque[i].index_count % 3 == 0);
        CHECK(fx.vis.slot_kind(opaque[i].slot) == WorldFaceKind::Opaque);
        CHECK(opaque[i].material == fx.vis.slot_material(opaque[i].slot));
        CHECK(opaque[i].page == fx.vis.slot_page(opaque[i].slot));
    }
    for (const WorldBatch& b : alpha) {
        CHECK(b.first_index == expected_first);
        expected_first += b.index_count;
        CHECK(fx.vis.slot_kind(b.slot) == WorldFaceKind::AlphaTest);
    }
    CHECK(expected_first <= n);
    // Every batch's indices are exactly the indices of its slot's visible faces.
    const auto map_indices = fx.map.indices();
    for (const WorldBatch& b : opaque) {
        std::multiset<u32> want, got;
        for (u32 f : fx.vis.visible_faces()) {
            if (fx.vis.face_slot(f) != b.slot) continue;
            const gbsp::Face& face = fx.map.faces()[f];
            for (u32 k = 0; k < face.num_indices; ++k) want.insert(map_indices[face.first_index + k]);
        }
        for (u32 k = 0; k < b.index_count; ++k) got.insert(fx.indices[b.first_index + k]);
        CHECK(want == got);
    }
    // Floors of material gb_floor on pages 0 and 1 are two batches.
    u32 floor_batches = 0;
    for (const WorldBatch& b : opaque) floor_batches += b.material == r.mat_floor ? 1u : 0u;
    CHECK(floor_batches == 2);
    // Nothing written past the reported count.
    CHECK(fx.indices[fx.vis.max_indices()] == 0xDEADBEEFu);
}

TEST_CASE("world vis: the index buffer bound is never exceeded") {
    Fixture fx;
    WorldVisInput in = fx.input(Vec3(450, 0, 64), 180.0f, 0.0f, 170.0f);
    in.novis = true;
    for (u32 cap : {0u, 5u, 6u, 13u, 30u}) {
        CAPTURE(cap);
        std::fill(fx.indices.begin(), fx.indices.end(), 0xDEADBEEFu);
        const u32 n = fx.vis.update(in, fx.indices.data(), cap);
        CHECK(n <= cap);
        for (usize i = cap; i < fx.indices.size(); ++i) REQUIRE(fx.indices[i] == 0xDEADBEEFu);
        CHECK(fx.vis.stats().overflow > 0);
        for (const WorldBatch& b : fx.vis.opaque_batches()) CHECK(b.first_index + b.index_count <= cap);
    }
    // Null output: no crash, nothing drawn.
    CHECK(fx.vis.update(in, nullptr, 100) == 0);
}

TEST_CASE("world vis: sky and liquid lists") {
    Fixture fx;
    const auto& r = fx.rooms;
    // In room B looking -X toward C: B's sky ceiling and both water faces.
    WorldVisInput in = fx.input(Vec3(-100, 0, 128), 180.0f, 0.0f, 170.0f);
    const u32 n = fx.run(in);
    CHECK(fx.vis.sky_index_count() == 6);
    CHECK(fx.vis.sky_first_index() + fx.vis.sky_index_count() <= n);
    const auto liquids = fx.vis.liquids();
    REQUIRE(liquids.size() == 2);
    // Back to front: the far surface first.
    CHECK(liquids[0].face == r.c_water_far);
    CHECK(liquids[1].face == r.c_water_near);
    CHECK(liquids[0].dist2 >= liquids[1].dist2);
    for (const WorldLiquidDraw& l : liquids) {
        CHECK(l.index_count == 6);
        CHECK(l.first_index + l.index_count <= n);
    }
    // Two-sided liquids are kept when seen from below the surface.
    fx.run(fx.input(Vec3(-700, 0, 8), 180.0f, -30.0f, 170.0f));
    CHECK(fx.vis.liquids().size() >= 1);
}

TEST_CASE("world vis: brush entities") {
    Fixture fx;
    const auto& r = fx.rooms;
    // In room A looking +X at the door.
    fx.run(fx.input(Vec3(100, 0, 48), 0.0f));
    REQUIRE(fx.vis.models().size() == 1);
    CHECK(fx.vis.models()[0].model == 1);
    REQUIRE(fx.vis.models()[0].batch_count == 1);
    const WorldBatch& b = fx.vis.model_batches()[0];
    CHECK(b.index_count == 6);
    CHECK(fx.indices[b.first_index] == fx.map.indices()[fx.map.faces()[r.door_face].first_index]);

    // Hidden models are not drawn.
    fx.vis.set_model_visible(1, false);
    fx.run(fx.input(Vec3(100, 0, 48), 0.0f));
    CHECK(fx.vis.models().empty());
    fx.vis.set_model_visible(1, true);

    // Moved behind the camera: culled by the frustum.
    fx.vis.set_model_transform(1, Vec3(-250, 0, 0), 0.0f);
    fx.run(fx.input(Vec3(100, 0, 48), 0.0f));
    CHECK(fx.vis.models().empty());

    // Rotated 180 degrees about its origin (0,0,0 here): the door now faces +X
    // at x = -300 (room B) and its world bounds follow.
    fx.vis.set_model_transform(1, Vec3(), 180.0f);
    const Bounds wb = fx.vis.model_world_bounds(1);
    CHECK(wb.mins.x == doctest::Approx(-300.0f).epsilon(1e-4));
    CHECK(wb.maxs.x == doctest::Approx(-300.0f).epsilon(1e-4));
    const Vec3 p = transform_point(fx.vis.model_matrix(1), Vec3(300, 32, 0));
    CHECK(p.x == doctest::Approx(-300.0f));
    CHECK(p.y == doctest::Approx(-32.0f));
    // Seen from its +X side (room B, looking -X) its now +X facing face is drawn.
    fx.run(fx.input(Vec3(-100, 0, 48), 180.0f));
    CHECK(fx.vis.models().size() == 1);
    // From behind (x < -300, looking +X) it is back-facing: the model is skipped.
    fx.run(fx.input(Vec3(-450, 0, 48), 0.0f));
    CHECK(fx.vis.models().empty());
}

TEST_CASE("world vis: dynamic lights per batch") {
    Fixture fx;
    const auto& r = fx.rooms;
    DynamicLight lights[6];
    // Five lights just above A's floor at increasing distance, one under it.
    for (int i = 0; i < 5; ++i) {
        lights[i].origin = Vec3(64.0f + 32.0f * static_cast<f32>(i), -128, 16.0f + 24.0f * static_cast<f32>(i));
        lights[i].radius = 200.0f;
        lights[i].color = Vec3(1, 0.5f, 0.2f);
    }
    lights[5].origin = Vec3(128, -128, -16);  // below the floor: N.L <= 0 everywhere
    lights[5].radius = 200.0f;
    WorldVisInput in = fx.input(Vec3(256, -100, 200), 0.0f, 80.0f, 170.0f);
    in.lights = lights;
    in.light_count = 6;
    in.max_lights_per_batch = 2;
    fx.run(in);
    const WorldBatch* floor0 = nullptr;
    for (const WorldBatch& b : fx.vis.opaque_batches()) {
        if (b.slot == fx.vis.face_slot(r.a_floor_0)) floor0 = &b;
    }
    REQUIRE(floor0);
    // At most 2, and the two strongest (closest to the floor) are picked.
    CHECK(std::popcount(floor0->light_mask) == 2);
    CHECK((floor0->light_mask & 0x3u) == 0x3u);
    CHECK((floor0->light_mask & (1u << 5)) == 0);
    CHECK(fx.vis.stats().lights_world >= 2);

    // Lights in room C (cluster 2) cannot reach room A's leaf (C does not see
    // A); faces in B (visible from C) are lit. The (material, page) slots of
    // a_floor_1 and a_floor_wall_p1 only hold faces of room A.
    DynamicLight far;
    far.origin = Vec3(-520, 0, 64);
    far.radius = 4000.0f;
    far.color = Vec3(1, 1, 1);
    in = fx.input(Vec3(0, 0, 200), 0.0f, 89.0f, 170.0f);  // in B, looking down: A and B floors
    in.novis = true;
    in.lights = &far;
    in.light_count = 1;
    in.max_lights_per_batch = 4;
    fx.run(in);
    bool saw_a = false;
    for (const WorldBatch& b : fx.vis.opaque_batches()) {
        if (b.slot == fx.vis.face_slot(r.a_floor_1) || b.slot == fx.vis.face_slot(r.a_floor_wall_p1)) {
            CHECK(b.light_mask == 0);
            saw_a = true;
        }
    }
    CHECK(saw_a);
    // a_floor_0 shares b_floor's slot: the slot's unlit faces and its lit faces are two batches.
    const WorldBatch* lit = fx.batch_of(r.b_floor);
    const WorldBatch* unlit = fx.batch_of(r.a_floor_0);
    REQUIRE(lit);
    REQUIRE(unlit);
    CHECK(lit->light_mask == 1);
    CHECK(unlit->light_mask == 0);
    CHECK(lit->slot == unlit->slot);
    CHECK(fx.vis.stats().lit_faces >= 1);
    in = fx.input(Vec3(256, -100, 200), 0.0f, 80.0f, 170.0f);
    in.max_lights_per_batch = 4;

    // kDLightNoWorld lights are ignored; r_dlights_max 0 disables lights.
    lights[0].flags = kDLightNoWorld;
    in.lights = lights;
    in.light_count = 1;
    fx.run(in);
    for (const WorldBatch& b : fx.vis.opaque_batches()) CHECK(b.light_mask == 0);
    lights[0].flags = 0;
    in.max_lights_per_batch = 0;
    fx.run(in);
    for (const WorldBatch& b : fx.vis.opaque_batches()) CHECK(b.light_mask == 0);
}

// Regression: a wand's cast flash behind a wall lit the floor on the near side of the wall (the
// PVS only keeps light out of rooms that cannot see the light's room).
TEST_CASE("world vis: a dynamic light does not light faces behind a wall") {
    Fixture fx;
    const auto& r = fx.rooms;
    // In room B next to room A: the sphere reaches both floors, and A is in B's PVS.
    DynamicLight lights[2];
    lights[0].origin = Vec3(-40, -128, 64);
    lights[0].radius = 300.0f;
    lights[1] = lights[0];
    lights[1].origin.x = 40.0f;                                         // the same in room A
    WorldVisInput in = fx.input(Vec3(0, 0, 200), 0.0f, 89.0f, 170.0f);  // over the border, looking down
    in.novis = true;
    in.lights = lights;
    in.light_count = 1;
    const auto mask = [&](u32 face) {
        const WorldBatch* b = fx.batch_of(face);
        REQUIRE(b);
        return b->light_mask;
    };

    // No test: the light is on both floors (they share a slot: one lit batch).
    fx.run(in);
    CHECK(mask(r.b_floor) == 1);
    CHECK(mask(r.a_floor_0) == 1);
    CHECK(fx.batch_of(r.b_floor) == fx.batch_of(r.a_floor_0));

    // With a wall between the rooms: only the floor on the light's side.
    in.light_reaches = wall_between_a_and_b;
    fx.run(in);
    CHECK(mask(r.b_floor) == 1);
    CHECK(mask(r.a_floor_0) == 0);
    CHECK(mask(r.a_floor_wall_p1) == 0);
    CHECK(fx.vis.stats().lights_world == 1);

    // A light on each side: every face draws with the lights that reach it, no others.
    in.light_count = 2;
    fx.run(in);
    CHECK(mask(r.b_floor) == 1);
    CHECK(mask(r.a_floor_0) == 2);
    CHECK(mask(r.a_floor_wall_p1) == 2);
    CHECK(fx.vis.stats().lights_world == 2);

    // A light inside something solid lights by its sphere, as without the test.
    in.light_count = 1;
    in.light_reaches = reaches_nothing;
    fx.run(in);
    CHECK(mask(r.b_floor) == 1);
    CHECK(mask(r.a_floor_0) == 1);
}

// Regression (playtest 2026-12-17): with two sample points (the nearest and the centre) a floor
// face beside a crate stayed dark, because both points were at the crate's foot.
TEST_CASE("world vis: a dynamic light lights a face it reaches only at a corner") {
    Fixture fx;
    const auto& r = fx.rooms;
    DynamicLight light;
    light.origin = Vec3(-40, -128, 64);  // over room B's floor (x -512..0, y -256..256)
    light.radius = 300.0f;
    WorldVisInput in = fx.input(Vec3(0, 0, 200), 0.0f, 89.0f, 170.0f);
    in.novis = true;
    in.lights = &light;
    in.light_count = 1;
    in.light_reaches = floor_hidden_but_a_strip;
    fx.run(in);
    const WorldBatch* b = fx.batch_of(r.b_floor);
    REQUIRE(b);
    CHECK(b->light_mask == 1);  // the corners at y = 170 are in sight
    const WorldBatch* a = fx.batch_of(r.a_floor_0);
    REQUIRE(a);
    CHECK(a->light_mask == 0);  // y -256..0: no point of it is
}

TEST_CASE("world vis: shutdown and empty input") {
    Fixture fx;
    fx.vis.shutdown();
    CHECK_FALSE(fx.vis.initialized());
    WorldVisInput in;
    CHECK(fx.vis.update(in, fx.indices.data(), 10) == 0);
    fx.vis.set_model_transform(1, Vec3(1, 2, 3), 10.0f);  // ignored, no crash
    CHECK(fx.vis.model_matrix(5).m[0] == 1.0f);
}

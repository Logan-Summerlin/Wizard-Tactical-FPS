// World visibility and batch building (engine/render/world_vis.h) on the three-room map of world_test_map.h: a
// brute-force reference over random cameras, the index buffer bound, brush entities and dynamic light assignment.
#include "engine/render/world_vis.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/core/rng.h"
#include "engine/render/view.h"
#include "world_test_map.h"

using namespace grim;

namespace {

constexpr f32 kBackfaceEpsilon = 0.01f;  // world_vis.cpp: faces this close behind their plane stay
constexpr u32 kUntouched = 0xDEADBEEFu;

using Tri = std::array<u32, 3>;

Vec3 v3(const float* f) { return Vec3(f[0], f[1], f[2]); }

struct Fixture {
    world_test::Rooms rooms;
    BspMap map;
    WorldVis vis;
    std::vector<u32> indices;

    Fixture() {
        world_test::MapData data;
        rooms = world_test::build_rooms(data);
        REQUIRE(data.load(map));
        std::vector<u32> flags;
        for (const gbsp::Material& m : map.materials()) flags.push_back(m.flags);
        REQUIRE(vis.init(map, Span<const u32>(flags.data(), flags.size()), MemTag::Temp).ok());
        indices.assign(vis.max_indices() + 16, kUntouched);
    }

    static WorldVisInput input(Vec3 eye, f32 yaw, f32 pitch = 0.0f, f32 fov = 90.0f) {
        WorldVisInput in;
        in.eye = eye;
        in.frustum = Frustum::from_camera(eye, Angles(pitch, yaw, 0.0f), deg_to_rad(fov), 1.0f, 4.0f, 8192.0f);
        return in;
    }
    u32 run(const WorldVisInput& in) { return vis.update(in, indices.data(), vis.max_indices()); }

    // Triangles of the written index range [first, first + count), or of the map's face f; sorted.
    void add_tris(std::vector<Tri>* out, const u32* p, u32 count) const {
        REQUIRE(count % 3 == 0);
        for (u32 k = 0; k < count; k += 3) out->push_back({p[k], p[k + 1], p[k + 2]});
        std::sort(out->begin(), out->end());
    }
    template <typename Pred>
    std::vector<Tri> visible_tris(Pred want) const {
        std::vector<Tri> out;
        for (const u32 f : vis.visible_faces()) {
            const gbsp::Face& face = map.faces()[f];
            if (want(f)) add_tris(&out, map.indices().data() + face.first_index, face.num_indices);
        }
        return out;
    }
    std::vector<Tri> written_tris(u32 first, u32 count) const {
        std::vector<Tri> out;
        add_tris(&out, indices.data() + first, count);
        return out;
    }

    // The lights of the opaque batch that draws `face`.
    u32 lights_on(u32 face) const {
        const Tri want = {map.indices()[map.faces()[face].first_index],
                          map.indices()[map.faces()[face].first_index + 1],
                          map.indices()[map.faces()[face].first_index + 2]};
        for (const WorldBatch& b : vis.opaque_batches()) {
            const std::vector<Tri> tris = written_tris(b.first_index, b.index_count);
            if (std::binary_search(tris.begin(), tris.end(), want)) return b.light_mask;
        }
        FAIL("face not drawn");
        return ~0u;
    }
};

// The faces a camera should see, straight from the map: PVS, leaf bounds, back faces, face bounds.
std::set<u32> reference_faces(const Fixture& fx, const WorldVisInput& in) {
    const auto leafs = fx.map.leafs();
    const gbsp::Leaf& eye_leaf = leafs[static_cast<usize>(std::max(fx.map.leaf_for_point(in.eye), 0))];
    const bool draw_all = in.novis || eye_leaf.cluster < 0 || (eye_leaf.contents & gbsp::kContentsSolid) != 0;
    std::set<u32> out;
    for (const gbsp::Leaf& leaf : leafs) {
        if (!draw_all && (leaf.cluster < 0 || !fx.map.cluster_visible(eye_leaf.cluster, leaf.cluster))) continue;
        if (!in.frustum.test_bounds(Bounds(v3(leaf.mins), v3(leaf.maxs)))) continue;
        for (u32 k = 0; k < leaf.num_leaf_faces; ++k) {
            const u32 fi = fx.map.leaf_faces()[leaf.first_leaf_face + k];
            if (fi == fx.rooms.door) continue;  // a brush entity
            const gbsp::Face& f = fx.map.faces()[fi];
            const gbsp::Plane& p = fx.map.planes()[f.plane];
            const bool water = fi == fx.rooms.c_water_near || fi == fx.rooms.c_water_far;  // drawn from both sides
            if (!water && dot(v3(p.normal), in.eye) - p.dist < -kBackfaceEpsilon) continue;
            if (in.frustum.test_bounds(Bounds(v3(f.mins), v3(f.maxs)).expanded(1.0f))) out.insert(fi);
        }
    }
    return out;
}

// What the last update wrote: the ranges tile [0, count), each holds exactly the visible faces of its slot or kind.
void check_output(const Fixture& fx, u32 count) {
    const WorldVis& vis = fx.vis;
    u32 cursor = 0;
    u32 last_slot = 0;
    const auto check_batches = [&](Span<const WorldBatch> batches, WorldFaceKind kind) {
        for (const WorldBatch& b : batches) {
            CHECK(b.first_index == cursor);
            cursor += b.index_count;
            CHECK((b.slot >= last_slot && vis.slot_kind(b.slot) == kind));  // sorted; opaque slots come first
            last_slot = b.slot + 1;
            CHECK((b.material == vis.slot_material(b.slot) && b.page == vis.slot_page(b.slot)));
            CHECK(fx.written_tris(b.first_index, b.index_count) ==
                  fx.visible_tris([&](u32 f) { return vis.face_slot(f) == b.slot; }));
        }
    };
    check_batches(vis.opaque_batches(), WorldFaceKind::Opaque);
    check_batches(vis.alpha_batches(), WorldFaceKind::AlphaTest);
    if (vis.sky_index_count() > 0) {
        CHECK(vis.sky_first_index() == cursor);
        cursor += vis.sky_index_count();
    }
    CHECK(fx.written_tris(vis.sky_first_index(), vis.sky_index_count()) ==
          fx.visible_tris([&](u32 f) { return vis.face_kind(f) == WorldFaceKind::Sky; }));
    f32 last_dist2 = 1e30f;
    for (const WorldLiquidDraw& l : vis.liquids()) {
        CHECK((l.first_index == cursor && l.dist2 <= last_dist2));  // back to front
        cursor += l.index_count;
        last_dist2 = l.dist2;
        CHECK(fx.written_tris(l.first_index, l.index_count) == fx.visible_tris([&](u32 f) { return f == l.face; }));
    }
    for (const WorldBatch& b : vis.model_batches()) {
        CHECK(b.first_index == cursor);
        cursor += b.index_count;
    }
    CHECK(cursor == count);
}

}  // namespace

TEST_CASE("world vis: random cameras match a brute-force reference") {
    Fixture fx;
    Rng rng(20261214);
    std::set<u32> locked;
    std::set<i32> clusters;
    for (int frame = 0; frame < 3000; ++frame) {
        CAPTURE(frame);
        // Mostly inside the rooms, sometimes outside the tree region (braces: the draws happen left to right).
        const Vec3 eye{rng.range_f32(-1100.0f, 600.0f), rng.range_f32(-300.0f, 300.0f), rng.range_f32(-20.0f, 280.0f)};
        const Angles angles{rng.range_f32(-89.0f, 89.0f), rng.range_f32(-180.0f, 180.0f), 0.0f};
        const f32 fov = deg_to_rad(rng.range_f32(60.0f, 150.0f));
        WorldVisInput in;
        in.eye = eye;
        in.frustum = Frustum::from_camera(eye, angles, fov, rng.range_f32(1.0f, 2.0f), 4.0f, 8192.0f);
        in.novis = rng.next_below(10) == 0;
        in.lock = frame > 0 && rng.next_below(8) == 0;  // r_lockpvs keeps the face set while the camera moves

        const u32 count = fx.run(in);
        CHECK(fx.vis.stats().overflow == 0);
        const auto got = fx.vis.visible_faces();
        const std::set<u32> faces(got.begin(), got.end());
        CHECK(faces.size() == got.size());  // each face once, although a leaf of room B lists one of room A
        CHECK(faces == (in.lock ? locked : reference_faces(fx, in)));
        locked = faces;
        clusters.insert(fx.vis.stats().camera_cluster);
        check_output(fx, count);
    }
    CHECK(clusters.size() >= 3);
    for (usize k = fx.vis.max_indices(); k < fx.indices.size(); ++k) REQUIRE(fx.indices[k] == kUntouched);
}

TEST_CASE("world vis: the index buffer bound is never exceeded") {
    Fixture fx;
    WorldVisInput in = Fixture::input(Vec3(450, 0, 64), 180.0f, 0.0f, 170.0f);
    in.novis = true;
    for (const u32 cap : {0u, 5u, 6u, 13u, 30u}) {
        CAPTURE(cap);
        std::fill(fx.indices.begin(), fx.indices.end(), kUntouched);
        CHECK(fx.vis.update(in, fx.indices.data(), cap) <= cap);
        for (usize i = cap; i < fx.indices.size(); ++i) REQUIRE(fx.indices[i] == kUntouched);
        CHECK(fx.vis.stats().overflow > 0);
        for (const WorldBatch& b : fx.vis.opaque_batches()) CHECK(b.first_index + b.index_count <= cap);
    }
    CHECK(fx.vis.update(in, nullptr, 100) == 0);
    fx.vis.shutdown();
    CHECK_FALSE(fx.vis.initialized());
    CHECK(fx.vis.update(in, fx.indices.data(), 10) == 0);
    fx.vis.set_model_transform(1, Vec3(1, 2, 3), 10.0f);  // ignored
    CHECK(fx.vis.model_matrix(5).m[0] == 1.0f);
}

TEST_CASE("world vis: brush entities are placed, hidden and culled") {
    Fixture fx;
    const auto door_drawn = [&](Vec3 eye, f32 yaw) {
        fx.run(Fixture::input(eye, yaw));
        return fx.vis.models().size() == 1;
    };
    const Vec3 in_a(100, 0, 48);
    REQUIRE(door_drawn(in_a, 0.0f));
    CHECK((fx.vis.models()[0].model == 1 && fx.vis.models()[0].batch_count == 1));
    const WorldBatch& b = fx.vis.model_batches()[0];
    CHECK(b.index_count == 6);
    CHECK(fx.indices[b.first_index] == fx.map.indices()[fx.map.faces()[fx.rooms.door].first_index]);

    fx.vis.set_model_visible(1, false);
    CHECK_FALSE(door_drawn(in_a, 0.0f));
    fx.vis.set_model_visible(1, true);
    fx.vis.set_model_transform(1, Vec3(-250, 0, 0), 0.0f);  // behind the camera
    CHECK_FALSE(door_drawn(in_a, 0.0f));

    // Turned about the origin, the door faces +X at x = -300 and its world bounds follow.
    fx.vis.set_model_transform(1, Vec3(), 180.0f);
    CHECK(fx.vis.model_world_bounds(1).mins.x == doctest::Approx(-300.0f).epsilon(1e-4));
    CHECK(fx.vis.model_world_bounds(1).maxs.x == doctest::Approx(-300.0f).epsilon(1e-4));
    const Vec3 corner = transform_point(fx.vis.model_matrix(1), Vec3(300, 32, 0));
    CHECK(corner.y == doctest::Approx(-32.0f));
    CHECK(door_drawn(Vec3(-100, 0, 48), 180.0f));
    CHECK_FALSE(door_drawn(Vec3(-450, 0, 48), 0.0f));  // its back
}

TEST_CASE("world vis: dynamic lights per batch: strongest first, by facing, flags and PVS") {
    Fixture fx;
    const auto& r = fx.rooms;
    DynamicLight lights[6];
    for (int i = 0; i < 5; ++i) {  // above A's floor at increasing distance
        const f32 f = static_cast<f32>(i);
        lights[i].origin = Vec3(64.0f + 32.0f * f, -128.0f, 16.0f + 24.0f * f);
        lights[i].radius = 200.0f;
    }
    lights[5].origin = Vec3(128, -128, -16);  // under it
    lights[5].radius = 200.0f;
    WorldVisInput in = Fixture::input(Vec3(256, -100, 200), 0.0f, 80.0f, 170.0f);
    in.lights = lights;
    in.light_count = 6;
    in.max_lights_per_batch = 2;
    fx.run(in);
    CHECK(fx.lights_on(r.a_floor_0) == 0x3);
    CHECK(fx.vis.stats().lights_world >= 2);
    in.max_lights_per_batch = 0;
    fx.run(in);
    CHECK(fx.lights_on(r.a_floor_0) == 0);
    in.max_lights_per_batch = 4;
    in.light_count = 1;
    lights[0].flags = kDLightNoWorld;
    fx.run(in);
    CHECK(fx.lights_on(r.a_floor_0) == 0);

    // A light in room C, whose leaf does not see A: B's floor is lit, A's floors (one shares B's slot) are not.
    DynamicLight far;
    far.origin = Vec3(-520, 0, 64);
    far.radius = 4000.0f;
    in = Fixture::input(Vec3(0, 0, 200), 0.0f, 89.0f, 170.0f);
    in.novis = true;
    in.lights = &far;
    in.light_count = 1;
    in.max_lights_per_batch = 4;
    fx.run(in);
    CHECK(fx.vis.face_slot(r.b_floor) == fx.vis.face_slot(r.a_floor_0));
    CHECK(fx.lights_on(r.b_floor) == 1);
    for (const u32 f : {r.a_floor_0, r.a_floor_1, r.a_floor_wall_p1}) CHECK(fx.lights_on(f) == 0);
}

// The sphere of a light reaches through walls; light_reaches keeps it on its own side.
TEST_CASE("world vis: a dynamic light lights only the faces it reaches") {
    Fixture fx;
    const auto& r = fx.rooms;
    DynamicLight lights[2];
    lights[0].origin = Vec3(-40, -128, 64);  // room B, next to room A
    lights[1].origin = Vec3(40, -128, 64);
    lights[0].radius = lights[1].radius = 300.0f;
    WorldVisInput in = Fixture::input(Vec3(0, 0, 200), 0.0f, 89.0f, 170.0f);  // over the border, looking down
    in.novis = true;
    in.lights = lights;

    const auto check = [&](u32 count, bool (*reaches)(Vec3, Vec3), u32 b_floor, u32 a_floor) {
        in.light_count = count;
        in.light_reaches = reaches;
        ++in.reach_serial;
        fx.run(in);
        CHECK(fx.lights_on(r.b_floor) == b_floor);
        CHECK(fx.lights_on(r.a_floor_0) == a_floor);
    };
    check(1, nullptr, 1, 1);
    const auto wall = [](Vec3 from, Vec3 to) { return from.x * to.x > 0.0f; };  // along x = 0
    check(1, wall, 1, 0);
    check(2, wall, 1, 2);
    // A light inside something solid (it does not even reach its own position) lights by its sphere.
    check(1, [](Vec3, Vec3) { return false; }, 1, 1);
    // Something low hides the floor but the strip y > 100: B's floor is lit through its far corners, although its
    // nearest point and centre are hidden; no point of A's (y -256..0) is in sight.
    check(1, [](Vec3, Vec3 to) { return to.y > 100.0f || to.z > 32.0f; }, 1, 0);
}

TEST_CASE("light reach cache: remembers while nothing moves, and never answers for another place") {
    constexpr u32 kFaces = 40;
    LightReachCache cache;
    cache.init(kFaces, MemTag::Temp);
    Rng rng(5);
    f32 door = 0.0f;
    u64 serial = 0;
    u32 tests = 0, asked = 0, wrong = 0;
    DynamicLight lights[4];
    u32 count = 4;
    const auto direct = [&](const DynamicLight& l, u32 face) {
        return std::fmod(std::fabs(l.origin.x * 7.0f + l.radius + door + static_cast<f32>(face) * 3.0f), 5.0f) < 2.5f;
    };
    for (u32 frame = 0; frame < 2000; ++frame) {
        for (DynamicLight& l : lights) {
            if (rng.range_f32(0.0f, 1.0f) < 0.05f) l.origin.x = std::floor(rng.range_f32(-100.0f, 100.0f));
            if (rng.range_f32(0.0f, 1.0f) < 0.05f) l.radius = std::floor(rng.range_f32(50.0f, 60.0f));
        }
        if (rng.range_f32(0.0f, 1.0f) < 0.1f) std::swap(lights[0], lights[2]);  // the same lights in another order
        if (rng.range_f32(0.0f, 1.0f) < 0.05f) count = 1 + frame % 4;           // some end, their slots are reused
        if (rng.range_f32(0.0f, 1.0f) < 0.02f) {
            door += 1.0f;
            ++serial;
        }
        cache.begin_frame(lights, count, serial);
        for (u32 i = 0; i < count; ++i) {
            for (u32 f = frame % 3; f < kFaces; f += 3) {
                ++asked;
                const bool answer = cache.reaches(i, f, [&] {
                    ++tests;
                    return direct(lights[i], f);
                });
                wrong += answer != direct(lights[i], f) ? 1u : 0u;
            }
        }
    }
    CHECK(wrong == 0);
    CHECK(tests < asked / 2);
}

// The navmesh bake (tools/grimc/navmesh_bake) and engine/nav's NavMesh on small programmatic maps: paths around walls,
// islands no spawn reaches, blocker classes, determinism, and malformed lumps refused before Detour.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/nav/nav_mesh.h"
#include "tools/grimc/navmesh_bake.h"

namespace {

using grim::Bounds;
using grim::f32;
using grim::NavMesh;
using grim::u32;
using grim::u8;
using grim::Vec3;

constexpr const char* kSpawn = R"({ "classname" "worldspawn" }
{ "classname" "info_player_start" "origin" "-400 -400 40" }
)";
const Bounds kPillar(Vec3(-300, 100, 0), Vec3(-172, 228, 128));
const Bounds kBlock(Vec3(200, -400, 0), Vec3(456, -144, 160));  // too tall to climb: no spawn reaches its top
const Vec3 kStart(-300, -300, 10), kGoal(300, 0, 10);           // on both sides of the wall

grim::Span<const u8> span(const std::vector<u8>& v) { return {v.data(), v.size()}; }

struct Baked {
    std::vector<u8> file;
    grimc::NavBakeResult result;
};

// Bakes a 1024 x 1024 room with the pillar, the block and a wall across x = 0 that leaves a gap at its +y end;
// `gap_model`: the classname of a brush entity across the gap.
Baked bake(const char* gap_model = nullptr, bool with_spawns = true) {
    grim::CollisionBuilder col;
    col.add_box(Vec3(-544, -544, -32), Vec3(544, 544, 0));
    col.add_box(Vec3(-544, -544, 256), Vec3(544, 544, 288));
    col.add_box(Vec3(-544, -544, 0), Vec3(-512, 544, 256));
    col.add_box(Vec3(512, -544, 0), Vec3(544, 544, 256));
    col.add_box(Vec3(-512, -544, 0), Vec3(512, -512, 256));
    col.add_box(Vec3(-512, 512, 0), Vec3(512, 544, 256));
    col.add_box(Vec3(-16, -512, 0), Vec3(16, 256, 256));
    col.add_box(kPillar.mins, kPillar.maxs);
    col.add_box(kBlock.mins, kBlock.maxs);
    std::string entities = kSpawn;
    if (gap_model) {
        col.begin_model();
        col.add_box(Vec3(-16, 256, 0), Vec3(16, 512, 256));
        col.end_model();
        entities += std::string("{ \"classname\" \"") + gap_model + "\" \"model\" \"*1\" }\n";
    }
    grim::GbspWriter w;
    w.set_source("navroom", 1);
    w.set_entities(entities);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    grim::Array<u8> out(grim::MemTag::Tools);
    REQUIRE(w.write(out).ok());
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(out.data(), out.size()), grim::MemTag::Tools).ok());
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    if (with_spawns) o.spawn_classes = {"info_player_start"};
    o.blocker_classes = {"func_wall"};
    Baked b;
    b.result = grimc::bake_navmesh(map, o);
    REQUIRE(!b.result.lump.empty());
    b.file = grimc::gbsp_with_lump(std::vector<u8>(out.begin(), out.end()), grim::gbsp::kLumpNavMesh, b.result.lump);
    return b;
}

void load(const std::vector<u8>& lump, NavMesh& nav) {
    const grim::Status st = nav.load(span(lump));
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    REQUIRE(nav.loaded());
}

}  // namespace

TEST_CASE("navmesh: the bake covers the floor and paths go around walls") {
    const Baked b = bake();
    NavMesh nav;
    load(b.result.lump, nav);
    CHECK(nav.poly_count() == b.result.polys);
    CHECK(nav.header().agent_radius == 16.0f);
    CHECK(nav.header().agent_height == 72.0f);
    CHECK(b.result.spawns == 1);
    CHECK(b.result.spawns_off_mesh == 0);

    Vec3 on;
    REQUIRE(nav.find_nearest(Vec3(-300, -300, 30), &on));
    CHECK(std::fabs(on.z) < 4.0f);
    REQUIRE(nav.find_nearest(kPillar.center(), &on));  // the closest point is outside the pillar
    CHECK((on.x < -300.0f + 1.0f || on.x > -172.0f - 1.0f || on.y < 100.0f + 1.0f || on.y > 228.0f - 1.0f));

    Vec3 corners[32];
    const grim::NavPath p = nav.find_path(kStart, kGoal, corners);
    REQUIRE(p.count >= 3);
    CHECK_FALSE(p.partial);
    bool through_gap = false;
    for (u32 i = 0; i < p.count; ++i) through_gap = through_gap || corners[i].y > 256.0f;
    CHECK(through_gap);
    CHECK(p.length > 700.0f);
    CHECK(nav.path_length(kStart, kGoal) == doctest::Approx(p.length));

    f32 fraction = 0.0f;
    CHECK_FALSE(nav.raycast(kStart, Vec3(300, -300, 10), &fraction));  // the wall
    CHECK(fraction < 0.6f);
    CHECK(nav.raycast(Vec3(-400, -400, 10), Vec3(-400, 0, 10)));
    // Far beyond any map, where Detour's int tile coordinate of the point would overflow, queries find nothing.
    CHECK_FALSE(nav.find_nearest(Vec3(3.0e9f, 0, 0), &on));
    CHECK(nav.find_path(kStart, Vec3(0, -1.0e20f, 10), corners).count == 0);
    CHECK_FALSE(nav.raycast(Vec3(1.0e30f, 0, 0), kStart, &fraction));
    CHECK(fraction == 0.0f);
}

TEST_CASE("navmesh: polygons cover the open floor, and only those a spawn point reaches are used") {
    const Baked b = bake();
    NavMesh nav;
    load(b.result.lump, nav);
    Bounds floor;
    u32 usable = 0;
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        const Vec3 c = nav.poly_center(i);
        const Bounds pb = nav.poly_bounds(i);
        CHECK((c.x >= pb.mins.x && c.x <= pb.maxs.x && c.y >= pb.mins.y && c.y <= pb.maxs.y));
        // Recast rasterises surfaces, not volumes: the floor below a tall brush must not stay walkable.
        for (const Bounds& s : {kPillar, kBlock}) {
            CHECK_FALSE((c.x > s.mins.x && c.x < s.maxs.x && c.y > s.mins.y && c.y < s.maxs.y && c.z < s.maxs.z - 1));
        }
        if (!nav.poly_usable(i)) continue;
        ++usable;
        CHECK(c.z < 100.0f);  // not the top of the block
        floor.add_bounds(pb);
    }
    CHECK(usable == b.result.reachable_polys);
    CHECK(usable < b.result.polys);
    CHECK(nav.reachable_poly_count(Vec3(-400, -400, 40)) == usable);
    // The room less the agent's radius (16) on each side, to the voxel size.
    CHECK(floor.size().x == doctest::Approx(1024.0f - 32.0f).epsilon(0.02));
    CHECK(floor.size().y == doctest::Approx(1024.0f - 32.0f).epsilon(0.02));
    CHECK_FALSE(nav.poly_usable(nav.poly_count()));  // out of range
    CHECK(nav.poly_bounds(nav.poly_count()).empty());
    Vec3 on;
    CHECK_FALSE(nav.find_nearest(Vec3(328, -272, 170), Vec3(32, 32, 32), &on));  // the top of the block
    const Baked all = bake(nullptr, false);  // without spawn classes every polygon counts as reachable
    CHECK(all.result.reachable_polys == all.result.polys);
}

TEST_CASE("navmesh: brush entities of blocker classes are walls, others are passable") {
    NavMesh closed, open;
    load(bake("func_wall").result.lump, closed);
    load(bake("func_door").result.lump, open);
    CHECK(closed.path_length(kStart, kGoal) < 0.0f);
    Vec3 corners[32];
    const grim::NavPath p = closed.find_path(kStart, kGoal, corners);
    CHECK((p.count == 0 || p.partial));
    CHECK(open.path_length(kStart, kGoal) > 0.0f);
}

TEST_CASE("navmesh: the bake is deterministic and the lump survives the file round trip") {
    const Baked a = bake();
    CHECK((a.file == bake().file));
    grim::BspMap map;
    REQUIRE(map.load(span(a.file), grim::MemTag::Tools).ok());
    const grim::Span<const u8> lump = map.lump_bytes(grim::gbsp::kLumpNavMesh);
    CHECK((std::vector<u8>(lump.begin(), lump.end()) == a.result.lump));
    CHECK(map.entities_text() == std::string_view(kSpawn));
}

TEST_CASE("navmesh: malformed lumps are refused before Detour reads them") {
    const std::vector<u8> good = bake().result.lump;
    NavMesh none;
    CHECK(none.load({}).ok());  // a map without a navmesh
    CHECK_FALSE(none.loaded());

    // The lump: NavMeshHeader, then the tile: dtMeshHeader (100 bytes: magic, version, x, y, layer, user id, counts, ...,
    // bmin at 72, bmax at 84, the quantization factor at 96), vertices, polygons, links, detail meshes, ...
    const size_t tile = sizeof(grim::gbsp::NavMeshHeader);
    int counts[16];
    std::memcpy(counts, good.data() + tile, sizeof(counts));
    const auto count = [&](int i) { return static_cast<size_t>(counts[i]); };
    const size_t polys = tile + 100 + 12 * count(7);
    const size_t detail_tris = polys + 32 * count(6) + 12 * (count(8) + count(9) + count(10));
    REQUIRE(detail_tris + 4 * count(11) <= good.size());

    const auto refusal = [](const std::vector<u8>& bytes) {
        NavMesh m;
        const grim::Status st = m.load(span(bytes));
        CHECK_FALSE(st.ok());
        CHECK_FALSE(m.loaded());
        return st ? std::string() : std::string(st.error().message);
    };
    const auto patched = [&](size_t at, auto value) {
        std::vector<u8> bytes = good;
        std::memcpy(bytes.data() + at, &value, sizeof(value));
        return bytes;
    };
    refusal(std::vector<u8>(good.begin(), good.begin() + 40));  // truncated header
    refusal(std::vector<u8>(good.begin(), good.end() - 4));     // truncated tile
    refusal(patched(0, u32{0}));                                // magic
    refusal(patched(12, u32{1}));                               // polygon count
    refusal(patched(polys + 4, grim::u16{0xFFFE}));             // the first polygon's first vertex
    // Detail triangles without edge flags make Detour's closest point on a polygon read through a null pointer.
    std::vector<u8> bad = good;
    for (size_t t = 0; t < count(11); ++t) bad[detail_tris + 4 * t + 3] = 0;
    refusal(bad);
    // A sliver tile, where the tile coordinate of a query overflows an int.
    f32 bmin_x = 0.0f;
    std::memcpy(&bmin_x, good.data() + tile + 72, sizeof(bmin_x));
    CHECK(refusal(patched(tile + 84, bmin_x + 0.5f)).find("narrower than one unit") != std::string::npos);
    CHECK(refusal(patched(tile + 96, 1.0e5f)).find("BV quantization") != std::string::npos);
}

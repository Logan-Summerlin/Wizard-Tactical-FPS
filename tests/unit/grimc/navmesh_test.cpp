// The navmesh bake (tools/grimc/navmesh_bake) and engine/nav's NavMesh on
// small programmatic maps: paths around walls, islands no spawn reaches,
// blocker classes, determinism, and malformed lumps refused before Detour.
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

using grim::f32;
using grim::u32;
using grim::u8;
using grim::Vec3;

constexpr const char* kSpawn = R"({ "classname" "worldspawn" }
{ "classname" "info_player_start" "origin" "-400 -400 40" }
)";

// A 1024 x 1024 room; a wall across x = 0 from y = -512 to y = 256 (a gap at
// the +y end); a 128-unit pillar; a 256-unit block whose top no spawn
// reaches; optionally a brush model "*1" (`model_class`) across the gap.
std::vector<u8> build_room(const std::string& entities, bool gap_blocker) {
    grim::CollisionBuilder col;
    col.add_box(Vec3(-544, -544, -32), Vec3(544, 544, 0));
    col.add_box(Vec3(-544, -544, 256), Vec3(544, 544, 288));
    col.add_box(Vec3(-544, -544, 0), Vec3(-512, 544, 256));
    col.add_box(Vec3(512, -544, 0), Vec3(544, 544, 256));
    col.add_box(Vec3(-512, -544, 0), Vec3(512, -512, 256));
    col.add_box(Vec3(-512, 512, 0), Vec3(512, 544, 256));
    col.add_box(Vec3(-16, -512, 0), Vec3(16, 256, 256));    // the wall
    col.add_box(Vec3(-300, 100, 0), Vec3(-172, 228, 128));  // pillar
    col.add_box(Vec3(200, -400, 0), Vec3(456, -144, 160));  // block: too tall to climb, top unreachable
    if (gap_blocker) {
        col.begin_model();
        col.add_box(Vec3(-16, 256, 0), Vec3(16, 512, 256));
        col.end_model();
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
    return std::vector<u8>(out.data(), out.data() + out.size());
}

grimc::NavBakeOptions options() {
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    o.spawn_classes = {"info_player_start"};
    o.blocker_classes = {"func_wall"};
    return o;
}

struct Baked {
    std::vector<u8> file;
    grimc::NavBakeResult result;
};

Baked bake(const std::string& entities, bool gap_blocker, const grimc::NavBakeOptions& o = options()) {
    Baked b;
    b.file = build_room(entities, gap_blocker);
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(b.file.data(), b.file.size()), grim::MemTag::Tools).ok());
    b.result = grimc::bake_navmesh(map, o);
    REQUIRE(!b.result.lump.empty());
    b.file = grimc::gbsp_with_lump(b.file, grim::gbsp::kLumpNavMesh, b.result.lump);
    return b;
}

void load(const std::vector<u8>& lump, grim::NavMesh& nav) {
    const grim::Status st = nav.load(grim::Span<const u8>(lump.data(), lump.size()));
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    REQUIRE(nav.loaded());
}

}  // namespace

TEST_CASE("navmesh: the bake covers the floor and paths go around walls") {
    const Baked b = bake(kSpawn, false);
    grim::NavMesh nav;
    load(b.result.lump, nav);
    CHECK(nav.poly_count() == b.result.polys);
    CHECK(nav.header().agent_radius == 16.0f);
    CHECK(nav.header().agent_height == 72.0f);
    CHECK(b.result.spawns == 1);
    CHECK(b.result.spawns_off_mesh == 0);

    Vec3 on;
    REQUIRE(nav.find_nearest(Vec3(-300, -300, 30), &on));
    CHECK(std::fabs(on.z) < 4.0f);
    // Inside the pillar: the closest point is outside it, kept a radius away.
    REQUIRE(nav.find_nearest(Vec3(-236, 164, 30), &on));
    CHECK((on.x < -300.0f + 1.0f || on.x > -172.0f - 1.0f || on.y < 100.0f + 1.0f || on.y > 228.0f - 1.0f));

    // Across the wall: the path goes through the gap at +y.
    Vec3 corners[32];
    const grim::NavPath p = nav.find_path(Vec3(-300, -300, 10), Vec3(300, 0, 10), corners);
    REQUIRE(p.count >= 3);
    CHECK_FALSE(p.partial);
    bool through_gap = false;
    for (u32 i = 0; i < p.count; ++i) through_gap = through_gap || corners[i].y > 256.0f;
    CHECK(through_gap);
    CHECK(p.length > 600.0f + 100.0f);
    CHECK(nav.path_length(Vec3(-300, -300, 10), Vec3(300, 0, 10)) == doctest::Approx(p.length));

    // Straight walks: blocked by the wall, clear in the open.
    f32 fraction = 0.0f;
    CHECK_FALSE(nav.raycast(Vec3(-300, -300, 10), Vec3(300, -300, 10), &fraction));
    CHECK(fraction < 0.6f);
    CHECK(nav.raycast(Vec3(-400, -400, 10), Vec3(-400, 0, 10)));

    // Far beyond any map, queries find nothing (fuzz regression: Detour's
    // int tile coordinate of the point overflowed).
    CHECK_FALSE(nav.find_nearest(Vec3(3.0e9f, 0, 0), &on));
    CHECK(nav.find_path(Vec3(-300, -300, 10), Vec3(0, -1.0e20f, 10), corners).count == 0);
    CHECK_FALSE(nav.raycast(Vec3(1.0e30f, 0, 0), Vec3(-400, 0, 10), &fraction));
    CHECK(fraction == 0.0f);
}

TEST_CASE("navmesh: polygons no spawn point reaches are left out of queries") {
    const Baked b = bake(kSpawn, false);
    grim::NavMesh nav;
    load(b.result.lump, nav);
    CHECK(b.result.reachable_polys < b.result.polys);  // the block's top, the roof
    CHECK(nav.reachable_poly_count(Vec3(-400, -400, 40)) == b.result.reachable_polys);
    Vec3 on;
    CHECK_FALSE(nav.find_nearest(Vec3(328, -272, 170), grim::Vec3(32, 32, 32), &on));  // the block's top
    // Without spawn classes every polygon is reachable.
    grimc::NavBakeOptions o = options();
    o.spawn_classes.clear();
    const Baked all = bake(kSpawn, false, o);
    CHECK(all.result.reachable_polys == all.result.polys);
}

TEST_CASE("navmesh: no polygon lies inside a solid brush") {
    // Regression: Recast rasterises surfaces, not volumes, so the floor under the pillar and the
    // block (both taller than the agent) stayed walkable, an island inside the brush.
    const Baked b = bake(kSpawn, false);
    grim::NavMesh nav;
    load(b.result.lump, nav);
    struct Box {
        Vec3 mins, maxs;
    };
    const Box solids[] = {{Vec3(-300, 100, 0), Vec3(-172, 228, 128)}, {Vec3(200, -400, 0), Vec3(456, -144, 160)}};
    u32 inside = 0;
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        const Vec3 c = nav.poly_center(i);
        for (const Box& s : solids) {
            inside += (c.x > s.mins.x && c.x < s.maxs.x && c.y > s.mins.y && c.y < s.maxs.y && c.z < s.maxs.z - 1.0f)
                          ? 1u
                          : 0u;
        }
    }
    CHECK(inside == 0);
}

TEST_CASE("navmesh: poly_usable is false exactly for the polygons no spawn point reaches") {
    const Baked b = bake(kSpawn, false);
    grim::NavMesh nav;
    load(b.result.lump, nav);
    u32 usable = 0;
    bool block_top_usable = false;
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        if (!nav.poly_usable(i)) continue;
        ++usable;
        const Vec3 c = nav.poly_center(i);
        block_top_usable = block_top_usable || c.z > 100.0f;
    }
    CHECK(usable == b.result.reachable_polys);
    CHECK_FALSE(block_top_usable);
    CHECK_FALSE(nav.poly_usable(nav.poly_count()));  // out of range
}

TEST_CASE("navmesh: polygon bounds hold their centres and cover the room's floor") {
    const Baked b = bake(kSpawn, false);
    grim::NavMesh nav;
    load(b.result.lump, nav);
    grim::Bounds floor;
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        const grim::Bounds pb = nav.poly_bounds(i);
        REQUIRE_FALSE(pb.empty());
        const Vec3 c = nav.poly_center(i);
        CHECK((c.x >= pb.mins.x && c.x <= pb.maxs.x && c.y >= pb.mins.y && c.y <= pb.maxs.y));
        if (nav.poly_usable(i)) floor.add_bounds(pb);
    }
    // The 1024-unit room less the agent's radius (16) on each side, to the voxel size.
    CHECK(floor.size().x == doctest::Approx(1024.0f - 32.0f).epsilon(0.02));
    CHECK(floor.size().y == doctest::Approx(1024.0f - 32.0f).epsilon(0.02));
    CHECK(nav.poly_bounds(nav.poly_count()).empty());  // out of range
}

TEST_CASE("navmesh: brush entities of blocker classes are walls, others are passable") {
    const std::string wall = std::string(kSpawn) + R"({ "classname" "func_wall" "model" "*1" }
)";
    const std::string door = std::string(kSpawn) + R"({ "classname" "func_door" "model" "*1" }
)";
    grim::NavMesh closed;
    load(bake(wall, true).result.lump, closed);
    grim::NavMesh open;
    load(bake(door, true).result.lump, open);
    Vec3 corners[32];
    // The func_wall closes the gap: no complete path to the other side.
    CHECK(closed.path_length(Vec3(-300, -300, 10), Vec3(300, 0, 10)) < 0.0f);
    const grim::NavPath p = closed.find_path(Vec3(-300, -300, 10), Vec3(300, 0, 10), corners);
    CHECK((p.count == 0 || p.partial));
    // A door is not a blocker: the gap stays open.
    CHECK(open.path_length(Vec3(-300, -300, 10), Vec3(300, 0, 10)) > 0.0f);
}

TEST_CASE("navmesh: the bake is deterministic and the lump survives the file round trip") {
    const Baked a = bake(kSpawn, false);
    const Baked b = bake(kSpawn, false);
    CHECK(a.result.lump == b.result.lump);
    CHECK(a.file == b.file);
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(a.file.data(), a.file.size()), grim::MemTag::Tools).ok());
    const grim::Span<const u8> lump = map.lump_bytes(grim::gbsp::kLumpNavMesh);
    REQUIRE(lump.size() == a.result.lump.size());
    CHECK(std::memcmp(lump.data(), a.result.lump.data(), lump.size()) == 0);
    CHECK(map.entities_text() == std::string_view(kSpawn));
}

TEST_CASE("navmesh: malformed lumps are refused before Detour reads them") {
    const Baked b = bake(kSpawn, false);
    const std::vector<u8>& good = b.result.lump;
    grim::NavMesh nav;
    CHECK(nav.load({}).ok());  // no navmesh
    CHECK_FALSE(nav.loaded());

    const auto refused = [&](std::vector<u8> bytes) {
        grim::NavMesh m;
        const grim::Status st = m.load(grim::Span<const u8>(bytes.data(), bytes.size()));
        return !st.ok() && !m.loaded();
    };
    CHECK(refused(std::vector<u8>(good.begin(), good.begin() + 40)));  // truncated header
    CHECK(refused(std::vector<u8>(good.begin(), good.end() - 4)));     // truncated tile
    std::vector<u8> bad = good;
    bad[0] ^= 0xFF;  // magic
    CHECK(refused(bad));
    bad = good;
    bad[12] ^= 1;  // poly_count
    CHECK(refused(bad));
    // The tile's polygons follow its header and vertices; make one vertex index point past the end.
    grim::gbsp::NavMeshHeader h;
    std::memcpy(&h, good.data(), sizeof(h));
    const u8* tile = good.data() + sizeof(h);
    int counts[16];
    std::memcpy(counts, tile, sizeof(counts));  // dtMeshHeader: magic, version, x, y, layer, userId, polys, verts, ...
    const int vert_count = counts[7];
    const size_t header_bytes = (100 + 3) & ~size_t{3};  // dtMeshHeader is 100 bytes
    const size_t polys_at =
        sizeof(h) + header_bytes + ((sizeof(float) * 3 * static_cast<size_t>(vert_count) + 3) & ~size_t{3});
    bad = good;
    const grim::u16 huge = 0xFFFE;
    std::memcpy(&bad[polys_at + 4], &huge, sizeof(huge));  // first polygon, first vertex index
    CHECK(refused(bad));
    // Detail triangles without polygon-boundary edge flags (fuzz regression:
    // Detour's closest point on the polygon then reads through a null pointer).
    // Sections after the polygons: links (12 bytes), detail meshes (12),
    // detail vertices (12), detail triangles (4: three indices and the flags).
    const auto align4 = [](size_t n) { return (n + 3) & ~size_t{3}; };
    const size_t tris_at = polys_at + align4(32 * static_cast<size_t>(counts[6])) +
                           align4(12 * static_cast<size_t>(counts[8])) + align4(12 * static_cast<size_t>(counts[9])) +
                           align4(12 * static_cast<size_t>(counts[10]));
    REQUIRE(tris_at + 4 * static_cast<size_t>(counts[11]) <= good.size());
    bad = good;
    for (int t = 0; t < counts[11]; ++t) bad[tris_at + 4 * static_cast<size_t>(t) + 3] = 0;
    CHECK(refused(bad));
    // Fuzz regressions: a sliver tile (Detour's tile coordinate of a query
    // overflows an int) and a BV quantization factor too large for 16 bits.
    // dtMeshHeader: 15 ints, walkable height/radius/climb, bmin, bmax, bvQuantFactor.
    const size_t bmin_at = sizeof(h) + 72;
    const size_t bmax_at = sizeof(h) + 84;
    const size_t quant_at = sizeof(h) + 96;
    const auto refusal = [&](const std::vector<u8>& bytes) {
        grim::NavMesh m;
        const grim::Status st = m.load(grim::Span<const u8>(bytes.data(), bytes.size()));
        return st ? std::string() : std::string(st.error().message);
    };
    bad = good;
    f32 x = 0.0f;
    std::memcpy(&x, &bad[bmin_at], sizeof(x));
    x += 0.5f;
    std::memcpy(&bad[bmax_at], &x, sizeof(x));
    CHECK(refusal(bad).find("narrower than one unit") != std::string::npos);
    bad = good;
    const f32 quant = 1.0e5f;
    std::memcpy(&bad[quant_at], &quant, sizeof(quant));
    CHECK(refusal(bad).find("BV quantization") != std::string::npos);
    // The good lump still loads after all that.
    load(good, nav);
}

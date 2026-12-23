// grimc: BSP2/BSPX reader and converter against the committed fixture
// tests/data/maps/test_room.{map,bsp,lit} (see make_test_room.py).
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/core/rng.h"
#include "test_support.h"
#include "tools/grimc/convert.h"
#include "tools/grimc/gbsp_report.h"

using namespace grimc;
namespace gb = grim::gbsp;

namespace {

// Fixture layout (mirrors tests/data/maps/make_test_room.py).
const grim::Vec3 kSpawn(-416, 0, 40);
const grim::Vec3 kRoomAFar(-650, 200, 200);
const grim::Vec3 kRoomBFar(-150, 920, 200);  // room_b, around the corner from room_a
const grim::Vec3 kStyleLight(96, 736, 200);
const grim::Vec3 kInWall(-740, 0, 100);  // inside the envelope's solid

struct Fixture {
    Bsp2File bsp;
    MapFile map;
    MaterialDb materials;
    ConvertResult result;
    grim::BspMap gbsp;

    Fixture() {
        bsp = load_bsp2(grim_test::data_path("maps/test_room.bsp"));
        map = load_map(grim_test::data_path("maps/test_room.map"));
        materials.load(fs::path(GRIM_SOURCE_DIR) / "content/defs/materials.gdf");
        ConvertOptions o;
        o.name = "test_room";
        o.textures_dir = fs::path(GRIM_SOURCE_DIR) / "content/textures";
        o.threads = 2;
        result = convert_bsp(bsp, map, materials, o);
        const grim::Status st =
            gbsp.load(grim::Span<const u8>(result.file.data(), result.file.size()), grim::MemTag::Tools);
        REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
    }
};

Fixture& fixture() {
    static Fixture f;
    return f;
}

}  // namespace

TEST_CASE("fixture: BSP2 + BSPX reader") {
    const Bsp2File& bsp = fixture().bsp;
    CHECK(bsp.models.size() == 2);
    CHECK(bsp.faces.size() == 114);
    CHECK(bsp.has_rgb);
    REQUIRE(bsp.bspx_lumps.size() >= 1);
    CHECK(std::find(bsp.bspx_lumps.begin(), bsp.bspx_lumps.end(), "RGBLIGHTING") != bsp.bspx_lumps.end());
    CHECK(bsp.rgb_lighting.size() == bsp.lighting.size() * 3);
    CHECK(!bsp.visibility.empty());
    // Miptex names and sizes survived the names-only WAD.
    bool door = false, floor = false;
    for (const Bsp2Miptex& m : bsp.miptex) {
        if (m.name == "door_wood1") {
            door = true;
            CHECK(m.width > 0);
        }
        if (m.name == "stone_floor1") floor = true;
    }
    CHECK(door);
    CHECK(floor);
    // The .lit file holds the same RGB data as the BSPX lump.
    Bsp2File copy = bsp;
    copy.rgb_lighting.clear();
    load_lit_file(copy, grim_test::data_path("maps/test_room.lit"));
    CHECK(copy.rgb_lighting == bsp.rgb_lighting);
    // Every face polygon has at least 3 vertices from its edges.
    for (const Bsp2Face& f : bsp.faces) CHECK(bsp.face_vertices(f).size() >= 3);
}

TEST_CASE("fixture: BSP2 reader rejects corrupt files") {
    const std::vector<u8> good = read_file(grim_test::data_path("maps/test_room.bsp"));
    CHECK_THROWS_AS(read_bsp2(std::vector<u8>(good.begin(), good.begin() + 30), "short"), Error);
    std::vector<u8> bad = good;
    bad[0] = 'X';
    CHECK_THROWS_AS(read_bsp2(bad, "magic"), Error);
    bad = good;
    const i32 huge = 0x7FFFFFF0;
    std::memcpy(bad.data() + 4 + 7 * 8, &huge, 4);  // faces offset
    CHECK_THROWS_AS(read_bsp2(bad, "faces"), Error);
    // Random corruption: either rejected or parsed, never a crash.
    grim::Rng rng(5);
    int rejected = 0;
    for (int i = 0; i < 300; ++i) {
        bad = good;
        for (int k = 0; k < 8; ++k)
            bad[static_cast<size_t>(rng.range_i32(0, static_cast<i32>(bad.size()) - 1))] ^= 0xFF;
        try {
            (void)read_bsp2(bad, "fuzz");
        } catch (const Error&) {
            ++rejected;
        }
    }
    CHECK(rejected > 0);
}

TEST_CASE("fixture: converted counts, pairing and entities") {
    Fixture& f = fixture();
    const grim::BspMap& m = f.gbsp;
    CHECK(m.faces().size() == 114);
    CHECK(f.result.stats.faces == 114);
    CHECK((m.header().flags & gb::kHeaderFromBridge));
    CHECK((m.header().flags & gb::kHeaderHasVis));
    CHECK((m.header().flags & gb::kHeaderHasColorLight));
    CHECK(m.header().source_checksum == f.bsp.checksum);
    CHECK(m.name() == "test_room");
    REQUIRE(m.model_count() == 2);
    // The door is *1 with one solid brush; the world has the rest.
    const gb::Model& door = m.models()[1];
    CHECK(door.num_brushes == 1);
    CHECK(door.num_faces == 6);
    CHECK(door.head_node == -1);
    CHECK(m.model_brushes(1)[0].contents == gb::kContentsSolid);
    CHECK(m.model_bounds(1).mins == grim::Vec3(0, -64, 0));
    CHECK(m.model_bounds(1).maxs == grim::Vec3(16, 64, 128));
    // World brushes: 16 structural + wedge + detail crate + clip = 18 (+ door = 19 in total).
    CHECK(m.models()[0].num_brushes == 18);
    CHECK(m.brushes().size() == 19);
    size_t clip = 0, detail = 0, bevel_sides = 0;
    for (const gb::Brush& b : m.brushes()) {
        clip += (b.contents == gb::kContentsPlayerClip) ? 1 : 0;
        detail += (b.contents & gb::kContentsDetail) ? 1 : 0;
    }
    for (const gb::BrushSide& s : m.brush_sides()) bevel_sides += (s.flags & gb::kSideBevel) ? 1 : 0;
    CHECK(clip == 1);
    CHECK(detail == 1);
    CHECK(bevel_sides == 2);  // the wedge
    // Sides face out: the bounds centre is never in front of a side (it lies
    // on the slope of a wedge), and bevels sit exactly on the bounds.
    for (const gb::Brush& b : m.brushes()) {
        const grim::Vec3 c((b.mins[0] + b.maxs[0]) * 0.5f, (b.mins[1] + b.maxs[1]) * 0.5f,
                           (b.mins[2] + b.maxs[2]) * 0.5f);
        for (u32 s = 0; s < b.num_sides; ++s) {
            const gb::Plane& p = m.planes()[m.brush_sides()[b.first_side + s].plane];
            CHECK(p.normal[0] * c.x + p.normal[1] * c.y + p.normal[2] * c.z - p.dist <= 1e-3f);
        }
    }
    // Entity text comes from the source map, with the model key added.
    grim::EntityList ents;
    REQUIRE(ents.parse(m.entities_text()).ok());
    CHECK(ents.count() == f.map.entities.size());
    const i32 door_ent = ents.find_first("func_door");
    REQUIRE(door_ent >= 0);
    CHECK(ents.model_index(static_cast<u32>(door_ent)) == 1);
    CHECK(ents.value(static_cast<u32>(door_ent), "speed") == "100");
    CHECK(ents.find_first("info_player_start") >= 0);
}

TEST_CASE("fixture: leafs, PVS and contents") {
    const grim::BspMap& m = fixture().gbsp;
    CHECK(m.has_vis());
    const i32 spawn_leaf = m.leaf_for_point(kSpawn);
    REQUIRE(spawn_leaf > 0);
    CHECK(m.leafs()[static_cast<size_t>(spawn_leaf)].contents == gb::kContentsEmpty);
    CHECK(m.leaf_contents_for_point(kInWall) == gb::kContentsSolid);
    CHECK(m.leaf_for_point(kInWall) == 0);
    const i32 a = m.cluster_for_point(kSpawn);
    const i32 a2 = m.cluster_for_point(kRoomAFar);
    const i32 b = m.cluster_for_point(kRoomBFar);
    REQUIRE(a >= 0);
    REQUIRE(a2 >= 0);
    REQUIRE(b >= 0);
    CHECK(m.cluster_visible(a, a));
    CHECK(m.cluster_visible(a, a2));       // same room
    CHECK_FALSE(m.cluster_visible(a, b));  // room_b is around the corner
    CHECK_FALSE(m.cluster_visible(b, a));  // and the PVS is symmetric here
    CHECK(m.visible_cluster_count(a) < m.num_clusters());
    // Every cluster sees itself; every open leaf has a cluster.
    for (u32 c = 0; c < m.num_clusters(); ++c) CHECK(m.cluster_visible(static_cast<i32>(c), static_cast<i32>(c)));
    for (size_t i = 1; i < m.leafs().size(); ++i) {
        if (!(m.leafs()[i].contents & gb::kContentsSolid)) CHECK(m.leafs()[i].cluster >= 0);
    }
    // bounds_visible_from: room_b's box is hidden from the spawn cluster.
    CHECK_FALSE(m.bounds_visible_from(a, grim::Bounds(kRoomBFar - grim::Vec3(16), kRoomBFar + grim::Vec3(16))));
    CHECK(m.bounds_visible_from(a, grim::Bounds(kRoomAFar - grim::Vec3(16), kRoomAFar + grim::Vec3(16))));
    // Leaf faces reference faces on the leaf's boundary: the spawn leaf has some.
    CHECK(m.leafs()[static_cast<size_t>(spawn_leaf)].num_leaf_faces > 0);
}

TEST_CASE("fixture: leafs that share a row of the BSP's visibility share a cluster and see what they saw") {
    const Bsp2File& bsp = fixture().bsp;
    const grim::BspMap& m = fixture().gbsp;
    const u32 visleafs = static_cast<u32>(bsp.models[0].visleafs);
    std::vector<i32> rows;
    std::vector<u8> row((visleafs + 7) / 8);
    u32 wrong = 0;
    for (u32 a = 1; a <= visleafs; ++a) {
        rows.push_back(bsp.leafs[a].visofs);
        REQUIRE(bsp.leafs[a].visofs >= 0);
        REQUIRE(q1_decompress_vis(bsp.visibility, static_cast<size_t>(bsp.leafs[a].visofs), row.data(),
                                  (visleafs + 7) / 8));
        for (u32 b = 1; b <= visleafs; ++b) {
            const i32 ca = m.leafs()[a].cluster;
            const i32 cb = m.leafs()[b].cluster;
            const bool seen = (row[(b - 1) >> 3] & (1u << ((b - 1) & 7))) != 0;
            wrong += ca >= 0 && cb >= 0 && m.cluster_visible(ca, cb) != (seen || ca == cb);
        }
    }
    CHECK(wrong == 0);
    std::sort(rows.begin(), rows.end());
    CHECK(m.num_clusters() == static_cast<u32>(std::unique(rows.begin(), rows.end()) - rows.begin()));
    CHECK(m.num_clusters() < visleafs);  // the fixture has leafs that share a row
}

TEST_CASE("fixture: geometry, winding and UVs") {
    const grim::BspMap& m = fixture().gbsp;
    const auto verts = m.vertices();
    const auto idx = m.indices();
    for (u32 fi = 0; fi < m.faces().size(); ++fi) {
        const gb::Face& f = m.faces()[fi];
        if (f.num_indices == 0) continue;
        const gb::Plane& p = m.planes()[f.plane];
        const grim::Vec3 n(p.normal[0], p.normal[1], p.normal[2]);
        for (u32 t = 0; t < f.num_indices; t += 3) {
            const gb::Vertex& v0 = verts[idx[f.first_index + t]];
            const gb::Vertex& v1 = verts[idx[f.first_index + t + 1]];
            const gb::Vertex& v2 = verts[idx[f.first_index + t + 2]];
            const grim::Vec3 a(v0.pos[0], v0.pos[1], v0.pos[2]);
            const grim::Vec3 b(v1.pos[0], v1.pos[1], v1.pos[2]);
            const grim::Vec3 c(v2.pos[0], v2.pos[1], v2.pos[2]);
            const grim::Vec3 cr = grim::cross(b - a, c - a);
            // Counter-clockwise seen from the front, never degenerate.
            CHECK(grim::dot(cr, n) > 0.0f);
            // Vertices lie on the face plane and inside the face bounds.
            CHECK(std::fabs(grim::dot(n, a) - p.dist) < 0.01f);
            CHECK(a.x >= f.mins[0] - 0.01f);
            CHECK(a.x <= f.maxs[0] + 0.01f);
        }
        // Vertex attributes agree with the face's projection vectors.
        for (u32 k = 0; k < f.num_vertices; ++k) {
            const gb::Vertex& v = verts[f.first_vertex + k];
            const grim::Vec3 pos(v.pos[0], v.pos[1], v.pos[2]);
            CHECK(grim::dot(grim::Vec3(v.normal[0], v.normal[1], v.normal[2]), n) == doctest::Approx(1.0f));
            for (int r = 0; r < 2; ++r) {
                const float u =
                    f.tex_vecs[r][0] * pos.x + f.tex_vecs[r][1] * pos.y + f.tex_vecs[r][2] * pos.z + f.tex_vecs[r][3];
                CHECK(u == doctest::Approx(v.uv[r]).epsilon(1e-4));
            }
            if (f.lm_page < 0) continue;
            const gb::LightmapPage& page = m.lightmap_pages()[static_cast<size_t>(f.lm_page)];
            for (int r = 0; r < 2; ++r) {
                const float l =
                    f.lm_vecs[r][0] * pos.x + f.lm_vecs[r][1] * pos.y + f.lm_vecs[r][2] * pos.z + f.lm_vecs[r][3];
                CHECK(l == doctest::Approx(v.lm_uv[r]).epsilon(1e-4));
                // Luxel coordinates stay inside the block's luxel centres:
                // [lm_x + 0.5, lm_x + lm_w - 0.5] (Quake extents round outward).
                const float size = static_cast<float>(r == 0 ? page.width : page.height);
                const float lux = v.lm_uv[r] * size;
                const float lo = static_cast<float>(r == 0 ? f.lm_x : f.lm_y) + 0.5f;
                const float hi = static_cast<float>(r == 0 ? f.lm_x + f.lm_w : f.lm_y + f.lm_h) - 0.5f;
                CHECK(lux >= lo - 1e-3f);
                CHECK(lux <= hi + 1e-3f);
            }
        }
    }
}

TEST_CASE("fixture: lightmaps, styles and pages") {
    const grim::BspMap& m = fixture().gbsp;
    size_t two_layer = 0, dynamic_faces = 0;
    for (u32 fi = 0; fi < m.faces().size(); ++fi) {
        const gb::Face& f = m.faces()[fi];
        if (f.lm_page < 0) continue;
        const gb::LightmapPage& page = m.lightmap_pages()[static_cast<size_t>(f.lm_page)];
        bool animated = false;
        for (u32 l = 0; l < grim::BspMap::face_layer_count(f); ++l) animated = animated || f.styles[l] != 0;
        CHECK(((page.flags & gb::kPageDynamic) != 0) == animated);
        if (grim::BspMap::face_layer_count(f) == 2) ++two_layer;
        if (animated) ++dynamic_faces;
        // Borders: blocks never touch the page edge.
        CHECK(f.lm_x >= 1);
        CHECK(f.lm_y >= 1);
        CHECK(f.lm_x + f.lm_w + 1u <= page.width);
        CHECK(f.lm_y + f.lm_h + 1u <= page.height);
    }
    CHECK(two_layer > 0);  // faces lit by both the static and the style-1 light
    CHECK(dynamic_faces > 0);
    // Blocks on the same page never overlap (including their borders).
    const auto faces = m.faces();
    for (size_t i = 0; i < faces.size(); ++i) {
        for (size_t j = i + 1; j < faces.size(); ++j) {
            const gb::Face& a = faces[i];
            const gb::Face& b = faces[j];
            if (a.lm_page < 0 || a.lm_page != b.lm_page) continue;
            // Padded rects [x - 1, x + w + 1) must not intersect.
            const bool apart = a.lm_x + a.lm_w + 1 <= b.lm_x - 1 || b.lm_x + b.lm_w + 1 <= a.lm_x - 1 ||
                               a.lm_y + a.lm_h + 1 <= b.lm_y - 1 || b.lm_y + b.lm_h + 1 <= a.lm_y - 1;
            CHECK(apart);
        }
    }
    // Light values: the minlight floor (byte 16) holds everywhere.
    ValidateOptions vo;
    vo.spawn_classes = {"info_player_start"};  // the schema's `role spawn_point` classes
    const GbspReport r = analyse_gbsp(m, vo);
    CHECK(r.failures.empty());
    CHECK(r.dark_luxels == 0);
    CHECK(r.min_luxel >= 15.9);
    CHECK(r.spawns == 1);
    CHECK(r.spawns_in_solid == 0);
    CHECK(r.spawn_visible_percent < 100.0);
    // A brighter floor (a budget profile's light_floor_percent, here 22%) finds the minlight luxels dark.
    ValidateOptions bright = vo;
    bright.light_floor = 0.22 * 128.0;
    const GbspReport dark = analyse_gbsp(m, bright);
    CHECK(dark.dark_luxels > 0);
    CHECK(dark.failures.size() == 1);
    // Spawn classes come from the project: without them nothing is a spawn point.
    CHECK(analyse_gbsp(m, ValidateOptions{}).spawns == 0);
    // A project that bakes navmeshes requires one; the fixture has none.
    vo.require_navmesh = true;
    const GbspReport nav = analyse_gbsp(m, vo);
    REQUIRE(nav.failures.size() == 1);
    CHECK(nav.failures[0].find("has none") != std::string::npos);
}

TEST_CASE("fixture: light grid") {
    const grim::BspMap& m = fixture().gbsp;
    REQUIRE(m.has_light_grid());
    const grim::LightSample near_static = m.sample_light_grid(grim::Vec3(-416, 0, 120));
    const grim::LightSample far = m.sample_light_grid(grim::Vec3(130, 300, 64));  // hall_n, unlit by style-0 lights
    CHECK(near_static.directed.x > far.directed.x);
    // The static light is above the spawn: the dominant direction points up.
    CHECK(near_static.direction.z > 0.8f);
    // The style-1 light is excluded from the grid; ambient floor >= minlight (16/128).
    const grim::LightSample b = m.sample_light_grid(kStyleLight - grim::Vec3(0, 0, 100));
    CHECK(b.ambient.x >= 16.0f / 128.0f - 1e-4f);
    // Cells in the solid envelope are marked solid (all zero).
    size_t solid = 0;
    for (const gb::LightGridCell& c : m.light_grid_cells()) {
        solid += (c.ambient[0] | c.ambient[1] | c.ambient[2] | c.directed[0] | c.directed[1] | c.directed[2] |
                  c.dir_lat | c.dir_lon) == 0;
    }
    CHECK(solid > 0);
    CHECK(solid < m.light_grid_cells().size());
}

TEST_CASE("fixture: conversion is deterministic and validates pairing") {
    Fixture& f = fixture();
    ConvertOptions o;
    o.name = "test_room";
    o.textures_dir = fs::path(GRIM_SOURCE_DIR) / "content/textures";
    o.threads = 3;
    const ConvertResult again = convert_bsp(f.bsp, f.map, f.materials, o);
    CHECK(again.file == f.result.file);

    // Removing the door from the source map breaks the pairing.
    MapFile no_door = f.map;
    for (size_t i = 0; i < no_door.entities.size(); ++i) {
        if (no_door.entities[i].classname() == "func_door")
            no_door.entities.erase(no_door.entities.begin() + static_cast<std::ptrdiff_t>(i));
    }
    CHECK_THROWS_AS(convert_bsp(f.bsp, no_door, f.materials, o), Error);
    // A different class at *1 is a mismatch.
    MapFile renamed = f.map;
    for (MapEntity& e : renamed.entities) {
        if (e.classname() == "func_door") e.set("classname", "func_wall");
    }
    CHECK_THROWS_AS(convert_bsp(f.bsp, renamed, f.materials, o), Error);
    // An extra brush entity (not in the BSP) is a mismatch.
    MapFile extra = f.map;
    for (const MapEntity& e : f.map.entities) {
        if (e.classname() == "func_door") extra.entities.push_back(e);
    }
    CHECK_THROWS_AS(convert_bsp(f.bsp, extra, f.materials, o), Error);

    // Grayscale fallback without RGB data.
    Bsp2File gray = f.bsp;
    gray.rgb_lighting.clear();
    gray.has_rgb = false;
    o.light_grid = false;
    const ConvertResult g = convert_bsp(gray, f.map, f.materials, o);
    grim::BspMap gm;
    REQUIRE(gm.load(grim::Span<const u8>(g.file.data(), g.file.size()), grim::MemTag::Tools).ok());
    CHECK_FALSE((gm.header().flags & gb::kHeaderHasColorLight));
    CHECK_FALSE(gm.has_light_grid());
    const grim::Span<const u8> layer = gm.face_lightmap_layer(0, 0);
    REQUIRE(!layer.empty());
    CHECK(layer[0] == layer[1]);
    CHECK(layer[1] == layer[2]);
}

TEST_CASE("fixture: lightmap extents helper") {
    const f32 vecs[2][4] = {{1, 0, 0, 0}, {0, -1, 0, 0}};
    const LightmapExtents e = compute_lightmap_extents({DVec3(0, 0, 0), DVec3(64, 0, 0), DVec3(64, -32, 0)}, vecs);
    CHECK(e.tex_min[0] == 0);
    CHECK(e.width == 5);  // 64 / 16 + 1
    CHECK(e.tex_min[1] == 0);
    CHECK(e.height == 3);  // t in [0, 32]
    const LightmapExtents e2 = compute_lightmap_extents({DVec3(8, 0, 0), DVec3(40, 0, 0), DVec3(40, -8, 0)}, vecs);
    CHECK(e2.tex_min[0] == 0);
    CHECK(e2.width == 4);  // floor(8/16)=0 .. ceil(40/16)=3 -> 3 + 1
}

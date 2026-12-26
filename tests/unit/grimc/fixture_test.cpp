// grimc: the BSP2/BSPX reader and the converter, on the committed fixture tests/data/maps/test_room.{map,bsp,lit}: two
// rooms around a corner, a door, a wedge, a detail crate, a player clip, a static light and one of style 1 (see
// make_test_room.py).
#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/collision/collision.h"
#include "engine/core/rng.h"
#include "tools/grimc/convert.h"
#include "tools/grimc/gbsp_report.h"
#include "unit/grimc/grimc_test_util.h"

using namespace grimc;
namespace gb = grim::gbsp;
using grim::Bounds;
using grim::Vec3;

namespace {

const Vec3 kSpawn(-416, 0, 40);
const Vec3 kRoomAFar(-650, 200, 200);
const Vec3 kRoomBFar(-150, 920, 200);  // around the corner from room_a
const Vec3 kInWall(-740, 0, 100);

ConvertOptions convert_options(int threads) {
    ConvertOptions o;
    o.name = "test_room";
    o.textures_dir = grim_test::source_path("content/textures");
    o.threads = threads;
    return o;
}

void load(grim::BspMap& map, const std::vector<u8>& file) {
    const grim::Status st = map.load(grim::Span<const u8>(file.data(), file.size()), grim::MemTag::Tools);
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
}

struct Fixture {
    Bsp2File bsp = load_bsp2(grim_test::data_path("maps/test_room.bsp"));
    MapFile map = grimc_test::test_room();
    MaterialDb materials = grimc_test::shipped_materials();
    ConvertResult result = convert_bsp(bsp, map, materials, convert_options(2));
    grim::BspMap gbsp;

    Fixture() { load(gbsp, result.file); }
};

const Fixture& fixture() {
    static const Fixture f;
    return f;
}

Vec3 v3(const float* f) { return Vec3(f[0], f[1], f[2]); }

f32 plane_distance(const gb::Plane& plane, Vec3 p) { return grim::dot(v3(plane.normal), p) - plane.dist; }

// The largest distance of `p` in front of a side of the brush: negative inside.
f32 brush_distance(const grim::BspMap& m, const gb::Brush& b, Vec3 p) {
    f32 d = -1e30f;
    for (u32 s = 0; s < b.num_sides; ++s) {
        d = std::max(d, plane_distance(m.planes()[m.brush_sides()[b.first_side + s].plane], p));
    }
    return d;
}

Vec3 random_in(grim::Rng& rng, const Bounds& b) {
    const f32 x = rng.range_f32(b.mins.x, b.maxs.x), y = rng.range_f32(b.mins.y, b.maxs.y);
    return Vec3(x, y, rng.range_f32(b.mins.z, b.maxs.z));
}

// Bounds of the file, with some slack for the rounding of the tools.
bool in_bounds(const float* mins, const float* maxs, Vec3 p, f32 slack) {
    return Bounds(v3(mins) - Vec3(slack), v3(maxs) + Vec3(slack)).contains(p);
}

}  // namespace

TEST_CASE("fixture: BSP2 + BSPX reader") {
    const Bsp2File& bsp = fixture().bsp;
    CHECK(bsp.models.size() == 2);
    CHECK(bsp.faces.size() == 114);
    CHECK(bsp.has_rgb);
    CHECK(std::count(bsp.bspx_lumps.begin(), bsp.bspx_lumps.end(), "RGBLIGHTING") == 1);
    CHECK(bsp.rgb_lighting.size() == bsp.lighting.size() * 3);
    CHECK(!bsp.visibility.empty());
    for (const char* name : {"door_wood1", "stone_floor1"}) {  // the names and sizes of the names-only WAD
        CHECK(std::any_of(bsp.miptex.begin(), bsp.miptex.end(),
                          [&](const Bsp2Miptex& m) { return m.name == name && m.width > 0; }));
    }
    for (const Bsp2Face& f : bsp.faces) CHECK(bsp.face_vertices(f).size() >= 3);
    Bsp2File from_lit = bsp;  // the .lit file holds the same data as the BSPX lump
    from_lit.rgb_lighting.clear();
    load_lit_file(from_lit, grim_test::data_path("maps/test_room.lit"));
    CHECK((from_lit.rgb_lighting == bsp.rgb_lighting));
}

TEST_CASE("fixture: the BSP2 reader rejects corrupt files") {
    const std::vector<u8> good = read_file(grim_test::data_path("maps/test_room.bsp"));
    // The byte offset of an element of a lump. The header: "BSP2", then an offset and a length per lump.
    const auto element = [&](size_t lump, size_t index, size_t size) {
        i32 offset = 0;
        std::memcpy(&offset, good.data() + 4 + lump * 8, 4);
        return static_cast<size_t>(offset) + index * size;
    };
    const auto accepts = [&](size_t at, auto value) {
        std::vector<u8> bytes = good;
        std::memcpy(bytes.data() + at, &value, sizeof(value));
        try {
            (void)read_bsp2(bytes, "patched");
        } catch (const Error&) {
            return false;
        }
        return true;
    };
    const f32 nan = std::numeric_limits<f32>::quiet_NaN(), inf = std::numeric_limits<f32>::infinity();
    CHECK_THROWS_AS((void)read_bsp2(std::vector<u8>(good.begin(), good.begin() + 30), "short"), Error);
    const size_t miptex = element(2, 0, 4), vertex = element(3, 0, 12), node = element(5, 0, sizeof(Bsp2Node));
    const size_t texinfo = element(6, 0, sizeof(Bsp2TexInfo)), face = element(7, 0, sizeof(Bsp2Face));
    const size_t leaf = element(10, 1, sizeof(Bsp2Leaf)), model = element(14, 0, sizeof(Bsp2Model));
    for (const size_t at : {vertex, texinfo, node + offsetof(Bsp2Node, mins), leaf + offsetof(Bsp2Leaf, maxs),
                            model + offsetof(Bsp2Model, origin), element(1, 0, 0) + offsetof(Bsp2Plane, dist)}) {
        CAPTURE(at);
        CHECK_FALSE(accepts(at, nan));
        CHECK_FALSE(accepts(at, -inf));
    }
    // A bad magic, an offset and a length of a lump, a count, and an index or a range of every lump that has them.
    const i32 huge = 0x7FFFFFF0;
    for (const size_t at : {size_t{0}, size_t{4 + 7 * 8}, size_t{8 + 7 * 8}, miptex, miptex + 4, element(12, 0, 4),
                            element(13, 0, 4), element(11, 0, 4), face, face + offsetof(Bsp2Face, side),
                            face + offsetof(Bsp2Face, first_edge), face + offsetof(Bsp2Face, texinfo), node,
                            node + offsetof(Bsp2Node, children), node + offsetof(Bsp2Node, num_faces),
                            leaf + offsetof(Bsp2Leaf, num_marks), model + offsetof(Bsp2Model, headnode),
                            model + offsetof(Bsp2Model, visleafs), model + offsetof(Bsp2Model, num_faces)}) {
        CAPTURE(at);
        CHECK_FALSE(accepts(at, huge));
    }
    // The engine wants unit normals; read_bsp2 allows for the rounding of the tools.
    const size_t normal = element(1, 0, sizeof(Bsp2Plane)) + offsetof(Bsp2Plane, normal);
    std::array<f32, 3> n;
    std::memcpy(&n, good.data() + normal, sizeof(n));
    const auto scaled = [&](f32 s) { return std::array<f32, 3>{n[0] * s, n[1] * s, n[2] * s}; };
    CHECK(accepts(normal, scaled(1.005f)));
    CHECK_FALSE(accepts(normal, scaled(2.0f)));
    CHECK_FALSE(accepts(normal, scaled(0.0f)));
}

TEST_CASE("fixture: converted counts, brushes and entities") {
    const Fixture& f = fixture();
    const grim::BspMap& m = f.gbsp;
    CHECK(m.name() == "test_room");
    CHECK(m.header().source_checksum == f.bsp.checksum);
    for (const u32 flag : {gb::kHeaderFromBridge, gb::kHeaderHasVis, gb::kHeaderHasColorLight}) {
        CHECK((m.header().flags & flag));
    }
    CHECK(m.faces().size() == 114);
    REQUIRE(m.model_count() == 2);
    const gb::Model& door = m.models()[1];
    CHECK(door.num_faces == 6);
    CHECK(door.head_node == -1);
    REQUIRE(door.num_brushes == 1);
    CHECK(m.model_brushes(1)[0].contents == gb::kContentsSolid);
    CHECK(m.model_bounds(1).mins == Vec3(0, -64, 0));
    CHECK(m.model_bounds(1).maxs == Vec3(16, 64, 128));
    CHECK(m.models()[0].num_brushes == 18);  // 16 structural (the wedge is one), the crate and the clip
    u32 clips = 0, details = 0, bevels = 0;
    for (const gb::Brush& b : m.brushes()) {
        clips += b.contents == gb::kContentsPlayerClip ? 1 : 0;
        details += (b.contents & gb::kContentsDetail) ? 1 : 0;
        // The sides face out: the centre of the bounds is never in front of one (it lies on the slope of the wedge).
        CHECK(brush_distance(m, b, (v3(b.mins) + v3(b.maxs)) * 0.5f) <= 1e-3f);
    }
    for (const gb::BrushSide& s : m.brush_sides()) bevels += (s.flags & gb::kSideBevel) ? 1 : 0;
    CHECK(clips == 1);
    CHECK(details == 1);
    CHECK(bevels == 2);  // of the wedge

    // The entity text is the source map's, with the model key added.
    grim::EntityList ents;
    REQUIRE(ents.parse(m.entities_text()).ok());
    CHECK(ents.count() == f.map.entities.size());
    const i32 door_entity = ents.find_first("func_door");
    REQUIRE(door_entity >= 0);
    CHECK(ents.model_index(static_cast<u32>(door_entity)) == 1);
    CHECK(ents.value(static_cast<u32>(door_entity), "speed") == "100");
}

TEST_CASE("fixture: leafs, clusters and PVS") {
    const Bsp2File& bsp = fixture().bsp;
    const grim::BspMap& m = fixture().gbsp;
    CHECK(m.leaf_for_point(kInWall) == 0);
    CHECK(m.leaf_contents_for_point(kInWall) == gb::kContentsSolid);
    const i32 a = m.cluster_for_point(kSpawn), a2 = m.cluster_for_point(kRoomAFar), b = m.cluster_for_point(kRoomBFar);
    REQUIRE(std::min({a, a2, b}) >= 0);
    CHECK(m.cluster_visible(a, a2));
    CHECK_FALSE(m.cluster_visible(a, b));
    CHECK_FALSE(m.cluster_visible(b, a));
    CHECK(m.bounds_visible_from(a, Bounds(kRoomAFar - Vec3(16), kRoomAFar + Vec3(16))));
    CHECK_FALSE(m.bounds_visible_from(a, Bounds(kRoomBFar - Vec3(16), kRoomBFar + Vec3(16))));

    // Leafs that share a row of the BSP's visibility share a cluster, and every leaf sees what it saw.
    const u32 visleafs = static_cast<u32>(bsp.models[0].visleafs);
    std::vector<u8> row((visleafs + 7) / 8);
    std::set<i32> rows;
    u32 wrong = 0;
    for (u32 from = 1; from <= visleafs; ++from) {
        rows.insert(bsp.leafs[from].visofs);
        REQUIRE(bsp.leafs[from].visofs >= 0);
        REQUIRE(q1_decompress_vis(bsp.visibility, static_cast<size_t>(bsp.leafs[from].visofs), row.data(),
                                  (visleafs + 7) / 8));
        const i32 cluster = m.leafs()[from].cluster;
        CHECK((cluster >= 0 || (m.leafs()[from].contents & gb::kContentsSolid)));
        for (u32 to = 1; to <= visleafs; ++to) {
            const i32 other = m.leafs()[to].cluster;
            const bool seen = (row[(to - 1) >> 3] & (1u << ((to - 1) & 7))) != 0;
            wrong += cluster >= 0 && other >= 0 && m.cluster_visible(cluster, other) != (seen || cluster == other);
        }
    }
    CHECK(wrong == 0);
    CHECK(m.num_clusters() == rows.size());
    CHECK(m.num_clusters() < visleafs);
}

TEST_CASE("fixture: points agree with the collision brushes, and what is in sight is in the PVS") {
    const grim::BspMap& m = fixture().gbsp;
    grim::CollisionWorld world;
    grim::CollisionData data;
    data.planes = m.planes();
    data.brushes = m.brushes();
    data.sides = m.brush_sides();
    data.models = m.models();
    REQUIRE(world.build(data, grim::MemTag::Tools).ok());
    // Sweeps a small box, so that a sight line keeps more distance from every edge than the tools round away.
    const auto clear = [&](Vec3 from, Vec3 to) {
        const grim::TraceResult t = world.trace_model(0, from, to, Vec3(-2), Vec3(2), gb::kContentsSolid);
        return !t.start_solid && !t.hit();
    };

    grim::Rng rng(1);
    std::vector<Vec3> open;
    int solid = 0;
    for (int i = 0; i < 20000; ++i) {
        const Vec3 p = random_in(rng, m.world_bounds());
        const gb::Leaf& leaf = m.leafs()[static_cast<size_t>(m.leaf_for_point(p))];
        bool inside = false;
        for (const gb::Brush& b : m.model_brushes(0)) {
            inside = inside || (b.contents == gb::kContentsSolid && brush_distance(m, b, p) < -0.25f);
        }
        if (inside) {
            ++solid;
            CHECK(leaf.contents == gb::kContentsSolid);
        } else if (leaf.cluster >= 0) {
            CHECK(in_bounds(leaf.mins, leaf.maxs, p, 1.0f));
            for (i32 n = m.models()[0].head_node; n >= 0;) {  // and of every node above it
                const gb::Node& node = m.nodes()[static_cast<size_t>(n)];
                CHECK(in_bounds(node.mins, node.maxs, p, 1.0f));
                n = node.children[plane_distance(m.planes()[node.plane], p) >= 0.0f ? 0 : 1];
            }
            if (open.size() < 250 && clear(p, p)) open.push_back(p);
        }
    }
    CHECK(solid >= 1000);
    REQUIRE(open.size() == 250);
    int in_sight = 0;
    for (const Vec3& from : open) {
        for (const Vec3& to : open) {
            const i32 a = m.cluster_for_point(from), b = m.cluster_for_point(to);
            if (a == b || !clear(from, to)) continue;
            ++in_sight;
            CHECK(m.cluster_visible(a, b));
        }
    }
    CHECK(in_sight >= 100);

    // The leaf in front of a point on a world face lists that face, and whoever sees the point has the leaf in its PVS.
    const gb::Model& model = m.models()[0];
    int points = 0, seen = 0;
    for (u32 fi = model.first_face; fi < model.first_face + model.num_faces; ++fi) {
        const gb::Face& f = m.faces()[fi];
        for (u32 t = 0; t < f.num_indices; t += 3) {
            Vec3 centre;
            for (u32 k = 0; k < 3; ++k) centre += v3(m.vertices()[m.indices()[f.first_index + t + k]].pos) / 3.0f;
            const Vec3 n = v3(m.planes()[f.plane].normal);
            const i32 leaf = m.leaf_for_point(centre + n * 0.25f);
            const gb::Leaf& l = m.leafs()[static_cast<size_t>(leaf)];
            if (l.contents & gb::kContentsSolid) continue;  // another brush touches the face here
            ++points;
            const u32* const listed = m.leaf_faces().data() + l.first_leaf_face;
            CHECK(std::count(listed, listed + l.num_leaf_faces, fi) == 1);
            CHECK(in_bounds(l.mins, l.maxs, centre, 1.0f));
            for (const Vec3& eye : open) {
                if (plane_distance(m.planes()[f.plane], eye) < 4.0f || !clear(eye, centre + n * 2.25f)) continue;
                ++seen;
                CHECK(m.cluster_visible(m.cluster_for_point(eye), l.cluster));
            }
        }
    }
    CHECK(points >= 100);
    CHECK(seen >= 100);
}

TEST_CASE("fixture: geometry, winding, texture and lightmap coordinates") {
    const grim::BspMap& m = fixture().gbsp;
    for (const gb::Face& f : m.faces()) {
        const gb::Plane& plane = m.planes()[f.plane];
        const Vec3 n = v3(plane.normal);
        for (u32 t = 0; t < f.num_indices; t += 3) {  // counter-clockwise from the front, never degenerate
            const auto corner = [&](u32 k) { return v3(m.vertices()[m.indices()[f.first_index + t + k]].pos); };
            CHECK(grim::dot(grim::cross(corner(1) - corner(0), corner(2) - corner(0)), n) > 0.0f);
        }
        for (u32 k = 0; k < f.num_vertices; ++k) {
            const gb::Vertex& v = m.vertices()[f.first_vertex + k];
            const Vec3 pos = v3(v.pos);
            CHECK(std::fabs(plane_distance(plane, pos)) < 0.01f);
            CHECK(in_bounds(f.mins, f.maxs, pos, 0.01f));
            CHECK(grim::dot(v3(v.normal), n) == doctest::Approx(1.0f));
            const auto projected = [&](const float* vec) { return grim::dot(v3(vec), pos) + vec[3]; };
            for (int r = 0; r < 2; ++r) {
                CHECK(projected(f.tex_vecs[r]) == doctest::Approx(v.uv[r]).epsilon(1e-4));
                if (f.lm_page < 0) continue;
                CHECK(projected(f.lm_vecs[r]) == doctest::Approx(v.lm_uv[r]).epsilon(1e-4));
                // The coordinates stay between the centres of the block's outer luxels.
                const gb::LightmapPage& page = m.lightmap_pages()[static_cast<size_t>(f.lm_page)];
                const float luxel = v.lm_uv[r] * static_cast<float>(r == 0 ? page.width : page.height);
                const int first = r == 0 ? f.lm_x : f.lm_y, count = r == 0 ? f.lm_w : f.lm_h;
                CHECK(luxel >= static_cast<float>(first) + 0.5f - 1e-3f);
                CHECK(luxel <= static_cast<float>(first + count) - 0.5f + 1e-3f);
            }
        }
    }
}

TEST_CASE("fixture: lightmaps, styles and the light grid") {
    const grim::BspMap& m = fixture().gbsp;
    int two_layers = 0;
    for (const gb::Face& f : m.faces()) {
        if (f.lm_page < 0) continue;
        const u32 layers = grim::BspMap::face_layer_count(f);
        const bool animated = std::any_of(f.styles, f.styles + layers, [](u8 style) { return style != 0; });
        const gb::LightmapPage& page = m.lightmap_pages()[static_cast<size_t>(f.lm_page)];
        CHECK(((page.flags & gb::kPageDynamic) != 0) == animated);
        two_layers += layers == 2 ? 1 : 0;
    }
    // The blocks of a page, each with a border of one luxel, stay apart and inside the page.
    const auto faces = m.faces();
    for (size_t i = 0; i < faces.size(); ++i) {
        const gb::Face& a = faces[i];
        if (a.lm_page < 0) continue;
        const gb::LightmapPage& page = m.lightmap_pages()[static_cast<size_t>(a.lm_page)];
        CHECK(std::min(a.lm_x, a.lm_y) >= 1);
        CHECK(a.lm_x + a.lm_w + 1u <= page.width);
        CHECK(a.lm_y + a.lm_h + 1u <= page.height);
        for (size_t j = i + 1; j < faces.size(); ++j) {
            const gb::Face& b = faces[j];
            if (b.lm_page != a.lm_page) continue;
            CHECK((a.lm_x + a.lm_w + 2 <= b.lm_x || b.lm_x + b.lm_w + 2 <= a.lm_x || a.lm_y + a.lm_h + 2 <= b.lm_y ||
                   b.lm_y + b.lm_h + 2 <= a.lm_y));
        }
    }
    CHECK(two_layers > 0);  // lit by the static light and by the one of style 1

    const grim::LightSample lit = m.sample_light_grid(Vec3(-416, 0, 120));
    CHECK(lit.directed.x > m.sample_light_grid(Vec3(130, 300, 64)).directed.x);  // a hall without a static light
    CHECK(lit.direction.z > 0.8f);                                               // the light hangs above the spawn
    CHECK(m.sample_light_grid(Vec3(96, 736, 100)).ambient.x >= 16.0f / 128.0f - 1e-4f);  // below the style-1 light
    const gb::LightGridCell zero{};
    size_t solid = 0;
    for (const gb::LightGridCell& c : m.light_grid_cells()) {
        solid += std::memcmp(&c, &zero, sizeof(zero)) == 0 ? 1 : 0;
    }
    CHECK(solid > 0);
    CHECK(solid < m.light_grid_cells().size());
}

TEST_CASE("fixture: the validation report") {
    const grim::BspMap& m = fixture().gbsp;
    ValidateOptions options;
    CHECK(analyse_gbsp(m, options).spawns == 0);  // the project names its spawn classes
    options.spawn_classes = {"info_player_start"};
    const GbspReport r = analyse_gbsp(m, options);
    CHECK(r.failures.empty());
    CHECK(r.dark_luxels == 0);
    CHECK(r.min_luxel >= 15.9);  // the map's _minlight
    CHECK(r.spawns == 1);
    CHECK(r.spawns_in_solid == 0);
    CHECK(r.spawn_visible_percent < 100.0);

    ValidateOptions bright = options;  // the light floor of a budget profile
    bright.light_floor = 0.22 * 128.0;
    const GbspReport dark = analyse_gbsp(m, bright);
    CHECK(dark.dark_luxels > 0);
    CHECK(dark.failures.size() == 1);
    options.require_navmesh = true;
    const GbspReport nav = analyse_gbsp(m, options);
    REQUIRE(nav.failures.size() == 1);
    CHECK(nav.failures[0].find("has none") != std::string::npos);
}

TEST_CASE("fixture: conversion is deterministic, checks the source map and falls back to gray light") {
    const Fixture& f = fixture();
    CHECK((convert_bsp(f.bsp, f.map, f.materials, convert_options(3)).file == f.result.file));

    ConvertOptions options = convert_options(2);
    options.light_grid = false;
    const auto error_of = [&](const Bsp2File& bsp, const MapFile& map) {
        try {
            (void)convert_bsp(bsp, map, f.materials, options);
        } catch (const Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(error_of(f.bsp, f.map).empty());
    // The brush entities of the source must be those of the BSP: not one of another class, one less or one more.
    MapFile changed = f.map;
    const auto door = std::find_if(changed.entities.begin(), changed.entities.end(),
                                   [](const MapEntity& e) { return e.classname() == "func_door"; });
    REQUIRE(door != changed.entities.end());
    const MapEntity copy = *door;
    door->set("classname", "func_wall");
    CHECK_FALSE(error_of(f.bsp, changed).empty());
    changed.entities.erase(door);
    CHECK_FALSE(error_of(f.bsp, changed).empty());
    changed.entities.push_back(copy);
    changed.entities.push_back(copy);
    CHECK_FALSE(error_of(f.bsp, changed).empty());

    // Texture vectors that are finite, but give a coordinate that is not: an error, not a map the engine rejects.
    Bsp2File overflow = f.bsp;
    Bsp2TexInfo& info = overflow.texinfo[static_cast<size_t>(overflow.faces[0].texinfo)];
    for (int c = 0; c < 3; ++c) info.vecs[1][c] = 3.0e38f;
    const std::string message = error_of(overflow, f.map);
    CHECK(message.find("fails the engine's validation") != std::string::npos);
    CHECK(message.find("not finite") != std::string::npos);

    Bsp2File gray = f.bsp;
    gray.rgb_lighting.clear();
    gray.has_rgb = false;
    grim::BspMap m;
    load(m, convert_bsp(gray, f.map, f.materials, options).file);
    CHECK_FALSE((m.header().flags & gb::kHeaderHasColorLight));
    CHECK_FALSE(m.has_light_grid());
    const grim::Span<const u8> layer = m.face_lightmap_layer(0, 0);
    REQUIRE(!layer.empty());
    CHECK(layer[0] == layer[1]);
    CHECK(layer[1] == layer[2]);
}

TEST_CASE("fixture: overlapping lightmaps are an error that names the texture, also one the file does not have") {
    const Fixture& f = fixture();
    // Two lit faces; the second one's light data starts inside the first one's.
    Bsp2File bsp = f.bsp;
    std::vector<size_t> lit;
    for (size_t i = 0; i < bsp.faces.size() && lit.size() < 2; ++i) {
        const u32 flags = static_cast<u32>(bsp.texinfo[static_cast<size_t>(bsp.faces[i].texinfo)].flags);
        if (bsp.faces[i].lightofs >= 0 && bsp.faces[i].styles[0] != 255 && !(flags & q1::kTexSpecial)) lit.push_back(i);
    }
    REQUIRE(lit.size() == 2);
    bsp.faces[lit[1]].lightofs = bsp.faces[lit[0]].lightofs + 1;
    // The first one gets a texinfo of its own.
    const Bsp2TexInfo info = bsp.texinfo[static_cast<size_t>(bsp.faces[lit[0]].texinfo)];
    bsp.faces[lit[0]].texinfo = static_cast<i32>(bsp.texinfo.size());
    bsp.texinfo.push_back(info);
    const auto error_with_miptex = [&](i32 miptex) {
        bsp.texinfo.back().miptex = miptex;
        try {
            (void)convert_bsp(bsp, f.map, f.materials, convert_options(1));
        } catch (const Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    const std::string& name = bsp.miptex[static_cast<size_t>(info.miptex)].name;
    CHECK(error_with_miptex(info.miptex).find("overlap in the lighting lump") != std::string::npos);
    CHECK(error_with_miptex(info.miptex).find(name + " at (") != std::string::npos);
    // read_bsp2 accepts a number without a texture: such faces get the "unknown" material.
    for (const i32 miptex : {-1, static_cast<i32>(bsp.miptex.size()), 0x7FFFFFF0}) {
        CAPTURE(miptex);
        CHECK(error_with_miptex(miptex).find("unknown at (") != std::string::npos);
    }
}

TEST_CASE("fixture: lightmap extents round outward to 16 units") {
    const f32 vecs[2][4] = {{1, 0, 0, 0}, {0, -1, 0, 0}};
    const auto extents = [&](double x0, double x1, double y) {
        return compute_lightmap_extents({DVec3(x0, 0, 0), DVec3(x1, 0, 0), DVec3(x1, y, 0)}, vecs);
    };
    const LightmapExtents exact = extents(0, 64, -32);
    CHECK(exact.tex_min[0] == 0);
    CHECK(exact.width == 5);  // 64 / 16 + 1
    CHECK(exact.height == 3);
    CHECK(extents(8, 40, -8).tex_min[0] == 0);
    CHECK(extents(8, 40, -8).width == 4);  // 0 .. 48
}

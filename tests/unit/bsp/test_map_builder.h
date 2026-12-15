// Builds a small synthetic .gbsp in memory for the engine/bsp tests.
//
// World (model 0): the space is split by two planes
//   node 0: plane z = 0   (+Z)   front -> node 1, back -> leaf 0 (solid)
//   node 1: plane x = 0   (+X)   front -> leaf 1 (cluster 0), back -> leaf 2 (cluster 1)
//   leaf 3 (cluster 2) is not referenced by the tree (only via the PVS).
// PVS: cluster 0 sees {0, 1}; cluster 1 sees {0, 1, 2}; cluster 2 sees {2}.
// Two quads (floor faces at z = 0 for x < 0 and x > 0), one lit with style 0
// on a static page and one with styles {0, 1} on a dynamic page; one brush
// (a 64 cube) for model 0 and one brush entity model "*1" with one brush; a
// 3 x 2 x 2 light grid with one solid cell.
#pragma once

#include <cstring>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/core/array.h"

namespace bsp_test {

namespace gbsp = grim::gbsp;
using grim::GbspWriter;

inline gbsp::Plane make_plane(float nx, float ny, float nz, float d) {
    gbsp::Plane p{};
    p.normal[0] = nx;
    p.normal[1] = ny;
    p.normal[2] = nz;
    p.dist = d;
    p.type = (nx == 1.0f) ? 0u : (ny == 1.0f) ? 1u : (nz == 1.0f) ? 2u : 3u;
    return p;
}

inline void set3(float* dst, float a, float b, float c) {
    dst[0] = a;
    dst[1] = b;
    dst[2] = c;
}

struct TestMapData {
    std::string entities;
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Material> materials;
    std::vector<gbsp::Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<gbsp::Face> faces;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs;
    std::vector<uint32_t> leaf_faces;
    std::vector<gbsp::Model> models;
    std::vector<gbsp::Brush> brushes;
    std::vector<gbsp::BrushSide> brush_sides;
    std::vector<gbsp::LightmapPage> pages;
    std::vector<uint8_t> lightmaps;
    std::vector<uint8_t> pvs_rows;  // decompressed
    uint32_t num_clusters = 3;
    gbsp::LightGridHeader grid{};
    std::vector<gbsp::LightGridCell> cells;
};

inline TestMapData make_test_map_data() {
    TestMapData d;
    d.entities =
        "{\n\"classname\" \"worldspawn\"\n\"message\" \"unit test\"\n}\n"
        "{\n\"classname\" \"info_player_start\"\n\"origin\" \"-64 32 40\"\n\"angle\" \"90\"\n}\n"
        "{\n\"classname\" \"func_door\"\n\"model\" \"*1\"\n\"speed\" \"100\"\n}\n";

    d.planes.push_back(make_plane(0, 0, 1, 0));  // 0: z = 0
    d.planes.push_back(make_plane(1, 0, 0, 0));  // 1: x = 0
    // Cube brush planes (64 cube at 100..164 on every axis), outward normals.
    d.planes.push_back(make_plane(1, 0, 0, 164));    // 2
    d.planes.push_back(make_plane(-1, 0, 0, -100));  // 3
    d.planes.push_back(make_plane(0, 1, 0, 164));    // 4
    d.planes.push_back(make_plane(0, -1, 0, -100));  // 5
    d.planes.push_back(make_plane(0, 0, 1, 164));    // 6
    d.planes.push_back(make_plane(0, 0, -1, -100));  // 7

    gbsp::Material m{};
    std::strcpy(m.name, "gb_floor");
    m.width = m.height = 128;
    d.materials.push_back(m);

    // Two quads on z = 0: x in [-128, 0] and [0, 128], y in [0, 128].
    for (int q = 0; q < 2; ++q) {
        const float x0 = q == 0 ? -128.0f : 0.0f;
        const uint32_t base = static_cast<uint32_t>(d.vertices.size());
        const float xs[4] = {x0, x0 + 128, x0 + 128, x0};
        const float ys[4] = {0, 0, 128, 128};
        for (int k = 0; k < 4; ++k) {
            gbsp::Vertex v{};
            set3(v.pos, xs[k], ys[k], 0.0f);
            v.uv[0] = xs[k] / 128.0f;
            v.uv[1] = ys[k] / 128.0f;
            set3(v.normal, 0, 0, 1);
            d.vertices.push_back(v);
        }
        const uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
        gbsp::Face f{};
        f.first_index = static_cast<uint32_t>(d.indices.size());
        for (uint32_t i : idx) d.indices.push_back(base + i);
        f.num_indices = 6;
        f.first_vertex = base;
        f.num_vertices = 4;
        f.plane = 0;
        f.material = 0;
        f.lm_page = q;
        f.lm_x = 1;
        f.lm_y = 1;
        f.lm_w = 9;
        f.lm_h = 9;
        f.lm_offset = static_cast<uint32_t>(d.lightmaps.size());
        std::memset(f.styles, gbsp::kStyleUnused, sizeof(f.styles));
        f.styles[0] = 0;
        if (q == 1) f.styles[1] = 1;
        const uint32_t layers = q == 1 ? 2 : 1;
        for (uint32_t i = 0; i < 9u * 9u * 3u * layers; ++i) d.lightmaps.push_back(static_cast<uint8_t>(40 + q * 20));
        set3(f.mins, x0, 0, 0);
        set3(f.maxs, x0 + 128, 128, 0);
        f.tex_vecs[0][0] = 1.0f / 128;
        f.tex_vecs[1][1] = 1.0f / 128;
        d.faces.push_back(f);
    }
    d.pages.push_back(gbsp::LightmapPage{64, 64, 0});
    d.pages.push_back(gbsp::LightmapPage{64, 64, gbsp::kPageDynamic});

    // Tree.
    gbsp::Node n0{};
    n0.plane = 0;
    n0.children[0] = 1;
    n0.children[1] = -1;  // leaf 0
    set3(n0.mins, -1024, -1024, -1024);
    set3(n0.maxs, 1024, 1024, 1024);
    gbsp::Node n1{};
    n1.plane = 1;
    n1.children[0] = -(1 + 1);  // leaf 1
    n1.children[1] = -(2 + 1);  // leaf 2
    set3(n1.mins, -1024, -1024, 0);
    set3(n1.maxs, 1024, 1024, 1024);
    d.nodes = {n0, n1};

    auto leaf = [](uint32_t contents, int32_t cluster, uint32_t first, uint32_t count) {
        gbsp::Leaf l{};
        l.contents = contents;
        l.cluster = cluster;
        set3(l.mins, -1024, -1024, -1024);
        set3(l.maxs, 1024, 1024, 1024);
        l.first_leaf_face = first;
        l.num_leaf_faces = count;
        return l;
    };
    d.leaf_faces = {1, 0};
    d.leafs.push_back(leaf(gbsp::kContentsSolid, -1, 0, 0));
    d.leafs.push_back(leaf(gbsp::kContentsEmpty, 0, 0, 1));  // x >= 0: face 1
    d.leafs.push_back(leaf(gbsp::kContentsEmpty, 1, 1, 1));  // x < 0: face 0
    d.leafs.push_back(leaf(gbsp::kContentsWater, 2, 0, 0));

    // PVS rows (1 byte each).
    d.pvs_rows = {0x03, 0x07, 0x04};

    // Brushes: model 0 owns brush 0 (cube), model 1 owns brush 1 (same planes).
    for (uint32_t b = 0; b < 2; ++b) {
        gbsp::Brush br{};
        br.first_side = static_cast<uint32_t>(d.brush_sides.size());
        br.num_sides = 6;
        br.contents = gbsp::kContentsSolid;
        set3(br.mins, 100, 100, 100);
        set3(br.maxs, 164, 164, 164);
        for (uint32_t s = 0; s < 6; ++s) d.brush_sides.push_back(gbsp::BrushSide{2 + s, 0});
        d.brushes.push_back(br);
    }

    gbsp::Model world{};
    set3(world.mins, -128, 0, 0);
    set3(world.maxs, 164, 164, 164);
    world.first_face = 0;
    world.num_faces = 2;
    world.first_brush = 0;
    world.num_brushes = 1;
    world.head_node = 0;
    gbsp::Model door{};
    set3(door.mins, 100, 100, 100);
    set3(door.maxs, 164, 164, 164);
    door.first_face = 2;
    door.num_faces = 0;
    door.first_brush = 1;
    door.num_brushes = 1;
    door.head_node = -1;
    d.models = {world, door};

    // Light grid: 3 x 2 x 2 cells of 64 x 64 x 128 starting at (-64, 0, 64).
    set3(d.grid.origin, -64, 0, 64);
    set3(d.grid.cell_size, 64, 64, 128);
    d.grid.dims[0] = 3;
    d.grid.dims[1] = 2;
    d.grid.dims[2] = 2;
    for (uint32_t i = 0; i < 12; ++i) {
        gbsp::LightGridCell c{};
        const uint8_t v = static_cast<uint8_t>(32 + 8 * i);
        c.ambient[0] = c.ambient[1] = c.ambient[2] = v;
        c.directed[0] = 64;
        c.directed[1] = 64;
        c.directed[2] = 64;
        c.dir_lat = 0;  // straight up
        c.dir_lon = 128;
        d.cells.push_back(c);
    }
    d.cells[11] = gbsp::LightGridCell{};  // solid cell (x=2, y=1, z=1)
    return d;
}

inline void write_test_map(const TestMapData& d, grim::Array<uint8_t>& out, uint32_t flags = gbsp::kHeaderHasVis) {
    GbspWriter w;
    w.set_flags(flags);
    w.set_source("unit_test", 0x1234);
    w.set_entities(d.entities);
    w.set_planes(d.planes);
    w.set_materials(d.materials);
    w.set_vertices(d.vertices);
    w.set_indices(d.indices);
    w.set_faces(d.faces);
    w.set_nodes(d.nodes);
    w.set_leafs(d.leafs);
    w.set_leaf_faces(d.leaf_faces);
    w.set_models(d.models);
    w.set_brushes(d.brushes);
    w.set_brush_sides(d.brush_sides);
    w.set_lightmap_pages(d.pages);
    w.set_lightmaps(d.lightmaps);
    w.set_visibility_rows(d.num_clusters, d.pvs_rows);
    w.set_light_grid(d.grid, d.cells);
    const grim::Status st = w.write(out);
    (void)st;
}

}  // namespace bsp_test

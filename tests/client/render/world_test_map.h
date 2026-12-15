// Synthetic .gbsp maps for the world renderer tests (GbspWriter -> BspMap).
//
// Three rooms along -X, each a leaf/cluster of the world tree:
//
//   node 0: x = 0     front (x >= 0)  -> leaf 1 (room A, cluster 0)
//                     back            -> node 1
//   node 1: x = -512  front (x >= -512) -> leaf 2 (room B, cluster 1)
//                     back              -> leaf 3 (room C, cluster 2)
//   leaf 0: the shared solid leaf (not reached by the tree: the map has no
//           real solid region, the PVS decides visibility).
//
//   room A: x 0..512,      y -256..256, z 0..256
//   room B: x -512..0
//   room C: x -1024..-512
//   PVS: A sees {A, B}; B sees {A, B, C}; C sees {B, C}.
//
// Faces are axis-aligned quads (two CCW triangles seen from the front).
// Model 1 (a "door" in room A) owns its own faces; room A's leaf also lists
// one of them, which the world pass must ignore.
#pragma once

#include <cstring>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/array.h"

namespace world_test {

namespace gbsp = grim::gbsp;
using grim::GbspWriter;

struct MapData {
    std::string entities =
        "{\n\"classname\" \"worldspawn\"\n\"skyname\" \"sky_test\"\n\"fog_color\" \"64 32 16\"\n"
        "\"fog_start\" \"100\"\n\"fog_end\" \"1100\"\n}\n"
        "{\n\"classname\" \"info_player_start\"\n\"origin\" \"256 0 36\"\n}\n"
        "{\n\"classname\" \"func_door\"\n\"model\" \"*1\"\n}\n"
        "{\n\"classname\" \"env_fog_plane\"\n\"origin\" \"0 0 32\"\n\"fog_height\" \"24\"\n\"fog_density\" "
        "\"0.02\"\n}\n";
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Material> materials;
    std::vector<gbsp::Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<gbsp::Face> faces;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs;
    std::vector<uint32_t> leaf_faces;
    std::vector<gbsp::Model> models;
    std::vector<gbsp::LightmapPage> pages;
    std::vector<uint8_t> lightmaps;
    std::vector<uint8_t> pvs_rows;
    uint32_t num_clusters = 3;

    uint32_t add_plane(float nx, float ny, float nz, float d) {
        gbsp::Plane p{};
        p.normal[0] = nx;
        p.normal[1] = ny;
        p.normal[2] = nz;
        p.dist = d;
        p.type = (nx == 1.0f) ? 0u : (ny == 1.0f) ? 1u : (nz == 1.0f) ? 2u : 3u;
        planes.push_back(p);
        return static_cast<uint32_t>(planes.size() - 1);
    }

    uint32_t add_material(const char* name, uint32_t flags) {
        gbsp::Material m{};
        std::strncpy(m.name, name, sizeof(m.name) - 1);
        m.width = m.height = 64;
        m.flags = flags;
        materials.push_back(m);
        return static_cast<uint32_t>(materials.size() - 1);
    }

    // Quad with corners c0..c3 counter-clockwise seen from the front (the
    // side `normal` points to). Returns the face index.
    uint32_t add_quad(const float c[4][3], const float normal[3], uint32_t material, int32_t lm_page = -1,
                      uint32_t face_flags = 0) {
        // Plane through c0 with the given (axis-aligned, unit) normal.
        const float d = normal[0] * c[0][0] + normal[1] * c[0][1] + normal[2] * c[0][2];
        const uint32_t plane = add_plane(normal[0], normal[1], normal[2], d);
        gbsp::Face f{};
        f.first_vertex = static_cast<uint32_t>(vertices.size());
        f.num_vertices = 4;
        f.first_index = static_cast<uint32_t>(indices.size());
        f.num_indices = 6;
        f.plane = plane;
        f.material = material;
        f.flags = face_flags;
        f.lm_page = lm_page;
        f.lm_offset = gbsp::kNone;
        std::memset(f.styles, gbsp::kStyleUnused, sizeof(f.styles));
        for (int k = 0; k < 3; ++k) {
            f.mins[k] = 1e30f;
            f.maxs[k] = -1e30f;
        }
        for (int i = 0; i < 4; ++i) {
            gbsp::Vertex v{};
            for (int k = 0; k < 3; ++k) {
                v.pos[k] = c[i][k];
                v.normal[k] = normal[k];
                if (c[i][k] < f.mins[k]) f.mins[k] = c[i][k];
                if (c[i][k] > f.maxs[k]) f.maxs[k] = c[i][k];
            }
            vertices.push_back(v);
        }
        const uint32_t tri[6] = {0, 1, 2, 0, 2, 3};
        for (uint32_t t : tri) indices.push_back(f.first_vertex + t);
        faces.push_back(f);
        return static_cast<uint32_t>(faces.size() - 1);
    }

    // Floor quad (normal +Z) at height z over [x0, x1] x [y0, y1].
    uint32_t add_floor(float x0, float x1, float y0, float y1, float z, uint32_t material, int32_t lm_page = -1,
                       uint32_t face_flags = 0) {
        const float c[4][3] = {{x0, y0, z}, {x1, y0, z}, {x1, y1, z}, {x0, y1, z}};
        const float n[3] = {0, 0, 1};
        return add_quad(c, n, material, lm_page, face_flags);
    }
    // Ceiling quad (normal -Z).
    uint32_t add_ceiling(float x0, float x1, float y0, float y1, float z, uint32_t material, int32_t lm_page = -1,
                         uint32_t face_flags = 0) {
        const float c[4][3] = {{x0, y0, z}, {x0, y1, z}, {x1, y1, z}, {x1, y0, z}};
        const float n[3] = {0, 0, -1};
        return add_quad(c, n, material, lm_page, face_flags);
    }
    // Wall at x = x0 facing -X (normal (-1, 0, 0)), y0..y1, z0..z1.
    uint32_t add_wall_neg_x(float x0, float y0, float y1, float z0, float z1, uint32_t material, int32_t lm_page = -1) {
        const float c[4][3] = {{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}};
        const float n[3] = {-1, 0, 0};
        return add_quad(c, n, material, lm_page);
    }
    // Wall at x = x0 facing +X.
    uint32_t add_wall_pos_x(float x0, float y0, float y1, float z0, float z1, uint32_t material, int32_t lm_page = -1) {
        const float c[4][3] = {{x0, y0, z0}, {x0, y1, z0}, {x0, y1, z1}, {x0, y0, z1}};
        const float n[3] = {1, 0, 0};
        return add_quad(c, n, material, lm_page);
    }

    // Lightmap block for face f: w x h luxels at (x, y) of `page`, layers
    // filled by fn(layer, s, t, channel) -> byte; styles in order.
    template <typename Fn>
    void set_lightmap(uint32_t f, int32_t page, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      std::vector<uint8_t> styles, Fn fn) {
        gbsp::Face& face = faces[f];
        face.lm_page = page;
        face.lm_x = x;
        face.lm_y = y;
        face.lm_w = w;
        face.lm_h = h;
        face.lm_offset = static_cast<uint32_t>(lightmaps.size());
        std::memset(face.styles, gbsp::kStyleUnused, sizeof(face.styles));
        for (size_t l = 0; l < styles.size(); ++l) face.styles[l] = styles[l];
        for (uint32_t l = 0; l < styles.size(); ++l) {
            for (uint32_t t = 0; t < h; ++t) {
                for (uint32_t s = 0; s < w; ++s) {
                    for (uint32_t ch = 0; ch < 3; ++ch) lightmaps.push_back(fn(l, s, t, ch));
                }
            }
        }
    }

    grim::Status write(grim::Array<uint8_t>& out) {
        GbspWriter w;
        w.set_flags(gbsp::kHeaderHasVis | gbsp::kHeaderHasColorLight);
        w.set_source("world_test", 1);
        w.set_entities(entities);
        w.set_planes(planes);
        w.set_materials(materials);
        w.set_vertices(vertices);
        w.set_indices(indices);
        w.set_faces(faces);
        w.set_nodes(nodes);
        w.set_leafs(leafs);
        w.set_leaf_faces(leaf_faces);
        w.set_models(models);
        w.set_lightmap_pages(pages);
        w.set_lightmaps(lightmaps);
        w.set_visibility_rows(num_clusters, pvs_rows);
        return w.write(out);
    }
};

inline void set3(float* dst, float a, float b, float c) {
    dst[0] = a;
    dst[1] = b;
    dst[2] = c;
}

// Face indices of the three-room map (see the top of the file).
struct Rooms {
    uint32_t mat_floor, mat_wall, mat_grate, mat_sky, mat_water;
    uint32_t a_floor_0, a_floor_1, a_floor_wall_p1, a_wall_east, a_wall_back, a_ceiling, a_grate;
    uint32_t b_floor, b_sky;
    uint32_t c_floor, c_water_near, c_water_far;
    uint32_t door_face;
};

// Builds the three-room map. Room A has floors with two materials on two
// pages, an east wall facing into the room (x = 512, -X normal), the back
// side of that wall (facing +X, out of the room), a ceiling and an
// alpha-tested grate; room B a floor and a sky ceiling; room C a floor and
// two water surfaces at different distances; model 1 a door face in A.
inline Rooms build_rooms(MapData& d) {
    Rooms r{};
    r.mat_floor = d.add_material("gb_floor", 0);
    r.mat_wall = d.add_material("gb_wall", 0);
    r.mat_grate = d.add_material("{grate1", gbsp::kMatAlphaTest);
    r.mat_sky = d.add_material("sky_dusk", gbsp::kMatSky);
    r.mat_water = d.add_material("*water1", gbsp::kMatLiquid);
    d.pages.push_back(gbsp::LightmapPage{64, 64, 0});
    d.pages.push_back(gbsp::LightmapPage{64, 64, gbsp::kPageDynamic});

    // Room A (x 0..512).
    r.a_floor_0 = d.add_floor(0, 256, -256, 0, 0, r.mat_floor, 0);
    r.a_floor_1 = d.add_floor(256, 512, -256, 0, 0, r.mat_floor, 1);
    r.a_floor_wall_p1 = d.add_floor(0, 512, 0, 256, 0, r.mat_wall, 1);
    r.a_wall_east = d.add_wall_neg_x(512, -256, 256, 0, 256, r.mat_wall, 0);
    r.a_wall_back = d.add_wall_pos_x(512, -256, 256, 0, 256, r.mat_wall, 0);
    r.a_ceiling = d.add_ceiling(0, 512, -256, 256, 256, r.mat_wall, 0);
    r.a_grate = d.add_wall_neg_x(400, -64, 64, 0, 128, r.mat_grate, 0);
    // Room B (x -512..0).
    r.b_floor = d.add_floor(-512, 0, -256, 256, 0, r.mat_floor, 0);
    r.b_sky = d.add_ceiling(-512, 0, -256, 256, 256, r.mat_sky, -1, gbsp::kFaceSky | gbsp::kFaceNoLight);
    // Room C (x -1024..-512).
    r.c_floor = d.add_floor(-1024, -512, -256, 256, 0, r.mat_floor, 0);
    r.c_water_near = d.add_floor(-640, -512, -256, 256, 16, r.mat_water, -1, gbsp::kFaceLiquid | gbsp::kFaceNoLight);
    r.c_water_far = d.add_floor(-1024, -896, -256, 256, 16, r.mat_water, -1, gbsp::kFaceLiquid | gbsp::kFaceNoLight);
    // Model 1: a door (one face facing -X) inside room A.
    r.door_face = d.add_wall_neg_x(300, -32, 32, 0, 96, r.mat_wall, 0);

    // Static lightmap blocks for every lit world face (1 layer of 128).
    uint16_t x = 1;
    for (uint32_t f :
         {r.a_floor_0, r.a_wall_east, r.a_wall_back, r.a_ceiling, r.a_grate, r.b_floor, r.c_floor, r.door_face}) {
        d.set_lightmap(f, 0, x, 1, 2, 2, {0}, [](uint32_t, uint32_t, uint32_t, uint32_t) { return uint8_t(128); });
        x = static_cast<uint16_t>(x + 4);
    }
    d.set_lightmap(r.a_floor_1, 1, 1, 1, 2, 2, {0, 1},
                   [](uint32_t l, uint32_t, uint32_t, uint32_t) { return uint8_t(l == 0 ? 64 : 32); });
    d.set_lightmap(r.a_floor_wall_p1, 1, 5, 1, 2, 2, {0, 2}, [](uint32_t, uint32_t, uint32_t, uint32_t) {
        return uint8_t(64);  // both styles at 64
    });

    // Tree.
    const uint32_t px0 = d.add_plane(1, 0, 0, 0);
    const uint32_t pxb = d.add_plane(1, 0, 0, -512);
    gbsp::Node n0{};
    n0.plane = px0;
    n0.children[0] = -(1 + 1);  // leaf 1
    n0.children[1] = 1;         // node 1
    set3(n0.mins, -1024, -256, 0);
    set3(n0.maxs, 512, 256, 256);
    gbsp::Node n1{};
    n1.plane = pxb;
    n1.children[0] = -(2 + 1);  // leaf 2
    n1.children[1] = -(3 + 1);  // leaf 3
    set3(n1.mins, -1024, -256, 0);
    set3(n1.maxs, 0, 256, 256);
    d.nodes = {n0, n1};

    auto leaf = [](uint32_t contents, int32_t cluster, float x0, float x1, uint32_t first, uint32_t count) {
        gbsp::Leaf l{};
        l.contents = contents;
        l.cluster = cluster;
        set3(l.mins, x0, -256, 0);
        set3(l.maxs, x1, 256, 256);
        l.first_leaf_face = first;
        l.num_leaf_faces = count;
        return l;
    };
    // Leaf face lists: A (with the door face, which must be ignored), B, C.
    // The east wall is also referenced by room B's list (a face in two leafs).
    const std::vector<uint32_t> a = {r.a_floor_0,   r.a_floor_1, r.a_floor_wall_p1, r.a_wall_east,
                                     r.a_wall_back, r.a_ceiling, r.a_grate,         r.door_face};
    const std::vector<uint32_t> b = {r.b_floor, r.b_sky, r.a_wall_east};
    const std::vector<uint32_t> c = {r.c_floor, r.c_water_near, r.c_water_far};
    d.leaf_faces.insert(d.leaf_faces.end(), a.begin(), a.end());
    d.leaf_faces.insert(d.leaf_faces.end(), b.begin(), b.end());
    d.leaf_faces.insert(d.leaf_faces.end(), c.begin(), c.end());
    gbsp::Leaf solid = leaf(gbsp::kContentsSolid, -1, -1024, 512, 0, 0);
    d.leafs.push_back(solid);
    d.leafs.push_back(leaf(0, 0, 0, 512, 0, static_cast<uint32_t>(a.size())));
    d.leafs.push_back(leaf(0, 1, -512, 0, static_cast<uint32_t>(a.size()), static_cast<uint32_t>(b.size())));
    d.leafs.push_back(leaf(gbsp::kContentsWater, 2, -1024, -512, static_cast<uint32_t>(a.size() + b.size()),
                           static_cast<uint32_t>(c.size())));

    // PVS rows (1 byte each): A sees A,B; B sees all; C sees B,C.
    d.pvs_rows = {0x03, 0x07, 0x06};

    // Models: world = every face but the door; door = the last face.
    gbsp::Model world{};
    set3(world.mins, -1024, -256, 0);
    set3(world.maxs, 512, 256, 256);
    world.first_face = 0;
    world.num_faces = r.door_face;
    world.head_node = 0;
    gbsp::Model door{};
    set3(door.mins, 300, -32, 0);
    set3(door.maxs, 300, 32, 96);
    door.first_face = r.door_face;
    door.num_faces = 1;
    door.head_node = -1;
    d.models = {world, door};
    return r;
}

// Loads `d` into `map`; returns false on failure.
inline bool load(MapData& d, grim::BspMap& map) {
    grim::Array<uint8_t> file(grim::MemTag::Temp);
    if (!d.write(file)) return false;
    return static_cast<bool>(map.load(file.span(), grim::MemTag::Temp, "world_test"));
}

}  // namespace world_test

// A synthetic .gbsp map for the world renderer tests: three rooms along the x axis, split by the planes x = 0 and
// x = -512 (all y -256..256, z 0..256):
//   A (x 0..512, cluster 0) sees A and B     floors on pages 0 and 1, walls, a grate, a door (brush model 1)
//   B (x -512..0, cluster 1) sees all        floor and a sky ceiling; its leaf also lists A's east wall
//   C (x -1024..-512, cluster 2) sees B, C   floor and two water surfaces, under water
#pragma once

#include <algorithm>
#include <cstring>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/array.h"

namespace world_test {

namespace gbsp = grim::gbsp;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u8;

inline void set3(float* dst, float a, float b, float c) {
    dst[0] = a;
    dst[1] = b;
    dst[2] = c;
}

struct MapData {
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Material> materials;
    std::vector<gbsp::Vertex> vertices;
    std::vector<u32> indices;
    std::vector<gbsp::Face> faces;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs;
    std::vector<u32> leaf_faces;
    std::vector<gbsp::Model> models;
    std::vector<gbsp::LightmapPage> pages;
    std::vector<u8> lightmaps;
    std::vector<u8> pvs_rows;

    u32 add_plane(u32 axis, float sign, float dist) {
        gbsp::Plane p{};
        p.normal[axis] = sign;
        p.dist = dist;
        p.type = sign > 0.0f ? axis : 3u;
        planes.push_back(p);
        return static_cast<u32>(planes.size() - 1);
    }

    u32 add_material(const char* name, u32 flags) {
        gbsp::Material m{};
        std::strncpy(m.name, name, sizeof(m.name) - 1);
        m.width = m.height = 64;
        m.flags = flags;
        materials.push_back(m);
        return static_cast<u32>(materials.size() - 1);
    }

    // Rectangle in the plane `axis` = at that faces `sign` along it, over [b0, b1] x [c0, c1] of the next two axes
    // (axis 2: x and y; axis 0: y and z). Returns the face index.
    u32 add_rect(u32 axis, float sign, float at, float b0, float b1, float c0, float c1, u32 material, u32 flags = 0) {
        gbsp::Face f{};
        f.first_vertex = static_cast<u32>(vertices.size());
        f.num_vertices = 4;
        f.first_index = static_cast<u32>(indices.size());
        f.num_indices = 6;
        f.plane = add_plane(axis, sign, sign * at);
        f.material = material;
        f.flags = flags;
        f.lm_page = -1;
        f.lm_offset = gbsp::kNone;
        std::memset(f.styles, gbsp::kStyleUnused, sizeof(f.styles));
        const u32 b = (axis + 1) % 3, c = (axis + 2) % 3;
        f.mins[axis] = f.maxs[axis] = at;
        f.mins[b] = b0;
        f.maxs[b] = b1;
        f.mins[c] = c0;
        f.maxs[c] = c1;
        const float corners[4][2] = {{b0, c0}, {b1, c0}, {b1, c1}, {b0, c1}};
        for (u32 i = 0; i < 4; ++i) {
            const float* corner = corners[sign > 0.0f ? i : (4 - i) % 4];  // counter-clockwise from the front
            gbsp::Vertex v{};
            v.pos[axis] = at;
            v.pos[b] = corner[0];
            v.pos[c] = corner[1];
            v.normal[axis] = sign;
            vertices.push_back(v);
        }
        for (const u32 t : {0u, 1u, 2u, 0u, 2u, 3u}) indices.push_back(f.first_vertex + t);
        faces.push_back(f);
        return static_cast<u32>(faces.size() - 1);
    }

    // Gives face f a block of w x h luxels at (x, y) of `page`, one layer per style: fn(layer, s, t, channel) -> byte.
    template <typename Fn>
    void set_lightmap(u32 f, i32 page, u16 x, u16 y, u16 w, u16 h, const std::vector<u8>& styles, Fn fn) {
        gbsp::Face& face = faces[f];
        face.lm_page = page;
        face.lm_x = x;
        face.lm_y = y;
        face.lm_w = w;
        face.lm_h = h;
        face.lm_offset = static_cast<u32>(lightmaps.size());
        std::memset(face.styles, gbsp::kStyleUnused, sizeof(face.styles));
        std::copy(styles.begin(), styles.end(), face.styles);
        for (u32 i = 0; i < styles.size() * w * h * 3; ++i) {
            lightmaps.push_back(fn(i / (w * h * 3u), i / 3 % w, i / 3 / w % h, i % 3));
        }
    }

    void add_leaf(u32 contents, i32 cluster, float x0, float x1, const std::vector<u32>& face_list) {
        gbsp::Leaf l{};
        l.contents = contents;
        l.cluster = cluster;
        set3(l.mins, x0, -256, 0);
        set3(l.maxs, x1, 256, 256);
        l.first_leaf_face = static_cast<u32>(leaf_faces.size());
        l.num_leaf_faces = static_cast<u32>(face_list.size());
        leaf_faces.insert(leaf_faces.end(), face_list.begin(), face_list.end());
        leafs.push_back(l);
    }

    void add_node(float split_x, i32 front, i32 back) {
        gbsp::Node n{};
        n.plane = add_plane(0, 1.0f, split_x);
        n.children[0] = front;
        n.children[1] = back;
        set3(n.mins, -1024, -256, 0);
        set3(n.maxs, 512, 256, 256);
        nodes.push_back(n);
    }

    void add_model(u32 first_face, u32 num_faces, i32 head_node) {
        gbsp::Model m{};
        for (int k = 0; k < 3; ++k) m.mins[k] = 1e30f, m.maxs[k] = -1e30f;
        for (u32 f = first_face; f < first_face + num_faces; ++f) {
            for (int k = 0; k < 3; ++k) {
                m.mins[k] = std::min(m.mins[k], faces[f].mins[k]);
                m.maxs[k] = std::max(m.maxs[k], faces[f].maxs[k]);
            }
        }
        m.first_face = first_face;
        m.num_faces = num_faces;
        m.head_node = head_node;
        models.push_back(m);
    }

    bool load(grim::BspMap& map) const {
        grim::GbspWriter w;
        w.set_flags(gbsp::kHeaderHasVis | gbsp::kHeaderHasColorLight);
        w.set_source("world_test", 1);
        w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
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
        w.set_visibility_rows(static_cast<u32>(pvs_rows.size()), pvs_rows);
        grim::Array<u8> file(grim::MemTag::Temp);
        return w.write(file).ok() && map.load(file.span(), grim::MemTag::Temp, "world_test").ok();
    }
};

// Face indices of the three rooms.
struct Rooms {
    u32 a_floor_0, a_floor_1, a_floor_wall_p1, a_wall_east, a_grate;
    u32 b_floor, b_sky;
    u32 c_floor, c_water_near, c_water_far;
    u32 door;
};

inline Rooms build_rooms(MapData& d) {
    const u32 floor = d.add_material("gb_floor", 0);
    const u32 wall = d.add_material("gb_wall", 0);
    const u32 grate = d.add_material("{grate1", gbsp::kMatAlphaTest);
    const u32 sky = d.add_material("sky_dusk", gbsp::kMatSky);
    const u32 water = d.add_material("*water1", gbsp::kMatLiquid);
    d.pages = {gbsp::LightmapPage{64, 64, 0}, gbsp::LightmapPage{64, 64, gbsp::kPageDynamic}};
    constexpr u32 kLiquid = gbsp::kFaceLiquid | gbsp::kFaceNoLight;

    Rooms r{};
    r.a_floor_0 = d.add_rect(2, 1, 0, 0, 256, -256, 0, floor);
    r.a_floor_1 = d.add_rect(2, 1, 0, 256, 512, -256, 0, floor);
    r.a_floor_wall_p1 = d.add_rect(2, 1, 0, 0, 512, 0, 256, wall);
    r.a_wall_east = d.add_rect(0, -1, 512, -256, 256, 0, 256, wall);
    const u32 a_wall_back = d.add_rect(0, 1, 512, -256, 256, 0, 256, wall);
    const u32 a_ceiling = d.add_rect(2, -1, 256, 0, 512, -256, 256, wall);
    r.a_grate = d.add_rect(0, -1, 400, -64, 64, 0, 128, grate);
    r.b_floor = d.add_rect(2, 1, 0, -512, 0, -256, 256, floor);
    r.b_sky = d.add_rect(2, -1, 256, -512, 0, -256, 256, sky, gbsp::kFaceSky | gbsp::kFaceNoLight);
    r.c_floor = d.add_rect(2, 1, 0, -1024, -512, -256, 256, floor);
    r.c_water_near = d.add_rect(2, 1, 16, -640, -512, -256, 256, water, kLiquid);
    r.c_water_far = d.add_rect(2, 1, 16, -1024, -896, -256, 256, water, kLiquid);
    r.door = d.add_rect(0, -1, 300, -32, 32, 0, 96, wall);

    // Page 0 is static, page 1 has styled layers.
    u16 x = 1;
    const auto grey = [](u32, u32, u32, u32) { return u8{128}; };
    for (const u32 f : {r.a_floor_0, r.a_wall_east, a_wall_back, a_ceiling, r.a_grate, r.b_floor, r.c_floor, r.door}) {
        d.set_lightmap(f, 0, x, 1, 2, 2, {0}, grey);
        x = static_cast<u16>(x + 4);
    }
    d.set_lightmap(r.a_floor_1, 1, 1, 1, 2, 2, {0, 1}, grey);
    d.set_lightmap(r.a_floor_wall_p1, 1, 5, 1, 2, 2, {0, 2}, grey);

    // Children: -(leaf + 1) or a node. Leaf 0 is solid; A's list has the door, which must be ignored.
    d.add_node(0, -2, 1);
    d.add_node(-512, -3, -4);
    d.add_leaf(gbsp::kContentsSolid, -1, -1024, 512, {});
    d.add_leaf(0, 0, 0, 512,
               {r.a_floor_0, r.a_floor_1, r.a_floor_wall_p1, r.a_wall_east, a_wall_back, a_ceiling, r.a_grate, r.door});
    d.add_leaf(0, 1, -512, 0, {r.b_floor, r.b_sky, r.a_wall_east});
    d.add_leaf(gbsp::kContentsWater, 2, -1024, -512, {r.c_floor, r.c_water_near, r.c_water_far});
    d.pvs_rows = {0x03, 0x07, 0x06};
    d.add_model(0, r.door, 0);
    d.add_model(r.door, 1, -1);
    return r;
}

}  // namespace world_test

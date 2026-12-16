// BSP2 (+ BSPX RGBLIGHTING / .lit) + .map source -> .gbsp.
//
// See docs/design/grimc.md for the full description. In short:
//   * faces: polygons from edges/surfedges (+ the model's origin offset for
//     origin-brush entities), wound counter-clockwise seen from the front,
//     fan-triangulated (a centroid fan when the polygon has collinear
//     T-junction vertices, so no triangle is degenerate) into one vertex and
//     index buffer; faces are 1:1 with the BSP faces, so model face ranges
//     and leaf faces keep their indices. Faces with kMatNoDraw materials are
//     kept (flagged kFaceNoDraw, plane/material/bounds valid) but get no
//     vertices or indices.
//   * lightmaps: per-face luxel blocks (Quake extents: 16 texels per luxel)
//     packed with a 1-luxel border into 1024^2 pages; faces using only style
//     0 on static pages, faces with any other style on kPageDynamic pages.
//     All layers' RGB samples are stored per face at lm_offset.
//   * nodes/leafs (world tree only), PVS (cluster = leaf - 1, rows
//     recompressed), contents mapped to gbsp bits, models, collision brushes
//     from the .map (paired with "*N" models and verified against the BSP
//     entity lump), entity text from the SOURCE map, light grid.
#pragma once

#include <string>
#include <vector>

#include "tools/grimc/bsp2.h"
#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"
#include "tools/grimc/navmesh_bake.h"

namespace grimc {

struct ConvertOptions {
    std::string name;       // map name stored in the header (source_name)
    fs::path textures_dir;  // PNG sizes for miptex entries without a size
    u32 page_size = 1024;
    bool light_grid = true;
    int threads = 0;
    // Bake the NavMesh lump for this agent (navmesh_bake.h); nullptr: no navmesh.
    const NavBakeOptions* nav = nullptr;
};

struct ConvertStats {
    size_t faces = 0, drawn_faces = 0, nodraw_faces = 0, lit_faces = 0, dynamic_faces = 0;
    size_t vertices = 0, triangles = 0, centroid_fans = 0;
    size_t materials = 0, planes = 0, nodes = 0, leafs = 0, clusters = 0;
    size_t models = 0, brushes = 0, brush_sides = 0, bevels = 0, degenerate_brushes = 0, excluded_brushes = 0;
    size_t static_pages = 0, dynamic_pages = 0, lightmap_bytes = 0;
    double avg_visible_clusters = 0;
    u32 grid_dims[3] = {0, 0, 0};
    size_t grid_solid_cells = 0;
    bool has_vis = false, has_rgb = false;
    size_t nav_polys = 0, nav_reachable_polys = 0, nav_spawns_off_mesh = 0;
};

struct ConvertResult {
    std::vector<u8> file;
    ConvertStats stats;
};

// Throws Error on any inconsistency (pairing mismatch, corrupt data).
ConvertResult convert_bsp(const Bsp2File& bsp, const MapFile& source, const MaterialDb& material_db,
                          const ConvertOptions& options);

// Quake lightmap extents of a face polygon (texture-space positions).
struct LightmapExtents {
    double tex_min[2] = {0, 0};  // texturemins (multiples of 16)
    u32 width = 0, height = 0;   // luxels
};
LightmapExtents compute_lightmap_extents(const std::vector<DVec3>& points, const f32 vecs[2][4]);

}  // namespace grimc

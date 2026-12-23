// Reader for ericw-tools BSP2 output (+ BSPX lumps and .lit files). BSP2 is the DarkPlaces/ericw "BSP2" variant of the
// Quake BSP: 15 lumps, 32-bit indices, float bounds in nodes and leafs.
#pragma once

#include <string>
#include <vector>

#include "tools/grimc/grimc_common.h"

namespace grimc {

namespace q1 {
constexpr i32 kContentsEmpty = -1;
constexpr i32 kContentsSolid = -2;
constexpr i32 kContentsWater = -3;
constexpr i32 kContentsSlime = -4;
constexpr i32 kContentsLava = -5;
constexpr i32 kContentsSky = -6;
constexpr u32 kTexSpecial = 1;  // texinfo flag: sky / liquid (no lightmap)
}  // namespace q1

struct Bsp2Plane {
    f32 normal[3];
    f32 dist;
    i32 type;
};
struct Bsp2Node {
    i32 plane;
    i32 children[2];
    f32 mins[3], maxs[3];
    u32 first_face, num_faces;
};
struct Bsp2TexInfo {
    f32 vecs[2][4];
    i32 miptex;
    i32 flags;
};
struct Bsp2Face {
    i32 plane;
    i32 side;
    i32 first_edge;
    i32 num_edges;
    i32 texinfo;
    u8 styles[4];
    i32 lightofs;
};
struct Bsp2Leaf {
    i32 contents;
    i32 visofs;
    f32 mins[3], maxs[3];
    u32 first_mark, num_marks;
    u8 ambient[4];
};
struct Bsp2Model {
    f32 mins[3], maxs[3], origin[3];
    i32 headnode[4];
    i32 visleafs;
    i32 first_face, num_faces;
};
static_assert(sizeof(Bsp2Plane) == 20 && sizeof(Bsp2Node) == 44 && sizeof(Bsp2TexInfo) == 40 &&
                  sizeof(Bsp2Face) == 28 && sizeof(Bsp2Leaf) == 44 && sizeof(Bsp2Model) == 64,
              "BSP2 struct layout");

struct Bsp2Miptex {
    std::string name;  // lower-cased, "" for a missing entry
    u32 width = 0, height = 0;
};

struct Bsp2File {
    std::string entities;
    std::vector<Bsp2Plane> planes;
    std::vector<Bsp2Miptex> miptex;
    std::vector<DVec3> vertices;  // kept in float precision as read
    std::vector<u8> visibility;
    std::vector<Bsp2Node> nodes;
    std::vector<Bsp2TexInfo> texinfo;
    std::vector<Bsp2Face> faces;
    std::vector<u8> lighting;  // grayscale
    std::vector<Bsp2Leaf> leafs;
    std::vector<u32> marksurfaces;
    std::vector<u32> edges;  // 2 per edge
    std::vector<i32> surfedges;
    std::vector<Bsp2Model> models;
    std::vector<u8> rgb_lighting;         // BSPX RGBLIGHTING or .lit (3 bytes per luxel), may be empty
    std::vector<std::string> bspx_lumps;  // names of BSPX lumps present
    bool has_rgb = false;
    u64 checksum = 0;  // xxh64 of the whole .bsp file

    // Vertex indices of face f's polygon, in surfedge order.
    std::vector<u32> face_vertices(const Bsp2Face& f) const;
};

// Parses and validates a BSP2 file (throws Error).
Bsp2File read_bsp2(const std::vector<u8>& bytes, const std::string& name);
Bsp2File load_bsp2(const fs::path& path);
// Loads RGB data from a .lit file into bsp.rgb_lighting (throws on errors).
void load_lit_file(Bsp2File& bsp, const fs::path& path);

// Decompresses a Quake 1 PVS row (lenient: clamps runs at the row end).
// Returns false if the data ends early.
bool q1_decompress_vis(const std::vector<u8>& vis, size_t offset, u8* out, u32 row_bytes);

}  // namespace grimc

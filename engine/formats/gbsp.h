// .gbsp: Grimoire compiled map format, version 2 (version 1 had no NavMesh lump).
//
// Produced by `grimc` (Phase 1: converted from ericw-tools BSP2 + BSPX output;
// Phase 3: native compiler). Consumed by engine/bsp (render, collision,
// server relevancy). See docs/design/formats.md for the full description.
//
// Conventions:
//   * Little-endian, all structs are POD with explicit padding, no pointers.
//   * Every lump starts at a 16-byte aligned file offset.
//   * World units: 1 unit = 1 inch. +X forward, +Y left, +Z up (Quake axes).
//   * Planes: dot(normal, p) == dist on the plane; "front" is dot > dist.
//   * Indices into other lumps are u32; "none" is kNone (0xFFFFFFFF).
#pragma once

#include <cstdint>

namespace grim::gbsp {

constexpr uint32_t kMagic = 0x50534247u;  // "GBSP"
constexpr uint32_t kVersion = 2;
constexpr uint32_t kNone = 0xFFFFFFFFu;

enum LumpId : uint32_t {
    kLumpEntities = 0,   // char[]: entity text, NUL-terminated (Quake style { "key" "value" })
    kLumpPlanes,         // Plane[]
    kLumpMaterials,      // Material[]
    kLumpVertices,       // Vertex[]: render vertices for the whole map (all models)
    kLumpIndices,        // uint32_t[]: triangle-list indices, absolute into Vertices;
                         // triangles are counter-clockwise seen from the front of
                         // their face (the side Face::plane's normal points to)
    kLumpFaces,          // Face[]
    kLumpNodes,          // Node[]: world BSP tree (model 0); used for leaf lookup and PVS
    kLumpLeafs,          // Leaf[]
    kLumpLeafFaces,      // uint32_t[]: face indices referenced by Leaf::first_leaf_face
    kLumpVisibility,     // VisHeader, uint32_t row_offsets[num_clusters], RLE row data
    kLumpModels,         // Model[]: 0 = world, N = brush entity "*N"
    kLumpBrushes,        // Brush[]: convex collision brushes, grouped per model
    kLumpBrushSides,     // BrushSide[]
    kLumpLightmapPages,  // LightmapPage[]
    kLumpLightmaps,      // uint8_t[]: RGB luxel samples, see Face::lm_offset
    kLumpLightGrid,      // LightGridHeader followed by LightGridCell[dims.x * dims.y * dims.z]
    kLumpNavMesh,        // NavMeshHeader followed by one Detour tile (engine/nav); empty = no navmesh
    kLumpCount
};

struct LumpEntry {
    uint32_t offset;  // byte offset from the start of the file
    uint32_t size;    // byte size of the lump
};

struct Header {
    uint32_t magic;       // kMagic
    uint32_t version;     // kVersion
    uint32_t flags;       // HeaderFlags
    uint32_t lump_count;  // kLumpCount
    LumpEntry lumps[kLumpCount];
    uint64_t source_checksum;  // xxh64 of the source .bsp (bridge) or .map (native)
    char source_name[64];      // e.g. "gb_sandbox", NUL-terminated
};

enum HeaderFlags : uint32_t {
    kHeaderHasVis = 1u << 0,         // Visibility lump holds real PVS data (vis was run)
    kHeaderHasColorLight = 1u << 1,  // lightmaps came from coloured (.lit / RGBLIGHTING) data
    kHeaderFromBridge = 1u << 2,     // converted from ericw-tools BSP2
};

// --- Geometry -------------------------------------------------------------

struct Plane {
    float normal[3];
    float dist;
    uint32_t type;  // 0/1/2 = axial X/Y/Z, 3 = non-axial
    // grimc writes 0/1/2 only when the normal is exactly +X/+Y/+Z, so that
    // dot(normal, p) == p[type]; negative axial normals are written as 3.
};

enum MaterialFlags : uint32_t {
    kMatSky = 1u << 0,         // draw with the sky shader; blocks nothing visually
    kMatLiquid = 1u << 1,      // water/slime/lava surface ('*' prefix in the bridge)
    kMatAlphaTest = 1u << 2,   // '{' prefix: alpha-tested (fences, grates)
    kMatNoDraw = 1u << 3,      // skip, clip, trigger, origin, hint: never rendered
    kMatFullbright = 1u << 4,  // ignores lightmaps
    kMatAnimated = 1u << 5,    // '+0'..'+9' frame sequence
};

struct Material {
    char name[64];   // texture/material name as authored, lower-case, NUL-terminated
    uint16_t width;  // texture size in texels (used to normalise UVs)
    uint16_t height;
    uint32_t flags;  // MaterialFlags
};

// Render vertex. One shared vertex buffer for the whole map.
struct Vertex {
    float pos[3];
    float uv[2];     // texture UV (already divided by Material width/height)
    float lm_uv[2];  // lightmap UV, normalised to the face's lightmap page (0..1)
    float normal[3];
};
static_assert(sizeof(Vertex) == 40, "gbsp::Vertex layout");

enum FaceFlags : uint32_t {
    kFaceSky = 1u << 0,
    kFaceLiquid = 1u << 1,
    kFaceNoDraw = 1u << 2,
    kFaceAlphaTest = 1u << 3,
    kFaceNoLight = 1u << 4,  // no lightmap (fullbright, sky, liquids)
};

constexpr uint32_t kMaxLightStyles = 4;
constexpr uint8_t kStyleUnused = 255;

struct Face {
    uint32_t first_index;   // into Indices
    uint32_t num_indices;   // multiple of 3
    uint32_t first_vertex;  // into Vertices (vertices of one face are contiguous)
    uint32_t num_vertices;
    uint32_t plane;       // into Planes
    uint32_t material;    // into Materials
    uint32_t flags;       // FaceFlags
    int32_t lm_page;      // into LightmapPages, -1 = no lightmap
    uint16_t lm_x, lm_y;  // top-left luxel of this face's block inside the page (excluding padding)
    uint16_t lm_w, lm_h;  // luxel dimensions of the block
    // Byte offset into Lightmaps, kNone if unlit. For each active style layer
    // (in styles[] order) the lump holds lm_h rows of lm_w RGB samples, row-major:
    // sample (s, t) is at lm_offset + ((layer * lm_h + t) * lm_w + s) * 3, where s
    // grows along tex_vecs[0] / lm_vecs[0] and t along tex_vecs[1] / lm_vecs[1].
    uint32_t lm_offset;
    uint8_t styles[kMaxLightStyles];  // light style per lightmap layer, kStyleUnused = layer absent
    float mins[3];                    // world-space bounds of the face
    float maxs[3];
    // world position -> texture UV:  u = dot(p, tex_vecs[0].xyz) + tex_vecs[0].w  (already normalised)
    float tex_vecs[2][4];
    // world position -> lightmap page UV (normalised 0..1); valid when lm_page >= 0
    float lm_vecs[2][4];
};

// --- BSP tree and visibility (model 0 only) -------------------------------

// children[i] >= 0: node index.  children[i] < 0: leaf index = -(children[i] + 1).
struct Node {
    uint32_t plane;
    int32_t children[2];  // [0] = front, [1] = back
    float mins[3];
    float maxs[3];
};

// Leaf 0 is the shared "outside/solid" leaf, as in Quake.
struct Leaf {
    uint32_t contents;  // Contents bitmask (kContentsSolid for solid leafs, 0 = empty)
    int32_t cluster;    // PVS row index, -1 = no visibility (solid / outside)
    float mins[3];
    float maxs[3];
    uint32_t first_leaf_face;  // into LeafFaces
    uint32_t num_leaf_faces;
};

// PVS: num_clusters rows; each decompressed row is row_bytes long, bit c set
// means cluster c is potentially visible. Rows are run-length compressed the
// Quake way: a zero byte is followed by a count byte of zero bytes to emit.
struct VisHeader {
    uint32_t num_clusters;
    uint32_t row_bytes;  // (num_clusters + 7) / 8
    // followed by: uint32_t row_offsets[num_clusters] (relative to the start of the lump),
    // then compressed row data
};

// --- Models (world + brush entities) --------------------------------------

struct Model {
    float mins[3];
    float maxs[3];
    float origin[3];  // rotation origin for brush entities (origin brush), else 0
    uint32_t first_face;
    uint32_t num_faces;
    uint32_t first_brush;
    uint32_t num_brushes;
    int32_t head_node;  // world only (model 0): root node index; -1 for brush entities
};

// --- Collision ------------------------------------------------------------

// Contents bits shared by collision, pmove, render and gameplay.
enum Contents : uint32_t {
    kContentsEmpty = 0,
    kContentsSolid = 1u << 0,
    kContentsWater = 1u << 1,
    kContentsSlime = 1u << 2,
    kContentsLava = 1u << 3,
    kContentsSky = 1u << 4,
    kContentsLadder = 1u << 5,      // func_ladder / func_ivy volumes
    kContentsPlayerClip = 1u << 6,  // 'clip' brushes: block players and minions, not spells
    kContentsMonsterClip = 1u << 7,
    kContentsTrigger = 1u << 8,
    kContentsNexus = 1u << 9,  // func_nexus volumes (gameplay query)
    kContentsBuyZone = 1u << 10,
    kContentsDetail = 1u << 11,  // informational
};

constexpr uint32_t kMaskPlayerSolid = kContentsSolid | kContentsPlayerClip;
constexpr uint32_t kMaskShot = kContentsSolid;
constexpr uint32_t kMaskLiquid = kContentsWater | kContentsSlime | kContentsLava;

// A convex brush: intersection of the back half-spaces of its sides' planes.
// Brushes include axial bevel planes (BrushSide::flags & kSideBevel) so that
// AABB sweeps are exact against brush edges aligned with the axes.
struct Brush {
    uint32_t first_side;  // into BrushSides
    uint32_t num_sides;
    uint32_t contents;  // Contents bitmask
    uint32_t pad;
    float mins[3];
    float maxs[3];
};

enum BrushSideFlags : uint32_t {
    kSideBevel = 1u << 0,  // added for collision, not an authored face
};

struct BrushSide {
    uint32_t plane;  // into Planes; the brush is on the back side
    uint32_t flags;  // BrushSideFlags
};

// --- Lighting -------------------------------------------------------------

constexpr uint32_t kLightmapPageSize = 1024;  // default page dimension in luxels
constexpr float kLuxelOne = 128.0f;           // stored byte value that means 1.0 (overbright up to ~2x)

enum LightmapPageFlags : uint32_t {
    kPageDynamic = 1u << 0,  // contains faces with animated light styles; recomposited at 10 Hz
};

// Pages are not stored as images: the renderer builds them from the Lightmaps
// lump. grimc packs every face block with a 1-luxel border on each side
// (lm_x/lm_y exclude it) that the renderer fills by replicating the block's
// edge luxels, so bilinear filtering never bleeds between faces.
struct LightmapPage {
    uint16_t width;
    uint16_t height;
    uint32_t flags;  // LightmapPageFlags
};

// Light grid for models, minions and props (Quake 3 style).
// Cell (x,y,z) centre = origin + (x,y,z) * cell_size; cells are stored
// x-fastest: index = x + dims[0] * (y + dims[1] * z).
// A cell whose 8 bytes are all zero lies inside solid (no data); samplers
// skip it. grimc never writes an all-zero cell for open space.
struct LightGridHeader {
    float origin[3];
    float cell_size[3];  // default 64, 64, 128
    uint32_t dims[3];
    uint32_t pad;
};

struct LightGridCell {
    uint8_t ambient[3];  // byte / kLuxelOne = linear light
    uint8_t directed[3];
    // Unit direction TOWARD the dominant light:
    //   dir_lat = round(acos(z) / pi * 255)                 (0 = straight up)
    //   dir_lon = round((atan2(y, x) + pi) / (2 pi) * 255) & 255
    uint8_t dir_lat;
    uint8_t dir_lon;
};
static_assert(sizeof(LightGridCell) == 8, "gbsp::LightGridCell layout");

// --- Navigation -----------------------------------------------------------

// The NavMesh lump: this header, then `data_size` bytes of one Detour
// navigation tile (dtCreateNavMeshData output, Recast/Detour 1.6 layout, in
// Detour's Y-up axes: detour (x, y, z) = world (x, z, -y)). grimc bakes it
// from the collision brushes with the agent of the project manifest
// (docs/design/nav.md); engine/nav validates every count and index before
// Detour sees the tile. The agent values are world units and degrees.
constexpr uint32_t kNavMagic = 0x56414E47u;  // "GNAV"
constexpr uint32_t kNavVersion = 1;

struct NavMeshHeader {
    uint32_t magic;    // kNavMagic
    uint32_t version;  // kNavVersion
    uint32_t data_size;
    uint32_t poly_count;    // polygons in the tile (informational, checked against the tile)
    float agent_radius;     // the navmesh keeps this far from walls
    float agent_height;     // headroom it needs
    float agent_climb;      // highest step it walks up
    float agent_max_slope;  // steepest walkable floor (degrees)
    float cell_size;        // voxel size of the bake (horizontal)
    float cell_height;      // voxel size of the bake (vertical)
    float bounds_min[3];    // world bounds of the walkable surface
    float bounds_max[3];
};
static_assert(sizeof(NavMeshHeader) == 64, "gbsp::NavMeshHeader layout");

}  // namespace grim::gbsp

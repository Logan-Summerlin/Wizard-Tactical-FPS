// .gmdl: Grimoire model, version 1. Written by `modelc` (glTF 2.0 + .gqc sidecar),
// read by engine/anim (skeleton, animation) and engine/render (meshes).
//
// Layout: Header, then each section at the offset given in the header
// (16-byte aligned). Positions are 16-bit quantised inside the model bounds,
// normals are octahedral snorm16, UVs are 16-bit quantised, skinning uses at
// most 2 bones per vertex and at most kMaxBones bones per model (GPU skinning
// with 3x4 matrices in one uniform block, PROJECT_PLAN §6.6).
#pragma once

#include <cstdint>

namespace grim::gmdl {

constexpr uint32_t kMagic    = 0x4C444D47u;  // "GMDL"
constexpr uint32_t kVersion  = 1;
constexpr uint32_t kMaxBones = 48;
constexpr uint32_t kMaxLods  = 3;

enum HeaderFlags : uint32_t {
    kFlagSkinned = 1u << 0,   // vertices carry bone indices/weights; num_bones > 0
};

struct Header {
    uint32_t magic;
    uint32_t version;
    uint32_t flags;
    uint32_t num_vertices;
    uint32_t num_indices;     // uint16_t indices if num_vertices <= 65535, else uint32_t (see index_size)
    uint32_t index_size;      // 2 or 4
    uint32_t num_meshes;
    uint32_t num_lods;        // >= 1
    uint32_t num_bones;       // 0 for rigid models
    uint32_t num_anims;
    uint32_t num_hitboxes;
    uint32_t num_attachments;
    uint32_t num_events;
    uint32_t ofs_vertices;
    uint32_t ofs_indices;
    uint32_t ofs_meshes;
    uint32_t ofs_lods;
    uint32_t ofs_bones;
    uint32_t ofs_anims;
    uint32_t ofs_anim_data;
    uint32_t anim_data_size;
    uint32_t ofs_hitboxes;
    uint32_t ofs_attachments;
    uint32_t ofs_events;
    float    bounds_min[3];
    float    bounds_max[3];
    float    pos_scale[3];    // position = q / 65535 * pos_scale + pos_offset
    float    pos_offset[3];
    float    uv_scale[2];     // uv = q / 65535 * uv_scale + uv_offset
    float    uv_offset[2];
};

struct Vertex {
    uint16_t pos[3];
    uint16_t pad;
    int16_t  normal_oct[2];   // octahedral encoding, snorm16
    uint16_t uv[2];
    uint8_t  bones[2];        // bone indices (0 for rigid models)
    uint8_t  weights[2];      // weights[0] + weights[1] == 255
};
static_assert(sizeof(Vertex) == 20, "gmdl::Vertex layout");

struct Mesh {
    uint32_t first_index;
    uint32_t num_indices;
    uint32_t base_vertex;     // added to every index of this mesh
    uint32_t num_vertices;
    char     material[64];    // material/texture name, e.g. "models/staff_storm"
};

struct Lod {
    uint32_t first_mesh;
    uint32_t num_meshes;
    // LOD selection. LOD i (i >= 1) is used once the model's projected height,
    // as a fraction of the viewport height, drops below screen_height; the
    // renderer picks the highest such i. LOD0 stores 0 (always eligible).
    // Matches the .gqc syntax 'lod <i> "<mesh>" <screen_height>'.
    float    screen_height;
    uint32_t pad;
};

struct Bone {
    char     name[32];
    int32_t  parent;          // -1 for roots; parents always precede children
    float    bind_translation[3];   // local (parent-relative) bind pose
    float    bind_rotation[4];      // quaternion x, y, z, w
    float    bind_scale[3];
    float    inverse_bind[12];      // model space -> bone space, row-major 3x4
};

enum AnimFlags : uint32_t {
    kAnimLoop = 1u << 0,
};

// Animation data: num_frames * num_bones AnimKey records, frame-major,
// starting at ofs_anim_data + data_offset.
struct Anim {
    char     name[32];
    uint32_t num_frames;
    float    fps;             // sampling rate (default 30)
    uint32_t flags;           // AnimFlags
    uint32_t data_offset;
};

struct AnimKey {
    float   translation[3];   // local
    int16_t rotation[4];      // snorm16 quaternion x, y, z, w
};
static_assert(sizeof(AnimKey) == 20, "gmdl::AnimKey layout");

enum HitGroup : uint32_t {
    kHitGeneric = 0,
    kHitHead    = 1,
    kHitChest   = 2,
    kHitStomach = 3,
    kHitArm     = 4,
    kHitLeg     = 5,
};

// Oriented box in bone space (PROJECT_PLAN §8.7 hitboxes).
struct Hitbox {
    uint32_t bone;
    uint32_t group;           // HitGroup
    float    mins[3];
    float    maxs[3];
};

struct Attachment {
    char     name[32];        // e.g. "focus_tip", "hand_r"
    uint32_t bone;
    float    translation[3];  // bone space
    float    rotation[4];
};

struct Event {
    uint32_t anim;
    uint32_t frame;
    char     name[32];        // e.g. "footstep", "cast_release"
};

}  // namespace grim::gmdl

// engine/anim: .gmdl models (skeleton, animation clips, hit boxes,
// attachments, events and the quantised mesh data used by engine/render).
//
//   grim::Model model;
//   if (grim::Status st = model.load(blob.span(), grim::MemTag::Models); !st) {
//       grim::log_error("%s", st.error().message);
//   }
//
// Model::load copies and VALIDATES a whole .gmdl image (engine/formats/gmdl.h):
// every offset, count, index, bone parent, string and float is checked, so a
// corrupt or hostile file returns an error and never crashes later code. The
// source buffer may be freed after load returns.
//
// Conventions
// -----------
//   * Engine space: +X forward, +Y left, +Z up, 1 unit = 1 inch.
//   * Bones are ordered so parents precede children (validated). Bone
//     matrices are model space (the model's own space, before the entity
//     transform).
//   * Attachments and hit boxes may name kModelOriginBone instead of a bone:
//     they are then relative to the model origin. Rigid models (no skeleton)
//     always use it.
//   * Animation clips are sampled at `fps` (30 by default); a clip of N frames
//     lasts (N - 1) / fps seconds. Looping clips repeat their first frame as
//     their last one.
//   * Vertex dequantisation (constants from quantization()):
//       position = q / 65535 * pos_scale + pos_offset
//       uv       = q / 65535 * uv_scale  + uv_offset
//       normal   = octahedral decode of normal_oct (snorm16), see decode_oct_normal().
//
// Threading: a loaded Model is immutable and may be read from any thread.
#pragma once

#include <span>
#include <string_view>

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/memory.h"
#include "engine/core/result.h"
#include "engine/core/string_id.h"
#include "engine/core/types.h"
#include "engine/formats/gmdl.h"

namespace grim {

class ByteReader;

// Maximum bones per model (GPU skinning with one uniform block of 3x4 matrices).
inline constexpr u32 kMaxBones = gmdl::kMaxBones;
// Bone index used by attachments/hit boxes that are relative to the model origin.
inline constexpr u32 kModelOriginBone = 0xFFFFFFFFu;

enum ModelLoadFlags : u32 {
    MODEL_LOAD_DEFAULT = 0,
    // Skip vertex and index data (dedicated server: skeleton, clips and hit
    // boxes only). Meshes and LODs are still loaded and validated.
    MODEL_LOAD_NO_GEOMETRY = 1u << 0,
};

// Dequantisation constants (header pos_scale/pos_offset/uv_scale/uv_offset).
struct ModelQuantization {
    Vec3 pos_scale;
    Vec3 pos_offset;
    Vec2 uv_scale;
    Vec2 uv_offset;
};

// Decodes an octahedral snorm16 normal (gmdl::Vertex::normal_oct) to a unit vector.
Vec3 decode_oct_normal(i16 x, i16 y);
// Dequantises a snorm16 quaternion (gmdl::AnimKey::rotation). A zero or
// degenerate quaternion decodes as identity.
Quat decode_snorm16_quat(const i16 q[4]);

class Model {
public:
    Model() = default;
    ~Model() = default;
    Model(Model&&) noexcept = default;
    Model& operator=(Model&&) noexcept = default;
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    // Copies and validates a .gmdl image. On failure the model is left empty
    // and the error names the first problem found. `tag` attributes every
    // allocation (normally MemTag::Models).
    Status load(std::span<const u8> data, MemTag tag = MemTag::Models, u32 flags = MODEL_LOAD_DEFAULT);
    // Reads `path` through the VFS (engine/fs, e.g. "models/props/crate.gmdl")
    // and loads it; errors are prefixed with the path.
    Status load_file(std::string_view path, MemTag tag = MemTag::Models, u32 flags = MODEL_LOAD_DEFAULT);
    void reset();
    bool loaded() const { return loaded_; }

    // Frees the CPU copy of vertices and indices (e.g. after the GPU upload).
    void release_geometry();
    bool has_geometry() const { return has_geometry_; }
    // Bytes held by this model on the heap.
    usize memory_bytes() const;

    const gmdl::Header& header() const { return header_; }
    bool skinned() const { return (header_.flags & gmdl::kFlagSkinned) != 0; }

    // -- Geometry -----------------------------------------------------------
    u32 vertex_count() const { return header_.num_vertices; }
    u32 index_count() const { return header_.num_indices; }
    u32 index_size() const { return header_.index_size; }  // 2 or 4
    std::span<const gmdl::Vertex> vertices() const { return vertices_.span(); }
    std::span<const u8> index_data() const { return indices_.span(); }
    // Index `i` of the whole index buffer (mesh-local: add Mesh::base_vertex).
    // Requires geometry (asserts i < index_count()).
    u32 index(u32 i) const;

    u32 mesh_count() const { return static_cast<u32>(meshes_.size()); }
    const gmdl::Mesh& mesh(u32 i) const { return meshes_[i]; }
    std::span<const gmdl::Mesh> meshes() const { return meshes_.span(); }

    u32 lod_count() const { return static_cast<u32>(lods_.size()); }
    const gmdl::Lod& lod(u32 i) const { return lods_[i]; }
    std::span<const gmdl::Mesh> lod_meshes(u32 lod) const;
    // LOD for a projected height given as a fraction of the viewport height:
    // the highest LOD i >= 1 whose screen_height exceeds `screen_fraction`,
    // else 0.
    u32 select_lod(f32 screen_fraction) const;

    ModelQuantization quantization() const { return quant_; }
    Vec3 vertex_position(const gmdl::Vertex& v) const;
    Vec3 vertex_normal(const gmdl::Vertex& v) const { return decode_oct_normal(v.normal_oct[0], v.normal_oct[1]); }
    Vec2 vertex_uv(const gmdl::Vertex& v) const;

    // Culling bounds in model space; cover the bind pose and every frame of
    // every animation clip.
    Bounds bounds() const { return bounds_; }

    // -- Skeleton -------------------------------------------------------------
    u32 bone_count() const { return static_cast<u32>(bones_.size()); }
    const gmdl::Bone& bone(u32 i) const { return bones_[i]; }
    i32 bone_parent(u32 i) const { return bones_[i].parent; }
    const char* bone_name(u32 i) const { return bones_[i].name; }
    // Index of the bone called `name`, or -1.
    i32 find_bone(std::string_view name) const;
    // Inverse bind matrix (model space -> bone space) as a column-major Mat4.
    const Mat4& inverse_bind(u32 i) const { return inverse_bind_[i]; }
    // Bind pose (local, parent-relative), rotation normalised.
    Vec3 bind_translation(u32 i) const;
    Quat bind_rotation(u32 i) const { return bind_rotation_[i]; }
    Vec3 bind_scale(u32 i) const;

    // -- Animation clips -------------------------------------------------------
    u32 anim_count() const { return static_cast<u32>(anims_.size()); }
    const gmdl::Anim& anim(u32 i) const { return anims_[i]; }
    const char* anim_name(u32 i) const { return anims_[i].name; }
    i32 find_anim(std::string_view name) const;
    // (num_frames - 1) / fps; 0 for single-frame clips.
    f32 anim_duration(u32 i) const;
    bool anim_loops(u32 i) const { return (anims_[i].flags & gmdl::kAnimLoop) != 0; }
    // Keys of `frame` (bone_count() of them). frame < num_frames.
    const gmdl::AnimKey* anim_frame(u32 anim, u32 frame) const;

    // -- Hit boxes, attachments, events ----------------------------------------
    u32 hitbox_count() const { return static_cast<u32>(hitboxes_.size()); }
    const gmdl::Hitbox& hitbox(u32 i) const { return hitboxes_[i]; }
    std::span<const gmdl::Hitbox> hitboxes() const { return hitboxes_.span(); }

    u32 attachment_count() const { return static_cast<u32>(attachments_.size()); }
    const gmdl::Attachment& attachment(u32 i) const { return attachments_[i]; }
    i32 find_attachment(std::string_view name) const;

    u32 event_count() const { return static_cast<u32>(events_.size()); }
    const gmdl::Event& event(u32 i) const { return events_[i]; }
    // StringId of the event name (compare with "footstep"_sid).
    StringId event_id(u32 i) const { return event_ids_[i]; }

private:
    Status parse(std::span<const u8> data, MemTag tag, u32 flags);
    // The steps of parse(), in the order it runs them. adopt_header stores the
    // validated header and what derives from it. Each read_* step then reads
    // one part of the image into the members and validates it against the
    // parts read before it (read_meshes checks the mesh indices only when the
    // geometry was read: want_geometry).
    void adopt_header(const gmdl::Header& h, MemTag tag);
    Status read_geometry(ByteReader& reader);
    Status read_meshes(ByteReader& reader, bool want_geometry);
    Status read_lods(ByteReader& reader);
    Status read_skeleton(ByteReader& reader);
    Status read_animations(ByteReader& reader);
    Status read_hitboxes(ByteReader& reader);
    Status read_attachments(ByteReader& reader);
    Status read_events(ByteReader& reader);

    gmdl::Header header_{};
    ModelQuantization quant_{};
    Bounds bounds_;
    Array<gmdl::Vertex> vertices_;
    Array<u8> indices_;
    Array<gmdl::Mesh> meshes_;
    Array<gmdl::Lod> lods_;
    Array<gmdl::Bone> bones_;
    Array<Mat4> inverse_bind_;
    Array<Quat> bind_rotation_;
    Array<gmdl::Anim> anims_;
    Array<u8> anim_data_;
    Array<gmdl::Hitbox> hitboxes_;
    Array<gmdl::Attachment> attachments_;
    Array<gmdl::Event> events_;
    Array<StringId> event_ids_;
    bool loaded_ = false;
    bool has_geometry_ = false;
};

}  // namespace grim

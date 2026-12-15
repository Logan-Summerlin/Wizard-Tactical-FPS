// engine/anim: poses, clip sampling, blending, model-space matrices, GPU skin
// matrices, attachments, hit boxes and animation events.
//
// Typical character update (no allocation anywhere below):
//
//   grim::Pose base, aim;
//   grim::sample_anim(model, run, t, true, base);
//   grim::sample_anim(model, cast, cast_t, false, aim);
//   grim::BoneMask upper = grim::bone_mask_subtree(model, "spine");
//   grim::blend_masked(base, aim, upper, 1.0f, base);
//   grim::Mat4 bones[grim::kMaxBones];
//   grim::compute_model_space(model, base, bones);
//   grim::SkinMatrix skin[grim::kMaxBones];          // -> GPU uniform block
//   grim::compute_skin_matrices(model, bones, skin);
//   grim::HitboxObb boxes[32];
//   grim::u32 n = grim::hitbox_obbs(model, bones, entity_transform, boxes);
//
// Poses hold LOCAL (parent-relative) transforms. Model-space matrices are
// column-major grim::Mat4 (engine/core/math_mat.h). Functions taking a
// `std::span` output assert that it is large enough for model.bone_count().
#pragma once

#include <span>
#include <string_view>

#include "engine/anim/model.h"
#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

// Local transforms of every bone of one model.
struct Pose {
    u32 bone_count = 0;
    Vec3 translation[kMaxBones];
    Quat rotation[kMaxBones];
    Vec3 scale[kMaxBones];
};

// One bit per bone (kMaxBones <= 64).
struct BoneMask {
    u64 bits = 0;

    static constexpr BoneMask all() { return BoneMask{~0ull}; }
    static constexpr BoneMask none() { return BoneMask{0}; }
    constexpr bool test(u32 bone) const { return bone < 64 && ((bits >> bone) & 1ull) != 0; }
    constexpr void set(u32 bone) {
        if (bone < 64) bits |= 1ull << bone;
    }
    constexpr void clear(u32 bone) {
        if (bone < 64) bits &= ~(1ull << bone);
    }
    constexpr bool empty() const { return bits == 0; }
};
static_assert(kMaxBones <= 64, "BoneMask holds one bit per bone");

// 3x4 row-major bone matrix for GPU skinning: m[row * 4 + column]; the fourth
// column is the translation. kMaxBones of them form the 2.3 KB uniform block.
struct SkinMatrix {
    f32 m[12];
};
static_assert(sizeof(SkinMatrix) == 48, "SkinMatrix is 12 floats");

// Oriented box of one hit box in world space. The first three members are
// layout-compatible with grim::Obb (engine/collision/collision.h), so a
// HitboxObb can be traced as an Obb.
struct HitboxObb {
    Vec3 center;
    Vec3 axes[3];         // unit axes (bone axes in world space)
    Vec3 half_extents;    // along axes[i]
    u32 group = 0;        // gmdl::HitGroup
    u32 bone = 0;         // bone index or kModelOriginBone
    u32 hitbox = 0;       // index into Model::hitbox()
};

// -- Poses --------------------------------------------------------------------

// Bind pose of every bone (the pose the mesh was modelled in).
void pose_set_bind(const Model& model, Pose& out);

// Samples clip `anim` at `time_seconds` into `out` (bind scale; translation
// lerp and rotation nlerp between the two neighbouring frames). With `loop`
// the time wraps at anim_duration(); otherwise it clamps to [0, duration].
// When `mask` is given only those bones are written; the others keep their
// previous values (initialise the pose first). out.bone_count is set.
void sample_anim(const Model& model, u32 anim, f32 time_seconds, bool loop, Pose& out, const BoneMask* mask = nullptr);

// out = lerp(a, b, weight) per bone (rotations nlerp on the shortest arc).
// `out` may alias `a` or `b`.
void blend_poses(const Pose& a, const Pose& b, f32 weight, Pose& out);

// Bones in `mask` become lerp(base, layer, weight); the others copy `base`.
// `out` may alias either input.
void blend_masked(const Pose& base, const Pose& layer, const BoneMask& mask, f32 weight, Pose& out);

// `root` and every bone below it (e.g. "spine" for an upper-body layer).
// An out-of-range bone or unknown name yields an empty mask.
BoneMask bone_mask_subtree(const Model& model, u32 root_bone);
BoneMask bone_mask_subtree(const Model& model, std::string_view root_bone_name);
// `mask` plus every ancestor of its bones (what compute_model_space needs to
// evaluate only a subset, e.g. the hit box bones on the server).
BoneMask bone_mask_with_ancestors(const Model& model, BoneMask mask);
// Bones referenced by hit boxes, with their ancestors.
BoneMask bone_mask_hitboxes(const Model& model);

// -- Matrices -----------------------------------------------------------------

// Model-space bone matrices: out[i] = out[parent] * TRS(pose[i]).
// With `mask`, only masked bones are computed (the mask must contain their
// ancestors; see bone_mask_with_ancestors).
void compute_model_space(const Model& model, const Pose& pose, std::span<Mat4> out, const BoneMask* mask = nullptr);

// out[i] = model_space[i] * inverse_bind[i], as 3x4 row-major floats.
void compute_skin_matrices(const Model& model, std::span<const Mat4> model_space, std::span<SkinMatrix> out);

// Applies a skin matrix to a point / direction (CPU skinning, tests).
Vec3 skin_transform_point(const SkinMatrix& m, Vec3 p);
Vec3 skin_transform_vector(const SkinMatrix& m, Vec3 v);

// Model-space transform of attachment `index` (bone matrix * attachment TRS).
// `model_space` may be empty for rigid models.
Mat4 attachment_transform(const Model& model, std::span<const Mat4> model_space, u32 index);

// World-space oriented boxes for every hit box: entity * bone * box. Returns
// the number written (min(hitbox_count, out.size())). `model_space` may be
// empty for rigid models (boxes on kModelOriginBone only).
u32 hitbox_obbs(const Model& model, std::span<const Mat4> model_space, const Mat4& entity, std::span<HitboxObb> out);

// -- Events -------------------------------------------------------------------

// Writes the indices (Model::event) of clip `anim`'s events whose time
// frame / fps lies in [t0, t1) to `out`, in time order, and returns how many
// were written (at most out.size()). Times are unwrapped clip times (seconds
// since the clip started; pass the previous and the current time each
// update). With `loop` an event fires once per cycle; the loop's last frame
// is the next cycle's frame 0. Without `loop` times are not clamped, so an
// event on the last frame fires once t1 passes the clip duration.
u32 anim_events_crossed(const Model& model, u32 anim, f32 t0, f32 t1, bool loop, std::span<u32> out);

}  // namespace grim

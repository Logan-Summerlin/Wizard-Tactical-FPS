// Fuzz target: the .gmdl model loader (engine/anim/model.h) and the animation runtime on models that load
// (engine/anim/anim.h). Input: a flags byte (bit 0: MODEL_LOAD_NO_GEOMETRY), then the .gmdl image. Model::load promises
// that a loaded model never makes this code read out of bounds or produce indices outside the model.
#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

void read_geometry(const Model& m) {
    for (u32 i = 0; i < m.mesh_count(); ++i) consume(m.mesh(i).first_index);
    for (u32 l = 0; l < m.lod_count(); ++l) consume(m.lod_meshes(l).size());
    consume(m.select_lod(0.01f) + m.select_lod(0.5f));
    if (!m.has_geometry()) return;
    for (u32 i = 0; i < m.index_count() && i < 4096; ++i) consume(m.index(i));
    for (u32 i = 0; i < m.vertex_count() && i < 1024; ++i) {
        const gmdl::Vertex& v = m.vertices()[i];
        consume(m.vertex_position(v).x + m.vertex_normal(v).y);
    }
}

void animate(const Model& m) {
    static Pose bind, a, b, mixed;  // static: large; every use overwrites them
    static Mat4 matrices[kMaxBones];
    static SkinMatrix skin[kMaxBones];
    static HitboxObb obbs[64];
    check(m.bone_count() <= kMaxBones);
    const std::span<Mat4> model_space(matrices, m.bone_count());
    for (u32 i = 0; i < m.bone_count(); ++i) {
        check(m.bone_parent(i) < static_cast<i32>(i));  // parents precede children
        consume(m.find_bone(m.bone_name(i)));
        consume(m.bind_translation(i).x + m.bind_scale(i).y);
    }
    pose_set_bind(m, bind);
    check(bind.bone_count == m.bone_count());
    compute_model_space(m, bind, model_space);
    compute_skin_matrices(m, model_space, std::span<SkinMatrix>(skin, m.bone_count()));

    const BoneMask mask = bone_mask_subtree(m, m.bone_count() / 2);
    const BoneMask with_ancestors = bone_mask_with_ancestors(m, mask);
    for (u32 clip = 0; clip < m.anim_count() && clip < 32; ++clip) {
        check(m.anim_duration(clip) >= 0.0f);
        consume(m.find_anim(m.anim_name(clip)));
        for (const f32 t : {0.0f, 0.016f, 0.5f, 1.0f, 3.7f, -1.0f, 1e9f}) {
            sample_anim(m, clip, t, true, a);
            sample_anim(m, clip, t, false, b);
            for (u32 i = 0; i < a.bone_count; ++i) check(std::isfinite(a.rotation[i].w));
            blend_poses(a, b, 0.25f, a);
            blend_masked(bind, a, mask, 0.5f, mixed);
            compute_model_space(m, mixed, model_space, &with_ancestors);
        }
    }
    compute_model_space(m, bind, model_space);
    for (u32 i = 0; i < m.attachment_count(); ++i) {
        consume(m.find_attachment(m.attachment(i).name));
        consume(attachment_transform(m, model_space, i).m[12]);
    }
    const u32 written = hitbox_obbs(m, model_space, Mat4::identity(), obbs);
    check(written <= 64 && written <= m.hitbox_count());
    for (u32 i = 0; i < written; ++i) check(obbs[i].hitbox < m.hitbox_count());
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    const u32 flags = (data[0] & 1u) ? MODEL_LOAD_NO_GEOMETRY : MODEL_LOAD_DEFAULT;
    Model model;
    const bool ok = static_cast<bool>(model.load(std::span<const u8>(data + 1, size - 1), MemTag::Temp, flags));
    check(model.loaded() == ok);
    if (!ok) return 0;
    check(model.has_geometry() == (flags == MODEL_LOAD_DEFAULT));
    read_geometry(model);
    animate(model);
    consume(model.bounds().mins.x);
    consume(model.memory_bytes());
    model.release_geometry();
    check(!model.has_geometry());
    const Model moved(std::move(model));
    check(moved.loaded());
    return 0;
}

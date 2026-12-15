// Fuzz target: .gmdl model loader (engine/anim/model.h) and the animation
// runtime on models that load (engine/anim/anim.h).
//
// Input: byte 0 = flags (bit 0: MODEL_LOAD_NO_GEOMETRY), then the .gmdl image.
// For a model that loads: every accessor (vertices, indices, meshes, LODs,
// bones, clips, hit boxes, attachments, events), bind pose, sampling of every
// clip at several times (looping and clamped), blending, masks, model-space
// and skin matrices, attachment transforms, hit box OBBs and event crossing.
// Model::load promises that a loaded model never makes this code read out of
// bounds or produce indices outside the model.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

struct Scratch {
    Pose a, b, c;
    Mat4 model_space[kMaxBones];
    SkinMatrix skin[kMaxBones];
    HitboxObb obbs[64];
    u32 events[32];
};

void exercise(const Model& m, Scratch& s) {
    s.a.bone_count = s.b.bone_count = s.c.bone_count = 0;  // nothing carries over from the previous input
    check(m.bone_count() <= kMaxBones);
    for (u32 i = 0; i < m.mesh_count(); ++i) {
        const gmdl::Mesh& mesh = m.mesh(i);
        grim_fuzz::consume(mesh.first_index);
    }
    for (u32 l = 0; l < m.lod_count(); ++l) grim_fuzz::consume(m.lod_meshes(l).size());
    grim_fuzz::consume(m.select_lod(0.01f));
    grim_fuzz::consume(m.select_lod(0.5f));
    if (m.has_geometry()) {
        const u32 nv = m.vertex_count();
        for (u32 i = 0; i < m.index_count() && i < 4096; ++i) {
            const u32 idx = m.index(i);
            grim_fuzz::consume(idx);
        }
        for (u32 i = 0; i < nv && i < 1024; ++i) {
            const gmdl::Vertex& v = m.vertices()[i];
            grim_fuzz::consume(m.vertex_position(v).x);
            grim_fuzz::consume(m.vertex_normal(v).y);
            grim_fuzz::consume(m.vertex_uv(v).x);
        }
    }
    for (u32 i = 0; i < m.bone_count(); ++i) {
        check(m.bone_parent(i) < static_cast<i32>(i));  // parents precede children
        grim_fuzz::consume(m.find_bone(m.bone_name(i)));
        grim_fuzz::consume(m.bind_translation(i).x + m.bind_scale(i).y);
    }
    for (u32 i = 0; i < m.attachment_count(); ++i) grim_fuzz::consume(m.find_attachment(m.attachment(i).name));
    for (u32 i = 0; i < m.event_count(); ++i) grim_fuzz::consume(m.event_id(i));

    pose_set_bind(m, s.a);
    check(s.a.bone_count == m.bone_count());
    compute_model_space(m, s.a, std::span<Mat4>(s.model_space, m.bone_count()));
    compute_skin_matrices(m, std::span<const Mat4>(s.model_space, m.bone_count()),
                          std::span<SkinMatrix>(s.skin, m.bone_count()));
    if (m.bone_count()) grim_fuzz::consume(skin_transform_point(s.skin[0], Vec3(1, 2, 3)).z);

    static constexpr f32 kTimes[] = {0.0f, 0.016f, 0.5f, 1.0f, 3.7f, -1.0f, 1e9f};
    for (u32 a = 0; a < m.anim_count() && a < 32; ++a) {
        const f32 dur = m.anim_duration(a);
        check(dur >= 0.0f);
        grim_fuzz::consume(m.find_anim(m.anim_name(a)));
        for (f32 t : kTimes) {
            sample_anim(m, a, t, true, s.b);
            sample_anim(m, a, t, false, s.c);
            for (u32 i = 0; i < s.b.bone_count; ++i) {
                check(std::isfinite(s.b.rotation[i].w) || !std::isfinite(t));
            }
            blend_poses(s.b, s.c, 0.25f, s.b);
            const BoneMask mask = bone_mask_subtree(m, m.bone_count() ? m.bone_count() / 2 : 0u);
            blend_masked(s.a, s.b, mask, 0.5f, s.c);
            const BoneMask full = bone_mask_with_ancestors(m, mask);
            compute_model_space(m, s.c, std::span<Mat4>(s.model_space, m.bone_count()), &full);
            const u32 n = anim_events_crossed(m, a, t, t + 0.75f, (a & 1) != 0, std::span<u32>(s.events, 32));
            check(n <= 32);
            for (u32 k = 0; k < n; ++k) check(s.events[k] < m.event_count());
        }
    }
    compute_model_space(m, s.b.bone_count == m.bone_count() ? s.b : s.a,
                        std::span<Mat4>(s.model_space, m.bone_count()));
    for (u32 i = 0; i < m.attachment_count(); ++i) {
        const Mat4 t = attachment_transform(m, std::span<const Mat4>(s.model_space, m.bone_count()), i);
        grim_fuzz::consume(t.m[12]);
    }
    const BoneMask hb = bone_mask_hitboxes(m);
    grim_fuzz::consume(hb.bits);
    const u32 written = hitbox_obbs(m, std::span<const Mat4>(s.model_space, m.bone_count()), Mat4::identity(),
                                    std::span<HitboxObb>(s.obbs, 64));
    check(written <= 64 && written <= m.hitbox_count());
    for (u32 i = 0; i < written; ++i) check(s.obbs[i].hitbox < m.hitbox_count());
    grim_fuzz::consume(m.bounds().mins.x);
    grim_fuzz::consume(m.memory_bytes());
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    const u32 flags = (data[0] & 1u) ? MODEL_LOAD_NO_GEOMETRY : MODEL_LOAD_DEFAULT;
    Model model;
    if (!model.load(std::span<const u8>(data + 1, size - 1), MemTag::Temp, flags)) {
        check(!model.loaded());
        return 0;
    }
    check(model.loaded());
    check(model.has_geometry() == (flags == MODEL_LOAD_DEFAULT));
    static Scratch scratch;  // ~25 KB of output buffers, fully rewritten per input
    exercise(model, scratch);
    model.release_geometry();
    check(!model.has_geometry());
    Model moved(std::move(model));
    check(moved.loaded());
    return 0;
}

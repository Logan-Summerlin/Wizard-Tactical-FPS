// engine/anim micro-benchmarks on the committed character blockout
// (content/models/characters/blockout.gqc: 20 bones, 7 clips, 16 hit
// boxes), compiled in process with the model compiler library so the
// benchmark needs no built content. Without GRIM_BUILD_TOOLS (no modelc_lib)
// these benchmarks report "skipped".
#include <span>
#include <string>
#include <vector>

#include "bench.h"
#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/math.h"

#if defined(GRIM_BENCH_HAS_MODELC)
#include "tools/modelc/modelc.h"
#endif

using namespace grim;

namespace {

struct ModelFixture {
    Model model;
    std::string error;
    i32 run = -1, cast = -1, idle = -1;
    BoneMask upper;
};

const ModelFixture& fixture() {
    static ModelFixture f;
    static const bool built = [] {
#if defined(GRIM_BENCH_HAS_MODELC)
        try {
            modelc::CompileOptions opt;
            opt.gqc_path = std::string(GRIM_SOURCE_DIR) + "/content/models/characters/blockout.gqc";
            opt.content_root = std::string(GRIM_SOURCE_DIR) + "/content";
            modelc::CompileReport report;
            const std::vector<uint8_t> bytes = modelc::compile_model(opt, &report);
            const Status st = f.model.load(std::span<const u8>(bytes.data(), bytes.size()));
            if (!st.ok()) {
                f.error = std::string("blockout.gmdl does not load: ") + st.error().message;
                return false;
            }
        } catch (const std::exception& ex) {
            f.error = std::string("modelc failed on blockout.gqc: ") + ex.what();
            return false;
        }
        f.run = f.model.find_anim("run");
        f.cast = f.model.find_anim("cast");
        f.idle = f.model.find_anim("idle");
        f.upper = bone_mask_subtree(f.model, "spine");
        if (f.run < 0 || f.cast < 0 || f.idle < 0 || f.upper.empty()) {
            f.error = "blockout lacks the run/cast/idle clips or the spine bone";
            return false;
        }
        return true;
#else
        f.error = "built without GRIM_BUILD_TOOLS: no model compiler to build the blockout character";
        return false;
#endif
    }();
    (void)built;
    return f;
}

bool ready(grim_bench::State& state, const ModelFixture& f) {
    if (f.error.empty()) return true;
#if defined(GRIM_BENCH_HAS_MODELC)
    state.error(f.error);
#else
    state.skip(f.error.c_str());
#endif
    return false;
}

}  // namespace

GRIM_BENCHMARK(bm_anim_sample, "anim/sample_clip",
               "sample_anim of the 20-bone run clip at an advancing time (keyframe lerp + nlerp)") {
    const ModelFixture& f = fixture();
    if (!ready(state, f)) return;
    Pose pose;
    f32 t = 0.0f;
    for (auto _ : state) {
        sample_anim(f.model, static_cast<u32>(f.run), t, true, pose);
        t += 1.0f / 144.0f;
        if (t > 100.0f) t = 0.0f;
        grim_bench::do_not_optimize(pose);
    }
}

GRIM_BENCHMARK(bm_anim_character, "anim/character_update",
               "full client character update: run + cast clips, upper-body masked blend, idle crossfade, "
               "model-space matrices and 20 GPU skin matrices") {
    const ModelFixture& f = fixture();
    if (!ready(state, f)) return;
    Pose base, layer, idle;
    Mat4 bones[kMaxBones];
    SkinMatrix skin[kMaxBones];
    const u32 n = f.model.bone_count();
    f32 t = 0.0f;
    for (auto _ : state) {
        sample_anim(f.model, static_cast<u32>(f.run), t, true, base);
        sample_anim(f.model, static_cast<u32>(f.idle), t, true, idle);
        blend_poses(idle, base, 0.75f, base);
        sample_anim(f.model, static_cast<u32>(f.cast), t * 0.5f, false, layer);
        blend_masked(base, layer, f.upper, 1.0f, base);
        compute_model_space(f.model, base, std::span<Mat4>(bones, n));
        compute_skin_matrices(f.model, std::span<const Mat4>(bones, n), std::span<SkinMatrix>(skin, n));
        t += 1.0f / 144.0f;
        if (t > 100.0f) t = 0.0f;
        grim_bench::do_not_optimize(skin);
    }
}

GRIM_BENCHMARK(bm_anim_hitboxes, "anim/server_hitboxes",
               "server lag-compensation pose: sample run, hit-box bones only (masked), 16 world OBBs") {
    const ModelFixture& f = fixture();
    if (!ready(state, f)) return;
    Pose pose;
    pose_set_bind(f.model, pose);
    Mat4 bones[kMaxBones];
    HitboxObb boxes[32];
    const BoneMask mask = bone_mask_hitboxes(f.model);
    const u32 n = f.model.bone_count();
    const Mat4 entity = Mat4::identity();
    f32 t = 0.0f;
    u32 count = 0;
    for (auto _ : state) {
        sample_anim(f.model, static_cast<u32>(f.run), t, true, pose, &mask);
        compute_model_space(f.model, pose, std::span<Mat4>(bones, n), &mask);
        count += hitbox_obbs(f.model, std::span<const Mat4>(bones, n), entity, boxes);
        t += 1.0f / 64.0f;
        if (t > 100.0f) t = 0.0f;
        grim_bench::do_not_optimize(boxes);
        grim_bench::do_not_optimize(count);
    }
}

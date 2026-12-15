// Pose sampling, blending, matrices, hit boxes and events (see anim.h).
// Nothing here allocates: every function works on caller storage.
#include "engine/anim/anim.h"

#include <cmath>
#include <cstring>

namespace grim {

namespace {

inline Vec3 vec3_from(const f32* v) { return Vec3(v[0], v[1], v[2]); }

inline f32 safe_weight(f32 w) { return std::isfinite(w) ? clamp(w, 0.0f, 1.0f) : 0.0f; }

// Event time ordering: (frame, file index) lexicographic.
inline bool event_key_before(u32 frame_a, u32 index_a, u32 frame_b, u32 index_b) {
    return frame_a < frame_b || (frame_a == frame_b && index_a < index_b);
}

}  // namespace

// ---------------------------------------------------------------------------
// Poses
// ---------------------------------------------------------------------------

void pose_set_bind(const Model& model, Pose& out) {
    const u32 n = min(model.bone_count(), kMaxBones);
    out.bone_count = n;
    for (u32 b = 0; b < n; ++b) {
        out.translation[b] = model.bind_translation(b);
        out.rotation[b] = model.bind_rotation(b);
        out.scale[b] = model.bind_scale(b);
    }
}

void sample_anim(const Model& model, u32 anim, f32 time_seconds, bool loop, Pose& out, const BoneMask* mask) {
    const u32 bones = min(model.bone_count(), kMaxBones);
    out.bone_count = bones;
    if (anim >= model.anim_count() || bones == 0) {
        if (anim >= model.anim_count()) pose_set_bind(model, out);
        return;
    }
    const gmdl::Anim& a = model.anim(anim);
    const u32 n = a.num_frames;

    // Fractional frame position.
    f32 f = 0.0f;
    if (n > 1) {
        const f32 last = static_cast<f32>(n - 1);
        f = std::isfinite(time_seconds) ? time_seconds * a.fps : 0.0f;
        if (loop) {
            f = std::fmod(f, last);
            if (f < 0.0f) f += last;
            if (!(f < last)) f = 0.0f;  // fmod rounding at the wrap point
        } else {
            f = clamp(f, 0.0f, last);
        }
    }
    u32 i0 = static_cast<u32>(f);
    u32 i1 = i0 + 1;
    f32 t = f - static_cast<f32>(i0);
    if (i1 >= n) {
        i0 = n - 1;
        i1 = n - 1;
        t = 0.0f;
    }
    const gmdl::AnimKey* k0 = model.anim_frame(anim, i0);
    const gmdl::AnimKey* k1 = model.anim_frame(anim, i1);
    for (u32 b = 0; b < bones; ++b) {
        if (mask && !mask->test(b)) continue;
        gmdl::AnimKey a0;
        gmdl::AnimKey a1;
        std::memcpy(&a0, k0 + b, sizeof(a0));
        std::memcpy(&a1, k1 + b, sizeof(a1));
        const Vec3 p0 = vec3_from(a0.translation);
        const Vec3 p1 = vec3_from(a1.translation);
        out.translation[b] = lerp(p0, p1, t);
        const Quat q0 = decode_snorm16_quat(a0.rotation);
        if (t == 0.0f) {
            out.rotation[b] = q0;
        } else {
            out.rotation[b] = nlerp(q0, decode_snorm16_quat(a1.rotation), t);
        }
        out.scale[b] = model.bind_scale(b);
    }
}

void blend_poses(const Pose& a, const Pose& b, f32 weight, Pose& out) {
    const f32 w = safe_weight(weight);
    const u32 n = min(min(a.bone_count, b.bone_count), kMaxBones);
    for (u32 i = 0; i < n; ++i) {
        const Vec3 t = lerp(a.translation[i], b.translation[i], w);
        const Quat r = nlerp(a.rotation[i], b.rotation[i], w);
        const Vec3 s = lerp(a.scale[i], b.scale[i], w);
        out.translation[i] = t;
        out.rotation[i] = r;
        out.scale[i] = s;
    }
    out.bone_count = n;
}

void blend_masked(const Pose& base, const Pose& layer, const BoneMask& mask, f32 weight, Pose& out) {
    const f32 w = safe_weight(weight);
    const u32 n = min(base.bone_count, kMaxBones);
    for (u32 i = 0; i < n; ++i) {
        if (mask.test(i) && i < layer.bone_count) {
            const Vec3 t = lerp(base.translation[i], layer.translation[i], w);
            const Quat r = nlerp(base.rotation[i], layer.rotation[i], w);
            const Vec3 s = lerp(base.scale[i], layer.scale[i], w);
            out.translation[i] = t;
            out.rotation[i] = r;
            out.scale[i] = s;
        } else if (&out != &base) {
            out.translation[i] = base.translation[i];
            out.rotation[i] = base.rotation[i];
            out.scale[i] = base.scale[i];
        }
    }
    out.bone_count = n;
}

BoneMask bone_mask_subtree(const Model& model, u32 root_bone) {
    BoneMask mask;
    const u32 n = model.bone_count();
    if (root_bone >= n) return mask;
    mask.set(root_bone);
    // Parents precede children, so one forward pass finds every descendant.
    for (u32 b = root_bone + 1; b < n; ++b) {
        const i32 parent = model.bone_parent(b);
        if (parent >= 0 && mask.test(static_cast<u32>(parent))) mask.set(b);
    }
    return mask;
}

BoneMask bone_mask_subtree(const Model& model, std::string_view root_bone_name) {
    const i32 bone = model.find_bone(root_bone_name);
    return bone < 0 ? BoneMask{} : bone_mask_subtree(model, static_cast<u32>(bone));
}

BoneMask bone_mask_with_ancestors(const Model& model, BoneMask mask) {
    const u32 n = model.bone_count();
    // Walk backwards: a child's parent has a lower index.
    for (u32 b = n; b-- > 0;) {
        if (!mask.test(b)) continue;
        const i32 parent = model.bone_parent(b);
        if (parent >= 0) mask.set(static_cast<u32>(parent));
    }
    return mask;
}

BoneMask bone_mask_hitboxes(const Model& model) {
    BoneMask mask;
    for (u32 i = 0; i < model.hitbox_count(); ++i) {
        const u32 bone = model.hitbox(i).bone;
        if (bone < model.bone_count()) mask.set(bone);
    }
    return bone_mask_with_ancestors(model, mask);
}

// ---------------------------------------------------------------------------
// Matrices
// ---------------------------------------------------------------------------

void compute_model_space(const Model& model, const Pose& pose, std::span<Mat4> out, const BoneMask* mask) {
    const u32 n = min(min(model.bone_count(), pose.bone_count), kMaxBones);
    GRIM_ASSERT(out.size() >= n);
    if (out.size() < n) return;
    for (u32 b = 0; b < n; ++b) {
        if (mask && !mask->test(b)) continue;
        const Mat4 local = Mat4::from_trs(pose.translation[b], pose.rotation[b], pose.scale[b]);
        const i32 parent = model.bone_parent(b);
        out[b] = parent >= 0 ? out[static_cast<u32>(parent)] * local : local;
    }
}

void compute_skin_matrices(const Model& model, std::span<const Mat4> model_space, std::span<SkinMatrix> out) {
    const u32 n = min(model.bone_count(), kMaxBones);
    GRIM_ASSERT(model_space.size() >= n && out.size() >= n);
    if (model_space.size() < n || out.size() < n) return;
    for (u32 b = 0; b < n; ++b) {
        const Mat4 s = model_space[b] * model.inverse_bind(b);
        SkinMatrix& dst = out[b];
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col) dst.m[row * 4 + col] = s.at(row, col);
        }
    }
}

Vec3 skin_transform_point(const SkinMatrix& m, Vec3 p) {
    return Vec3(m.m[0] * p.x + m.m[1] * p.y + m.m[2] * p.z + m.m[3],
                m.m[4] * p.x + m.m[5] * p.y + m.m[6] * p.z + m.m[7],
                m.m[8] * p.x + m.m[9] * p.y + m.m[10] * p.z + m.m[11]);
}

Vec3 skin_transform_vector(const SkinMatrix& m, Vec3 v) {
    return Vec3(m.m[0] * v.x + m.m[1] * v.y + m.m[2] * v.z, m.m[4] * v.x + m.m[5] * v.y + m.m[6] * v.z,
                m.m[8] * v.x + m.m[9] * v.y + m.m[10] * v.z);
}

Mat4 attachment_transform(const Model& model, std::span<const Mat4> model_space, u32 index) {
    if (index >= model.attachment_count()) return Mat4::identity();
    const gmdl::Attachment& at = model.attachment(index);
    const Quat r = normalize(Quat(at.rotation[0], at.rotation[1], at.rotation[2], at.rotation[3]));
    const Mat4 local = Mat4::from_trs(vec3_from(at.translation), r, Vec3(1.0f));
    if (at.bone == kModelOriginBone || at.bone >= model_space.size()) return local;
    return model_space[at.bone] * local;
}

u32 hitbox_obbs(const Model& model, std::span<const Mat4> model_space, const Mat4& entity, std::span<HitboxObb> out) {
    u32 written = 0;
    for (u32 i = 0; i < model.hitbox_count() && written < out.size(); ++i) {
        const gmdl::Hitbox& hb = model.hitbox(i);
        Mat4 m = entity;
        if (hb.bone != kModelOriginBone) {
            if (hb.bone >= model_space.size()) continue;  // bone matrices not provided
            m = entity * model_space[hb.bone];
        }
        const Vec3 mins = vec3_from(hb.mins);
        const Vec3 maxs = vec3_from(hb.maxs);
        const Vec3 center = (mins + maxs) * 0.5f;
        const Vec3 half = (maxs - mins) * 0.5f;
        HitboxObb& o = out[written++];
        o.center = transform_point(m, center);
        for (int axis = 0; axis < 3; ++axis) {
            const Vec3 c = m.col(axis).xyz();
            const f32 len = length(c);
            o.axes[axis] = len > 1e-12f
                               ? c * (1.0f / len)
                               : Vec3(axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f);
            o.half_extents[static_cast<usize>(axis)] = half[static_cast<usize>(axis)] * len;
        }
        o.group = hb.group;
        o.bone = hb.bone;
        o.hitbox = i;
    }
    return written;
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

u32 anim_events_crossed(const Model& model, u32 anim, f32 t0, f32 t1, bool loop, std::span<u32> out) {
    if (anim >= model.anim_count() || out.empty() || !std::isfinite(t0) || !std::isfinite(t1) || !(t1 > t0)) return 0;
    const gmdl::Anim& a = model.anim(anim);
    const f32 duration = model.anim_duration(anim);
    const u32 last_frame = a.num_frames - 1;
    const bool cyclic = loop && duration > 0.0f;
    u32 written = 0;

    // Frame an event fires on; the loop's last frame is the next cycle's frame 0.
    auto event_frame = [&](const gmdl::Event& e) { return (cyclic && e.frame >= last_frame) ? 0u : e.frame; };

    // Fires every event of this clip whose (cycle-relative) time + base is in
    // [t0, t1), in frame order. Clips have few events, so a selection pass per
    // event is cheaper than sorting into scratch memory.
    auto emit_cycle = [&](f32 base) {
        bool have_prev = false;
        u32 prev_frame = 0;
        u32 prev_index = 0;
        for (;;) {
            bool found = false;
            u32 best_frame = 0;
            u32 best_index = 0;
            for (u32 i = 0; i < model.event_count(); ++i) {
                const gmdl::Event& e = model.event(i);
                if (e.anim != anim) continue;
                const u32 frame = event_frame(e);
                if (have_prev && !event_key_before(prev_frame, prev_index, frame, i)) continue;
                if (!found || event_key_before(frame, i, best_frame, best_index)) {
                    found = true;
                    best_frame = frame;
                    best_index = i;
                }
            }
            if (!found) return;
            have_prev = true;
            prev_frame = best_frame;
            prev_index = best_index;
            const f32 t = base + static_cast<f32>(best_frame) / a.fps;
            if (t >= t0 && t < t1 && written < out.size()) out[written++] = best_index;
        }
    };

    if (!cyclic) {
        emit_cycle(0.0f);
        return written;
    }
    // Cycles overlapping [t0, t1); bounded so a huge time step cannot spin.
    const f32 first_cycle = std::floor(t0 / duration);
    for (u32 k = 0; k < 256 && written < out.size(); ++k) {
        const f32 base = (first_cycle + static_cast<f32>(k)) * duration;
        if (base >= t1) break;
        emit_cycle(base);
    }
    return written;
}

}  // namespace grim

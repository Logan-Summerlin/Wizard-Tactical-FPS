// Character hit boxes: the Phase 1 AABB layout (docs/design/game.md 7.3) and the
// model hit boxes of the spell system (docs/design/spells.md 6).
#include "game/shared/hitbox.h"

#include "engine/anim/anim.h"
#include "engine/collision/collision.h"
#include "engine/core/hash.h"
#include "game/shared/hitbox_builtin.h"

namespace game {

namespace {

// Standing layout relative to the hull centre (z in -36..36).
struct LayoutBox {
    f32 forward;     // centre offset along the facing direction
    f32 left;        // centre offset to the character's left
    f32 half_fwd;    // half extent along the facing direction
    f32 half_left;   // half extent sideways
    f32 z0, z1;      // standing z range
    u8 group;
};

constexpr LayoutBox kLayout[kMaxCharacterHitboxes] = {
    {0.0f, 0.0f, 6.0f, 6.0f, 23.0f, 36.0f, kHitHead},
    {0.0f, 0.0f, 8.0f, 9.0f, 6.0f, 23.0f, kHitChest},
    {0.0f, 13.0f, 4.0f, 4.0f, 0.0f, 22.0f, kHitArm},
    {0.0f, -13.0f, 4.0f, 4.0f, 0.0f, 22.0f, kHitArm},
    {0.0f, 0.0f, 8.0f, 8.0f, -6.0f, 6.0f, kHitStomach},
    {0.0f, 0.0f, 8.0f, 8.0f, -36.0f, -6.0f, kHitLeg},
};

constexpr f32 kStandHeight = 72.0f;
constexpr f32 kDuckHeight = 36.0f;

}  // namespace

u32 character_hitboxes(Vec3 origin, f32 yaw_degrees, Vec3 hull_mins, Vec3 hull_maxs, f32 duck_amount,
                       CharacterHitbox* out) {
    f32 s = 0.0f, c = 1.0f;
    grim::det_sincos(grim::deg_to_rad(yaw_degrees), &s, &c);
    const f32 as = grim::abs(s), ac = grim::abs(c);
    const f32 bottom = origin.z + hull_mins.z;
    f32 height = hull_maxs.z - hull_mins.z;
    const f32 d = grim::clamp(duck_amount, 0.0f, 1.0f);
    if (height > kDuckHeight + 0.5f) height -= (height - kDuckHeight) * d;  // ground crouch in progress
    if (!(height > 1.0f)) height = 1.0f;
    const f32 zscale = height / kStandHeight;
    for (u32 i = 0; i < kMaxCharacterHitboxes; ++i) {
        const LayoutBox& b = kLayout[i];
        // forward = (c, s), left = (-s, c)
        const f32 cx = origin.x + b.forward * c - b.left * s;
        const f32 cy = origin.y + b.forward * s + b.left * c;
        const f32 ex = ac * b.half_fwd + as * b.half_left;
        const f32 ey = as * b.half_fwd + ac * b.half_left;
        CharacterHitbox& h = out[i];
        h.mins = Vec3(cx - ex, cy - ey, bottom + (b.z0 + 36.0f) * zscale);
        h.maxs = Vec3(cx + ex, cy + ey, bottom + (b.z1 + 36.0f) * zscale);
        h.group = b.group;
    }
    return kMaxCharacterHitboxes;
}

bool trace_hitboxes(Vec3 start, Vec3 end, const CharacterHitbox* boxes, u32 count, HitboxHit* out) {
    const Vec3 delta = end - start;
    bool found = false;
    HitboxHit best;
    for (u32 i = 0; i < count; ++i) {
        f32 t = 0.0f;
        Vec3 n;
        // dir = delta with max_dist 1: t is the fraction along the segment.
        if (!grim::ray_vs_aabb(start, delta, 1.0f, boxes[i].mins, boxes[i].maxs, &t, &n)) continue;
        if (!found || t < best.fraction) {
            found = true;
            best.fraction = t;
            best.normal = n;
            best.box = i;
            best.group = boxes[i].group;
        }
    }
    if (found && out) *out = best;
    return found;
}

}  // namespace game

// ===============================================================================================
// Model hit boxes (Spike D)
// ===============================================================================================

namespace game {

const char* hitbox_pose_name(HitboxPose pose) {
    switch (pose) {
        case HitboxPose::Idle: return "idle";
        case HitboxPose::Run: return "run";
        case HitboxPose::Crouch: return "crouch";
        case HitboxPose::Count: break;
    }
    return "?";
}

HitboxPose hitbox_pose_for_pmove(const PmoveState& pm) {
    if (pmove_ducked(pm) || pm.duck_amount >= 0.5f) return HitboxPose::Crouch;
    if (!pmove_on_ground(pm)) return HitboxPose::Run;
    const f32 sq = pm.velocity.x * pm.velocity.x + pm.velocity.y * pm.velocity.y;
    return sq > kHitboxRunSpeed * kHitboxRunSpeed ? HitboxPose::Run : HitboxPose::Idle;
}

void CharacterHitboxModel::load_builtin() {
    count_ = kBuiltinHitboxCount;
    from_model_ = false;
    for (u32 p = 0; p < kHitboxPoseCount; ++p) {
        for (u32 i = 0; i < kMaxModelHitboxes; ++i) boxes_[p][i] = ModelHitbox{};
        for (u32 i = 0; i < count_; ++i) {
            const BuiltinHitbox& b = kBuiltinHitboxes[p][i];
            ModelHitbox& m = boxes_[p][i];
            m.center = Vec3(b.c[0], b.c[1], b.c[2]);
            m.axes[0] = Vec3(b.ax[0], b.ax[1], b.ax[2]);
            m.axes[1] = Vec3(b.ay[0], b.ay[1], b.ay[2]);
            m.axes[2] = Vec3(b.az[0], b.az[1], b.az[2]);
            m.half_extents = Vec3(b.h[0], b.h[1], b.h[2]);
            m.group = b.group;
        }
    }
}

grim::Status CharacterHitboxModel::load_from_model(const grim::Model& model) {
    if (!model.loaded() || model.hitbox_count() == 0) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "hitboxes: model has no hit boxes");
    }
    if (model.hitbox_count() > kMaxModelHitboxes) {
        return grim::make_error(grim::ErrorCode::LimitExceeded, "hitboxes: %u hit boxes (max %u)", model.hitbox_count(),
                                kMaxModelHitboxes);
    }
    static constexpr const char* kClips[kHitboxPoseCount] = {"idle", "run", "crouch_idle"};
    grim::Pose* pose = grim::mem_new<grim::Pose>(grim::MemTag::Temp);
    grim::Mat4* bones = static_cast<grim::Mat4*>(grim::mem_alloc(sizeof(grim::Mat4) * grim::kMaxBones, 16, grim::MemTag::Temp));
    grim::HitboxObb obbs[kMaxModelHitboxes];
    const u32 nb = model.bone_count();
    for (u32 p = 0; p < kHitboxPoseCount; ++p) {
        grim::pose_set_bind(model, *pose);
        const i32 clip = model.find_anim(kClips[p]);
        if (clip >= 0) grim::sample_anim(model, static_cast<u32>(clip), 0.0f, true, *pose);
        grim::compute_model_space(model, *pose, std::span<grim::Mat4>(bones, nb));
        const u32 n = grim::hitbox_obbs(model, std::span<const grim::Mat4>(bones, nb), grim::Mat4::identity(),
                                        std::span<grim::HitboxObb>(obbs, kMaxModelHitboxes));
        for (u32 i = 0; i < kMaxModelHitboxes; ++i) boxes_[p][i] = ModelHitbox{};
        for (u32 i = 0; i < n; ++i) {
            ModelHitbox& m = boxes_[p][i];
            m.center = obbs[i].center;
            for (int a = 0; a < 3; ++a) m.axes[a] = obbs[i].axes[a];
            m.half_extents = obbs[i].half_extents;
            m.group = obbs[i].group < kHitGroupCount ? static_cast<u8>(obbs[i].group) : static_cast<u8>(kHitGeneric);
        }
        count_ = n;
    }
    grim::mem_free(bones);
    grim::mem_delete(pose);
    from_model_ = true;
    return {};
}

u64 CharacterHitboxModel::hash() const {
    grim::Hasher64 h(0x484954424F584553ull);  // "HITBOXES"
    h.update(&count_, sizeof(count_));
    for (u32 p = 0; p < kHitboxPoseCount; ++p) {
        for (u32 i = 0; i < count_; ++i) {
            const ModelHitbox& m = boxes_[p][i];
            const f32 v[15] = {m.center.x,     m.center.y,     m.center.z,     m.axes[0].x,   m.axes[0].y,
                               m.axes[0].z,    m.axes[1].x,    m.axes[1].y,    m.axes[1].z,   m.axes[2].x,
                               m.axes[2].y,    m.axes[2].z,    m.half_extents.x, m.half_extents.y, m.half_extents.z};
            h.update(v, sizeof(v));
            h.update(&m.group, 1);
        }
    }
    return h.digest();
}

void CharacterHitboxModel::place(HitboxPose pose, Vec3 feet, f32 yaw_degrees, CharacterHitboxSet& out) const {
    f32 s = 0.0f, c = 1.0f;
    grim::det_sincos(grim::deg_to_rad(yaw_degrees), &s, &c);
    auto rot = [&](Vec3 v) { return Vec3(v.x * c - v.y * s, v.x * s + v.y * c, v.z); };
    out.count = count_;
    Vec3 mins(1e30f), maxs(-1e30f);
    const u32 p = static_cast<u32>(pose) < kHitboxPoseCount ? static_cast<u32>(pose) : 0;
    for (u32 i = 0; i < count_; ++i) {
        const ModelHitbox& m = boxes_[p][i];
        grim::Obb& o = out.boxes[i];
        o.center = feet + rot(m.center);
        for (int a = 0; a < 3; ++a) o.axes[a] = rot(m.axes[a]);
        o.half_extents = m.half_extents;
        out.groups[i] = m.group;
        // AABB of the OBB: |axes| . half extents per world axis.
        for (int k = 0; k < 3; ++k) {
            const usize uk = static_cast<usize>(k);
            const f32 r = grim::abs(o.axes[0][uk]) * o.half_extents.x + grim::abs(o.axes[1][uk]) * o.half_extents.y +
                          grim::abs(o.axes[2][uk]) * o.half_extents.z;
            mins[uk] = grim::min(mins[uk], o.center[uk] - r);
            maxs[uk] = grim::max(maxs[uk], o.center[uk] + r);
        }
    }
    if (count_ == 0) {
        mins = feet;
        maxs = feet;
    }
    out.mins = mins;
    out.maxs = maxs;
}

bool trace_hitbox_set(Vec3 start, Vec3 end, const CharacterHitboxSet& set, f32 inflate, HitboxHit* out) {
    const Vec3 delta = end - start;
    const f32 grow = inflate > 0.0f ? inflate : 0.0f;
    // Broad phase against the bounds of every box.
    f32 tb = 0.0f;
    if (!grim::ray_vs_aabb(start, delta, 1.0f, set.mins - Vec3(grow), set.maxs + Vec3(grow), &tb, nullptr)) return false;
    bool found = false;
    HitboxHit best;
    for (u32 i = 0; i < set.count && i < kMaxModelHitboxes; ++i) {
        grim::Obb box = set.boxes[i];
        box.half_extents += Vec3(grow);
        f32 t = 0.0f;
        Vec3 n;
        if (!grim::ray_vs_obb(start, delta, 1.0f, box, &t, &n)) continue;
        if (!found || t < best.fraction) {
            found = true;
            best.fraction = t;
            best.normal = n;
            best.box = i;
            best.group = set.groups[i];
        }
    }
    if (found && out) *out = best;
    return found;
}

}  // namespace game

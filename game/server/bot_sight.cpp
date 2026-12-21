// Bot sight: which points of a character a bot sees (bot_sight.h, docs/design/bots.md 3).
#include "game/server/bot_sight.h"

#include "game/server/bot_annotations.h"
#include "game/server/sv_spell.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kViewRange = 4000.0f;
constexpr f32 kHalfFovCos = 0.5f;  // 120 degree field of view

Vec3 view_dir(const PlayerComponent& p) {
    const Angles a = usercmd_angles(p.last_cmd);
    const f32 yaw = a.yaw * grim::kPi / 180.0f;
    const f32 pitch = a.pitch * grim::kPi / 180.0f;
    const f32 c = grim::det_cos(pitch);
    return Vec3(grim::det_cos(yaw) * c, grim::det_sin(yaw) * c, -grim::det_sin(pitch));
}

// The points of a character a bot looks for, in the order it tries them: the eye, the chest, the shins.
constexpr u32 kSightPointCount = 3;
Vec3 sight_point(const PlayerComponent& q, u32 i) {
    if (i == 0) return bot_eye(q);
    if (i == 1) return q.pm.origin + Vec3(0.0f, 0.0f, 8.0f);
    return bot_feet(q) + Vec3(0.0f, 0.0f, 12.0f);
}

// Whether `pt`, a point of the player in `target_slot`, is in clear sight of `viewer`'s eye: a shot
// there meets nothing but the target, and no fog lies between.
bool point_in_sight(const GameWorld& w, const PlayerComponent& viewer, u32 target_slot, Vec3 pt) {
    const Vec3 eye = bot_eye(viewer);
    const WorldTrace tr = w.trace_shot(eye, pt, w.player_handle(viewer.slot));
    const bool clear = tr.entity == w.player_handle(target_slot) || (!tr.tr.hit() && !tr.hit_character);
    return clear && !sv_vision_blocked(w, eye, pt);
}

}  // namespace

bool bot_can_see(const GameWorld& w, const PlayerComponent& viewer, u32 target_slot) {
    const PlayerComponent* q = w.player(target_slot);
    if (!q || !q->alive || !viewer.alive) return false;
    if (status_active(viewer.status_end_tick, kStatusBlind, w.tick())) return false;
    const Vec3 eye = bot_eye(viewer);
    const Vec3 to = q->pm.origin - eye;
    const f32 dist = grim::length(to);
    if (dist > kViewRange || dist < 1.0f) return dist < 1.0f;
    if (grim::dot(view_dir(viewer), to * (1.0f / dist)) < kHalfFovCos) return false;
    for (u32 i = 0; i < kSightPointCount; ++i) {
        if (point_in_sight(w, viewer, target_slot, sight_point(*q, i))) return true;
    }
    return false;
}

Vec3 bot_aim_point(const GameWorld& w, const PlayerComponent& viewer, u32 target_slot, bool head) {
    const PlayerComponent* q = w.player(target_slot);
    if (!q) return Vec3();
    const Vec3 wanted = sight_point(*q, head ? 0 : 1);
    if (point_in_sight(w, viewer, target_slot, wanted)) return wanted;
    for (u32 i = 0; i < kSightPointCount; ++i) {
        const Vec3 pt = sight_point(*q, i);
        if (point_in_sight(w, viewer, target_slot, pt)) return pt;
    }
    return wanted;
}

}  // namespace game

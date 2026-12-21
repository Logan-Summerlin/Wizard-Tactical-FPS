// Projectile primitive (docs/design/spells.md 5.2).
#include "game/shared/projectile.h"

namespace game {

Trajectory projectile_trajectory(Vec3 origin, Vec3 dir, f32 speed, f32 gravity, u32 time) {
    Trajectory tr;
    tr.start_tick = time / kSubTicks;
    const f32 tf = static_cast<f32>(time % kSubTicks) / static_cast<f32>(kSubTicks) *
                   grim::kTickSecondsF;  // seconds after start_tick
    const Vec3 v = dir * speed;
    if (gravity > 0.0f) {
        // position(t) = base + delta t - 0.5 g t^2 (z), velocity(t) = delta - g t (z):
        // at t = tf the projectile is at origin with velocity v.
        tr.type = TrajectoryType::Gravity;
        tr.gravity = gravity;
        tr.delta = Vec3(v.x, v.y, v.z + gravity * tf);
        tr.base = origin - tr.delta * tf + Vec3(0.0f, 0.0f, 0.5f * gravity * tf * tf);
    } else {
        tr.type = TrajectoryType::Linear;
        tr.delta = v;
        tr.base = origin - v * tf;
    }
    return tr;
}

SpellHit projectile_sweep(const SpellTraceWorld& world, const Trajectory& traj, u32 tick, Vec3 from, f32 radius,
                          u32 owner_entity, Vec3* to, bool characters) {
    const Vec3 end = trajectory_position(traj, tick + 1);
    if (to) *to = end;
    if (!characters) return spell_trace_brushes(world, from, end, radius, kSpellTraceMask);
    return spell_trace(world, from, end, radius, kSpellTraceMask, owner_entity);
}

}  // namespace game

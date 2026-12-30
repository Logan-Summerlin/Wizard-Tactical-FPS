// Thrown flight: bounce, stick, rest.
#include "game/shared/thrown.h"

#include "game/shared/game_types.h"
#include "game/shared/projectile.h"

namespace game {

namespace {

constexpr f32 kSurfaceStandoff = 0.25f;  // relaunch this far off the surface it bounced on

// The body at rest where it hit.
void rest_at(ThrownBody& body, Vec3 at, u32 tick) {
    body.resting = true;
    body.origin = at;
    body.traj = Trajectory{};
    body.traj.type = TrajectoryType::Stationary;
    body.traj.start_tick = tick + 1;
    body.traj.base = at;
}

}  // namespace

ThrownBody thrown_launch(Vec3 origin, Vec3 dir, f32 speed, Vec3 carrier_velocity, f32 gravity, u64 time) {
    const Vec3 v = dir * speed + carrier_velocity;
    const f32 len = grim::length(v);
    ThrownBody body;
    body.traj = projectile_trajectory(origin, len > 0.0f ? v * (1.0f / len) : dir, len, gravity, time);
    body.origin = origin;
    return body;
}

ThrownEvent thrown_advance(const SpellTraceWorld& world, const ThrownDef& def, f32 gravity, ThrownBody& body, u32 tick,
                           u32 ignore_entity, SpellHit* hit) {
    if (body.resting) return ThrownEvent::None;
    Vec3 to;
    const SpellHit h = projectile_sweep(world, body.traj, tick, body.origin, kThrownRadius, ignore_entity, &to);
    if (!h.hit) {
        body.origin = to;
        return ThrownEvent::None;
    }
    if (hit) *hit = h;
    if (h.sky) return ThrownEvent::Sky;
    if (def.fuse == FuseKind::Impact) {
        body.origin = h.end;
        return ThrownEvent::Impact;
    }
    if (def.stick && !h.character) {
        rest_at(body, h.end, tick);
        return ThrownEvent::Rest;
    }
    // Bounce: the speed along the normal reversed and scaled by `bounce`, the rest by the friction.
    const Vec3 v = trajectory_velocity(body.traj, tick);
    const Vec3 n = h.normal;
    const Vec3 vn = n * grim::dot(v, n);
    Vec3 out = (v - vn) * kThrownFriction - vn * def.bounce;
    f32 speed = grim::length(out);
    ++body.bounces;
    if ((n.z >= kThrownFloorNormal && speed < kThrownRestSpeed) || body.bounces >= kThrownMaxBounces) {
        if (!h.character) {
            rest_at(body, h.end, tick);
            return ThrownEvent::Rest;
        }
        // Nothing rests on a body, which would leave it hanging in the air: it slides off and falls.
        out = grim::normalize_or(Vec3(v.x, v.y, 0.0f), Vec3(1.0f, 0.0f, 0.0f)) * kThrownRestSpeed;
        speed = kThrownRestSpeed;
    }
    const Vec3 from = h.end + n * kSurfaceStandoff;
    body.traj = projectile_trajectory(from, out * (1.0f / speed), speed, gravity, sub_ticks(tick + 1));
    body.origin = from;
    return ThrownEvent::Bounce;
}

bool thrown_simulate(const SpellTraceWorld& world, const ThrownDef& def, f32 gravity, ThrownBody body, u32 tick,
                     u32 ignore_entity, Vec3* out) {
    const u32 limit = seconds_to_ticks(kThrownMaxSeconds);
    const u32 fuse = def.fuse == FuseKind::Timer ? seconds_to_ticks(def.fuse_time) : limit;
    const u32 airburst = def.fuse == FuseKind::Impact && def.airburst > 0.0f ? seconds_to_ticks(def.airburst) : limit;
    const u32 end = fuse < airburst ? fuse : airburst;
    for (u32 t = 0; t < end; ++t) {
        const ThrownEvent ev = thrown_advance(world, def, gravity, body, tick + t, ignore_entity, nullptr);
        if (ev == ThrownEvent::Sky) return false;
        if (ev == ThrownEvent::Impact || (ev == ThrownEvent::Rest && def.fuse == FuseKind::Rest)) break;
        if (body.resting && def.fuse != FuseKind::Timer) break;
    }
    *out = body.origin;
    return true;
}

}  // namespace game

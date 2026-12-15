// Trajectory evaluation (PROJECT_PLAN 5.7: projectiles replicate
// trajectories). Plain IEEE float arithmetic in a fixed order, so server and
// clients evaluate bit-identical positions for the same tick.
#include "game/shared/entity_state.h"

namespace game {

namespace {

f32 elapsed_seconds(const Trajectory& tr, f32 tick) {
    const f32 dt = tick - static_cast<f32>(tr.start_tick);
    return dt > 0.0f ? dt * grim::kTickSecondsF : 0.0f;
}

Vec3 evaluate(const Trajectory& tr, f32 t) {
    switch (tr.type) {
        case TrajectoryType::Stationary: return tr.base;
        case TrajectoryType::Linear: return tr.base + tr.delta * t;
        case TrajectoryType::LinearStop: {
            const f32 limit = static_cast<f32>(tr.duration) * grim::kTickSecondsF;
            return tr.base + tr.delta * (t < limit ? t : limit);
        }
        case TrajectoryType::Gravity: {
            Vec3 p = tr.base + tr.delta * t;
            p.z -= 0.5f * tr.gravity * t * t;
            return p;
        }
    }
    return tr.base;
}

}  // namespace

Vec3 trajectory_position(const Trajectory& tr, u32 tick) {
    if (tick <= tr.start_tick) return evaluate(tr, 0.0f);
    return evaluate(tr, static_cast<f32>(tick - tr.start_tick) * grim::kTickSecondsF);
}

Vec3 trajectory_position_at(const Trajectory& tr, f32 tick) { return evaluate(tr, elapsed_seconds(tr, tick)); }

Vec3 trajectory_velocity(const Trajectory& tr, u32 tick) {
    switch (tr.type) {
        case TrajectoryType::Stationary: return Vec3();
        case TrajectoryType::Linear: return tr.delta;
        case TrajectoryType::LinearStop:
            return (tick >= tr.start_tick && tick - tr.start_tick < tr.duration) ? tr.delta : Vec3();
        case TrajectoryType::Gravity: {
            const f32 t = tick > tr.start_tick ? static_cast<f32>(tick - tr.start_tick) * grim::kTickSecondsF : 0.0f;
            Vec3 v = tr.delta;
            v.z -= tr.gravity * t;
            return v;
        }
    }
    return Vec3();
}

}  // namespace game

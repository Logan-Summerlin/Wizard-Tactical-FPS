// Projectile primitive (8.7 slow projectiles, 10.3 Projectile). A projectile is its Trajectory (entity_state.h): base,
// velocity, gravity and start tick. Its position at any tick is a pure function of the trajectory, so the server
// simulates it, the netcode replicates only the trajectory, and a predicting client draws the very same path.
#pragma once

#include "game/shared/entity_state.h"
#include "game/shared/spell_defs.h"
#include "game/shared/spell_trace.h"

namespace game {

inline constexpr u32 kSubTicks = 256;  // sub-tick resolution of cast times (UserCmd::fire_fraction units)

// Trajectory of a projectile cast at sub-tick time `time` (tick * kSubTicks + fraction) from `origin` along unit `dir`
// at `speed`, with `gravity` in u/s^2 (0 = Linear).
Trajectory projectile_trajectory(Vec3 origin, Vec3 dir, f32 speed, f32 gravity, u32 time);

// Gravity of a cast (u/s^2): CastDef::gravity x MoveVars::gravity.
inline f32 projectile_gravity(const CastDef& cast, f32 world_gravity) { return cast.gravity * world_gravity; }

// One tick of flight: sweeps from `from` (its position at the start of `tick`) to trajectory_position(traj, tick + 1).
// Returns the hit (hit = false: the projectile reached `*to`).
SpellHit projectile_sweep(const SpellTraceWorld& world, const Trajectory& traj, u32 tick, Vec3 from, f32 radius,
                          u32 owner_entity, Vec3* to, bool characters = true);

}  // namespace game

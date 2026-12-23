// Thrown flight: how a thrown scroll, rune or flask flies, bounces and comes to rest. A pure function of the trace
// world, the definition and the body, so the server moves thrown items with it and the bots plan their throws with the
// very same code (thrown_simulate).
#pragma once

#include "game/shared/entity_state.h"
#include "game/shared/spell_defs.h"
#include "game/shared/spell_trace.h"

namespace game {

inline constexpr f32 kThrownRadius = 2.0f;       // collision half-size of a thrown item
inline constexpr f32 kThrownFriction = 0.75f;    // share of the speed along the surface kept by a bounce
inline constexpr f32 kThrownRestSpeed = 48.0f;   // u/s: slower than this after a floor bounce: at rest
inline constexpr f32 kThrownFloorNormal = 0.7f;  // a surface it can rest on (as pmove's standable floor)
inline constexpr u32 kThrownMaxBounces = 12;     // then it rests wherever it is
inline constexpr f32 kThrownMaxSeconds = 8.0f;   // a rest or impact fuse goes off at the latest after this

struct ThrownBody {
    Trajectory traj;
    Vec3 origin;  // position at the start of the next tick
    u32 bounces = 0;
    bool resting = false;
};

enum class ThrownEvent : u8 { None = 0, Bounce, Rest, Impact, Sky };

// A body thrown at sub-tick time `time` from `origin` along unit `dir` at `speed`, plus the
// thrower's velocity, under `gravity` (u/s^2).
ThrownBody thrown_launch(Vec3 origin, Vec3 dir, f32 speed, Vec3 carrier_velocity, f32 gravity, u32 time);

// One tick of flight of `body` (ignoring character `ignore_entity`, the thrower). Returns what
// happened; `hit` (optional) receives the trace of a Bounce, Rest, Impact or Sky.
ThrownEvent thrown_advance(const SpellTraceWorld& world, const ThrownDef& def, f32 gravity, ThrownBody& body, u32 tick,
                           u32 ignore_entity, SpellHit* hit);

// Where a throw goes off (the bots' lineups): flies the body from `tick` until its fuse (Timer: `fuse_ticks` after the
// throw), its impact (FuseKind::Impact; an airburst after `airburst_ticks`), its rest (FuseKind::Rest) or
// kThrownMaxSeconds.
bool thrown_simulate(const SpellTraceWorld& world, const ThrownDef& def, f32 gravity, ThrownBody body, u32 tick,
                     u32 ignore_entity, Vec3* out);

}  // namespace game

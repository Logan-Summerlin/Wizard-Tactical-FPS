// The minions GameSystem: skeletons raised by a Grave Bell (MVP M8;
// PROJECT_PLAN 9.11, 11.1; docs/design/minions.md).
//
//   game::sv_minions_init();   // sv_init registers it (order 120: after the spells and archetypes)
//
// A thrown item whose definition has `summon { minion skeleton count 2 ... }`
// raises its minions where it goes off (sv_thrown.cpp calls sv_minions_summon).
// Each minion is a character entity (EntityType::Minion, MinionComponent):
// the world collides with it, traces its hit boxes and damages it; any
// headshot kills it. This system runs its state machine
//
//   Rise -> Advance (along the throw, up to `advance` walking units on the
//   navmesh) -> Engage (an enemy player in sight within sight_range) ->
//   Guard (hold the advance's end) -> Collapse (lifetime over, killed, or
//   the round ended)
//
// deciding at think_rate (10 Hz, staggered) and moving every tick with pmove
// and a command it makes itself. A swing is telegraphed by a 0.4 s wind-up
// and lands only if the target is still in reach. Sight respects fog and
// Arcane Barriers (sv_vision_blocked). Caps: cap_per_team per kind and team
// and kMaxMinionsAlive in all; raising one more collapses the oldest.
// Damage a minion deals is credited to its owner with the summoning item
// (the owner gets that item's kill reward); destroying one pays its
// kill_reward (the Sunder module).
#pragma once

#include "game/server/game_world.h"
#include "game/server/minion_defs.h"

namespace game {

inline constexpr u32 kMaxMinionsAlive = 10;  // both teams (PROJECT_PLAN 11.1)

void sv_minions_init();
void sv_minions_shutdown();

// The minion definitions (the `minion` blocks of defs/items.gdf, else built in).
const MinionTable& sv_minion_defs();

// Raises the minions of `summon` for `owner` at `at`, to advance along `dir` (horizontal, unit).
// `item` is the summoning item (ItemTable id + 1). Returns how many rose.
u32 sv_minions_summon(GameWorld& world, EntityHandle owner, u16 item, const SummonDef& summon, Vec3 at, Vec3 dir);

// Server time spent on minions (the PROJECT_PLAN 11.1 budget: 0.3 ms per tick at the cap).
struct MinionTiming {
    u32 alive = 0;       // after the last tick
    f64 last_ms = 0.0;   // the last tick
    f64 max_ms = 0.0;    // since the map loaded
    f64 total_ms = 0.0;
    u64 ticks = 0;       // ticks with at least one minion
};
const MinionTiming& sv_minion_timing();

}  // namespace game

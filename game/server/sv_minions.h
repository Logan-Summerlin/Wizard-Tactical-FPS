// The minions GameSystem: skeletons raised by a Grave Bell.
#pragma once

#include "game/server/game_world.h"
#include "game/server/minion_defs.h"

namespace game {

inline constexpr u32 kMaxMinionsAlive = 10;  // both teams

void sv_minions_init();
void sv_minions_shutdown();

// The minion definitions (the `minion` blocks of defs/items.gdf, else built in).
const MinionTable& sv_minion_defs();
// Reads them again. The names must be the same while a world runs: minions refer to their kind by number.
void sv_minions_load_definitions();

// Raises the minions of `summon` for `owner` at `at`, to advance along `dir` (horizontal, unit).
// `item` is the summoning item (ItemTable id + 1). Returns how many rose.
u32 sv_minions_summon(GameWorld& world, EntityHandle owner, u16 item, const SummonDef& summon, Vec3 at, Vec3 dir);

// Server time spent on minions.
struct MinionTiming {
    u32 alive = 0;      // after the last tick
    f64 last_ms = 0.0;  // the last tick
    f64 max_ms = 0.0;   // since the map loaded
    f64 total_ms = 0.0;
    u64 ticks = 0;  // ticks with at least one minion
};

}  // namespace game

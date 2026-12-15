// The Sunder rules module (docs/design/sunder.md; sunder-rules.md,
// economy.md): the "sunder" GameSystem that runs a match in every world whose
// rules say GameMode::Sunder.
//
//   game::sv_sunder_init();   // sv_init registers it (order 50: before the spells)
//
// It drives GameWorld::sunder() (SunderState) through the match phases
// (warmup, countdown, freeze time, live, planted, round end, halftime,
// overtime, match end), owns the economy (gold per player, round income,
// kill rewards), the Rift Seed (carrier, drops, returns, plant, Seal),
// buying, radar spotting and the HUD config strings. Every decision is a
// function of the world state and its recorded inputs, so demos replay it.
//
// Hooks (game_system.h) and the tick order of sunder-rules.md 5:
//   on_tick_begin    phase timers (step 0), player restrictions for the tick
//   on_player_cmd    channel input (plant / Seal start and key release)
//   on_damage        channel interruption (enemy damage), assists, kill credit
//   on_player_death  rewards, drops, warmup respawn
//   on_tick_end      steps 4-8: channels, objectives, eliminations, timers,
//                    round end; then the seed, spotting and config strings
//   on_player_action buy, sell, ready
#pragma once

#include "game/server/game_world.h"

namespace game {

void sv_sunder_init();
void sv_sunder_shutdown();

// The default kit of a side (its free wand and the Dagger), ItemTable ids;
// returns the count.
u32 sunder_base_loadout(const ItemTable& items, u8 team, u16* out, u32 capacity);

}  // namespace game

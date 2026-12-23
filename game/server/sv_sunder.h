// The Sunder rules module: the "sunder" GameSystem that runs a match in every world whose rules say GameMode::Sunder.
#pragma once

#include "game/server/game_world.h"

namespace game {

void sv_sunder_init();
void sv_sunder_shutdown();

// The default kit of a side (its free wand and the Dagger), ItemTable ids;
// returns the count.
u32 sunder_base_loadout(const ItemTable& items, u8 team, u16* out, u32 capacity);

}  // namespace game

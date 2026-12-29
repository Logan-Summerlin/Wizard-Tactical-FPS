// The spell system's server integration. sv_spells_init() registers the "spells" GameSystem (order 100), so every
// GameWorld in the process runs spells.
#pragma once

#include "game/server/game_world.h"
#include "game/server/sv_combat.h"

namespace game {

// Registers the spell GameSystem (idempotent) and links the cvars/commands.
// Call once from init code (sv_init does), before maps are loaded.
void sv_spells_init();
// Unregisters the system and frees every SpellWorld.
void sv_spells_shutdown();

// The spell state of a loaded world (nullptr when none: system not
// registered when the map loaded, or the world is not loaded).
SpellWorld* sv_spell_world(const GameWorld& world);

// Whether fog or a Barrier hides `to` from `from` (combat_vision_blocked; false without a spell system).
bool sv_vision_blocked(const GameWorld& world, Vec3 from, Vec3 to);
// Whether an eye at `from` sees `to`: neither the map nor a Barrier nor fog is in the way. What spells pass is
// GameWorld::path_clear.
bool sv_sees(const GameWorld& world, Vec3 from, Vec3 to);

// The process-wide character hit box model.
const CharacterHitboxModel& sv_hitbox_model();

// Definitions text used instead of defs/items.gdf (tests, tools); empty
// string_view = read the VFS. The text must outlive the next map load.
void sv_spells_set_definitions_override(std::string_view gdf_text);

// The acceptance harness (sv_spell_range.cpp): runs on the loaded map with sv_frame(), prints the damage/TTK table.
// `what`: "all", "storm", "fireball", "jump". Returns the number of rows that disagree with the expected numbers.
u32 sv_spike_d_range(std::string_view what);

// Replaces the spell definitions of a running world (`reload_defs`): same items, new numbers. Returns false (and loads
// the built-ins) on a GDF syntax error.
bool sv_spells_reload(GameWorld& world, std::string_view gdf_text, const char* source);

}  // namespace game

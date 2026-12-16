// The spell system's server integration (Spike D; PROJECT_PLAN 10;
// docs/design/spells.md 2).
//
// sv_spells_init() registers the "spells" GameSystem (order 100), so every
// GameWorld in the process runs spells:
//
//   on_map_load      builds the world's SpellWorld: SpellTable from
//                    defs/items.gdf through the VFS (built-in definitions
//                    when the VFS has none), registers fx/sound config
//                    strings, surface penetration from defs/surfaces.gdf,
//                    clears the lag compensation history and burns.
//   on_map_unload    frees it.
//   on_tick_begin    burn damage, status speed scales, fields (fire damage, parted fog, expiry).
//   on_player_spawn  fills charges and reserves (spell_state_reset).
//   on_player_cmd    spell_step() for the command, then the shots
//                    (combat_execute_cast): casting happens here, after pmove.
//   on_player_death  stops burns, clears telegraph bits.
//   on_tick_end      projectiles (combat_run_projectiles), then the lag
//                    compensation frame (combat_record_history).
//   on_entity_free   forgets per-entity state.
//
// Hit boxes: the process loads models/characters/blockout.gmdl through the
// VFS once (sv_hitbox_model) and falls back to the built-in table.
//
// Cvars (game/server, CVAR_SERVER):
//   sv_unlag 1          lag-compensate hitscan and melee casts of human players
//   sv_maxunlag 0.2     maximum rewind in seconds (PROJECT_PLAN 8.7)
//   sv_spell_log 0      log every spell hit (item, target, hit group, distance, raw/health/ward damage)
//   sv_hitbox_model "models/characters/blockout.gmdl"   character model for hit boxes ("" = built-in)
// Commands:
//   spell_info [item]   prints the loaded spell definitions
//   spike_d_range [all|storm|fireball|jump]  the Spike D acceptance run on the loaded map (sv_spell_range.cpp)
#pragma once

#include "game/server/game_world.h"
#include "game/server/sv_combat.h"

namespace game {

// Registers the spell GameSystem (idempotent) and links the cvars/commands.
// Call once from init code (sv_init does), before maps are loaded.
void sv_spells_init();
// Unregisters the system and frees every SpellWorld.
void sv_spells_shutdown();
bool sv_spells_registered();

// The spell state of a loaded world (nullptr when none: system not
// registered when the map loaded, or the world is not loaded).
SpellWorld* sv_spell_world(const GameWorld& world);

// Whether fog hides `to` from `from` in this world (combat_vision_blocked; false without a
// spell system). Bot sight and radar spotting use it on top of their world traces.
bool sv_vision_blocked(const GameWorld& world, Vec3 from, Vec3 to);

// The process-wide character hit box model.
const CharacterHitboxModel& sv_hitbox_model();

// Definitions text used instead of defs/items.gdf (tests, tools); empty
// string_view = read the VFS. The text must outlive the next map load.
void sv_spells_set_definitions_override(std::string_view gdf_text);

// The acceptance harness (sv_spell_range.cpp): runs on the loaded map with
// sv_frame(), prints the damage/TTK table. `what`: "all", "storm",
// "fireball", "jump". Returns the number of rows that disagree with the
// expected numbers (0 = matches ttk-tables.md).
u32 sv_spike_d_range(std::string_view what);

// Replaces the spell definitions of a running world (`reload_defs`, MVP M2):
// same items, new numbers. Returns false (and loads the built-ins) on a GDF
// syntax error.
bool sv_spells_reload(GameWorld& world, std::string_view gdf_text, const char* source);

}  // namespace game

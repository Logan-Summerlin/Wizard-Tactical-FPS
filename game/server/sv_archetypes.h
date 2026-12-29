// The archetypes GameSystem: archetype picks, passives and the signature spells.
#pragma once

#include <string_view>

#include "game/server/game_world.h"
#include "game/shared/archetypes.h"

namespace game {

void sv_archetypes_init();
void sv_archetypes_shutdown();

// The archetype definitions (defs/archetypes.gdf, else the built-in table), loaded once per process.
const ArchetypeTable& sv_archetypes();
// Reads them again. The names must be the same while a world runs: players refer to archetypes by number.
void sv_archetypes_load_definitions();
// Tests: definitions text used instead of the file ("" = the file).
void sv_archetypes_set_definitions_override(std::string_view gdf_text);
// A playable archetype by name or display name (case-insensitive), -1 when none.
i32 sv_archetype_find(std::string_view name);

// The recharge time multiplier of a player's passive (1 without archetypes).
f32 sv_archetype_recharge_scale(const GameWorld& world, const PlayerComponent& player);
// Whether `player` may pick an archetype now (archetypes on, the phase allows it).
bool sv_archetype_pick_open(const GameWorld& world);
// How many players of `team` play archetype `id` (ArchetypeTable id), not counting slot `except`.
u32 sv_archetype_team_count(const GameWorld& world, u8 team, i32 id, i32 except = -1);

// The placement of an Arcane Barrier a caster at `eye` looking along `forward` would get (barrier_placement): false
// when refused (the floor is too far, not walkable, no headroom, or it would cover a character, the Rift Seed or the
// planted Rift).
bool sv_barrier_placement(const GameWorld& world, const SignatureDef& sig, Vec3 eye, Vec3 forward,
                          BarrierPlacement* out);

}  // namespace game

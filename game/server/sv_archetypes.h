// The archetypes GameSystem: archetype picks, passives and the signature
// spells (MVP M8; docs/design/archetypes.md, PROJECT_PLAN 9.5).
//
//   game::sv_archetypes_init();   // sv_init registers it (order 110: after the spells)
//
// It runs in every world whose rules have archetypes on (GameRules::archetypes,
// mp_archetypes); with them off (the Classic rule set) it does nothing.
//
//   * Picks: the recorded player action Archetype (`archetype wizard`) during
//     warmup, the countdown, halftime, an overtime intro or the freeze time of
//     a half's first round; at most GameRules::archetype_limit per team. A
//     player who spawns without one gets a random playable archetype that
//     respects the limit (seeded stream).
//   * Passives: Studious (recharge x 0.85, read by the cast step through
//     sv_archetype_recharge_scale) and Soul Siphon (+15 health per kill).
//   * Signatures, cast with kButtonSpell during Live or RiftPlanted, one
//     charge per round (restored at every spawn): the Arcane Barrier (hold,
//     release: a wall on the floor point under the crosshair that rises,
//     blocks movement, spells and sight, takes 600 damage and stands 10 s) and
//     the Hex Mark (a bolt that Marks the first enemy player it hits: +10%
//     damage taken, seen through walls by the caster's team, a charge back
//     when the Marked player dies to that team, at most 2).
//   * The config string kCsArchetypes: per player slot its archetype and
//     signature charges (HUD, scoreboard, the client's own Studious).
//
// Hooks: on_tick_begin (Barriers rise, break, end; Mark bits), on_player_spawn
// (a pick, the charges), on_player_cmd (signature casts), on_player_death
// (Soul Siphon, the Hex Mark refund), on_tick_end (Hex Mark bolts), on_player_action.
#pragma once

#include <string_view>

#include "game/server/game_world.h"
#include "game/shared/archetypes.h"

namespace game {

void sv_archetypes_init();
void sv_archetypes_shutdown();

// The archetype definitions (defs/archetypes.gdf, else the built-in table), loaded once per process.
const ArchetypeTable& sv_archetypes();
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

// The placement of an Arcane Barrier a caster at `eye` looking along `forward` would get
// (archetypes.md 2; barrier_placement): false when refused (the floor is too far, not walkable,
// no headroom, or it would cover a character, the Rift Seed or the planted Rift). Bots use it to aim.
bool sv_barrier_placement(const GameWorld& world, const SignatureDef& sig, Vec3 eye, Vec3 forward,
                          BarrierPlacement* out);

}  // namespace game

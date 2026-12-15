// Simulation rules that are not movement (docs/design/game.md 5.2).
//
// Like MoveVars, GameRules is plain data passed into the world: game code
// never reads cvars. The server builds it from its sv_*/mp_* cvars
// (game/server/sv_main.cpp), demos store it, and changing it mid-game is an
// explicit, recorded world input (GameWorld::set_rules).
#pragma once

#include <type_traits>

#include "game/shared/game_types.h"

namespace game {

enum class GameMode : u32 {
    Sandbox = 0,  // Phase 1: free movement, respawns, default loadout, training dummies
};

struct GameRules {
    u32 mode = static_cast<u32>(GameMode::Sandbox);
    f32 respawn_time = 3.0f;           // seconds from death to respawn (< 0: never)
    u32 friendly_fire = 1;             // 0: no damage between teammates (team != none)
    f32 friendly_fire_direct = 0.33f;  // scale for direct hits on teammates (PROJECT_PLAN 9.3)
    f32 friendly_fire_area = 0.5f;     // scale for area damage on teammates
    u32 fall_damage = 1;               // 0: no fall damage
    u32 cheats = 0;                    // sv_cheats: noclip/god allowed
    f32 dummy_respawn_scale = 1.0f;    // multiplies info_target_dummy "respawn" delays
};
static_assert(std::is_trivially_copyable_v<GameRules>, "GameRules must be POD");
static_assert(sizeof(GameRules) == 8 * 4, "GameRules: 4-byte fields only");

inline constexpr u32 kGameRulesFieldCount = sizeof(GameRules) / 4;

// xxHash64 of every field's bits (little-endian).
u64 game_rules_hash(const GameRules& rules);
// NaN -> default, clamps to sane ranges; returns true if anything changed.
bool game_rules_sanitize(GameRules& rules);

}  // namespace game

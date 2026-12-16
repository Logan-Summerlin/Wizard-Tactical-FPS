// Simulation rules that are not movement (docs/design/game.md 5.2).
//
// Like MoveVars, GameRules is plain data passed into the world: game code
// never reads cvars. The server builds it from its sv_*/mp_* cvars and the
// mode definitions (defs/modes.gdf, defs/economy.gdf; game/server/sv_mode.cpp),
// demos store it, and changing it mid-game is an explicit, recorded world
// input (GameWorld::set_rules).
//
// The Sunder block holds every number of the Sunder rules module
// (docs/design/sunder-rules.md, economy.md): it is read only while `mode` is
// GameMode::Sunder. Durations are seconds; the rules module converts them to
// ticks once (sunder-rules.md 3.1).
#pragma once

#include <cstddef>
#include <type_traits>

#include "game/shared/game_types.h"

namespace game {

enum class GameMode : u32 {
    Sandbox = 0,  // Phase 1: free movement, respawns, default loadout, training dummies
    Sunder = 1,   // 5v5 attack and defence with the Rift Seed (sunder-rules.md)
};

inline constexpr u32 kLossBonusLevels = 5;  // economy.md 2.2: levels 0..4

// Sunder rules (sunder-rules.md 12, economy.md 2). Defaults are the
// competitive values of the design documents; the server overrides them from
// defs/modes.gdf, defs/economy.gdf and the mp_* cvars.
struct SunderRules {
    // Phases (seconds).
    f32 warmup_time = 0.0f;  // 0: no warmup (straight to the countdown)
    f32 countdown_time = 10.0f;
    f32 freeze_time = 15.0f;
    f32 buy_time = 20.0f;  // after the freeze time ends
    f32 round_time = 115.0f;
    f32 plant_time = 3.2f;
    f32 rift_timer = 40.0f;
    f32 seal_time = 10.0f;
    f32 seal_time_sigil = 5.0f;
    f32 seal_checkpoint = 0.5f;  // fraction of the Seal kept after an interruption
    f32 round_end_delay = 7.0f;
    f32 halftime_duration = 20.0f;
    f32 overtime_intro = 15.0f;
    f32 match_end_duration = 15.0f;
    f32 seed_pickup_delay = 1.0f;  // re-pickup lock after a manual drop
    // Format.
    u32 max_rounds = 24;  // regulation rounds (halftime after max_rounds / 2, win at max_rounds / 2 + 1)
    u32 overtime_enable = 1;
    u32 overtime_max_rounds = 6;
    u32 match_can_clinch = 1;
    // Objective.
    u32 channel_interrupt_on_damage = 1;  // D-15
    f32 rift_radius = 1500.0f;
    f32 rift_damage = 500.0f;  // at the Rift; linear to 0 at rift_radius
    u32 rift_timer_hud = 0;    // show the numeric Rift countdown
    // Economy (gold).
    u32 start_money = 800;
    u32 max_money = 16000;
    u32 overtime_start_money = 10000;
    u32 warmup_money = 16000;
    u32 starting_loss_level = 0;
    u32 buy_refund = 1;
    u32 win_elimination = 3250;
    u32 win_time = 3250;
    u32 win_eruption = 3500;
    u32 win_seal = 3500;
    u32 loss_bonus[kLossBonusLevels] = {1400, 1900, 2400, 2900, 3400};
    u32 loss_after_plant = 800;  // each Covenant player when they lose after planting
    u32 plant_reward = 300;
    u32 seal_reward = 300;
    u32 kill_reward_default = 300;  // items without a kill_reward
    u32 teamkill_penalty = 300;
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
    // Fields above are the Phase 1 rules: a demo recorded before the Sunder block
    // existed stores only those 8 words (DemoReader fills the rest with defaults).
    SunderRules sunder;
    // Archetypes (docs/design/archetypes.md; MVP M8). A demo recorded before these
    // fields existed reads the defaults: the Classic rule set.
    u32 archetypes = 0;       // mp_archetypes: 1 = passives and signatures, 0 = Classic
    u32 archetype_limit = 2;  // mp_archetype_limit: players of one team sharing an archetype
};
static_assert(std::is_trivially_copyable_v<GameRules>, "GameRules must be POD");
static_assert(sizeof(GameRules) % 4 == 0 && alignof(GameRules) == 4, "GameRules: 4-byte fields only");

inline constexpr u32 kGameRulesFieldCount = sizeof(GameRules) / 4;
// The rules fields of a Phase 1 demo (before SunderRules).
inline constexpr u32 kGameRulesPhase1FieldCount = 8;
static_assert(offsetof(GameRules, sunder) == kGameRulesPhase1FieldCount * 4, "Phase 1 rules come first");

inline bool game_rules_sunder(const GameRules& rules) { return rules.mode == static_cast<u32>(GameMode::Sunder); }
inline bool game_rules_archetypes(const GameRules& rules) { return rules.archetypes != 0; }

// xxHash64 of every field's bits (little-endian).
u64 game_rules_hash(const GameRules& rules);
// NaN -> default, clamps to sane ranges; returns true if anything changed.
bool game_rules_sanitize(GameRules& rules);

}  // namespace game

// Simulation rules that are not movement. Like MoveVars, GameRules is plain data passed into the world: game code never
// reads cvars. The Sunder block holds every number of the Sunder rules module: it is read only while `mode` is
// GameMode::Sunder. Durations are seconds; the rules module converts them to ticks once.
#pragma once

#include <cstddef>
#include <string_view>
#include <type_traits>

#include "game/shared/game_types.h"

namespace game {

enum class GameMode : u32 {
    Sandbox = 0,  // free movement, respawns, default loadout, training dummies
    Sunder = 1,   // 5v5 attack and defence with the Rift Seed
};

inline constexpr u32 kLossBonusLevels = 5;  // levels 0..4

// The files of content/defs that may set a rule: `mode sunder` of modes.gdf, `economy sunder` of economy.gdf.
enum class RuleFile : u8 { None = 0, Mode, Economy };

// The Sunder rules, one row each: the struct, its limits, the mp_* cvars and the keys of modes.gdf and economy.gdf all
// come from this table, so a new rule is a new row. A definition file overrides the default given here, and a cvar that
// was set overrides both. The order is the layout that demos and the network copy: a row that is added, removed or
// moved needs a new kNetGameProtocol and new replay goldens.
//   CVAR(type, field, default, min, max, RuleFile, key, cvar, help)
//   PLAIN(type, field, default, min, max, RuleFile, key)            no cvar
//   LIST(type, field, count, min, max, RuleFile, key, defaults...)  `key [ ... ]`, no cvar
// clang-format off
#define GAME_SUNDER_RULES(CVAR, PLAIN, LIST) \
    /* Phases (seconds) */ \
    CVAR( f32, warmup_time,                 0,               0,    3600,  None,    "", "mp_warmup_time", "Warmup seconds (0 = none: straight to the countdown)") \
    CVAR( f32, countdown_time,              10,              0,    600,   None,    "", "mp_match_countdown", "Countdown before round 1 (s)") \
    CVAR( f32, freeze_time,                 15,              0,    600,   Mode,    "freeze_time", "mp_freezetime", "Freeze and buy time at round start (s)") \
    CVAR( f32, buy_time,                    20,              0,    600,   Mode,    "buy_time", "mp_buytime", "Buying after the freeze time ends (s)") \
    CVAR( f32, round_time,                  115,             5,    3600,  Mode,    "round_time", "mp_roundtime", "Round time (s)") \
    CVAR( f32, plant_time,                  3.2,             0.1f, 60,    Mode,    "plant_time", "mp_plant_time", "Plant channel (s)") \
    CVAR( f32, rift_timer,                  40,              1,    600,   Mode,    "rift_timer", "mp_rift_timer", "Seconds from the plant to the eruption") \
    CVAR( f32, seal_time,                   10,              0.1f, 120,   Mode,    "seal_time", "mp_seal_time", "Seal channel (s)") \
    CVAR( f32, seal_time_sigil,             5,               0.1f, 120,   Mode,    "seal_time_sigil", "mp_seal_time_sigil", "Seal channel with a Sealing Sigil (s)") \
    CVAR( f32, seal_checkpoint,             0.5,             0,    1,     Mode,    "seal_progress_kept", "mp_seal_checkpoint", "Seal progress kept after an interruption (fraction)") \
    CVAR( f32, round_end_delay,             7,               0,    120,   Mode,    "round_end_delay", "mp_round_restart_delay", "Round-end delay (s)") \
    CVAR( f32, halftime_duration,           20,              0,    600,   None,    "", "mp_halftime_duration", "Halftime (s)") \
    PLAIN(f32, overtime_intro,              15,              0,    600,   None,    "") \
    PLAIN(f32, match_end_duration,          15,              0,    600,   None,    "") \
    CVAR( f32, seed_pickup_delay,           1,               0,    10,    None,    "", "mp_seed_pickup_delay", "Re-pickup lock after dropping the Rift Seed (s)") \
    /* Format: halftime after max_rounds / 2, win at max_rounds / 2 + 1; both round counts are made even */ \
    CVAR( u32, max_rounds,                  24,              2,    98,    Mode,    "max_rounds", "mp_maxrounds", "Regulation rounds: 24 = MR12 (first to 13), 16 = MR8 (first to 9)") \
    CVAR( u32, overtime_enable,             1,               0,    1,     None,    "", "mp_overtime_enable", "Overtime at a regulation tie") \
    CVAR( u32, overtime_max_rounds,         6,               2,    30,    Mode,    "overtime_max_rounds", "mp_overtime_maxrounds", "Rounds of one overtime (MR3)") \
    CVAR( u32, match_can_clinch,            1,               0,    1,     None,    "", "mp_match_can_clinch", "End the match when a team reaches its target") \
    /* Objective: rift_damage at the Rift, linear to 0 at rift_radius */ \
    CVAR( u32, channel_interrupt_on_damage, 1,               0,    1,     None,    "", "mp_channel_interrupt_on_damage", "Enemy damage cancels plant and Seal channels") \
    CVAR( f32, rift_radius,                 1500,            0,    16384, None,    "", "mp_rift_radius", "Eruption blast radius (u)") \
    PLAIN(f32, rift_damage,                 500,             0,    10000, None,    "") \
    CVAR( u32, rift_timer_hud,              0,               0,    1,     None,    "", "mp_rift_timer_hud", "Show the numeric Rift countdown") \
    /* Economy (gold; PlayerState carries it in 16 bits). The start sums are at most max_money */ \
    CVAR( u32, start_money,                 800,             0,    65535, Economy, "start_gold", "mp_startmoney", "Gold at the start of each half") \
    CVAR( u32, max_money,                   16000,           0,    65535, Economy, "max_gold", "mp_maxmoney", "Gold cap") \
    CVAR( u32, overtime_start_money,        10000,           0,    65535, Economy, "overtime_start_gold", "mp_overtime_startmoney", "Gold at the start of each overtime half") \
    PLAIN(u32, warmup_money,                16000,           0,    65535, None,    "") \
    CVAR( u32, starting_loss_level,         0,               0,    4,     None,    "", "mp_starting_loss_level", "Loss level at the start of each half") \
    CVAR( u32, buy_refund,                  1,               0,    1,     None,    "", "mp_buy_refund", "Sell-back during the freeze time") \
    PLAIN(u32, win_elimination,             3250,            0,    65535, Economy, "win_elimination") \
    PLAIN(u32, win_time,                    3250,            0,    65535, Economy, "win_time_expired") \
    PLAIN(u32, win_eruption,                3500,            0,    65535, Economy, "win_rift_eruption") \
    PLAIN(u32, win_seal,                    3500,            0,    65535, Economy, "win_seal") \
    LIST( u32, loss_bonus,                  kLossBonusLevels,0,    65535, Economy, "loss_bonus", 1400, 1900, 2400, 2900, 3400) \
    /* loss_after_plant: each Covenant player when they lose after planting; kill_reward_default: items without one */ \
    PLAIN(u32, loss_after_plant,            800,             0,    65535, Economy, "covenant_lose_after_plant") \
    PLAIN(u32, plant_reward,                300,             0,    65535, Economy, "plant_reward") \
    PLAIN(u32, seal_reward,                 300,             0,    65535, Economy, "seal_reward") \
    PLAIN(u32, kill_reward_default,         300,             0,    65535, Economy, "kill_reward_default") \
    CVAR( u32, teamkill_penalty,            300,             0,    65535, Economy, "teamkill_penalty", "mp_tkpenalty_gold", "Gold a team kill costs")
// clang-format on

struct SunderRules {
#define GAME_RULE_FIELD(type, field, def, ...) type field = static_cast<type>(def);
#define GAME_RULE_LIST_FIELD(type, field, count, lo, hi, file, key, ...) type field[count] = {__VA_ARGS__};
    GAME_SUNDER_RULES(GAME_RULE_FIELD, GAME_RULE_FIELD, GAME_RULE_LIST_FIELD)
#undef GAME_RULE_FIELD
#undef GAME_RULE_LIST_FIELD
};

// One enumerator per row; the count is the enumerator after the last.
#define GAME_RULE_INDEX(type, field, ...) kSunderRule_##field,
enum SunderRuleIndex : u32 { GAME_SUNDER_RULES(GAME_RULE_INDEX, GAME_RULE_INDEX, GAME_RULE_INDEX) kSunderRuleCount };
#undef GAME_RULE_INDEX

struct SunderRuleInfo {
    const char* key;  // in `file` ("" with RuleFile::None)
    RuleFile file;
    bool is_u32;
    u32 offset;  // in SunderRules
    u32 count;   // values (more than 1: a list)
    f32 min_value;
    f32 max_value;
};
const SunderRuleInfo& sunder_rule_info(SunderRuleIndex rule);
// The row of a key of `file`, kSunderRuleCount when there is none.
SunderRuleIndex sunder_rule_find(RuleFile file, std::string_view key);
// Sets value `element` of a rule, clamped to its limits (NaN: the minimum; whole numbers are cut off).
void sunder_rule_set(SunderRules& rules, SunderRuleIndex rule, u32 element, f32 value);

struct GameRules {
    u32 mode = static_cast<u32>(GameMode::Sandbox);
    f32 respawn_time = 3.0f;           // seconds from death to respawn (< 0: never)
    u32 friendly_fire = 1;             // 0: no damage between teammates (team != none)
    f32 friendly_fire_direct = 0.33f;  // scale for direct hits on teammates
    f32 friendly_fire_area = 0.5f;     // scale for area damage on teammates
    u32 fall_damage = 1;               // 0: no fall damage
    u32 cheats = 0;                    // sv_cheats: noclip/god allowed
    f32 dummy_respawn_scale = 1.0f;    // multiplies info_target_dummy "respawn" delays
    // Fields above are the Phase 1 rules: a demo recorded before the Sunder block existed stores only those 8 words
    // (DemoReader fills the rest with defaults).
    SunderRules sunder;
    // Archetypes. A demo recorded before these fields existed reads the defaults: the Classic rule set.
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

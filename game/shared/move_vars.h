// MoveVars: every tunable of player movement, passed into pmove by value.
//
// game/shared never reads cvars (architecture.md 9): the server builds a
// MoveVars from its REPLICATED sv_* cvars (game/server/sv_movevars.h:
// sv_move_vars()) and the client builds the same struct from the replicated
// values, so prediction and the server simulate with identical numbers.
// Golden tests and the movement lab construct MoveVars directly.
//
// Defaults are PROJECT_PLAN 7.3 / Appendix A plus the decisions recorded in
// docs/design/open-decisions.md:
//   D-11 (decided, fix B): accelerate_min_speed floors the ground
//        acceleration RATE: step = min(accelerate * max(wishspeed,
//        accelerate_min_speed) * dt, wishspeed - current).
//   D-12 (decided, provisional): after a landing that followed at least
//        landing_min_air_ticks airborne ticks, a timer of landing_time seconds
//        starts; while it runs the factor m = 1 - (1 - landing_slow) *
//        remaining / landing_time (0.80 -> 1.0) scales the ground wish speed
//        and the bunny-hop cap of a jump made during it. landing_penalty 0
//        disables it.
//   D-13 (open, model B implemented): ground velocity is horizontal at the
//        start of every ground move and is clipped by slopes during it.
// docs/design/pmove.md documents every field.
//
// The field list is a single X-macro (GAME_MOVE_VARS) so that the struct, the
// hash, the sanitiser and the server's cvars can never disagree:
//   X(type, field, default value, default text, cvar name, min, max, help)
// Every field is 4 bytes (f32, or u32 for counts and 0/1 switches), so the
// struct has no padding and move_vars_hash()/memcmp are well defined.
#pragma once

#include <type_traits>

#include "engine/core/types.h"

namespace game {

using grim::f32;
using grim::u32;
using grim::u64;
using grim::usize;

// clang-format off
#define GAME_MOVE_VARS(X)                                                                                              \
    /* ---- PROJECT_PLAN 7.3 -------------------------------------------------------------------------------- */    \
    X(f32, gravity,          800.0f,  "800",   "sv_gravity",          0.0f, 10000.0f, "Gravity (u/s^2)")               \
    X(f32, maxspeed,         320.0f,  "320",   "sv_maxspeed",         0.0f, 2000.0f,  "Hard cap on any wish speed (u/s); real speed comes from the held item") \
    X(f32, accelerate,       5.5f,    "5.5",   "sv_accelerate",       0.0f, 100.0f,   "Ground acceleration")           \
    X(f32, airaccelerate,    12.0f,   "12",    "sv_airaccelerate",    0.0f, 1000.0f,  "Air acceleration")              \
    X(f32, air_wishcap,      30.0f,   "30",    "sv_air_wishcap",      0.0f, 2000.0f,  "Air wish-speed clamp (target only; the rate uses the full wish speed)") \
    X(f32, friction,         5.0f,    "5",     "sv_friction",         0.0f, 100.0f,   "Ground friction")               \
    X(f32, stopspeed,        80.0f,   "80",    "sv_stopspeed",        0.0f, 1000.0f,  "Minimum control speed of ground friction (u/s)") \
    X(f32, stepsize,         18.0f,   "18",    "sv_stepsize",         0.0f, 64.0f,    "Highest step walked up, and snapped down (u)") \
    X(f32, jump_impulse,     268.3f,  "268.3", "sv_jump_impulse",     0.0f, 2000.0f,  "Vertical speed set by a jump (u/s)") \
    X(f32, walk_scale,       0.52f,   "0.52",  "sv_walk_scale",       0.0f, 1.0f,     "Ground wish speed multiplier while walking") \
    X(f32, duck_scale,       0.34f,   "0.34",  "sv_duck_scale",       0.0f, 1.0f,     "Ground wish speed multiplier fully crouched") \
    X(f32, duck_time,        0.25f,   "0.25",  "sv_duck_time",        0.001f, 5.0f,   "Ground crouch/stand transition time (s)") \
    X(f32, bhop_cap,         1.15f,   "1.15",  "sv_bhop_cap",         0.0f, 100.0f,   "Jump horizontal speed cap as a multiple of item speed (0 = uncapped)") \
    X(u32, landing_penalty,  1u,      "1",     "sv_landing_penalty",  0.0f, 1.0f,     "Landing stamina slowdown (D-12) on/off") \
    X(u32, autobunnyhop,     0u,      "0",     "sv_autobunnyhop",     0.0f, 1.0f,     "Holding jump re-jumps on landing") \
    X(f32, edgefriction,     2.0f,    "2",     "sv_edgefriction",     0.0f, 100.0f,   "Friction multiplier near ledges") \
    X(f32, fall_safe,        580.0f,  "580",   "sv_fall_safe",        0.0f, 100000.0f, "Impact speed with no fall damage (u/s)") \
    X(f32, fall_fatal,       1024.0f, "1024",  "sv_fall_fatal",       1.0f, 100000.0f, "Impact speed that is lethal (u/s)") \
    X(f32, tagging,          0.55f,   "0.55",  "sv_tagging",          0.0f, 1.0f,     "Speed multiplier right after being hit") \
    X(f32, tagging_time,     0.4f,    "0.4",   "sv_tagging_time",     0.0f, 10.0f,    "Recovery time of tagging (s)") \
    /* ---- Decisions D-11 / D-12 ------------------------------------------------------------------------- */    \
    X(f32, accelerate_min_speed, 120.0f, "120", "sv_accelerate_min_speed", 0.0f, 2000.0f, "D-11: floor of the ground acceleration rate (u/s)") \
    X(f32, landing_time,     0.5f,    "0.5",   "sv_landing_time",     0.0f, 10.0f,    "D-12: landing penalty duration (s)") \
    X(f32, landing_slow,     0.80f,   "0.8",   "sv_landing_slow",     0.0f, 1.0f,     "D-12: speed factor right after landing") \
    X(u32, landing_min_air_ticks, 4u, "4",     "sv_landing_min_air_ticks", 0.0f, 10000.0f, "D-12: airborne ticks before a landing is penalised") \
    /* ---- Ground rules (PROJECT_PLAN 7.2, 7.4 step 1) ----------------------------------------------------- */    \
    X(f32, standable_normal, 0.7f,    "0.7",   "sv_standable_normal", 0.0f, 1.0f,     "Floors need a normal z of at least this") \
    X(f32, ground_max_vz,    180.0f,  "180",   "sv_ground_max_vz",    0.0f, 10000.0f, "Upward speed above which the player is airborne (u/s)") \
    X(f32, maxvelocity,      3500.0f, "3500",  "sv_maxvelocity",      1.0f, 100000.0f, "Per-axis velocity clamp (u/s)") \
    /* ---- Duck fatigue ------------------------------------------------------------------------------------- */    \
    X(f32, duck_fatigue_window, 1.0f, "1",     "sv_duck_fatigue_window", 0.0f, 10.0f, "A 3rd duck press within this many seconds of the 1st fatigues") \
    X(f32, duck_fatigue_time, 1.0f,   "1",     "sv_duck_fatigue_time", 0.0f, 10.0f,   "Duration of duck fatigue (s)") \
    X(f32, duck_fatigue_slow, 2.0f,   "2",     "sv_duck_fatigue_slow", 1.0f, 10.0f,   "Crouch transition time multiplier while fatigued") \
    /* ---- Ladders and ivy (PROJECT_PLAN 7.7) -------------------------------------------------------------- */    \
    X(f32, ladder_speed,     200.0f,  "200",   "sv_ladder_speed",     0.0f, 2000.0f,  "Ladder climb and strafe speed (u/s)") \
    X(f32, ladder_down_pitch, 25.0f,  "25",    "sv_ladder_down_pitch", -89.0f, 89.0f, "Looking down more than this (deg) makes forward climb down") \
    X(f32, ladder_jump_speed, 270.0f, "270",   "sv_ladder_jump_speed", 0.0f, 2000.0f, "Horizontal push of a jump off a ladder (u/s)") \
    X(f32, ladder_cooldown,  0.25f,   "0.25",  "sv_ladder_cooldown",  0.0f, 5.0f,     "No ladder re-attach for this long after a jump-off (s)") \
    /* ---- Water ------------------------------------------------------------------------------------------------- */ \
    X(f32, water_speed_scale, 0.7f,   "0.7",   "sv_water_speed_scale", 0.0f, 1.0f,    "Swim speed as a multiple of item speed") \
    X(f32, water_accelerate, 10.0f,   "10",    "sv_water_accelerate", 0.0f, 100.0f,   "Acceleration while swimming") \
    X(f32, water_friction,   1.0f,    "1",     "sv_water_friction",   0.0f, 100.0f,   "Water friction per second, times the water level (2 or 3)") \
    X(f32, water_sink_speed, 60.0f,   "60",    "sv_water_sink_speed", 0.0f, 1000.0f,  "Idle drift down in water without input (u/s)") \
    X(f32, water_jump_speed, 350.0f,  "350",   "sv_water_jump_speed", 0.0f, 2000.0f,  "Vertical speed of a jump out of water onto a ledge (u/s)") \
    X(f32, water_jump_push,  50.0f,   "50",    "sv_water_jump_push",  0.0f, 1000.0f,  "Horizontal push toward the ledge during a water jump (u/s)") \
    X(f32, water_jump_time,  1.0f,    "1",     "sv_water_jump_time",  0.0f, 10.0f,    "Longest water jump state (s)") \
    /* ---- Damage and feedback ------------------------------------------------------------------------------ */    \
    X(f32, fall_damage_scale, 100.0f, "100",   "sv_fall_damage_scale", 0.0f, 10000.0f, "Fall damage (HP) at sv_fall_fatal") \
    X(f32, footstep_distance, 80.0f,  "80",    "sv_footstep_distance", 1.0f, 10000.0f, "Ground travel per footstep event (u)")
// clang-format on

// Bumped whenever a field is added, removed or reordered (part of the hash).
inline constexpr u32 kMoveVarsVersion = 1;

struct MoveVars {
#define GAME_MOVE_VAR_FIELD(type, field, def, def_text, cvar, lo, hi, help) type field = def;
    GAME_MOVE_VARS(GAME_MOVE_VAR_FIELD)
#undef GAME_MOVE_VAR_FIELD
};

// One enumerator per variable; the count is the enumerator after the last.
#define GAME_MOVE_VAR_INDEX(type, field, def, def_text, cvar, lo, hi, help) kMoveVarIndex_##field,
enum MoveVarIndex : u32 { GAME_MOVE_VARS(GAME_MOVE_VAR_INDEX) kMoveVarIndexCount };
#undef GAME_MOVE_VAR_INDEX
inline constexpr u32 kMoveVarCount = kMoveVarIndexCount;

static_assert(std::is_trivially_copyable_v<MoveVars>, "MoveVars must be POD");
static_assert(std::is_standard_layout_v<MoveVars>, "MoveVars must be standard layout");
static_assert(sizeof(MoveVars) == kMoveVarCount * 4, "MoveVars: 4-byte fields only, no padding");

// Description of one field (for the server's cvars, tools and docs).
struct MoveVarInfo {
    const char* field;         // C++ field name
    const char* cvar;          // replicated server cvar name ("sv_...")
    const char* default_text;  // default as cvar text
    const char* help;
    f32 min_value;             // sanitiser / cvar range
    f32 max_value;
    u32 offset;                // byte offset in MoveVars
    bool is_u32;               // u32 switch/count (else f32)
};
// kMoveVarCount entries in declaration order.
const MoveVarInfo* move_var_infos();

// The defaults (equivalent to MoveVars{}).
inline MoveVars move_vars_default() { return MoveVars{}; }

// Reads/writes a field as float (u32 fields convert; writes round and clamp
// to >= 0). Index in [0, kMoveVarCount).
f32 move_var_get(const MoveVars& vars, u32 index);
void move_var_set(MoveVars& vars, u32 index, f32 value);

// Stable 64-bit hash (xxHash64) of kMoveVarsVersion and every field's bits
// in declaration order (little-endian). Demos and golden files record it so
// a rule change is visible.
u64 move_vars_hash(const MoveVars& vars);

// Clamps every field into its [min, max] range (non-finite values reset to
// the default; switches to 0/1) so replicated or console-set values cannot
// break pmove (division by zero, NaN). Returns true if anything changed.
bool move_vars_sanitize(MoveVars& vars);

// Field-by-field bit equality.
bool move_vars_equal(const MoveVars& a, const MoveVars& b);

}  // namespace game

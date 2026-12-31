// The cast step: one UserCmd of one player against its spell state. spell_step() is a pure function of (definitions,
// caster snapshot, command, tick, match seed) that updates PlayerSpellState and returns the shots to execute.
#pragma once

#include "engine/core/rng.h"
#include "game/shared/entity_state.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_defs.h"
#include "game/shared/usercmd.h"

namespace game {

inline constexpr u32 kMaxSpellShots = kMaxPellets;    // shots one command can produce
inline constexpr u32 kMaxCastsPerStep = 4;            // casts per command (intervals shorter than a tick)
inline constexpr f32 kAccurateSpeedFraction = 0.34f;  // accurate-speed threshold
inline constexpr f32 kWalkSpreadMargin = 0.10f;       // walk state up to (walk_scale + margin) x item speed
inline constexpr f32 kAccurateSpeedTolerance = 0.5f;  // u/s above the threshold that still count as accurate
inline constexpr f32 kViewKickRecovery = 10.0f;       // deg/s for view_kick items without a drift pattern
inline constexpr u8 kSpellNoHeld = 0xFF;

enum SpellStateFlags : u8 {
    kSpellFlagHeldMask = 0x0F,     // held inventory index + 1 seen by the last step (switch detection)
    kSpellFlagPrimaryDown = 0x10,  // kButtonCast was down on the previous command
    kSpellFlagAltDown = 0x20,      // kButtonAlt was down on the previous command
    kSpellFlagLastAlt = 0x40,      // the last cast (or running burst) was the alt cast
    kSpellFlagReady = 0x80,        // spell_state_reset ran for this life
};

// What spell_step reads about the caster: the player after this command's pmove.
struct SpellCaster {
    u32 slot = 0;
    bool alive = true;
    PmoveState pm;
    u8 inventory_count = 0;
    u8 held_index = kSpellNoHeld;
    u16 inventory[kMaxInventory] = {};  // ItemTable ids
    u32 item_switch_tick = 0;           // the held item is ready (deployed) at this tick
    f32 item_speed = 250.0f;            // held item's move speed
    u32 status_end_tick[kStatusCount] = {};
    f32 recharge_scale = 1.0f;  // recharge times x this (the Wizard's Studious: 0.85)
};

struct SpellStepParams {
    const SpellTable* spells = nullptr;
    const MoveVars* move_vars = nullptr;
    u64 seed = 0;  // match seed (GameWorld::rng_seed)
    // A client does not know the seed: its shots go where the aim points, however far they may stray (SpellShot::spread),
    // and its drift does not wander.
    bool seed_known = true;
    u32 tick = 0;  // the tick that executes this command
};

struct SpellShot {
    CastDelivery delivery = CastDelivery::None;
    u8 cast = 0;      // 0 primary, 1 alt
    u8 index = 0;     // pellet / shot index within the command
    u16 item_id = 0;  // ItemTable id
    u8 inventory_index = 0;
    SpellMoveState move_state = SpellMoveState::Stand;
    bool first_cast = false;  // first-cast accuracy applied
    u64 time = 0;             // sub-ticks
    u32 command_number = 0;
    u32 predict_id = 0;  // spell_predict_id(command_number, slot)
    f32 spread = 0.0f;   // degrees used
    f32 power = 1.0f;    // draw casts: 0 at the minimum draw .. 1 at a full draw (others 1)
    Vec3 origin;         // eye
    Vec3 dir;            // unit, spread and drift applied (the aim when the seed is not known)
    Vec3 aim;            // unit, drift applied, no spread (tracers, debugging)
};

enum SpellStepEvent : u32 {
    kStepCast = 1u << 0,
    kStepDryFire = 1u << 1,
    kStepRechargeStart = 1u << 2,
    kStepRechargeDone = 1u << 3,
    kStepRechargeCancel = 1u << 4,
    kStepChargeStart = 1u << 5,
    kStepChargeCancel = 1u << 6,
    kStepSwitched = 1u << 7,
    kStepCharging = 1u << 8,     // a charge-up is in progress after the step
    kStepRecharging = 1u << 9,   // a recharge is in progress after the step
    kStepChanneling = 1u << 10,  // a channel is running after the step (SpellStepResult::channel_cast)
};

struct SpellStepResult {
    u32 events = 0;  // SpellStepEvent bits
    u32 casts = 0;   // casts this command
    u32 shot_count = 0;
    SpellShot shots[kMaxSpellShots];
    u16 item_id = 0;  // held item (ItemTable id) when held_valid
    bool held_valid = false;
    u8 inventory_index = 0;
    u8 cast = 0;             // cast index of the last cast
    u8 channel_cast = 0;     // kStepChanneling: the cast index of the channel
    u16 charges = 0;         // held item's charges after the step
    u32 recharge_ticks = 0;  // kStepRechargeStart: duration
    u32 charge_ticks = 0;    // kStepChargeStart: required hold
    Vec3 punch;              // the caster's view punch after the step (pitch, yaw, roll)
};

// Fills charges and reserves for a new life (every inventory item with a
// resource) and marks the state ready. `held_index` is the held inventory index.
void spell_state_reset(const SpellTable& spells, const u16* inventory, u32 inventory_count, u8 held_index,
                       PlayerSpellState& state);

void spell_step(const SpellStepParams& params, const SpellCaster& caster, const UserCmd& cmd, PlayerSpellState& state,
                SpellStepResult* out);

// ---- Building blocks (shared and unit-tested) ----
// Movement state for the spread table: Air when not on the ground (or on a ladder / swimming: Run); Crouch when
// crouched and at most the accurate speed; Stand at <= 34 % of the item speed; Walk up to (walk_scale + 0.10) x item
// speed; Run above.
SpellMoveState spell_move_state(const PmoveState& pm, f32 item_speed, const MoveVars& vars);
// Spread cone half-angle (degrees) of a cast in a state; `zoomed` uses the
// cast's spread_zoomed table when it has one.
f32 spell_spread(const CastDef& cast, SpellMoveState state, bool first_cast, bool zoomed = false);
// What an item change does to the state: recharge, charge-up, burst, refire, drift and zoom end. `held_code` is the
// inventory index of the item now held + 1 (0: none).
void spell_state_switch(PlayerSpellState& state, u8 held_code);
// Hold-to-release casts: charge-ups (charge_time) and draws (draw.time).
inline bool spell_cast_is_charged(const CastDef& c) { return c.charge_time > 0.0f || c.draw.time > 0.0f; }
// Draw power of a release after `held_ticks` (0 at the minimum draw, 1 at a full draw).
f32 spell_draw_power(const DrawDef& draw, u32 held_ticks);
// The strength of a throw released after holding these buttons: the primary alone long, the alt
// alone short, both medium.
ThrowStrength spell_throw_strength(bool primary, bool alt);
// Zoom levels an item's alt cast steps through (0: it does not zoom).
u32 spell_zoom_levels(const ItemSpellDef& def);
// The zoom magnification of the held item's alt cast at `zoom` (1 = not zoomed).
f32 spell_zoom_factor(const ItemSpellDef& def, u8 zoom);
// Uniform direction inside a cone of half-angle `spread_deg` around `forward`
// (det_* trigonometry; consumes two numbers from `rng`).
Vec3 spell_spread_dir(Vec3 forward, Vec3 right, Vec3 up, f32 spread_deg, grim::Rng& rng);
// Seeded stream for a command ((match_seed, player, command_number)).
grim::Rng spell_rng(u64 seed, u32 slot, u32 command_number);
// Projectile prediction id: (command_number << 5) | slot.
inline u32 spell_predict_id(u32 command_number, u32 slot) { return (command_number << 5) | (slot & 31u); }
// Where casts leave from: the camera eye (origin + the smoothed view offset), so a cast made while
// crouching or standing up goes where the crosshair points.
inline Vec3 spell_eye(const PmoveState& pm) { return pmove_eye_position(pm); }
// Seconds -> sub-ticks (rounded).
u32 spell_seconds_to_subticks(f32 seconds);

// Channels. The first tick of a channel needs a new press. Returns the channelling cast (0 or 1), or -1.
i32 spell_channel_cast(const ItemSpellDef& def, const PlayerSpellState& st, u64 now);
// Whether an item has a channelled cast: its per-charge resource is fuel, which refills by itself
// once the item is not casting.
bool spell_item_has_channel(const ItemSpellDef& def);

}  // namespace game

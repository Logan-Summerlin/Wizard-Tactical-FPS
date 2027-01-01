// Replicable presentation state. EntityState: what a client needs to draw and hear one entity. PlayerState: the local
// player's full predicted state. The server fills them from the world every tick (GameWorld:: fill_entity_state /
// fill_player_state); the netcode quantises (positions 1/8 unit, angles 16 bit, ...) when it encodes, never here.
#pragma once

#include <type_traits>

#include "engine/core/math.h"
#include "game/shared/entity.h"
#include "game/shared/pmove.h"

namespace game {

// ---- Trajectories (projectiles replicate trajectories, not positions) ----
enum class TrajectoryType : u8 {
    Stationary = 0,  // position = base
    Linear,          // base + delta * t
    Gravity,         // base + delta * t - 0.5 * gravity * t^2 (z)
    LinearStop,      // Linear for `duration` ticks, then frozen (movers, sliding doors)
};

// t is measured in seconds from start_tick (tick-exact, deterministic):
// position(tick) = evaluate with t = (tick - start_tick) / 64.
struct Trajectory {
    TrajectoryType type = TrajectoryType::Stationary;
    u8 pad[3] = {};
    u32 start_tick = 0;
    u32 duration = 0;    // LinearStop: ticks of motion
    f32 gravity = 0.0f;  // Gravity: u/s^2 (pass MoveVars::gravity * the item's gravity scale)
    Vec3 base;           // position at start_tick
    Vec3 delta;          // velocity (u/s)
};
static_assert(std::is_trivially_copyable_v<Trajectory>, "Trajectory must be POD");
static_assert(sizeof(Trajectory) == 40, "Trajectory layout");

// Position at `tick` (ticks before start_tick evaluate at the start).
Vec3 trajectory_position(const Trajectory& tr, u32 tick);
// Velocity at `tick`.
Vec3 trajectory_velocity(const Trajectory& tr, u32 tick);
// Position at a fractional tick (interpolation/extrapolation on the client).
Vec3 trajectory_position_at(const Trajectory& tr, f32 tick);

// ---- Per-entity presentation bits ----
enum EntityEffectBits : u16 {
    kEfTeleport = 1u << 0,  // toggles on every discontinuous move: do not interpolate across it
    kEfDead = 1u << 1,      // character is dead (ragdoll/corpse pose)
    kEfDucked = 1u << 2,    // character uses the crouched hull
    kEfOnGround = 1u << 3,
    kEfMoving = 1u << 4,    // mover in motion (play loop_sound)
    kEfHidden = 1u << 5,    // do not draw (broken breakable, disabled sprite)
    kEfStartOff = 1u << 6,  // ambient sound / sprite switched off
    kEfHurt = 1u << 7,      // took damage this tick (hit flash)
    kEfGod = 1u << 8,       // invulnerable (cheat): no hit feedback
    kEfNoclip = 1u << 9,
    kEfInWater = 1u << 10,  // water level >= 2 (characters)
    kEfOnLadder = 1u << 11,
};

// Game-mode presentation bits (EntityState::mode_bits).
enum EntityModeBits : u16 {
    kMbSpottedByCovenant = 1u << 0,  // a living Covenant player sees this entity (radar spotting)
    kMbSpottedByWardens = 1u << 1,   // a living Warden sees it
    kMbSeedCarrier = 1u << 2,        // characters: carries the Rift Seed (glow)
    kMbZoomGlint = 1u << 3,          // characters: zoomed with a glinting scope (Void Lance)
    kMbChannelling = 1u << 4,        // characters: planting or sealing
    kMbRiftPlanted = 1u << 5,        // the Rift Seed entity is a planted Rift (light, pulse)
    kMbMarkedByCovenant = 1u << 6,   // characters: a Covenant Hex Mark is on it (seen through walls by the Covenant)
    kMbMarkedByWardens = 1u << 7,    // characters: a Wardens' Hex Mark is on it
};
// The marked bit of a team's Hex Mark.
constexpr u16 mode_bit_marked_by(u8 team) {
    return team == kTeamCovenant ? static_cast<u16>(kMbMarkedByCovenant)
                                 : (team == kTeamWardens ? static_cast<u16>(kMbMarkedByWardens) : u16{0});
}
// The spotted bit a team's sight sets.
constexpr u16 mode_bit_spotted_by(u8 team) {
    return team == kTeamCovenant ? static_cast<u16>(kMbSpottedByCovenant)
                                 : (team == kTeamWardens ? static_cast<u16>(kMbSpottedByWardens) : u16{0});
}

// Solid kinds for client-side prediction of collisions with other entities.
enum class SolidKind : u8 {
    None = 0,       // not solid
    Box = 1,        // axis-aligned box mins/maxs around origin (characters)
    BrushModel = 2  // brush_model at origin/angles (movers, func_wall)
};

// What a client needs to draw and hear one entity. 4-byte aligned, no
// implicit padding.
struct EntityState {
    u16 number = 0;      // entity index (0..2047)
    u8 type = 0;         // EntityType
    u8 team = 0;         // Team
    u32 handle = 0;      // packed EntityHandle (index + generation)
    Vec3 origin;         // characters: hull centre; brush movers: offset from the compiled position
    Vec3 velocity;       // for extrapolation (characters, movers)
    f32 angles[3] = {};  // pitch, yaw, roll (degrees)
    u16 model_id = 0;    // ConfigStrings model index (brush models are "*N" strings)
    u16 owner = 0;       // owner entity index + 1 (0 = none)
    u16 anim_seq = 0;
    u8 anim_cycle = 0;  // unorm8 phase
    u8 solid = 0;       // SolidKind
    i16 mins[3] = {};   // integer bounds relative to origin (SolidKind::Box)
    i16 maxs[3] = {};
    i16 brush_model = -1;  // collision model index for SolidKind::BrushModel, -1 otherwise
    u16 effect_bits = 0;   // EntityEffectBits
    u16 loop_sound = 0;    // ConfigStrings sound index of a looping sound (0 none)
    u8 event_type = 0;     // last per-entity event (GameEventType) for parity-based detection
    u8 event_parm = 0;
    u8 event_seq = 0;    // increments per entity event (send the low 2 bits)
    u8 health_frac = 0;  // 0..255 health fraction (dummies, breakables; 0 for players)
    u8 duck_frac = 0;    // characters: PmoveState::duck_amount as unorm8
    u8 pad = 0;
    u16 held_item = 0;  // characters: ItemTable id + 1 of the held item (0 none)
    u16 mode_bits = 0;  // EntityModeBits (game modes: spotting, the Rift Seed, zoom glint)
    Trajectory pos;     // projectiles/movers: authoritative trajectory (Stationary otherwise)
};
static_assert(std::is_trivially_copyable_v<EntityState>, "EntityState must be POD");
static_assert(std::is_standard_layout_v<EntityState>, "EntityState must be standard layout");
static_assert(sizeof(EntityState) == 120, "EntityState: explicit padding only");

// ---- Status effects ----
enum StatusEffect : u8 {
    kStatusBurn = 0,
    kStatusChill,
    kStatusShock,
    kStatusMarked,
    kStatusBlind,
    kStatusRime,
    kStatusRevealed,
    kStatusGrounded,  // cannot jump (a Snare Glyph)
    kStatusCount = 8,
};

// Cast times are sub-ticks: tick * kSubTicks + UserCmd::fire_fraction. In 32 bits they would end after three days on one
// map, so they are 64 bits wide and stored as tick and fraction.
inline constexpr u32 kSubTicks = 256;
constexpr u64 sub_ticks(u32 tick, u32 fraction = 0) { return static_cast<u64>(tick) * kSubTicks + fraction; }

// Spell/resource state of one player, owned by the spell system: the world only stores, resets (on spawn) and
// replicates it. Indices of the per-item arrays are inventory indices.
struct PlayerSpellState {
    u16 charges[kMaxInventory] = {};  // charges loaded per carried item
    u16 reserve[kMaxInventory] = {};  // reserve per carried item
    u32 next_cast_tick = 0;           // primary/alt fire ready at next_cast() (0: since the switch)
    u32 recharge_end_tick = 0;        // recharge (reload) completes at this tick (0 none)
    u32 charge_start_tick = 0;        // draw/charge-up started (0 none)
    u32 cast_seq = 0;                 // increments per cast (prediction ids)
    f32 heat = 0.0f;                  // heat resource (0..1)
    f32 drift_pitch = 0.0f;           // current Arcane Drift offset (degrees)
    f32 drift_yaw = 0.0f;
    u16 drift_index = 0;  // casts into the drift pattern
    u8 burst_remaining = 0;
    u8 flags = 0;  // spell-system defined
    u8 zoom = 0;   // zoom level of the held item (0 = not zoomed; index + 1 into its zoom_levels)
    u8 next_cast_fraction = 0;
    u16 pad1 = 0;

    u64 next_cast() const { return sub_ticks(next_cast_tick, next_cast_fraction); }
    void set_next_cast(u64 time) {
        next_cast_tick = static_cast<u32>(time / kSubTicks);
        next_cast_fraction = static_cast<u8>(time % kSubTicks);
    }
};
static_assert(std::is_trivially_copyable_v<PlayerSpellState>, "PlayerSpellState must be POD");

// Player restrictions and objective state set by a game mode
// (PlayerComponent::mode_flags, replicated in PlayerState::mode_flags).
enum PlayerModeFlags : u16 {
    kModeFrozen = 1u << 0,    // freeze time: movement input is ignored (looking is allowed)
    kModeNoCast = 1u << 1,    // casting is disabled (freeze, countdown, halftime, match end)
    kModeRooted = 1u << 2,    // channelling (plant / Seal): movement input is ignored
    kModeCanBuy = 1u << 3,    // the player may buy now (phase, buy zone, alive)
    kModeHasSigil = 1u << 4,  // carries a Sealing Sigil
    kModePlanting = 1u << 5,
    kModeSealing = 1u << 6,
    kModeReady = 1u << 7,  // warmup ready-up
};

// What the mode flags take away from a command, applied by the server before it runs the command and by client
// prediction alike: frozen and rooted players do not move or jump (they may look and crouch), rooted players do not
// switch items, and casting (signatures too) is off with kModeNoCast.
inline void usercmd_apply_mode_flags(UserCmd& cmd, u16 mode_flags) {
    if (mode_flags & (kModeFrozen | kModeRooted)) {
        cmd.forward = 0;
        cmd.side = 0;
        cmd.up = 0;
        cmd.buttons = static_cast<u16>(cmd.buttons & ~kButtonJump);
    }
    if (mode_flags & kModeRooted) cmd.item_select = 0;
    if (mode_flags & kModeNoCast) {
        cmd.buttons = static_cast<u16>(cmd.buttons & ~(kButtonCast | kButtonAlt | kButtonSpell));
    }
}

// The local player's full predicted state (snapshot "local player" block). 4-byte aligned, no implicit padding.
struct PlayerState {
    PmoveState pm;           // the predicted movement state (bit-exact)
    u32 command_number = 0;  // last UserCmd executed by the server (prediction ack)
    u32 server_tick = 0;     // tick at which this state was produced
    u16 entity = 0;          // entity index (slot + 1)
    u8 slot = 0;             // player slot
    u8 team = 0;
    i16 health = 0;  // 0..100 (rounded up)
    i16 ward = 0;    // 0..100 (rounded up)
    u8 alive = 0;
    u8 has_hood = 0;    // ward covers the head
    u8 held_index = 0;  // inventory index of the held item (0xFF none)
    u8 inventory_count = 0;
    u16 inventory[kMaxInventory] = {};       // ItemTable ids + 1 (0 empty)
    f32 item_move_speed = 250.0f;            // held item's move speed (player_item_speed)
    u32 item_switch_tick = 0;                // the held item becomes ready at this tick (deploy)
    u32 status_end_tick[kStatusCount] = {};  // StatusEffect expiry ticks (0 = inactive)
    f32 view_height = kEyeOffsetStand;       // smoothed eye height above the origin (= pm.view_offset)
    f32 punch_angles[3] = {};                // view punch (degrees), decays on the client
    f32 forced_angles[3] = {};               // view angles set by the server (spawn, teleport)
    u32 forced_angles_seq = 0;               // increments whenever forced_angles must be applied
    u32 respawn_tick = 0;                    // dead: respawn at this tick
    u16 flags = 0;                           // EntityFlags subset: kEntNoclip, kEntGod, kEntBot, kEntDead
    u16 kills = 0;
    u16 deaths = 0;
    u8 last_held_index = 0xFF;  // the item "last item" goes back to (0xFF none)
    u8 pad = 0;
    f32 recharge_scale = 1.0f;  // recharge times x this (an archetype's passive)
    PlayerSpellState spell;
    // Game modes (Sunder): gold, PlayerModeFlags, scoreboard assists.
    u16 gold = 0;
    u16 mode_flags = 0;
    u16 assists = 0;
    u16 pad2 = 0;
};
static_assert(std::is_trivially_copyable_v<PlayerState>, "PlayerState must be POD");
static_assert(std::is_standard_layout_v<PlayerState>, "PlayerState must be standard layout");
static_assert(sizeof(PlayerSpellState) == 68, "PlayerSpellState: explicit padding only");
static_assert(sizeof(PlayerState) == 320, "PlayerState: explicit padding only");

}  // namespace game

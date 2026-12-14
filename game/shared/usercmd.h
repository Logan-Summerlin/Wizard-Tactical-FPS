// UserCmd: one tick of player input (PROJECT_PLAN 8.3).
//
// A UserCmd is what the client samples every simulation tick and sends to the
// server (each packet repeats the two previous commands). The server runs
// pmove with exactly these values and the client predicts with exactly these
// values, so everything the simulation reads is quantised here first:
//
//   * View angles are 16-bit steps of 360/65536 degrees (grim::angle_to_u16).
//     pmove only ever reads the DEQUANTISED angles (usercmd_pitch /
//     usercmd_yaw), never the client's float view, so client and server see
//     bit-identical angles.
//   * Movement intent is int8 in [-127, 127] per axis (-128 is clamped by
//     usercmd_sanitize). forward > 0 moves along the view, side > 0 moves to
//     the player's RIGHT, up > 0 swims up.
//
// The struct is plain old data with no padding (static_asserts below), so it
// can be hashed, compared and memcpy'd; the network layer bit-packs it
// field by field (about 16-20 bytes after deltas).
#pragma once

#include <type_traits>

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace game {

using grim::f32;
using grim::i16;
using grim::i32;
using grim::i8;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::usize;

// Button bits of UserCmd::buttons. Bits 11..15 are reserved and cleared by
// usercmd_sanitize so that future protocol versions can use them.
enum UserCmdButton : u16 {
    kButtonCast = 1u << 0,      // +attack: primary cast (fire_fraction says when in the tick)
    kButtonAlt = 1u << 1,       // +attack2: alt cast / zoom / charge
    kButtonJump = 1u << 2,      // +jump (pmove: jump, swim up, ladder jump-off, water jump)
    kButtonDuck = 1u << 3,      // +duck (pmove: crouch, swim down)
    kButtonWalk = 1u << 4,      // +walk: silent walking at sv_walk_scale
    kButtonUse = 1u << 5,       // +use: plant / seal / doors / pick up
    kButtonRecharge = 1u << 6,  // +reload: recharge from reserve
    kButtonInspect = 1u << 7,   // inspect the held item
    kButtonDrop = 1u << 8,      // drop the held item
    kButtonScore = 1u << 9,     // +showscores (server needs it for spectator/score requests)
    kButtonSpell = 1u << 10,    // signature spell / utility quick-cast
};
inline constexpr u16 kButtonMaskValid = 0x07FFu;  // bits 0..10

// Pitch is clamped to this many degrees either side of the horizon
// (architecture.md 5: positive pitch looks DOWN).
inline constexpr f32 kMaxPitch = 89.0f;
// kMaxPitch in 16-bit angle steps (round(89 * 65536 / 360)).
inline constexpr i32 kMaxPitchSteps = 16202;
// Movement axes use [-kMoveAxisMax, kMoveAxisMax].
inline constexpr i8 kMoveAxisMax = 127;

struct UserCmd {
    u32 command_number = 0;  // increments by one per command; never reused within a connection
    u32 tick = 0;            // client's estimate of the server tick this command is for
    u16 pitch = 0;           // view pitch, 16-bit angle (two's complement: 0xFFFF is -360/65536 deg)
    u16 yaw = 0;             // view yaw, 16-bit angle, 0 = +X, counter-clockwise
    i8 forward = 0;          // -127..127, + = along the view
    i8 side = 0;             // -127..127, + = to the right
    i8 up = 0;               // -127..127, + = up (swimming)
    u8 fire_fraction = 0;    // sub-tick moment the cast was pressed: 0 = start of the tick, 255 = end
    u16 buttons = 0;         // UserCmdButton bits
    u8 item_select = 0;      // item slot change request (0 = none)
    u8 interp_ticks = 0;     // client interpolation delay in ticks (validated by the server)
};
static_assert(std::is_trivially_copyable_v<UserCmd>, "UserCmd must be POD");
static_assert(sizeof(UserCmd) == 20, "UserCmd must have no padding (hashing/memcmp rely on it)");

// ---- Angles ------------------------------------------------------------------
// Quantises and stores view angles (pitch is clamped to +-kMaxPitch first).
void usercmd_set_angles(UserCmd& cmd, const grim::Angles& view);
// Dequantised pitch in degrees, in [-180, 180) (in practice [-89, 89]).
inline f32 usercmd_pitch(const UserCmd& cmd) { return grim::u16_to_angle_signed(cmd.pitch); }
// Dequantised yaw in degrees, in [0, 360).
inline f32 usercmd_yaw(const UserCmd& cmd) { return grim::u16_to_angle(cmd.yaw); }
// Both, as the simulation sees them (roll 0).
inline grim::Angles usercmd_angles(const UserCmd& cmd) {
    return grim::Angles(usercmd_pitch(cmd), usercmd_yaw(cmd), 0.0f);
}

// ---- Buttons -------------------------------------------------------------------
inline bool usercmd_button(const UserCmd& cmd, u16 button) { return (cmd.buttons & button) != 0; }

// ---- Validation ------------------------------------------------------------------
// Makes a command received from the network safe to simulate: movement axes
// in [-127, 127], reserved button bits cleared, pitch clamped to +-kMaxPitch
// (re-quantised). Returns true if anything had to be changed.
bool usercmd_sanitize(UserCmd& cmd);

// ---- Comparison and hashing --------------------------------------------------------
// Field-by-field equality (the struct has no padding, so this equals memcmp).
bool usercmd_equal(const UserCmd& a, const UserCmd& b);
inline bool operator==(const UserCmd& a, const UserCmd& b) { return usercmd_equal(a, b); }
inline bool operator!=(const UserCmd& a, const UserCmd& b) { return !usercmd_equal(a, b); }
// xxHash64 of the command bytes (demo and golden stream checksums).
u64 usercmd_hash(const UserCmd& cmd, u64 seed = 0);

}  // namespace game

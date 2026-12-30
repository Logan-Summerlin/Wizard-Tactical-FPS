// ---- pmove: deterministic player movement, shared by the ----
// server and the predicting client. One call to pmove_run() advances one player by exactly one 64 Hz tick
// (grim::kTickSecondsF). The camera eye height is smoothed (PmoveState::view_offset) so hull switches never pop the
// view; pmove_eye_position() gives the eye.
#pragma once

#include <type_traits>

#include "engine/collision/collision.h"
#include "engine/core/math.h"
#include "engine/core/types.h"
#include "game/shared/move_vars.h"
#include "game/shared/usercmd.h"

namespace game {

using grim::i32;
using grim::TraceResult;
using grim::Vec3;

// ---- Hull and eye constants ----
inline constexpr Vec3 kHullStandMins(-16.0f, -16.0f, -36.0f);
inline constexpr Vec3 kHullStandMaxs(16.0f, 16.0f, 36.0f);
inline constexpr Vec3 kHullDuckMins(-16.0f, -16.0f, -18.0f);
inline constexpr Vec3 kHullDuckMaxs(16.0f, 16.0f, 18.0f);
inline constexpr f32 kEyeOffsetStand = 28.0f;      // eye above the origin, standing hull (64 above the feet)
inline constexpr f32 kEyeOffsetDuck = 12.0f;       // eye above the origin, crouched hull (30 above the feet)
inline constexpr f32 kDuckHullShift = 18.0f;       // stand half height - crouch half height
inline constexpr f32 kGroundTraceDistance = 2.0f;  // step 1
inline constexpr i32 kPmoveMaxBumps = 4;           // FlyMove iterations
inline constexpr i32 kPmoveMaxClipPlanes = 5;
// Slide moves clip velocities with this overbounce: the result points 0.1% away from the plane, so float noise never
// re-hits the plane that was just clipped.
inline constexpr f32 kPmoveOverclip = 1.001f;
// Edge friction probe: a ray from the feet, kEdgeProbeAhead units ahead of the hull centre in the horizontal velocity
// direction (the leading face of the hull), down stepsize + kEdgeProbeExtraDepth. No floor found -> edge.
inline constexpr f32 kEdgeProbeAhead = 16.0f;
inline constexpr f32 kEdgeProbeExtraDepth = 16.0f;
// Footsteps are audible above walk speed + this tolerance (u/s).
// Footsteps are silent up to this much above walking speed. Ground acceleration lifts a player who turns while walking
// or crouching by up to 27 u/s, still well below running: with the key held the limit is higher.
inline constexpr f32 kFootstepSilentTolerance = 2.0f;
inline constexpr f32 kFootstepSilentTurning = 32.0f;
// Water jump probes: kWaterJumpProbeAhead units in front of the hull face.
inline constexpr f32 kWaterJumpProbeAhead = 8.0f;
// Velocities below this (u/s, horizontal) are zeroed by ground friction.
inline constexpr f32 kStopEpsilon = 0.1f;

// ---- State ----
enum PmoveFlags : u32 {
    kPmOnGround = 1u << 0,   // standing on a standable surface (ground_* valid)
    kPmDucked = 1u << 1,     // crouched hull
    kPmDuckHeld = 1u << 2,   // duck button was held last tick (press detection)
    kPmJumpHeld = 1u << 3,   // jump button was held last tick (no pogo without sv_autobunnyhop)
    kPmOnLadder = 1u << 4,   // touching ladder/ivy volume, ladder movement active
    kPmWaterJump = 1u << 5,  // jumping out of water onto a ledge
    kPmStuck = 1u << 6,      // the hull is inside solid and no nudge freed it
};

// Everything that must be predicted, as plain data: the netcode snapshots,
// restores and compares it byte for byte. 4-byte fields only (no padding).
struct PmoveState {
    Vec3 origin;                                 // hull centre
    Vec3 velocity;                               // u/s
    Vec3 ground_normal;                          // normal of the ground plane (zero when airborne)
    Vec3 water_jump_velocity;                    // horizontal push re-applied during a water jump
    f32 view_offset = kEyeOffsetStand;           // smoothed eye height above the origin
    f32 duck_amount = 0.0f;                      // 0 standing .. 1 crouched (ground transition progress; drives anims)
    f32 duck_fatigue_timer = 0.0f;               // > 0 while duck-spam fatigued (s)
    f32 duck_press_age[2] = {1000.0f, 1000.0f};  // seconds since the last / second-last duck press
    f32 landing_timer = 0.0f;                    // landing penalty remaining (s)
    f32 tag_timer = 0.0f;                        // tagging slowdown remaining (s)
    f32 water_jump_timer = 0.0f;                 // water jump remaining (s)
    f32 ladder_cooldown = 0.0f;                  // no ladder attach while > 0 (s)
    f32 fall_speed = 0.0f;                       // downward speed at the latest airborne integration step (u/s)
    f32 step_distance = 0.0f;                    // ground travel since the last footstep (u)
    i32 ground_model = -1;                       // -1 none, 0 world, N brush model *N, <= -2 PmoveBox (-2 - index)
    i32 ground_brush = -1;                       // brush index of the ground (CollisionData::brushes), -1 none
    u32 ground_contents = 0;                     // contents of the ground brush
    u32 flags = 0;                               // PmoveFlags
    u32 water_level = 0;                         // 0 dry, 1 feet, 2 waist (origin), 3 eyes
    u32 water_contents = 0;                      // liquid contents bits at the deepest wet sample (0 when dry)
    u32 air_ticks = 0;                           // consecutive ticks ended airborne (saturates)
};
static_assert(std::is_trivially_copyable_v<PmoveState>, "PmoveState must be POD");
static_assert(sizeof(PmoveState) == 30 * 4, "PmoveState: 4-byte fields only, no padding");

// ---- Input ----
struct PmoveInput {
    const UserCmd* cmd = nullptr;  // the tick's command (nullptr = no input)
    f32 max_speed = 250.0f;        // held item's move speed (items.gdf move_speed), u/s
    f32 speed_scale = 1.0f;        // status effects (Rime 0.55, Chill, ...), multiplies max_speed
    bool no_jump = false;          // the Grounded status: the jump button does nothing
};

// ---- World ----
// What pmove needs to know about the world. Every call must be deterministic and allocation-free.
class PmoveWorld {
public:
    virtual ~PmoveWorld() = default;
    // Swept box [mins, maxs] (relative to the position) from start to end, with engine/collision semantics.
    virtual TraceResult trace(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const = 0;
    // OR of the contents of everything containing p.
    virtual u32 point_contents(Vec3 p) const = 0;
    // OR of the contents of everything overlapping (or touching) the box
    // [abs_mins, abs_maxs] given in world space.
    virtual u32 box_contents(Vec3 abs_mins, Vec3 abs_maxs) const = 0;
    // Footstep surface hint for a ground trace (0 = unknown). The default
    // knows nothing; the game can map brushes to surfaces.gdf types.
    virtual u8 surface_at(const TraceResult& ground) const {
        GRIM_UNUSED(ground);
        return 0;
    }
};

// Axis-aligned box of another player (or any solid hull), world space.
struct PmoveBox {
    Vec3 mins;
    Vec3 maxs;
    u32 contents = grim::gbsp::kContentsSolid;
};

// PmoveWorld over a CollisionWorld plus a borrowed list of boxes. A trace that ends on box i reports model == -2 - i
// (brush -1). Ties between the world and a box go to the world, between boxes to the lowest index.
class CollisionPmoveWorld final : public PmoveWorld {
public:
    explicit CollisionPmoveWorld(const grim::CollisionWorld* world = nullptr) : world_(world) {}

    const grim::CollisionWorld* world() const { return world_; }
    // Boxes are borrowed: keep the memory alive while pmove runs.
    void set_boxes(grim::Span<const PmoveBox> boxes) { boxes_ = boxes; }
    // Optional surface id per brush (indexed by TraceResult::brush).
    void set_brush_surfaces(grim::Span<const u8> surfaces) { brush_surfaces_ = surfaces; }

    TraceResult trace(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const override;
    u32 point_contents(Vec3 p) const override;
    u32 box_contents(Vec3 abs_mins, Vec3 abs_maxs) const override;
    u8 surface_at(const TraceResult& ground) const override;

private:
    const grim::CollisionWorld* world_ = nullptr;
    grim::Span<const PmoveBox> boxes_;
    grim::Span<const u8> brush_surfaces_;
    i32 skip_model_ = -1;
};

// ---- Events ----
enum PmoveEventFlags : u32 {
    kPmEvJumped = 1u << 0,        // left the ground by jumping
    kPmEvLanded = 1u << 1,        // airborne -> ground; land_speed set
    kPmEvFallDamage = 1u << 2,    // fall_damage > 0 (and fall_lethal maybe)
    kPmEvFootstep = 1u << 3,      // footstep_* set
    kPmEvEnterWater = 1u << 4,    // water level 0 -> > 0 (water_contents)
    kPmEvLeaveWater = 1u << 5,    // water level > 0 -> 0
    kPmEvHeadUnder = 1u << 6,     // water level -> 3
    kPmEvHeadOut = 1u << 7,       // water level 3 -> < 3
    kPmEvLadderOn = 1u << 8,      // started ladder movement
    kPmEvLadderOff = 1u << 9,     // stopped ladder movement
    kPmEvLadderJump = 1u << 10,   // jumped off a ladder
    kPmEvWaterJump = 1u << 11,    // jumped out of water onto a ledge
    kPmEvDuck = 1u << 12,         // switched to the crouched hull
    kPmEvUnduck = 1u << 13,       // switched to the standing hull
    kPmEvStuck = 1u << 14,        // became stuck in solid (no nudge worked)
    kPmEvUnstuck = 1u << 15,      // was inside solid, nudged out by unstuck_offset
    kPmEvStep = 1u << 16,         // stepped up a stair or snapped down one (step_height)
    kPmEvDuckFatigue = 1u << 17,  // duck-spam fatigue started (or was refreshed)
};

struct PmoveEvents {
    u32 flags = 0;                  // PmoveEventFlags
    f32 land_speed = 0.0f;          // impact speed (u/s, positive) on kPmEvLanded
    f32 fall_damage = 0.0f;         // HP on kPmEvFallDamage (see pmove_fall_damage)
    bool fall_lethal = false;       // impact at or above sv_fall_fatal: kill regardless of health
    bool footstep_audible = false;  // false while walking/crouching
    u8 footstep_surface = 0;        // PmoveWorld::surface_at of the ground (0 unknown)
    u32 ground_contents = 0;        // contents of the ground brush for footsteps / landing
    i32 ground_model = -1;
    i32 ground_brush = -1;
    u32 water_contents = 0;  // liquid bits for enter/leave/head events
    f32 step_height = 0.0f;  // vertical change from stepping this tick (+ up, - down)
    Vec3 unstuck_offset;     // applied nudge on kPmEvUnstuck

    bool has(u32 flag) const { return (flags & flag) != 0; }
    void clear() { *this = PmoveEvents{}; }
};

// ---- Main entry point ----
// Advances `state` by one tick (kTickSecondsF) with the order. `events` may be null; otherwise it is cleared and
// filled. Never allocates.
void pmove_run(PmoveState& state, const PmoveInput& input, const MoveVars& vars, const PmoveWorld& world,
               PmoveEvents* events);

// ---- Helpers ----
// A standing player at `origin` (hull centre), at rest, airborne until the
// first categorisation finds the ground.
PmoveState pmove_spawn_state(Vec3 origin);
// Moves the player straight down by up to `max_drop` units onto a standable floor (map spawns are 4 units above the
// floor). Returns true when it found one (the player is then on the ground).
bool pmove_drop_to_floor(PmoveState& state, const MoveVars& vars, const PmoveWorld& world, f32 max_drop = 64.0f);

inline bool pmove_on_ground(const PmoveState& s) { return (s.flags & kPmOnGround) != 0; }
inline bool pmove_ducked(const PmoveState& s) { return (s.flags & kPmDucked) != 0; }
inline Vec3 pmove_hull_mins(const PmoveState& s) { return pmove_ducked(s) ? kHullDuckMins : kHullStandMins; }
inline Vec3 pmove_hull_maxs(const PmoveState& s) { return pmove_ducked(s) ? kHullDuckMaxs : kHullStandMaxs; }
// World-space hull bottom (the "feet").
inline f32 pmove_feet_z(const PmoveState& s) { return s.origin.z + pmove_hull_mins(s).z; }
// Smoothed camera position (origin + view_offset).
inline Vec3 pmove_eye_position(const PmoveState& s) { return s.origin + Vec3(0.0f, 0.0f, s.view_offset); }
// Eye height used for gameplay (hitscan origin): not smoothed, hull based.
inline f32 pmove_hull_eye_offset(const PmoveState& s) { return pmove_ducked(s) ? kEyeOffsetDuck : kEyeOffsetStand; }

// Current landing factor (1 when no penalty is running).
f32 pmove_landing_factor(const PmoveState& state, const MoveVars& vars);
// Current tagging factor (sv_tagging right after a hit, recovering linearly
// to 1 over sv_tagging_time).
f32 pmove_tag_factor(const PmoveState& state, const MoveVars& vars);
// Called by the damage code when the player is hit (restarts tagging).
void pmove_apply_tag(PmoveState& state, const MoveVars& vars);

// One tick of flight through walls (the noclip cheat), instead of pmove_run.
void pmove_noclip(PmoveState& state, const UserCmd& cmd);
// Fall damage for an impact speed (u/s): 0 up to sv_fall_safe, then linear up to sv_fall_damage_scale HP at
// sv_fall_fatal; at or above sv_fall_fatal it is lethal (`lethal` set, damage = sv_fall_damage_scale).
f32 pmove_fall_damage(f32 impact_speed, const MoveVars& vars, bool* lethal);
// Wish speed (u/s) the held item and status effects allow right now:
// clamp(max_speed * speed_scale * tag factor, 0, sv_maxspeed).
f32 pmove_effective_speed(const PmoveState& state, const PmoveInput& input, const MoveVars& vars);

// Bit-exact comparison and hash of the whole state (prediction checks,
// golden tests).
bool pmove_state_equal(const PmoveState& a, const PmoveState& b);
grim::u64 pmove_state_hash(const PmoveState& state, grim::u64 seed = 0);

// ---- Core algorithms, exposed for tests and other movers ----
// Ground acceleration with the rate floor (pass rate_floor = 0 for the plain 7.5 form).
void pmove_accelerate(Vec3& vel, Vec3 wishdir, f32 wishspeed, f32 accel, f32 rate_floor, f32 dt);
// Air acceleration: target clamped to wishcap, rate uses the full wishspeed.
void pmove_air_accelerate(Vec3& vel, Vec3 wishdir, f32 wishspeed, f32 accel, f32 wishcap, f32 dt);
// Ground friction (3D speed, minimum control speed `stopspeed`); speeds
// below kStopEpsilon become exactly zero.
void pmove_friction(Vec3& vel, f32 friction, f32 stopspeed, f32 edge_mult, f32 dt);
// Removes the velocity component into the plane (overbounce 1 = exact
// slide); components below 1e-4 snap to zero.
Vec3 pmove_clip_velocity(Vec3 vel, Vec3 normal, f32 overbounce = 1.0f);

// Result of a slide move.
struct PmoveSlideResult {
    u32 hits = 0;             // planes touched
    bool floor = false;       // touched a standable plane (normal.z >= standable)
    bool wall = false;        // touched a non-standable plane facing up or sideways
    bool ceiling = false;     // touched a plane facing down
    bool all_solid = false;   // started stuck; velocity zeroed
    TraceResult floor_trace;  // first standable plane hit
};
// Quake-style FlyMove: up to kPmoveMaxBumps traces, clipping the velocity (overbounce kPmoveOverclip) against every
// plane hit; a crease between two planes slides along their intersection, three or more planes (or a reversal of the
// entry velocity) stop the move.
PmoveSlideResult pmove_slide_move(const PmoveWorld& world, Vec3& origin, Vec3& velocity, Vec3 mins, Vec3 maxs, f32 dt,
                                  u32 mask, f32 standable_normal);

}  // namespace game

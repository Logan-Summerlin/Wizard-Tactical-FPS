// Animation of a third-person character (PREALPHA_PLAN §5; docs/design/client.md 4.1): which
// clips play on which layer, how far into them, and how strongly, from the replicated state and
// the game events of one character. Pure logic like cl_viewmodel_anim.h: no model, no renderer;
// character_pose (cl_character_pose.cpp) samples the clips into a pose.
//
// The clip names are a fixed contract of every character model (tools/content_gen/README.md,
// the clips table). Two layers:
//
//   base   the whole body: locomotion from the movement (idle, walk, run, the backward and
//          sideways clips, crouch, jump -> fall -> land) or a full-body override (plant, seal,
//          a death, victory, defeat)
//   upper  bones from `spine` up, blended over the base with a weight that fades in and out:
//          the cast clip of the held focus, the looping channel pose, recharge, flinch
//
// Every change of clip on a layer cross-fades from the clip that was playing (kCharFadeSeconds;
// a death snaps faster); the upper layer's weight ramps over kCharUpperFadeSeconds, so nothing
// pops. The aim pitch (character_aim_bend) bends spine, chest and neck after the layers.
//
//   CharacterAnim anim;                                   // per character, zeroed on a new entity
//   CharacterInput in;  in.dt = dt;  in.velocity = ...;   // from EntityState and the events
//   character_anim_advance(anim, clips, in);
//   character_pose(model, clips, anim, upper_mask, pose); // cl_character_pose.cpp
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace game {

using grim::f32;
using grim::i32;
using grim::u32;
using grim::u8;

// The thirty clips of a character model, by role (character_clip_name gives the model's name).
enum class CharClip : u8 {
    Idle = 0,
    IdleAlt,
    Walk,
    WalkBack,
    Run,
    RunBack,
    StrafeLeft,
    StrafeRight,
    CrouchIdle,
    CrouchWalk,
    Jump,
    Fall,
    Land,
    Cast,
    CastWand,
    CastStream,
    CastTome,
    CastBow,
    CastThrow,
    Melee,
    Recharge,
    Flinch,
    Plant,
    Seal,
    Death,
    DeathFront,
    DeathLeft,
    DeathRight,
    Victory,
    Defeat,
    Count
};
inline constexpr u32 kCharClipCount = static_cast<u32>(CharClip::Count);

// Seconds of a cross-fade between two clips of a layer.
inline constexpr f32 kCharFadeSeconds = 0.15f;
// A death starts faster (the hit is sudden).
inline constexpr f32 kCharDeathFadeSeconds = 0.06f;
// The upper layer's weight goes from 0 to 1 (and back) in this time.
inline constexpr f32 kCharUpperFadeSeconds = 0.15f;
// Playback rate of a locomotion clip = speed / its design speed, clamped to this range.
inline constexpr f32 kCharMinRate = 0.4f;
inline constexpr f32 kCharMaxRate = 1.75f;

// The clip's name in a model ("idle", "strafe_left" ...).
const char* character_clip_name(CharClip clip);
// True for the clips that loop while their state lasts (locomotion, idle, channel, plant, seal).
bool character_clip_loops(CharClip clip);
// The clip played in place of `clip` by a model that lacks it (the minions' and older models);
// Count when there is none (the layer then plays nothing new).
CharClip character_clip_fallback(CharClip clip);
// The speed (u/s) at which a locomotion clip's feet do not slide; 0 for other clips.
f32 character_clip_design_speed(CharClip clip);

// The clips of one model: per role the clip's index in the model (after fallbacks; -1 none)
// and that clip's length in seconds.
struct CharacterClips {
    i32 index[kCharClipCount];
    f32 seconds[kCharClipCount];

    CharacterClips() {
        for (u32 i = 0; i < kCharClipCount; ++i) {
            index[i] = -1;
            seconds[i] = 0.0f;
        }
    }
    bool has(CharClip clip) const { return index[static_cast<u32>(clip)] >= 0; }
    f32 length(CharClip clip) const { return seconds[static_cast<u32>(clip)]; }
};
// Resolves fallbacks: a role the model lacks takes its fallback's index and length.
void character_clips_resolve(CharacterClips& clips);

// One layer's clip, and the clip it fades from.
struct ClipTrack {
    CharClip clip = CharClip::Idle;
    f32 time = 0.0f;  // seconds into the clip, in the clip's own time
    f32 rate = 1.0f;
    CharClip from = CharClip::Idle;
    f32 from_time = 0.0f;
    f32 from_rate = 1.0f;
    f32 fade = 0.0f;        // seconds of cross-fade left
    f32 fade_total = 0.0f;  // the cross-fade's length
    bool started = false;
};
// How much of the new clip the layer shows (0 just after a change, 1 once the fade is over).
f32 clip_track_weight(const ClipTrack& track);

// Direction of movement relative to the facing.
enum class MoveDir : u8 { Forward = 0, Left, Back, Right };
// The quadrant of `angle_deg` (direction of movement relative to the facing; + = to her left),
// keeping `current` until the angle is kMoveDirHysteresis past its 45-degree border.
inline constexpr f32 kMoveDirHysteresis = 12.0f;
MoveDir move_dir_quadrant(f32 angle_deg, MoveDir current);

// The death clip for a killing hit travelling along `direction` (world, the damage's direction)
// at a victim facing `yaw_deg`: pushed back (hit from the front) -> death (falls backward),
// pushed forward -> death_front, pushed to her left / right -> death_left / death_right; no
// direction -> death.
CharClip character_death_clip(grim::Vec3 direction, f32 yaw_deg);

// The round's end for a living character: Won -> victory, Lost -> defeat (held to the next round).
enum class RoundOutcome : u8 { None = 0, Won, Lost };

// What one frame tells the animation of one character.
struct CharacterInput {
    f32 dt = 0.0f;
    u32 seed = 0;  // per character (the entity number): when idle_alt plays
    // Replicated state.
    bool alive = true;
    bool on_ground = true;
    bool crouched = false;
    grim::Vec3 velocity;  // u/s, world
    f32 yaw = 0.0f;       // facing, degrees
    bool planting = false;
    bool sealing = false;
    bool channeling = false;  // a channelled spell is running (loops channel_clip)
    CharClip channel_clip = CharClip::CastStream;
    bool recharging = false;      // the held item recharges
    f32 recharge_seconds = 0.0f;  // how long that recharge takes in all (0: the clip's length)
    bool windup = false;          // a minion's swing wind-up: hold `cast` on the upper layer
    RoundOutcome round = RoundOutcome::None;
    CharClip death_clip = CharClip::Death;  // which death to play when `alive` goes false
    // Events of this frame.
    CharClip cast = CharClip::Count;  // a cast started: its upper-body clip (Count: none)
    bool flinch = false;              // took damage
    bool jumped = false;              // a Jump event
};

struct CharacterAnim {
    ClipTrack base;
    ClipTrack upper;
    f32 upper_weight = 0.0f;  // 0..1: the upper layer over the base
    f32 aim_weight = 0.0f;    // 0..1: how much of the aim bend applies (none in a full-body override)
    bool upper_active = false;
    bool upper_oneshot = false;  // the upper clip is a cast / flinch that ends by itself
    // Locomotion memory.
    MoveDir dir = MoveDir::Forward;
    bool moving = false;
    bool running = false;
    bool airborne = false;   // in the air long enough (or by a jump) to show it
    bool jump_clip = false;  // the airborne phase started with a jump
    f32 air_time = 0.0f;
    f32 jump_pending = 0.0f;  // seconds a Jump event still counts
    f32 idle_time = 0.0f;     // seconds of quiet idle (counts toward idle_alt)
    u32 idle_alts = 0;        // idle_alt plays so far (with the seed: when the next one comes)
    f32 since_cast = 1e3f;    // seconds since the last cast
    f32 last_yaw = 0.0f;
    bool yaw_known = false;
    bool was_recharging = false;
    f32 recharge_elapsed = 0.0f;
};

// One frame: chooses and advances the clips of both layers and the upper layer's weight.
void character_anim_advance(CharacterAnim& anim, const CharacterClips& clips, const CharacterInput& in);

// Seconds of quiet idle before idle_alt plays for the `count`-th time (6..14 s, from the seed).
f32 character_idle_alt_delay(u32 seed, u32 count);

// The aim pitch bent into the upper body: degrees of rotation (about the character's left axis;
// + = forward/down, the view pitch's sign) for spine, chest and neck.
struct AimBend {
    f32 spine = 0.0f;
    f32 chest = 0.0f;
    f32 neck = 0.0f;
};
// The view pitch is clamped to kAimPitchLimit and kAimPitchShare of it is distributed 30/35/35
// over spine, chest and neck.
inline constexpr f32 kAimPitchLimit = 60.0f;
inline constexpr f32 kAimPitchShare = 0.6f;
AimBend character_aim_bend(f32 pitch_deg);

}  // namespace game

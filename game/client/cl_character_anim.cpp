// Clip selection, timing and layer weights of a third-person character (see cl_character_anim.h).
#include "game/client/cl_character_anim.h"

#include <cmath>

namespace game {
namespace {

u32 idx(CharClip clip) { return static_cast<u32>(clip); }

// Locomotion thresholds (u/s) with hysteresis: a character that moves keeps moving down to the
// lower value, one that runs keeps running down to the lower run value.
constexpr f32 kMoveStart = 12.0f;
constexpr f32 kMoveStop = 6.0f;
constexpr f32 kRunStart = 170.0f;
constexpr f32 kRunStop = 150.0f;
// Off the ground for this long without a jump: falling (a step down does not show).
constexpr f32 kFallGrace = 0.12f;
// In the air for at least this long: the landing shows (a hop does not).
constexpr f32 kLandMinAir = 0.25f;
// A take-off this fast upward is a jump even without the Jump event (interpolated entities).
constexpr f32 kJumpSpeed = 100.0f;
// A Jump event counts for this long (the state may leave the ground a little later).
constexpr f32 kJumpPendingSeconds = 0.25f;
// A landing that moves on is cut after this long.
constexpr f32 kLandMovingCut = 0.1f;
// Turning faster than this (degrees per second) is not quiet: no idle_alt.
constexpr f32 kTurnRate = 45.0f;
// No idle_alt this soon after a cast.
constexpr f32 kAltAfterCast = 2.0f;
// A stretched recharge plays between these rates (as the viewmodel's).
constexpr f32 kRechargeMinRate = 0.25f;
constexpr f32 kRechargeMaxRate = 4.0f;

struct ClipInfo {
    const char* name;
    bool loops;
    CharClip fallback;
    f32 design_speed;
};

// The one table of the clip contract: name, loop, the fallback of a model without the clip, the design speed of
// locomotion.
constexpr ClipInfo kClips[kCharClipCount] = {
    {"idle", true, CharClip::Count, 0.0f},           {"idle_alt", true, CharClip::Idle, 0.0f},
    {"walk", true, CharClip::Count, 90.0f},          {"walk_back", true, CharClip::Walk, 90.0f},
    {"run", true, CharClip::Walk, 195.0f},           {"run_back", true, CharClip::WalkBack, 190.0f},
    {"strafe_left", true, CharClip::Run, 190.0f},    {"strafe_right", true, CharClip::Run, 190.0f},
    {"crouch_idle", true, CharClip::Idle, 0.0f},     {"crouch_walk", true, CharClip::CrouchIdle, 65.0f},
    {"jump", false, CharClip::Count, 0.0f},          {"fall", true, CharClip::Jump, 0.0f},
    {"land", false, CharClip::Count, 0.0f},          {"cast", false, CharClip::Count, 0.0f},
    {"cast_wand", false, CharClip::Cast, 0.0f},      {"cast_stream", true, CharClip::Cast, 0.0f},
    {"cast_tome", true, CharClip::CastStream, 0.0f}, {"cast_bow", false, CharClip::Cast, 0.0f},
    {"cast_throw", false, CharClip::Cast, 0.0f},     {"melee", false, CharClip::Cast, 0.0f},
    {"recharge", false, CharClip::Count, 0.0f},      {"flinch", false, CharClip::Count, 0.0f},
    {"plant", true, CharClip::CrouchIdle, 0.0f},     {"seal", true, CharClip::Plant, 0.0f},
    {"death", false, CharClip::Count, 0.0f},         {"death_front", false, CharClip::Death, 0.0f},
    {"death_left", false, CharClip::Death, 0.0f},    {"death_right", false, CharClip::Death, 0.0f},
    {"victory", false, CharClip::Count, 0.0f},       {"defeat", false, CharClip::Count, 0.0f},
};

f32 smoothstep01(f32 t) {
    t = grim::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

f32 approach(f32 value, f32 target, f32 step) {
    return value < target ? grim::min(value + step, target) : grim::max(value - step, target);
}

// Degrees in (-180, 180].
f32 wrap_degrees(f32 a) {
    a = std::fmod(a, 360.0f);
    if (a > 180.0f) a -= 360.0f;
    if (a <= -180.0f) a += 360.0f;
    return a;
}

f32 center_of(MoveDir d) {
    switch (d) {
        case MoveDir::Forward: return 0.0f;
        case MoveDir::Left: return 90.0f;
        case MoveDir::Back: return 180.0f;
        case MoveDir::Right: return -90.0f;
    }
    return 0.0f;
}

// Starts `clip` on `track` (a looping clip that already plays only takes the new rate).
// `restart` starts even the same clip again (a new cast).
void track_play(ClipTrack& track, CharClip clip, f32 rate, f32 fade, bool restart = false) {
    if (track.started && track.clip == clip && !restart) {
        track.rate = rate;
        return;
    }
    if (track.started) {
        // Mid-fade, the clip faded from still dominates while the new one is under half: keep
        // fading from it, so a quick change of mind does not pop.
        const bool keep_from = track.fade > 0.0f && clip_track_weight(track) < 0.5f;
        if (!keep_from) {
            track.from = track.clip;
            track.from_time = track.time;
            track.from_rate = track.rate;
        }
        track.fade = fade;
        track.fade_total = fade;
    }
    track.clip = clip;
    track.time = 0.0f;
    track.rate = rate;
    track.started = true;
}

void track_advance(ClipTrack& track, f32 dt) {
    track.time += dt * track.rate;
    track.from_time += dt * track.from_rate;
    track.fade = grim::max(track.fade - dt, 0.0f);
}

bool track_ended(const ClipTrack& track, const CharacterClips& clips) {
    return !character_clip_loops(track.clip) && track.time >= clips.length(track.clip);
}

f32 loco_rate(CharClip clip, f32 speed) {
    const f32 design = character_clip_design_speed(clip);
    if (design <= 0.0f) return 1.0f;
    return grim::clamp(speed / design, kCharMinRate, kCharMaxRate);
}

// The full-body override of this frame (Count: none).
CharClip full_body_override(const CharacterAnim& anim, const CharacterInput& in) {
    if (!in.alive) {
        const CharClip c = anim.base.clip;
        const bool dying =
            c == CharClip::Death || c == CharClip::DeathFront || c == CharClip::DeathLeft || c == CharClip::DeathRight;
        return dying ? c : in.death_clip;
    }
    if (in.round == RoundOutcome::Won) return CharClip::Victory;
    if (in.round == RoundOutcome::Lost) return CharClip::Defeat;
    if (in.planting) return CharClip::Plant;
    if (in.sealing) return CharClip::Seal;
    return CharClip::Count;
}

// Ground, air and landing: updates the memory; returns the clip the air phase shows (Count: none).
CharClip air_clip(CharacterAnim& anim, const CharacterClips& clips, const CharacterInput& in) {
    if (!in.on_ground) {
        const bool takeoff = anim.air_time == 0.0f;
        anim.air_time += in.dt;
        if (anim.jump_pending > 0.0f || (takeoff && in.velocity.z > kJumpSpeed)) {
            anim.airborne = true;
            anim.jump_clip = true;
        } else if (anim.air_time >= kFallGrace) {
            anim.airborne = true;
        }
        if (!anim.airborne) return CharClip::Count;
        if (anim.jump_clip && (anim.base.clip != CharClip::Jump || !track_ended(anim.base, clips)) &&
            !(anim.base.clip == CharClip::Fall)) {
            return CharClip::Jump;
        }
        return CharClip::Fall;
    }
    const bool landed = anim.airborne && anim.air_time >= kLandMinAir;
    if (anim.air_time > 0.0f) anim.jump_pending = 0.0f;  // that jump is over
    anim.airborne = false;
    anim.jump_clip = false;
    anim.air_time = 0.0f;
    if (landed) return CharClip::Land;
    return CharClip::Count;
}

// Where a gait clip stands in the cycle of the feet (0..1), or a cycle's place in the clip: the backward clips run
// through the cycle in reverse.
f32 mirrored_cycle(CharClip clip, f32 share) {
    return clip == CharClip::WalkBack || clip == CharClip::RunBack ? 1.0f - share : share;
}

// A gait that follows another gait takes over its step: the feet do not cross in the cross-fade.
void keep_step(ClipTrack& track, const ClipTrack& before, const CharacterClips& clips) {
    if (track.clip >= CharClip::Count || before.clip >= CharClip::Count) return;
    const f32 length = clips.length(before.clip);
    if (kClips[idx(track.clip)].design_speed <= 0.0f || kClips[idx(before.clip)].design_speed <= 0.0f) return;
    if (length <= 0.0f) return;
    const f32 cycle = mirrored_cycle(before.clip, std::fmod(before.time, length) / length);
    track.time = mirrored_cycle(track.clip, cycle) * clips.length(track.clip);
}

// The turn of the hips that is left when the clip shows its quadrant's direction. There is one crouched clip for all
// directions: her hips turn along the line she moves on, as far as a crouched body can.
f32 leg_yaw_target(f32 angle, MoveDir dir, bool crouched) {
    if (!crouched) return wrap_degrees(angle - center_of(dir));
    const f32 ahead = std::fabs(angle) > 90.0f ? wrap_degrees(angle - 180.0f) : angle;
    return grim::clamp(ahead, -60.0f, 60.0f);
}

// Walk / run / crouch / the four directions from the velocity, with hysteresis.
CharClip locomotion_clip(CharacterAnim& anim, const CharacterInput& in, f32 speed) {
    anim.moving = speed > (anim.moving ? kMoveStop : kMoveStart);
    anim.running = speed > (anim.running ? kRunStop : kRunStart);
    if (!anim.moving) return in.crouched ? CharClip::CrouchIdle : CharClip::Idle;
    const f32 yaw = grim::deg_to_rad(in.yaw);
    const f32 fwd = in.velocity.x * std::cos(yaw) + in.velocity.y * std::sin(yaw);
    const f32 left = -in.velocity.x * std::sin(yaw) + in.velocity.y * std::cos(yaw);
    const f32 angle = grim::rad_to_deg(std::atan2(left, fwd));
    anim.dir = move_dir_quadrant(angle, anim.dir);
    anim.leg_yaw_wanted = leg_yaw_target(angle, anim.dir, in.crouched);
    if (in.crouched) return CharClip::CrouchWalk;
    switch (anim.dir) {
        case MoveDir::Forward: return anim.running ? CharClip::Run : CharClip::Walk;
        case MoveDir::Back: return anim.running ? CharClip::RunBack : CharClip::WalkBack;
        case MoveDir::Left: return CharClip::StrafeLeft;
        case MoveDir::Right: return CharClip::StrafeRight;
    }
    return CharClip::Idle;
}

// Idle or, now and then while she stands quietly, idle_alt once.
CharClip idle_clip(CharacterAnim& anim, const CharacterClips& clips, const CharacterInput& in, bool turning) {
    const bool quiet = !turning && anim.since_cast >= kAltAfterCast && !anim.upper_active;
    if (anim.base.clip == CharClip::IdleAlt) {
        if (quiet && anim.base.time < clips.length(CharClip::IdleAlt)) return CharClip::IdleAlt;
        anim.idle_time = 0.0f;
        return CharClip::Idle;
    }
    anim.idle_time = quiet ? anim.idle_time + in.dt : 0.0f;
    if (anim.idle_time < character_idle_alt_delay(in.seed, anim.idle_alts) || !clips.has(CharClip::IdleAlt)) {
        return CharClip::Idle;
    }
    anim.idle_time = 0.0f;
    ++anim.idle_alts;
    return CharClip::IdleAlt;
}

void advance_base(CharacterAnim& anim, const CharacterClips& clips, const CharacterInput& in) {
    const f32 speed = grim::length2d(in.velocity);
    bool turning = false;
    if (anim.yaw_known && in.dt > 0.0f) turning = std::fabs(wrap_degrees(in.yaw - anim.last_yaw)) / in.dt > kTurnRate;
    const bool first_frame = !anim.yaw_known;
    anim.last_yaw = in.yaw;
    anim.yaw_known = true;
    anim.leg_yaw_wanted = 0.0f;

    const CharClip over = full_body_override(anim, in);
    if (over != CharClip::Count) {
        anim.air_time = 0.0f;
        anim.airborne = false;
        const bool death = !in.alive;
        track_play(anim.base, over, 1.0f, death ? kCharDeathFadeSeconds : kCharFadeSeconds);
        // Dead when it comes into view: a corpse that lies there, not one that falls again.
        if (death && first_frame) anim.base.time = clips.length(over);
        return;
    }
    const CharClip air = air_clip(anim, clips, in);
    if (air != CharClip::Count) {
        track_play(anim.base, air, 1.0f, kCharFadeSeconds, air == CharClip::Land);
        return;
    }
    const CharClip loco = locomotion_clip(anim, in, speed);
    if (anim.base.clip == CharClip::Land && !track_ended(anim.base, clips) &&
        !(anim.moving && anim.base.time >= kLandMovingCut)) {
        return;  // the landing plays out
    }
    const CharClip clip = loco == CharClip::Idle ? idle_clip(anim, clips, in, turning) : loco;
    if (loco != CharClip::Idle) anim.idle_time = 0.0f;
    const ClipTrack before = anim.base;
    track_play(anim.base, clip, loco_rate(clip, speed), kCharFadeSeconds);
    if (clip != before.clip) keep_step(anim.base, before, clips);
}

f32 recharge_rate(const CharacterClips& clips, f32 seconds_left) {
    const f32 authored = clips.length(CharClip::Recharge);
    if (seconds_left <= 0.0f || authored <= 0.0f) return 1.0f;
    return grim::clamp(authored / seconds_left, kRechargeMinRate, kRechargeMaxRate);
}

// The upper layer: cast > channel > recharge > flinch; nothing during a full-body override.
void advance_upper(CharacterAnim& anim, const CharacterClips& clips, const CharacterInput& in, bool override_on) {
    if (in.recharging) {
        anim.recharge_elapsed = anim.was_recharging ? anim.recharge_elapsed + in.dt : 0.0f;
    }
    const bool recharge_began = in.recharging && !anim.was_recharging;
    anim.was_recharging = in.recharging;
    if (override_on) {
        anim.upper_active = false;
        return;
    }
    const bool oneshot_playing = anim.upper_active && anim.upper_oneshot && !track_ended(anim.upper, clips);
    if (in.cast != CharClip::Count && clips.has(in.cast)) {
        track_play(anim.upper, in.cast, 1.0f, kCharFadeSeconds, true);
        anim.upper_active = anim.upper_oneshot = true;
        anim.since_cast = 0.0f;
    } else if (in.windup && clips.has(CharClip::Cast)) {
        if (anim.upper.clip != CharClip::Cast || !anim.upper_active)
            track_play(anim.upper, CharClip::Cast, 1.0f, kCharFadeSeconds, true);
        anim.upper_active = true;
        anim.upper_oneshot = false;  // held on its last frame while the wind-up lasts
    } else if (oneshot_playing) {
        // A cast or a flinch plays out.
    } else if (in.channeling && clips.has(in.channel_clip)) {
        track_play(anim.upper, in.channel_clip, 1.0f, kCharFadeSeconds);
        anim.upper_active = true;
        anim.upper_oneshot = false;
    } else if (in.recharging && clips.has(CharClip::Recharge)) {
        const f32 total = in.recharge_seconds > 0.0f ? in.recharge_seconds : clips.length(CharClip::Recharge);
        const f32 left = grim::max(total - anim.recharge_elapsed, 0.05f);
        // A new recharge, or the next charge of an item that refills one at a time: the clip again.
        const bool again = anim.upper.clip != CharClip::Recharge || !anim.upper_active || recharge_began ||
                           track_ended(anim.upper, clips);
        if (again) {
            track_play(anim.upper, CharClip::Recharge, recharge_rate(clips, left), kCharFadeSeconds, true);
            if (track_ended(anim.upper, clips) || recharge_began) anim.recharge_elapsed = 0.0f;
        }
        anim.upper_active = true;
        anim.upper_oneshot = false;
    } else if (in.flinch && clips.has(CharClip::Flinch)) {
        track_play(anim.upper, CharClip::Flinch, 1.0f, kCharFadeSeconds, true);
        anim.upper_active = anim.upper_oneshot = true;
    } else {
        anim.upper_active = anim.upper_active && anim.upper_oneshot && !track_ended(anim.upper, clips);
    }
}

}  // namespace

const char* character_clip_name(CharClip clip) { return clip < CharClip::Count ? kClips[idx(clip)].name : ""; }

bool character_clip_loops(CharClip clip) { return clip < CharClip::Count && kClips[idx(clip)].loops; }

CharClip character_clip_fallback(CharClip clip) {
    return clip < CharClip::Count ? kClips[idx(clip)].fallback : CharClip::Count;
}

f32 character_clip_design_speed(CharClip clip) {
    return clip < CharClip::Count ? kClips[idx(clip)].design_speed : 0.0f;
}

void character_clips_resolve(CharacterClips& clips) {
    for (u32 i = 0; i < kCharClipCount; ++i) {
        // Follow the chain until a clip the model has (at most kCharClipCount steps).
        CharClip c = static_cast<CharClip>(i);
        for (u32 n = 0; n < kCharClipCount && c != CharClip::Count && clips.index[idx(c)] < 0; ++n) {
            c = character_clip_fallback(c);
        }
        if (c == CharClip::Count || c == static_cast<CharClip>(i)) continue;
        clips.index[i] = clips.index[idx(c)];
        clips.seconds[i] = clips.seconds[idx(c)];
    }
}

f32 clip_track_weight(const ClipTrack& track) {
    if (track.fade <= 0.0f || track.fade_total <= 0.0f) return 1.0f;
    return smoothstep01(1.0f - track.fade / track.fade_total);
}

MoveDir move_dir_quadrant(f32 angle_deg, MoveDir current) {
    const f32 a = wrap_degrees(angle_deg);
    if (std::fabs(wrap_degrees(a - center_of(current))) <= 45.0f + kMoveDirHysteresis) return current;
    if (std::fabs(a) <= 45.0f) return MoveDir::Forward;
    if (std::fabs(a) >= 135.0f) return MoveDir::Back;
    return a > 0.0f ? MoveDir::Left : MoveDir::Right;
}

CharClip character_death_clip(grim::Vec3 direction, f32 yaw_deg) {
    if (grim::length2d(direction) < 0.1f) return CharClip::Death;
    const f32 yaw = grim::deg_to_rad(yaw_deg);
    const f32 fwd = direction.x * std::cos(yaw) + direction.y * std::sin(yaw);
    const f32 left = -direction.x * std::sin(yaw) + direction.y * std::cos(yaw);
    if (std::fabs(fwd) >= std::fabs(left)) return fwd > 0.0f ? CharClip::DeathFront : CharClip::Death;
    return left > 0.0f ? CharClip::DeathLeft : CharClip::DeathRight;
}

f32 character_idle_alt_delay(u32 seed, u32 count) {
    // A small integer hash (no RNG state to keep): the same character waits the same time.
    u32 h = seed * 0x9E3779B1u + count * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return 6.0f + static_cast<f32>(h % 8001u) / 1000.0f;
}

void character_anim_advance(CharacterAnim& anim, const CharacterClips& clips, const CharacterInput& in) {
    track_advance(anim.base, in.dt);
    track_advance(anim.upper, in.dt);
    anim.since_cast += in.dt;
    // The Jump event may come a frame before the interpolated state leaves the ground.
    anim.jump_pending = in.jumped ? kJumpPendingSeconds : grim::max(anim.jump_pending - in.dt, 0.0f);
    advance_base(anim, clips, in);
    anim.leg_yaw = approach(anim.leg_yaw, anim.leg_yaw_wanted, kLegTurnRate * in.dt);
    const bool override_on = full_body_override(anim, in) != CharClip::Count;
    advance_upper(anim, clips, in, override_on);
    const f32 step = in.dt / kCharUpperFadeSeconds;
    anim.upper_weight = approach(anim.upper_weight, anim.upper_active ? 1.0f : 0.0f, step);
    anim.aim_weight = approach(anim.aim_weight, override_on ? 0.0f : 1.0f, step);
}

AimBend character_aim_bend(f32 pitch_deg) {
    const f32 bend = grim::clamp(pitch_deg, -kAimPitchLimit, kAimPitchLimit) * kAimPitchShare;
    AimBend b;
    b.spine = bend * 0.30f;
    b.chest = bend * 0.35f;
    b.neck = bend * 0.35f;
    return b;
}

}  // namespace game

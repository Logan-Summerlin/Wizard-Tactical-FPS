// Clip selection of the first-person item model (see cl_viewmodel_anim.h).
#include "game/client/cl_viewmodel_anim.h"

#include <cmath>

#include "engine/core/math.h"

namespace game {
namespace {

// A stretched clip never plays slower or faster than this (a recharge far from its authored
// length still reads as the same motion).
constexpr f32 kMinRate = 0.25f;
constexpr f32 kMaxRate = 4.0f;

u32 idx(ViewmodelClip clip) { return static_cast<u32>(clip); }

// Idle from its first frame, without a fade: the clip before it ended on that frame.
void start_idle(ViewmodelAnim& anim) {
    anim.clip = ViewmodelClip::Idle;
    anim.started = true;
    anim.time = 0.0f;
    anim.rate = 1.0f;
}

// A recharge that is running and far enough from its end to be worth the clip.
bool recharge_to_show(const ViewmodelClips& clips, f32 recharge_seconds) {
    if (!clips.has(ViewmodelClip::Recharge)) return false;
    return recharge_seconds >= kViewmodelRechargeMinShare * clips.seconds[idx(ViewmodelClip::Recharge)] &&
           recharge_seconds > 0.0f;
}

// Runs up to the pose a channel holds (from the clip's start when the channel was seen without it), then swings round it.
void channel_pose(ViewmodelAnim& anim, const ViewmodelClips& clips, f32 dt) {
    const bool casting = anim.clip == ViewmodelClip::Cast || anim.clip == ViewmodelClip::CastAlt;
    if (!casting) viewmodel_anim_play(anim, clips, ViewmodelClip::Cast);
    const f32 length = clips.seconds[idx(anim.clip)];
    const f32 pose = length * kViewmodelChannelHoldShare;
    if (anim.held == 0.0f && anim.time < pose) {
        anim.time = grim::min(anim.time + dt * anim.rate, pose);
        return;
    }
    anim.held = std::fmod(anim.held + dt, kViewmodelChannelPeriod);
    const f32 swing =
        length * kViewmodelChannelSwing * std::sin(2.0f * grim::kPi * anim.held / kViewmodelChannelPeriod);
    anim.time = pose + swing;
}

}  // namespace

const char* viewmodel_clip_name(ViewmodelClip clip) {
    switch (clip) {
        case ViewmodelClip::Idle: return "idle";
        case ViewmodelClip::Draw: return "draw";
        case ViewmodelClip::Cast: return "cast";
        case ViewmodelClip::CastAlt: return "cast_alt";
        case ViewmodelClip::Recharge: return "recharge";
        case ViewmodelClip::Inspect: return "inspect";
        case ViewmodelClip::Count: break;
    }
    return "";
}

bool viewmodel_anim_play(ViewmodelAnim& anim, const ViewmodelClips& clips, ViewmodelClip clip, f32 real_seconds) {
    if (clip == ViewmodelClip::CastAlt && !clips.has(clip)) clip = ViewmodelClip::Cast;
    if (clip >= ViewmodelClip::Count || !clips.has(clip)) return false;
    if (anim.started) {
        anim.fade = kViewmodelFadeSeconds;
        ++anim.fades;
    }
    anim.clip = clip;
    anim.started = true;
    anim.time = 0.0f;
    anim.rate = 1.0f;
    const f32 authored = clips.seconds[idx(clip)];
    if (real_seconds > 0.0f && authored > 0.0f) anim.rate = grim::clamp(authored / real_seconds, kMinRate, kMaxRate);
    return true;
}

void viewmodel_anim_advance(ViewmodelAnim& anim, const ViewmodelClips& clips, const ViewmodelFrame& frame) {
    anim.fade = grim::max(anim.fade - frame.dt, 0.0f);
    if (!anim.started) start_idle(anim);
    if (frame.channeling && clips.has(ViewmodelClip::Cast)) {
        channel_pose(anim, clips, frame.dt);
        return;
    }
    anim.held = 0.0f;
    anim.time += frame.dt * anim.rate;
    const f32 length = clips.seconds[idx(anim.clip)];
    if (anim.clip != ViewmodelClip::Idle) {
        if (anim.time < length) return;
        // Sampling clamps to the clip's end, so waiting here holds the last frame.
        const bool hold = frame.recharge_due && anim.time < length + kViewmodelHoldSeconds * anim.rate;
        if (hold && !recharge_to_show(clips, frame.recharge_seconds)) return;
        start_idle(anim);
    } else if (length > 0.0f) {
        anim.time = std::fmod(anim.time, length);  // keeps the time small over a long idle
    }
    if (recharge_to_show(clips, frame.recharge_seconds)) {
        viewmodel_anim_play(anim, clips, ViewmodelClip::Recharge, frame.recharge_seconds);
    } else if (frame.inspect) {
        viewmodel_anim_play(anim, clips, ViewmodelClip::Inspect);
    }
}

i32 viewmodel_anim_clip_index(const ViewmodelAnim& anim, const ViewmodelClips& clips) {
    return clips.index[idx(anim.clip)];
}

bool viewmodel_anim_loops(const ViewmodelAnim& anim) { return anim.clip == ViewmodelClip::Idle; }

f32 viewmodel_anim_fade_weight(const ViewmodelAnim& anim) {
    const f32 t = grim::clamp(anim.fade / kViewmodelFadeSeconds, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);  // smoothstep: no jump in speed at either end
}

}  // namespace game

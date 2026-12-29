// Which animation clip of the held item's first-person model plays, and how far into it the model is. The view of the
// game client (cl_view.cpp) owns one ViewmodelAnim. A game event starts a clip with viewmodel_anim_play;
// viewmodel_anim_advance moves the time once per frame and chooses what follows a clip that has ended.
#pragma once

#include "engine/core/types.h"

namespace game {

using grim::f32;
using grim::i32;
using grim::u32;
using grim::u8;

enum class ViewmodelClip : u8 { Idle = 0, Draw, Cast, CastAlt, Recharge, Inspect, Count };
inline constexpr u32 kViewmodelClipCount = static_cast<u32>(ViewmodelClip::Count);

// Share of the cast clip at which a channel holds it, and how far (shares) and how fast (seconds there and back) the
// clip swings round that pose, so a running stream shakes the item and stirs what floats on it.
inline constexpr f32 kViewmodelChannelHoldShare = 0.35f;
inline constexpr f32 kViewmodelChannelSwing = 0.05f;
inline constexpr f32 kViewmodelChannelPeriod = 0.45f;
// Seconds over which the pose of an interrupted clip fades out.
inline constexpr f32 kViewmodelFadeSeconds = 0.12f;
// Longest time a finished clip keeps its last frame while a recharge is due.
inline constexpr f32 kViewmodelHoldSeconds = 0.25f;
// A recharge that is already under way (its start event was not seen, or it is the next charge of
// a per-charge item) plays the clip when at least this share of the clip's authored length is left.
inline constexpr f32 kViewmodelRechargeMinShare = 0.4f;

// The clip's name in a model ("idle", "cast_alt" ...).
const char* viewmodel_clip_name(ViewmodelClip clip);

// The clips of one model: for each role the clip's index in the model (-1: the model has no such
// clip) and its length in seconds.
struct ViewmodelClips {
    i32 index[kViewmodelClipCount] = {-1, -1, -1, -1, -1, -1};
    f32 seconds[kViewmodelClipCount] = {};

    bool has(ViewmodelClip clip) const { return index[static_cast<u32>(clip)] >= 0; }
};

struct ViewmodelAnim {
    ViewmodelClip clip = ViewmodelClip::Idle;
    bool started = false;  // false until a clip has started (a model just selected)
    f32 time = 0.0f;       // seconds into the clip, in the clip's own time
    f32 rate = 1.0f;       // clip seconds per second (not 1 for a stretched recharge)
    f32 fade = 0.0f;       // seconds of cross-fade left
    u32 fades = 0;         // counts the cross-fades begun: the view captures its offset when it changes
    f32 held = 0.0f;       // seconds a channel has held the cast pose
};

// Starts `clip` from its beginning; cast_alt falls back to cast. A clip that follows another begins a cross-fade.
// `real_seconds` > 0 stretches the clip to last that long.
bool viewmodel_anim_play(ViewmodelAnim& anim, const ViewmodelClips& clips, ViewmodelClip clip, f32 real_seconds = 0.0f);

struct ViewmodelFrame {
    f32 dt = 0.0f;                // seconds since the last frame
    f32 recharge_seconds = 0.0f;  // until the held item's running recharge completes (0: none)
    bool recharge_due = false;    // the held item is empty and has a reserve: its recharge starts soon
    bool inspect = false;         // the inspect key went down this frame
    bool channeling = false;      // a channel of the held item is running: stay in the cast pose
};

// One frame: moves the clip on, goes back to idle when it has ended (after the hold while a recharge is due), and from
// idle starts the recharge clip of a recharge under way or the inspect clip.
void viewmodel_anim_advance(ViewmodelAnim& anim, const ViewmodelClips& clips, const ViewmodelFrame& frame);

// The playing clip's index in the model (-1: the model has not even an idle clip).
i32 viewmodel_anim_clip_index(const ViewmodelAnim& anim, const ViewmodelClips& clips);
// True while the looping clip (idle) plays.
bool viewmodel_anim_loops(const ViewmodelAnim& anim);
// Share of the cross-fade offset still applied: 1 when a clip has just interrupted another, 0
// once the fade is over.
f32 viewmodel_anim_fade_weight(const ViewmodelAnim& anim);

}  // namespace game

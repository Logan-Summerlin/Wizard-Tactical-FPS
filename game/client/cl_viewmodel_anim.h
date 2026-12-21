// Which animation clip of the held item's first-person model plays, and how
// far into it the model is (PROJECT_PLAN 6.9; the clips an item model has are
// described in tools/content_gen/assets/viewmodels/README.md).
//
// The view of the game client (cl_view.cpp) owns one ViewmodelAnim. A game
// event starts a clip with viewmodel_anim_play; viewmodel_anim_advance moves
// the time once per frame and chooses what follows a clip that has ended.
// Clips are named by role, so nothing here needs a model: the caller looks
// the clip names up once per model and passes them as ViewmodelClips.
//
//   idle      loops whenever nothing else plays
//   draw      the item was selected
//   cast      a primary cast (a new cast starts the clip again)
//   cast_alt  an alt cast; a model without it plays cast
//   recharge  a recharge. It is stretched to the time the recharge really
//             takes and starts again while the item goes on recharging: an
//             item that refills one charge at a time repeats it per charge
//   inspect   the inspect key, from idle only
//
// A channel (a held stream or beam, arsenal-v2 2.1) plays one cast clip at its start and holds it
// at kViewmodelChannelHoldShare of its length while the channel lasts (ViewmodelFrame::channeling),
// so the hand stays raised instead of starting the clip at every tick; it runs on to idle when the
// channel ends.
//
// Every clip except idle ends on idle's first frame (the content tools check
// it), so the change to idle at the end of a clip needs no blending. A clip
// that ends while the item is empty and about to recharge keeps its last
// frame for a moment (kViewmodelHoldSeconds): an item that shows its last
// charge leaving (the Hand Crossbow's bolt) must not show it again in the
// frames before the server's recharge event arrives.
//
// Cross-fade: a clip that interrupts another starts from the pose on the
// screen. viewmodel_anim_fade_weight says how much of the difference between
// that pose and the new clip's first frame is still applied (1 -> 0); the
// view adds it as an offset. A clip that starts where the model already is,
// such as a cast out of idle, therefore plays exactly as authored.
//
//   ViewmodelAnim anim;                                  // a new model: start from scratch
//   viewmodel_anim_play(anim, clips, ViewmodelClip::Draw);
//   ...
//   viewmodel_anim_advance(anim, clips, {dt, recharge_seconds_left, inspect_pressed});
//   sample_anim(model, viewmodel_anim_clip_index(anim, clips), anim.time, viewmodel_anim_loops(anim), pose);
#pragma once

#include "engine/core/types.h"

namespace game {

using grim::f32;
using grim::i32;
using grim::u32;
using grim::u8;

enum class ViewmodelClip : u8 { Idle = 0, Draw, Cast, CastAlt, Recharge, Inspect, Count };
inline constexpr u32 kViewmodelClipCount = static_cast<u32>(ViewmodelClip::Count);

// Share of the cast clip at which a channel holds it.
inline constexpr f32 kViewmodelChannelHoldShare = 0.35f;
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
};

// Starts `clip` from its beginning; cast_alt falls back to cast. A clip that follows another
// begins a cross-fade. `real_seconds` > 0 stretches the clip to last that long. Returns false,
// changing nothing, when the model has no such clip.
bool viewmodel_anim_play(ViewmodelAnim& anim, const ViewmodelClips& clips, ViewmodelClip clip, f32 real_seconds = 0.0f);

struct ViewmodelFrame {
    f32 dt = 0.0f;                // seconds since the last frame
    f32 recharge_seconds = 0.0f;  // until the held item's running recharge completes (0: none)
    bool recharge_due = false;    // the held item is empty and has a reserve: its recharge starts soon
    bool inspect = false;         // the inspect key went down this frame
    bool channeling = false;      // a channel of the held item is running: hold the cast pose
};

// One frame: moves the clip on, goes back to idle when it has ended (after the hold while a
// recharge is due), and from idle starts the recharge clip of a recharge under way or the
// inspect clip.
void viewmodel_anim_advance(ViewmodelAnim& anim, const ViewmodelClips& clips, const ViewmodelFrame& frame);

// The playing clip's index in the model (-1: the model has not even an idle clip).
i32 viewmodel_anim_clip_index(const ViewmodelAnim& anim, const ViewmodelClips& clips);
// True while the looping clip (idle) plays.
bool viewmodel_anim_loops(const ViewmodelAnim& anim);
// Share of the cross-fade offset still applied: 1 when a clip has just interrupted another, 0
// once the fade is over.
f32 viewmodel_anim_fade_weight(const ViewmodelAnim& anim);

}  // namespace game

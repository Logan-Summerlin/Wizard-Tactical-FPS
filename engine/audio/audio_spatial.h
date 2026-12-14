// Audio spatialisation math shared by the mixer (audio thread) and the main
// thread (voice stealing estimates). Header-only, allocation-free, no state.
// Full guide: docs/design/audio.md section 5.
//
// Engine space: 1 unit = 1 inch, +X forward, +Y left, +Z up. The listener
// basis comes from angle_vectors(): `right` points to the listener's right.
//
// Model (per positional voice, evaluated once per 64-frame mix block):
//   distance gain   g(d) = (1 - x^2)^2 / (1 + k x),  x = (d - min) / (radius - min)
//                   1 inside the class's near distance, exactly 0 at and beyond
//                   the audible radius, monotonically decreasing, zero slope at
//                   the radius (no audible "edge"). k shapes the curve per class.
//   panning         equal-power stereo law from the listener-relative direction
//                   (L = cos t, R = sin t, t = (pan + 1) pi / 4), collapsed
//                   toward the centre inside kNearFieldDistance so a source
//                   passing through the head does not snap from ear to ear.
//   front/back cue  behind = max(0, -dot(dir, forward)) drives a one-pole
//                   low-pass toward kRearCutoffHz (cheap head shadow).
//   occlusion       0..1 from the game's trace callback: gain lerps to -6 dB
//                   and a two-pole low-pass closes toward kOcclusionCutoffHz.
#pragma once

#include <cmath>

#include "engine/core/math_vec.h"
#include "engine/core/types.h"

namespace grim {

// Sound classes from sounds.gdf. The order of the enumerators is part of the
// steal ranking (see sound_class_rank).
enum class SoundClass : u8 {
    World,      // doors, platforms, ambient loops ("ambient" is accepted as an alias)
    Footstep,   // footsteps, jumps, landings
    Spell,      // casts, impacts, projectiles
    Voice,      // grunts, radio lines
    Ui,         // hit markers, kill confirmations, menu clicks (usually 2D)
    Objective,  // plant chant, Rift pulse, Seal chant: never stolen
    Count
};

// "world", "footstep", ... (lower case).
const char* sound_class_name(SoundClass cls);

inline constexpr i32 kSoundPriorityMin = 0;
inline constexpr i32 kSoundPriorityMax = 10;
inline constexpr i32 kSoundPriorityDefault = 5;
// Audible radius used when neither a definition nor PlayParams give one.
inline constexpr f32 kDefaultAudibleRadius = 1000.0f;
// Inside this distance the stereo image collapses toward the centre.
inline constexpr f32 kNearFieldDistance = 48.0f;
// Equal-power pan gain of a centred mono source (-3 dB per channel). 2D mono
// voices use it as well, so a sound is equally loud as UI and in front of you.
inline constexpr f32 kCenterGain = 0.70710678f;
// Full occlusion: -6.02 dB and a 1.5 kHz two-pole low-pass.
inline constexpr f32 kOcclusionGain = 0.5f;
inline constexpr f32 kOcclusionCutoffHz = 1500.0f;
// Source directly behind the listener: one-pole low-pass at this cutoff.
inline constexpr f32 kRearCutoffHz = 4000.0f;

// Per-class distance curve: full volume inside `min_distance`, then
// (1 - x^2)^2 / (1 + curve * x) down to zero at the audible radius.
struct SoundRolloff {
    f32 min_distance;
    f32 curve;
};

inline constexpr SoundRolloff kSoundRolloff[static_cast<usize>(SoundClass::Count)] = {
    {64.0f, 2.0f},   // World: falls off quickly, background information
    {64.0f, 2.0f},   // Footstep: loud nearby, readable tail to 1100 u
    {128.0f, 1.0f},  // Spell: casts carry 2000-3000 u
    {64.0f, 1.5f},   // Voice
    {64.0f, 1.0f},   // Ui (only when played positionally)
    {256.0f, 0.5f},  // Objective: audible map-wide at importance level
};

inline const SoundRolloff& sound_rolloff(SoundClass cls) {
    const usize i = static_cast<usize>(cls);
    return kSoundRolloff[i < static_cast<usize>(SoundClass::Count) ? i : 0];
}

// Steal ranking: objective > ui > voice > spell = footstep > world.
inline i32 sound_class_rank(SoundClass cls) {
    switch (cls) {
        case SoundClass::World: return 0;
        case SoundClass::Footstep: return 1;
        case SoundClass::Spell: return 1;
        case SoundClass::Voice: return 2;
        case SoundClass::Ui: return 3;
        case SoundClass::Objective: return 4;
        default: return 0;
    }
}

// Combined steal key: the class rank dominates, the 0..10 priority orders
// voices inside a rank. Lower keys are stolen first.
inline i32 sound_steal_key(SoundClass cls, i32 priority) {
    const i32 p = priority < kSoundPriorityMin ? kSoundPriorityMin
                                               : (priority > kSoundPriorityMax ? kSoundPriorityMax : priority);
    return sound_class_rank(cls) * 16 + p;
}

// Distance attenuation in [0, 1]. radius <= 0 means "not attenuated" (2D).
inline f32 sound_distance_gain(f32 distance, f32 radius, SoundClass cls) {
    if (!(radius > 0.0f)) return 1.0f;
    if (!(distance < radius)) return 0.0f;  // also catches NaN distances
    const SoundRolloff& r = sound_rolloff(cls);
    // (not named "near": windows.h defines near/far as macros)
    const f32 full_dist = r.min_distance < radius * 0.5f ? r.min_distance : radius * 0.5f;
    if (distance <= full_dist) return 1.0f;
    const f32 x = (distance - full_dist) / (radius - full_dist);
    const f32 a = 1.0f - x * x;
    return (a * a) / (1.0f + r.curve * x);
}

// Gain factor of an occlusion amount (0 = clear, 1 = fully occluded).
inline f32 sound_occlusion_gain(f32 occlusion) { return 1.0f + (kOcclusionGain - 1.0f) * occlusion; }

// Coefficient a of the one-pole low-pass y += a * (x - y) for a cutoff.
// a = 1 is a pass-through.
inline f32 one_pole_coefficient(f32 cutoff_hz, f32 sample_rate) {
    if (!(sample_rate > 0.0f) || !(cutoff_hz > 0.0f)) return 1.0f;
    const f32 a = 1.0f - std::exp(-6.28318530718f * cutoff_hz / sample_rate);
    return a > 1.0f ? 1.0f : a;
}

// Listener frame (main thread fills it once per frame; see audio_update).
struct AudioListener {
    Vec3 position;
    Vec3 forward{1.0f, 0.0f, 0.0f};
    Vec3 right{0.0f, -1.0f, 0.0f};
    Vec3 up{0.0f, 0.0f, 1.0f};
    Vec3 velocity;  // reserved: Doppler is not implemented in v1
};

// Result of spatialising one source for one listener.
struct SpatialResult {
    f32 distance_gain = 1.0f;  // sound_distance_gain
    f32 pan_left = kCenterGain;
    f32 pan_right = kCenterGain;
    f32 behind = 0.0f;  // 0 in front/side, 1 directly behind
    f32 distance = 0.0f;
};

// Spatialises a source for a listener whose basis vectors are unit length.
inline SpatialResult sound_spatialize(const AudioListener& listener, Vec3 source, f32 radius, SoundClass cls) {
    SpatialResult r;
    const Vec3 delta = source - listener.position;
    const f32 dist = length(delta);
    r.distance = dist;
    r.distance_gain = sound_distance_gain(dist, radius, cls);
    if (!(dist > 1e-3f)) return r;  // at the listener: centred, in front
    const Vec3 dir = delta * (1.0f / dist);
    f32 pan = dot(dir, listener.right);
    f32 front = dot(dir, listener.forward);
    if (!(pan == pan)) pan = 0.0f;  // NaN guard for degenerate bases
    if (!(front == front)) front = 1.0f;
    pan = pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan);
    if (dist < kNearFieldDistance) pan *= dist / kNearFieldDistance;
    const f32 theta = (pan + 1.0f) * 0.785398163397f;  // [0, pi/2]
    r.pan_left = std::cos(theta);
    r.pan_right = std::sin(theta);
    f32 behind = -front;
    if (dist < kNearFieldDistance) behind *= dist / kNearFieldDistance;
    r.behind = behind > 0.0f ? (behind < 1.0f ? behind : 1.0f) : 0.0f;
    return r;
}

}  // namespace grim

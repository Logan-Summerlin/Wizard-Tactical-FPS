// Beams (PROJECT_PLAN 6.7, rendering-look 2.6): segmented, camera-facing
// ribbons between two points with per-segment noise displacement that is
// re-randomised at a fixed rate (20 Hz by default), optional forks, texture
// scrolling and a minimum on-screen width (long-range readability).
//
// Beams are submitted every frame they are visible (the effect system does
// it for `beam` components):
//
//   BeamDesc b; b.start = staff_tip; b.end = hit; b.sprite = sprite_find("beam_lightning");
//   b.segments = 12; b.noise = 6; b.width = 10; b.seed = shot_id; b.time = age;
//   beam_add(b);
//
// Geometry: points p_0 = start .. p_n = end (n = segments); interior points
// are displaced perpendicular to the beam by up to `noise` units in each of
// two perpendicular axes, scaled by an envelope that keeps the endpoints
// exact (4 t (1 - t), clamped to 1 beyond the middle half). The random
// numbers come from a PCG stream seeded with (seed, floor(time * noise_rate)),
// so the shape holds for one window (50 ms at 20 Hz) and changes at the next.
// Forks start at a random interior point and run `branch_length` of the
// remaining length in a direction bent away from the beam.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/sprite.h"

namespace grim {

inline constexpr u32 kMaxBeamSegments = 64;
inline constexpr u32 kMaxBeamBranches = 4;
inline constexpr u32 kMaxBeamsPerFrame = 128;

enum BeamFlags : u32 {
    BEAM_NONE = 0,
    BEAM_VIEWMODEL = 1u << 0,  // first-person layer (viewmodel projection)
    BEAM_ALPHA = 1u << 1,      // alpha blended (default additive)
};

struct BeamDesc {
    Vec3 start;
    Vec3 end;
    SpriteId sprite = kSpriteNone;   // texture along +u (tiles); kSpriteNone = beam_lightning
    f32 width = 8.0f;                // world units
    Vec4 color = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
    u32 segments = 12;
    f32 noise = 6.0f;                // max displacement per axis, world units
    f32 noise_rate = 20.0f;          // re-randomisations per second (0 = never)
    f32 scroll = 0.0f;               // texture repeats per second along the beam
    f32 tile_length = 128.0f;        // world units per texture repeat
    u32 branches = 0;                // forks (<= kMaxBeamBranches)
    f32 branch_length = 0.4f;        // fraction of the remaining beam length
    f32 branch_width = 0.5f;         // fraction of `width`
    f32 min_pixels = 2.0f;           // minimum projected width (pixels at 720p)
    u32 seed = 0;
    f32 time = 0.0f;                 // seconds since the beam started (noise window, scroll)
    u32 flags = BEAM_NONE;
};

// Queues one beam for this frame. Returns false when invalid or full.
bool beam_add(const BeamDesc& desc);

// ---------------------------------------------------------------------------
// Pure helpers (tested)
// ---------------------------------------------------------------------------

// Noise window seed: changes when floor(time * rate) changes.
u32 beam_noise_seed(u32 seed, f32 time, f32 rate);
// Writes segments + 1 points (clamped to [1, kMaxBeamSegments] segments and
// `max_out`) from start to end with displacement as described above using
// `window_seed`. Returns the number of points written.
u32 beam_generate_points(Vec3 start, Vec3 end, u32 segments, f32 noise, u32 window_seed, Vec3* out, u32 max_out);

}  // namespace grim

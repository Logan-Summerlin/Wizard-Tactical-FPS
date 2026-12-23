// Glow sprites and flares: additive halos drawn after every other effect without depth testing, faded by occlusion.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/sprite.h"

namespace grim {

inline constexpr u32 kMaxGlowsPerFrame = 512;
inline constexpr u32 kMaxGlowCacheEntries = 1024;
inline constexpr u32 kMaxGlowTracesPerFrame = 128;
inline constexpr f32 kGlowFadeSeconds = 0.1f;

enum GlowFlags : u32 {
    GLOW_NONE = 0,
    GLOW_NO_OCCLUSION = 1u << 0,  // never faded by occlusion
    GLOW_VIEWMODEL = 1u << 1,     // first-person layer (viewmodel projection, never occluded)
};

struct GlowDesc {
    u32 id = 0;  // occlusion cache key (glow_make_id); 0 = no smoothing
    Vec3 origin;
    SpriteId sprite = kSpriteNone;              // kSpriteNone = glow_soft
    Vec4 color = Vec4(1.0f, 1.0f, 1.0f, 1.0f);  // rgb, a = brightness
    f32 size = 32.0f;                           // world units (full width)
    f32 min_pixels = 2.0f;                      // pixels at 720p
    f32 screen_size = 0.0f;                     // > 0: constant pixels at 720p (flares)
    f32 fade_distance = 0.0f;                   // > 0: fully faded at this distance (env_glow)
    f32 rotation = 0.0f;                        // degrees
    u32 flags = GLOW_NONE;
};

bool glow_add(const GlowDesc& desc);
// Stable non-zero id from two keys (entity index, slot).
u32 glow_make_id(u32 a, u32 b);

// Pure helpers (tested): projected full width in pixels of a glow of world width `size` at view depth `depth` after the
// min-pixel clamp, for a viewport of `viewport_height` pixels and vertical half-FOV tangent.
f32 glow_pixel_size(f32 size, f32 depth, f32 tan_half_fovy, i32 viewport_height, f32 min_pixels_720);
// Moves `current` toward `target` (0/1) at 1 / kGlowFadeSeconds per second.
f32 glow_fade_step(f32 current, f32 target, f32 dt);

}  // namespace grim

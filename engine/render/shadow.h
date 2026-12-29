// Character shadows: blob shadow decals (Classic/Low) and planar projected shadows (Medium/High), selected by r_shadows
// / render_scene_shadow_mode(). No shadow maps (6.2 feature ceiling). Every model instance submitted with
// render_add_model that is not a prop, not the viewmodel and not flagged MODEL_NO_SHADOW casts one.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

inline constexpr f32 kShadowMaxHeight = 256.0f;
inline constexpr f32 kShadowAlpha = 0.5f;
inline constexpr u32 kMaxShadowsPerFrame = 128;

// Blob alpha at `height` units above the ground (pure, tested).
f32 shadow_blob_alpha(f32 height);
// Projection direction for planar shadows: the light direction (toward the light) bent so that it is at least 30
// degrees above the plane with normal `n` (pure, tested). Returns a unit vector with dot(result, n) >= 0.5.
Vec3 shadow_planar_direction(Vec3 light_dir, Vec3 n);
// `l`, a result of shadow_planar_direction, raised so far that something `height` over the plane throws its shadow no
// further than `reach` along it (pure, tested).
Vec3 shadow_shorten(Vec3 l, Vec3 n, f32 height, f32 reach);

}  // namespace grim

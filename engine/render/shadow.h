// Character shadows (PROJECT_PLAN 6.6): blob shadow decals (Classic/Low)
// and planar projected shadows (Medium/High), selected by r_shadows /
// render_scene_shadow_mode(). No shadow maps (6.2 feature ceiling).
//
// Every model instance submitted with render_add_model that is not a prop,
// not the viewmodel and not flagged MODEL_NO_SHADOW casts one. The ground is
// found by a ray straight down (kShadowMaxHeight) from the instance origin
// through the bound CollisionWorld; without a collision world the ground is
// the plane z = origin.z.
//
//   Blob     a soft dark disc (procedural radial texture) on the hit plane,
//            radius from the model's horizontal bounds, alpha fading
//            linearly to 0 at kShadowMaxHeight above the ground; drawn in
//            the Ground layer (stage 650) with polygon offset.
//   Planar   the skinned model flattened onto the hit plane along the light
//            grid's dominant direction (kept at least 30 degrees above the
//            plane), drawn at stage 450 as a flat dark colour with a stencil
//            test (ref 0, EQUAL, INCR) so every pixel is darkened once. The
//            stencil buffer keeps 1 under shadows for the rest of the frame.
//            Classic artefact kept on purpose: the flattened shadow can
//            overhang ledges.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

inline constexpr f32 kShadowMaxHeight = 256.0f;
inline constexpr f32 kShadowAlpha = 0.5f;
inline constexpr u32 kMaxShadowsPerFrame = 128;

// Blob alpha at `height` units above the ground (pure, tested).
f32 shadow_blob_alpha(f32 height);
// Projection direction for planar shadows: the light direction (toward the
// light) bent so that it is at least 30 degrees above the plane with normal
// `n` (pure, tested). Returns a unit vector with dot(result, n) >= 0.5.
Vec3 shadow_planar_direction(Vec3 light_dir, Vec3 n);

}  // namespace grim

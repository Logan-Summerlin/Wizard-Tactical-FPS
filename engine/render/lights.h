// Scene lights shared by every 3D renderer module: per-frame dynamic point
// lights (PROJECT_PLAN 6.4 "Dynamic lights") and animated light styles
// (6.4 "Light styles", content/defs/lightstyles.gdf).
//
// Producers (game client effects, spells, muzzle flashes) add dynamic lights
// every frame; consumers (world, brush entities, models, viewmodel) read the
// frame's list and pick the lights that touch what they draw. The world
// renderer assigns them to BSP leafs; model renderers pick the N strongest
// by bounds overlap. Both use the same attenuation so a fireball lights the
// wall and the character beside it alike:
//
//     att = max(0, 1 - dist / radius)^2,   light += color * att * N.L
//
// Light styles scale lightmap layers (world, brush entities) and, for
// style 0 only, nothing else: the light grid stores style-0 light.
//
// Main-thread only.
#pragma once

#include <string_view>

#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

// ---------------------------------------------------------------------------
// Dynamic lights
// ---------------------------------------------------------------------------

inline constexpr u32 kMaxDynamicLights = 32;  // PROJECT_PLAN 5.6 fixed pool

enum DynamicLightFlags : u32 {
    kDLightNone = 0,
    kDLightNoWorld = 1u << 0,    // skip world and brush-entity surfaces
    kDLightNoModels = 1u << 1,   // skip models (e.g. the caster's own viewmodel flash)
    kDLightViewmodel = 1u << 2,  // also light the first-person viewmodel
};

struct DynamicLight {
    Vec3 origin;
    f32 radius = 0.0f;          // world units; contribution reaches 0 at `radius`
    Vec3 color = Vec3(1.0f, 1.0f, 1.0f);  // linear; 1.0 adds the light of a
                                          // nominal (kLuxelOne) lightmap luxel
    u32 flags = kDLightNone;
    i32 key = 0;                // optional owner key (entity index); 0 = none
};

// The list is cleared by render_begin_frame(); add lights between
// render_begin_frame() and render_end_frame(). Returns false when the frame
// already holds kMaxDynamicLights (the new light is dropped; the r_speeds
// overlay counts drops). Lights with radius <= 0 or zero colour are ignored
// (returns true).
bool render_add_dlight(const DynamicLight& light);
u32 render_dlight_count();
const DynamicLight* render_dlights();  // render_dlight_count() entries
u32 render_dlights_dropped();          // drops this frame

// Attenuation helper shared by CPU-side consumers (light picking, tests).
inline f32 dlight_attenuation(const DynamicLight& l, Vec3 p) {
    const f32 d = length(p - l.origin);
    if (d >= l.radius) return 0.0f;
    const f32 t = 1.0f - d / l.radius;
    return t * t;
}

// ---------------------------------------------------------------------------
// Light styles
// ---------------------------------------------------------------------------
//
// A pattern is a string of letters 'a'..'z' played at rate_hz (10) and
// looped; brightness = (letter - 'a') / 12, so 'm' = 1.0 and 'z' = 25/12.
// An empty pattern means 1.0. Styles 32..63 are switchable lights (the game
// sets their pattern to "m" or "a", or anything else).

inline constexpr u32 kMaxLightStyles = 64;
inline constexpr u32 kMaxLightStyleLength = 64;
inline constexpr u32 kLightStyleNone = 255;  // gbsp face styles[] terminator

// Loads every `lightstyle N { pattern "..." }` and `lightstyle_settings`
// (rate_hz) statement from a GDF file through the VFS. Styles not defined
// keep their current pattern. Called by the world renderer at map load; safe
// to call more than once.
Status render_lightstyles_load(std::string_view gdf_path = "defs/lightstyles.gdf");
// Resets every style to "m" (1.0) and the rate to 10 Hz.
void render_lightstyles_reset();
// Sets one style's pattern (truncated to kMaxLightStyleLength letters;
// characters outside 'a'..'z' read as 'm'). Ignored for style >= kMaxLightStyles.
void render_set_lightstyle(u32 style, std::string_view pattern);
std::string_view render_lightstyle_pattern(u32 style);

// The clock light styles are evaluated at. The game sets it from server time
// every frame so every client flickers in step; when never set, the render
// frame time is used.
void render_set_lightstyle_time(f64 seconds);
f64 render_lightstyle_time();
// Brightness of `style` at the current light style time (1.0 for unknown
// styles). render_lightstyle_frame() increments whenever any style's value
// may have changed (the 10 Hz step), so consumers recomposite only then.
f32 render_lightstyle_value(u32 style);
u64 render_lightstyle_frame();

// Internal: called by render_begin_frame.
void lights_begin_frame(f64 frame_time);

}  // namespace grim

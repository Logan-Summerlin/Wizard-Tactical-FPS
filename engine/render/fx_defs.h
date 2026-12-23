// Effect definitions: the data model of content/defs/fx.gdf (see
// docs/design/render-models-fx.md for the file format reference).
//
// An effect is a named list of components with timing; fx.cpp instantiates
// them (fx.h). Definitions are parsed once at load (render_scene_init calls
// fx_defs_load) after the sprite definitions, because components reference
// sprites by name.
#pragma once

#include <string_view>

#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/render/sprite.h"

namespace grim {

using FxId = u16;
inline constexpr FxId kFxNone = 0xFFFF;
inline constexpr u32 kMaxFxDefs = 256;
inline constexpr u32 kMaxFxComponents = 2048;  // over all effects
inline constexpr u32 kMaxFxComponentsPerEffect = 16;

enum class FxComponentType : u8 { Sprite, Glow, Particles, Beam, Trail, Decal, DLight, Shake, Sound, Count };

// Where particles start: the origin, in a sphere, a box, a disc (cone) or on a circle (ring) of
// `radius` about the axis (the edge of an area: a field's border, a blast's reach).
enum class FxShape : u8 { Point, Sphere, Box, Cone, Ring };
// Base direction of particle velocities and offsets.
enum class FxAxis : u8 {
    Normal,     // the spawn normal (impacts)
    Direction,  // the spawn direction (projectile travel / aim)
    Back,       // -direction (trails, exhaust)
    Up,         // +Z
    Random,     // uniform random directions
    Outward,    // from the component origin to the particle's start point (a ring or sphere spreading)
};
enum class FxBlendOverride : u8 { Sprite, Additive, Alpha };

struct FxComponentDef {
    FxComponentType type = FxComponentType::Sprite;
    // Timing (seconds). duration 0 means "automatic": flipbook length for
    // non-looping sprites, one-shot for decals/sounds/shakes/bursts, and
    // "until the effect is stopped" for looping sprites, glows, emitting
    // particles (rate > 0), beams, trails and dlights.
    f32 delay = 0.0f;
    f32 duration = 0.0f;
    f32 fade_out = 0.0f;  // seconds of fade after duration / fx_stop
    // Placement
    Vec3 offset;                  // world axes
    f32 normal_offset = 0.0f;     // along the spawn normal
    f32 direction_offset = 0.0f;  // along the spawn direction
    // Appearance
    SpriteId sprite = kSpriteNone;
    Vec3 color = Vec3(1.0f, 1.0f, 1.0f);
    Vec3 color_end = Vec3(-1.0f, -1.0f, -1.0f);  // < 0 = same as color
    f32 alpha = 1.0f;
    f32 alpha_end = -1.0f;         // < 0 = same as alpha
    bool tint = true;              // multiply by FxSpawnParams::tint
    bool scale_with_spawn = true;  // multiply sizes by FxSpawnParams::scale
    FxBlendOverride blend = FxBlendOverride::Sprite;
    // sprite
    f32 scale = 1.0f;
    f32 scale_end = -1.0f;  // < 0 = same as scale
    f32 rotation = 0.0f;    // degrees
    bool random_rotation = false;
    f32 min_pixels = 0.0f;  // sprite / glow / beam / trail minimum projected size (720p)
    bool axial = false;     // sprite: axial along the spawn direction
    // glow
    f32 size = 32.0f;
    f32 screen_size = 0.0f;
    f32 fade_distance = 0.0f;
    bool occlusion = true;
    f32 pulse_hz = 0.0f;      // glow/sprite/dlight brightness pulse (0 = none)
    f32 pulse_amount = 0.0f;  // 0..1
    // particles
    u16 count = 0;    // burst at start
    f32 rate = 0.0f;  // per second while active
    FxShape shape = FxShape::Point;
    f32 radius = 0.0f;       // sphere / cone base / ring radius
    Vec3 extents;            // box half extents
    f32 cone_angle = 30.0f;  // degrees (half angle)
    FxAxis axis = FxAxis::Normal;
    f32 speed_min = 0.0f;
    f32 speed_max = 0.0f;
    f32 life_min = 0.5f;
    f32 life_max = 1.0f;
    f32 size_start = 4.0f;
    f32 size_end = -1.0f;  // < 0 = size_start
    f32 gravity = 0.0f;
    f32 drag = 0.0f;
    f32 spin_min = 0.0f;  // degrees/s
    f32 spin_max = 0.0f;
    bool random_frame = false;
    bool animate = false;
    bool pixel = false;  // Quake II pixel particles
    f32 pixel_min = 1.0f;
    f32 pixel_max = 3.0f;
    f32 inherit_velocity = 0.0f;  // fraction of FxSpawnParams::velocity
    bool along_path = false;      // spread rate emission along the moved path (trails)
    bool gameplay = false;        // set from the effect: never reduced by density
    bool cosmetic = false;        // opt out of the effect's gameplay flag (extra sparks)
    // beam
    f32 width = 8.0f;
    u16 segments = 12;
    f32 noise = 6.0f;
    f32 noise_rate = 20.0f;
    f32 scroll = 0.0f;
    f32 tile_length = 128.0f;
    u8 branches = 0;
    f32 branch_length = 0.4f;
    // trail
    f32 width_end = 0.0f;
    f32 life = 0.4f;  // trail point life
    f32 min_distance = 12.0f;
    u16 max_points = 32;
    // decal
    f32 depth = 0.0f;
    f32 lifetime = -1.0f;  // < 0 = preset
    // dlight
    f32 light_radius = 0.0f;
    f32 light_radius_end = -1.0f;  // < 0 = same
    f32 intensity = 1.0f;
    u32 dlight_flags = 0;  // DynamicLightFlags
    f32 flicker = 0.0f;    // 0..1 random brightness flicker
    // shake
    f32 amplitude = 0.0f;
    f32 frequency = 20.0f;
    // sound hint
    char sound[64] = {};
};

struct FxDef {
    char name[32] = {};
    u16 first_component = 0;
    u16 component_count = 0;
    bool gameplay = false;     // PROJECT_PLAN 6.11: never reduced by presets
    bool placeholder = false;  // informational
    bool persistent = false;   // has components that live until fx_stop
    f32 duration = 0.0f;       // automatic length of one-shot parts
    f32 max_lifetime = 30.0f;  // safety cap for persistent effects never stopped
};

// Parses fx.gdf text into the global table (replacing it). Sprite names are
// resolved with sprite_find, so the sprite table must be loaded first.
// Unknown keys / components and unknown sprites are warnings (counted in
// `warnings`); a GDF syntax error is an error. Main thread, load time.
Status fx_defs_parse(std::string_view text, const char* source_name, u32* warnings = nullptr);
Status fx_defs_load(std::string_view path = "defs/fx.gdf");
void fx_defs_clear();

u32 fx_def_count();
FxId fx_find(std::string_view name);
const FxDef* fx_def(FxId id);
const FxComponentDef* fx_component(u32 index);  // FxDef::first_component + i
const char* fx_component_type_name(FxComponentType type);

}  // namespace grim

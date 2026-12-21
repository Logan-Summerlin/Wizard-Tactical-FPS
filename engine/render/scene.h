// Scene binding and shared settings of the model and effects renderers
// (PROJECT_PLAN 6.6, 6.7, 6.10): the map the models and effects live in, the
// preset-dependent quality settings, and the init/shutdown of every module
// in this family (models, sprites, particles, beams, trails, decals, glows,
// shadows, effect system).
//
//   render_init(...);                       // render core
//   render_scene_init();                    // pipelines, pools, sprite + fx definitions
//   ... map load:
//   render_scene_set_map(&bsp_map, &collision_world);   // light grid, decal faces, traces
//   ... per frame (between render_begin_frame and render_end_frame):
//   render_set_view(view);
//   fx_update(dt, view);                    // effects, particles, dlights of this frame
//   render_add_model(...); sprite_add(...); glow_add(...); ...
//   ... map change:
//   render_scene_set_map(nullptr, nullptr); // before the BspMap / CollisionWorld die
//   render_scene_shutdown();                // before render_shutdown
//
// Everything works without a map (modelview, menus): models are lit by
// kNeutralLightSample, glows are never occluded, decals are not placed and
// blob shadows fall on the plane z = model origin.
//
// Main-thread only.
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/core/cvar.h"
#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

class CollisionWorld;

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

// Creates every pipeline and fixed pool of the model/effects family and loads
// sprites/sprites.gdf and defs/fx.gdf through the VFS (missing definition
// files are logged, not fatal). Call once after render_init(). Returns false
// when a GPU object cannot be created.
bool render_scene_init();
void render_scene_shutdown();

// ---------------------------------------------------------------------------
// Map binding
// ---------------------------------------------------------------------------

// Binds the map (light grid, BSP faces for decals) and its collision world
// (glow occlusion, shadow and decal traces). Either may be nullptr; pass
// nullptr for both before unloading them. Both are borrowed: they must stay
// alive and unmodified (apart from CollisionWorld mover updates) until the
// next call. Changing the map removes every decal.
void render_scene_set_map(const BspMap* map, const CollisionWorld* collision);
const BspMap* render_scene_map();
const CollisionWorld* render_scene_collision();
// Incremented by every render_scene_set_map call.
u32 render_scene_map_generation();

// Light grid sample at `p` (BspMap::sample_light_grid), or
// kNeutralLightSample without a map / light grid.
LightSample render_scene_light_at(Vec3 p);

struct SceneTrace {
    f32 fraction = 1.0f;
    Vec3 end_pos;
    Vec3 normal;
    bool hit = false;
};
// Ray through the bound collision world (solid brushes of every solid
// model). Without a collision world nothing is hit.
SceneTrace render_scene_trace(Vec3 from, Vec3 to);
// True when nothing solid lies between the two points (always true without
// a collision world).
bool render_scene_visible(Vec3 from, Vec3 to);

// ---------------------------------------------------------------------------
// Quality settings (PROJECT_PLAN 6.10)
// ---------------------------------------------------------------------------
//
// Each setting has its own cvar; the value -1 means "from the preset": the
// preset is read from the cvar `r_preset` (classic | low | medium | high;
// "auto", empty or unknown count as medium) owned by the world renderer's
// preset module. A preset module may also set these cvars directly.

enum class ScenePreset : u8 { Classic, Low, Medium, High };
ScenePreset render_scene_preset();

enum class ModelLighting : u8 {
    PerVertex,         // Classic, Low
    PerPixel,          // Medium
    PerPixelSpecular,  // High: + specular highlight masked by the multipurpose R channel
};
ModelLighting render_scene_model_lighting();  // r_model_lighting -1/0/1/2

enum class ShadowMode : u8 { Off, Blob, Planar };
// r_drawshadows 0 -> Off; else r_shadows (-1 preset, 0 blob, 1 planar; the
// presets module's table uses the same values: 0/0/1/1).
ShadowMode render_scene_shadow_mode();

// Maximum dynamic lights per model: r_dlights_max (world renderer cvar, also
// set by default.cfg) when it exists, else r_model_dlights; -1 = preset
// (2/4/6/8). Clamped to [0, kMaxModelDlights].
u32 render_scene_model_dlights();
inline constexpr u32 kMaxModelDlights = 8;

// Cosmetic particle density: 0.5 Classic/Low, 1.0 Medium/High (r_particle_density).
// Effects flagged `gameplay` in fx.gdf ignore it (PROJECT_PLAN 6.11).
f32 render_scene_particle_density();

// Cosmetic decal lifetime in seconds (r_decal_time): 15/15/30/60 by preset.
f32 render_scene_decal_lifetime();

// Cvars owned by this family (all ARCHIVE unless noted).
extern Cvar r_model_lighting;          // -1 preset, 0 per-vertex, 1 per-pixel, 2 per-pixel + specular
extern Cvar r_shadows;                 // -1 preset, 0 blob (Classic/Low), 1 planar (Medium/High)
extern Cvar r_drawshadows;             // 0 disables character shadows
extern Cvar r_model_dlights;           // -1 preset; used only when r_dlights_max does not exist
extern Cvar r_particle_density;        // -1 preset, else 0..1 (cosmetic effects only)
extern Cvar r_decals;                  // 0/1
extern Cvar r_decal_time;              // -1 preset, else seconds
extern Cvar r_model_lod_scale;         // 1; multiplies every LOD switch height (no preset row: 1 everywhere)
extern Cvar r_model_lod_bias;          // 0; LOD steps after the choice (presets: 1/1/0/0, Low never draws LOD 0)
extern Cvar r_character_light_floor;   // 0.45; least light of MODEL_MIN_LIGHT instances
extern Cvar r_character_rim;           // 1; rim light strength (x ModelInstance::rim_color)
extern Cvar r_character_rim_exponent;  // 2; fresnel exponent of the rim light (shrinks beyond 400 units)
extern Cvar r_drawmodels;              // 0 hides models (developer)
extern Cvar r_draweffects;             // 0 hides sprites, particles, beams, trails, glows (developer)
extern Cvar viewmodel_fov;             // 68, horizontal FOV of the first-person viewmodel

// ---------------------------------------------------------------------------
// Statistics (r_speeds 1 draws them in a small box under the core overlay)
// ---------------------------------------------------------------------------

struct SceneStats {
    u32 models = 0;       // model instances drawn (all stages)
    u32 model_draws = 0;  // draw calls issued by the model stages
    u32 model_tris = 0;
    u32 props = 0;            // instanced prop instances drawn
    u32 culled = 0;           // model instances rejected by frustum culling
    u32 sprites = 0;          // sprite quads (flipbooks, sprite particles excluded)
    u32 particles = 0;        // live particles drawn
    u32 particles_alive = 0;  // live particles in the pool
    u32 beams = 0;
    u32 trails = 0;
    u32 decals = 0;  // live decals
    u32 glows = 0;
    u32 effects = 0;  // live effect instances
    u32 shadows = 0;  // blob + planar shadows drawn
    u32 quads = 0;    // quads streamed by the effects batcher
    u32 batches = 0;  // effects batcher draws
    u32 dlights = 0;  // dynamic lights added by effects this frame
};
// Counters of the last completed frame.
const SceneStats& render_scene_stats();

namespace scene_detail {
// Counters of the frame being built (modules add to these).
SceneStats& stats();
// Latches stats() into render_scene_stats() when a new render frame starts;
// called by every module entry point that records per-frame data.
void touch_frame();
}  // namespace scene_detail

}  // namespace grim

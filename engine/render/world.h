// World renderer v1 (PROJECT_PLAN 6.3 steps 1-3, 6, 8; 6.4; 6.8; 6.12):
// the BSP world and its brush entities, lightmapped (RGBM pages with
// animated light styles), with detail textures, per-batch dynamic lights,
// fog, the cube-map sky and translucent warped liquids.
//
//   world_init();                          // once, after render_init()
//   ...
//   BspMap map;  map.load(bytes);          // the game / viewer owns the map
//   world_load(map);                       // keeps &map until world_unload()
//   per frame (between render_begin_frame and render_end_frame):
//     render_set_view(view);               // the stages read frame.view
//     world_set_model_transform(...);      // movers, when they move
//     render_add_dlight(...);              // lights.h
//   world_unload();                        // before the BspMap dies
//   world_shutdown();                      // before render_shutdown()
//
// Stages (render.h orders; names are the r_speeds 2 / gfxinfo labels):
//   world.lightstyles  PrePass kRenderStageUploads      dynamic lightmap recomposite + upload (10 Hz)
//   world.visibility   PrePass kRenderStageUploads + 1  PVS, frustum, dlight assignment, batches,
//                                                       one index StreamBuffer upload
//   world.opaque       Main    kRenderStageWorldOpaque  opaque batches by (material, lightmap page)
//   world.brush        Main    kRenderStageBrushEntities brush entities (opaque + alpha-tested)
//   world.sky          Main    kRenderStageSky          sky faces at the far plane
//   world.alphatest    Main    kRenderStageAlphaTest    '{' world batches
//   world.liquid       Main    kRenderStageTranslucent  liquids, back to front
//   world.speeds       Main    kRenderStageDebugOverlay + 10  world lines of the r_speeds overlay
//
// Nothing is allocated per frame after world_load (fixed arrays sized at
// load, one StreamBuffer for the frame's u32 indices).
// Main thread only. See docs/design/render-world.md.
#pragma once

#include "engine/core/cvar.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

class BspMap;
class EntityList;
struct WorldFog;

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

// Creates the pipelines and registers the stages. Requires render_init().
bool world_init();
void world_shutdown();
bool world_initialized();

// Prepares `map` for rendering: materials and textures, lightmap pages,
// light styles (defs/lightstyles.gdf), sky, fog, the static vertex buffer
// (every face of every model, gbsp::Vertex layout) and the per-frame
// buffers. `map` must stay loaded until world_unload(). Calls world_init()
// if needed. On failure nothing stays loaded.
Status world_load(const BspMap& map);
void world_unload();
bool world_loaded();
const BspMap* world_map();
// Entities of the loaded map (parsed once at load).
const EntityList* world_entities();

// ---------------------------------------------------------------------------
// Brush entities (models >= 1)
// ---------------------------------------------------------------------------

// Translation relative to the compiled position and yaw in degrees (CCW seen
// from above) about gbsp::Model::origin, the same convention as
// CollisionWorld::set_model_transform. Call when the mover moves (every
// frame is fine). Ignored for model 0 or unknown models.
void world_set_model_transform(u32 model, Vec3 offset, f32 yaw_deg);
// Hidden models are neither drawn nor lit. All models start visible, except
// env_fog_volume models (fog only).
void world_set_model_visible(u32 model, bool visible);
bool world_model_visible(u32 model);
// Model -> world matrix (identity for model 0 and unknown models).
Mat4 world_model_matrix(u32 model);

// ---------------------------------------------------------------------------
// Queries (valid after the frame's visibility stage ran; the last frame's
// values between frames)
// ---------------------------------------------------------------------------

// Contents bits (gbsp::Contents) of the leaf at the last rendered eye
// position (kContentsWater etc. for underwater tints; kContentsSolid outside
// the world or without a map).
u32 world_camera_contents();
i32 world_camera_leaf();
// True when the leaf passed the PVS and frustum tests in the last frame.
bool world_leaf_visible(i32 leaf);
// PVS test of a box from the last rendered eye position (true when the PVS
// is not in use: no map vis, camera in solid, r_novis).
bool world_bounds_potentially_visible(const Bounds& bounds);
// Fog settings of the loaded map (linear fog, planes, volumes).
const WorldFog& world_fog();

struct WorldStats {
    i32 camera_leaf = -1;
    i32 camera_cluster = -1;
    u32 camera_contents = 0;
    bool draw_all = false;          // PVS not used this frame
    u32 pvs_leafs = 0;
    u32 visible_leafs = 0;
    u32 surfaces = 0;               // world faces drawn (also in render_stats().surfaces)
    u32 triangles = 0;              // world + brush entity triangles submitted
    u32 batches = 0;                // world draw calls (opaque + alpha + sky + liquid + brush)
    u32 opaque_batches = 0;
    u32 alpha_batches = 0;
    u32 sky_faces = 0;
    u32 liquid_faces = 0;
    u32 brush_models = 0;           // brush entities drawn
    u32 dlights = 0;                // dynamic lights touching drawn world surfaces
    u32 uniform_skips = 0;          // batch uniform uploads saved (identical data)
    u32 index_bytes = 0;            // streamed index data this frame
    f64 vis_ms = 0.0;               // CPU time of world.visibility
    f64 lightstyle_ms = 0.0;        // CPU time of the last light style update
    f64 lightstyle_max_ms = 0.0;    // worst update since load (or the last reset)
    f64 lightstyle_avg_ms = 0.0;
    u32 lightstyle_faces = 0;       // faces recomposited by the last update
};
// Statistics of the last completed frame.
const WorldStats& world_stats();

// ---------------------------------------------------------------------------
// Cvars (render-world.md has the full table)
// ---------------------------------------------------------------------------

extern Cvar r_drawworld;    // 0 hides the world (cheat)
extern Cvar r_novis;        // 1 ignores the PVS (cheat)
extern Cvar r_lockpvs;      // 1 freezes the visible face set (cheat)
extern Cvar r_fullbright;   // 1 ignores lightmaps (cheat)
extern Cvar r_lightmap;     // 1 shows the lighting on white albedo (cheat)
extern Cvar r_dlights;      // 0 disables dynamic lights on the world
extern Cvar r_wateralpha;   // liquid opacity (default 0.6)
extern Cvar r_fog;          // 0 disables fog (cheat)

}  // namespace grim

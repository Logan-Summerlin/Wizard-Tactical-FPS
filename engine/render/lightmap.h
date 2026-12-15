// World lightmap pages on the GPU (PROJECT_PLAN 6.4). Built at world load from
// the .gbsp Lightmaps lump (engine/render/lightmap_build.h for the encoding):
//
//   * static pages (no kPageDynamic flag): composited once at load (their
//     faces only have style-0 layers) into immutable RGBA8 RGBM textures;
//   * dynamic pages (kPageDynamic): a CPU copy is kept; whenever
//     render_lightstyle_frame() changes (the 10 Hz light style step, or a
//     style pattern change) the faces whose style values changed are
//     recomposited (sum of layer * render_lightstyle_value(style)) and the
//     dirty rows of each page are uploaded.
//
// The upload runs in the world's PrePass stage at kRenderStageUploads
// (outside any pass, before the Main stages that sample the pages) through
// this module's own staging buffer and sg_copy_buffer_to_image: the render
// core's texture_update() only accepts updates recorded before
// render_end_frame starts (it flushes its copies before the PrePass stages).
//
// r_lightstyles 0 freezes the dynamic pages at their current state.
// r_lightstyle_budget bounds the luxels recomposited per frame (default
// 16384, about 0.1-0.17 ms of compositing plus the upload on the dev VM): a
// step that changes more is finished over the next frames (ashford_gb's
// 56k dynamic luxels: 4 frames, inside the 100 ms step above ~40 fps).
// Dynamic faces are kept in page order, so each frame's faces share rows,
// and only the dirty rows are uploaded (full-width runs, no repacking).
// Main thread.
#pragma once

#include "engine/core/cvar.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/render/texture.h"

namespace grim {

class BspMap;

struct LightmapStats {
    u32 static_pages = 0;
    u32 dynamic_pages = 0;
    u32 dynamic_faces = 0;        // faces on dynamic pages
    u32 dynamic_luxels = 0;       // their luxels (interior, all layers composited)
    usize gpu_bytes = 0;          // all pages (RGBA8)
    usize cpu_bytes = 0;          // CPU copies of dynamic pages + staging
    // Light style updates: a 10 Hz step that changed style values marks
    // faces; frames that recomposite and upload them are "work frames".
    u64 update_count = 0;         // style steps that changed something
    u64 work_frames = 0;          // frames that recomposited faces
    u32 max_luxels = 0;           // most luxels recomposited in one frame
    u32 last_faces = 0;           // faces recomposited by the last work frame
    usize last_upload_bytes = 0;
    f64 last_update_ms = 0.0;     // CPU time of the last work frame (composite + upload calls)
    f64 last_composite_ms = 0.0;  // ... of which recompositing on the CPU
    u32 last_luxels = 0;          // luxels recomposited by the last update
    f64 max_update_ms = 0.0;      // worst work frame
    f64 total_update_ms = 0.0;    // sum over work frames (average = total / work_frames)
    f64 total_composite_ms = 0.0; // CPU recomposite part of total_update_ms (the rest is the upload)
    u64 total_luxels = 0;         // luxels recomposited over the work frames
    u64 total_upload_bytes = 0;   // bytes uploaded over the work frames
    u32 frame_faces = 0;          // faces recomposited this frame (0 on most frames)
};

// Builds and uploads every page of `map`. Requires render_init.
Status lightmaps_load(const BspMap& map);
void lightmaps_unload();
bool lightmaps_loaded();

u32 lightmap_page_count();
// Texture of a page; invalid for -1 or an index out of range.
TextureHandle lightmap_page_texture(i32 page);
bool lightmap_page_dynamic(i32 page);

// Recomposites and uploads dynamic pages when the light styles changed.
// Called by the world's PrePass stage (outside any pass). `force` rebuilds
// every dynamic face (used after load and for tests).
void lightmaps_update(bool force = false);

const LightmapStats& lightmap_stats();
void lightmap_stats_reset_timing();

extern Cvar r_lightstyles;        // 0 freezes animated light styles (debugging)
extern Cvar r_lightstyle_budget;  // luxels recomposited per frame (default 16384, 0 = unlimited)

}  // namespace grim

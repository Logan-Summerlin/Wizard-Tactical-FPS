// Internal interfaces between the render core files. Not part of the public
// API: backend hooks (render_backend_gl.cpp / render_backend_d3d11.cpp) and
// the init/shutdown/per-frame entry points of the texture, buffer, 2D, font
// and screenshot subsystems that render.cpp drives.
#pragma once

#include <sokol_gfx.h>

#include "engine/core/types.h"
#include "engine/render/render.h"

namespace grim::render_detail {

// ---------------------------------------------------------------------------
// Backend (exactly one of render_backend_gl.cpp / render_backend_d3d11.cpp)
// ---------------------------------------------------------------------------

struct BackendInfo {
    char name[16] = {};          // "GL" / "D3D11"
    char renderer[128] = {};
    char vendor[128] = {};
    char version[128] = {};
    bool depth_zero_to_one = false;
};

// Creates the device / checks the context and fills the sokol environment
// (device pointers, default formats, sample count). Called before sg_setup.
bool backend_init(const RenderConfig& config, sg_environment* env, BackendInfo* info);
// Called after sg_setup (GL: query strings through the live context).
void backend_post_setup(BackendInfo* info);
void backend_shutdown();
// Recreates size-dependent surfaces (D3D11 swap chain buffers).
void backend_resize(i32 width, i32 height);
// Fills the swapchain description for this frame's pass. Returns false when
// the swapchain cannot be rendered to (lost device, zero size).
bool backend_swapchain(i32 width, i32 height, sg_swapchain* out);
// Presents the frame (GL: swap buffers; D3D11: IDXGISwapChain::Present).
void backend_present(bool vsync);
// Applies the vsync preference (GL: swap interval; D3D11: next Present).
void backend_set_vsync(bool vsync);
// Reads the just-rendered swapchain image as RGBA8, rows top first, into
// `out` (width * height * 4 bytes). Called after the swapchain pass ended
// and before present. Returns false if unsupported or on failure.
bool backend_read_pixels(i32 width, i32 height, u8* out);
// Texture binds after the backend's state cache, from sokol's frame stats.
u32 backend_texture_binds(const sg_frame_stats& stats);

// ---------------------------------------------------------------------------
// Subsystems
// ---------------------------------------------------------------------------

bool textures_init();         // samplers, built-in textures (texture.cpp)
void textures_shutdown();
void textures_begin_frame();  // sampler cvar changes
void textures_flush_uploads();  // pending dynamic texture copies (outside any pass)

void buffers_begin_frame();   // resets StreamBuffers (buffer.cpp)
void buffers_shutdown_all();

bool draw2d_init();           // pipelines, index buffer, stream buffers (draw2d.cpp)
void draw2d_shutdown();
void draw2d_begin_frame(i32 width, i32 height);

bool fonts_init();            // built-in font (font.cpp)
void fonts_shutdown();

bool screenshot_init();       // console command (screenshot.cpp)
void screenshot_shutdown();
bool screenshot_pending();
// Reads back and writes the PNG; called after the swapchain pass.
void screenshot_capture(i32 width, i32 height);

void rspeeds_draw_overlay(const RenderFrame& frame);  // rspeeds.cpp

// Uploaded-bytes accounting for the r_speeds overlay.
void stats_add_uploaded(usize bytes);
void stats_add_streamed(usize bytes);

// Common sokol helpers.
const char* sg_backend_label(sg_backend backend);

}  // namespace grim::render_detail

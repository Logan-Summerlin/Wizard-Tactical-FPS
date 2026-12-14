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

// --- Graphics API validation (render.h: render_gfx_error_count) -------------
//
// backend_init installs the API-level validation when gfx_debug_requested()
// (platform.h): GL debug output (KHR_debug) with a synchronous callback, or
// the D3D11 debug layer. Errors go to gfx_validation_error below.

// True when the API-level validation is running (GL debug output or the
// glGetError fallback; D3D11 debug layer).
bool backend_validation_active();
// Collects pending validation messages (D3D11: drains the info queue; GL
// without KHR_debug: drains glGetError). Called once per frame after
// present, by r_gfx_selftest and before shutdown. Main thread.
void backend_poll_validation();
// Triggers exactly one deliberate API validation error (r_gfx_selftest)
// and leaves no error state behind (GL: drains glGetError).
void backend_gfx_selftest();
// Debug groups for RenderDoc / PIX / Nsight captures (GL: glPushDebugGroup
// when KHR_debug or GL 4.3 is available; D3D11: ID3DUserDefinedAnnotation).
// sokol_gfx only implements sg_push_debug_group on Metal.
void backend_push_debug_group(const char* name);
void backend_pop_debug_group();

// Counts one validation error (render_gfx_error_count) and logs it as
// "gfx validation error: <message>". `key` identifies the message kind
// (API, id): each key is logged at most kGfxMaxRepeats times, later
// repeats are only counted. Main thread (the GL callback is synchronous).
void gfx_validation_error(u64 key, const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
// Same for warnings: logged (rate-limited by `key`), not counted.
void gfx_validation_warning(u64 key, const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
inline constexpr u32 kGfxMaxRepeats = 3;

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

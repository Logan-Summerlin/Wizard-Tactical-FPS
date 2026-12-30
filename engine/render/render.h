// engine/render core: sokol_gfx setup, the per-frame structure, render stages, backend queries and r_speeds statistics.
#pragma once

#include <sokol_gfx.h>

#include "engine/core/array.h"
#include "engine/core/cvar.h"
#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

struct RenderView;

// ---- Initialisation and queries ----

struct RenderConfig {
    // Must equal window_msaa_samples(): GL renders into the window's (possibly multisampled) default framebuffer; D3D11
    // creates an MSAA target of this sample count and resolves into the swap chain.
    i32 msaa_samples = 1;
    bool vsync = true;
    // sokol_gfx resource pool sizes (live objects of each kind).
    i32 buffer_pool = 512;
    i32 image_pool = 2048;
    i32 view_pool = 4096;
    i32 sampler_pool = 64;
    i32 shader_pool = 64;
    i32 pipeline_pool = 256;
    i32 uniform_buffer_bytes = 4 * 1024 * 1024;  // sg_apply_uniforms data per frame
};

// Returns false (and logs) when the graphics device cannot be initialised.
bool render_init(const RenderConfig& config);
void render_shutdown();
bool render_initialized();

// Call on EventType::WindowResized (drawable pixels). render_begin_frame
// also detects size changes by itself, so this is an optimisation.
void render_resize(i32 width, i32 height);

const char* render_backend_name();  // "GL" or "D3D11"
// One line for logs and the console: "GL | llvmpipe (LLVM 15.0.7, 256 bits) | 4.5 (Core Profile) Mesa".
const char* render_description();

// True on D3D11 (clip-space depth 0..1); false on GL (-1..1). Pass this to
// perspective()/ortho() and Frustum::from_matrix().
bool render_depth_zero_to_one();

struct RenderCaps {
    bool bc_textures = false;  // BC1/BC3/BC4 sampling (else CPU decode at load)
    bool anisotropic_filtering = false;
    i32 max_texture_size = 0;  // 2D
    i32 max_cube_size = 0;
    i32 msaa_samples = 1;      // swapchain sample count
    bool base_vertex = false;  // sg_draw_ex base_vertex support
    bool base_instance = false;
};
const RenderCaps& render_caps();

// Swapchain attributes: pipelines that render into the swapchain pass must use these (they are also sokol's defaults,
// so a zero-initialised sg_pipeline_desc already matches).
i32 render_sample_count();
sg_pixel_format render_depth_format();

// ---- Frame ----

// Starts a frame. Returns false when nothing can be drawn (window minimised
// or zero-sized); render_end_frame must still be called.
bool render_begin_frame();
void render_end_frame();
bool render_in_frame();  // between begin and end
// The graphics device is gone (its driver crashed or was updated, D3D11 only). Nothing can be drawn again in this process.
bool render_device_lost();
// True while r_fixed_time >= 0 (cheat; reference screenshots, render tests): RenderFrame::time is then that value,
// RenderFrame::dt is 0 and the light style clock is pinned to it as well (it wins over render_set_lightstyle_time), so
// every time-driven render effect is frozen.
bool render_time_frozen(f64* seconds);
u64 render_frame_index();  // increments every render_begin_frame
i32 render_width();        // drawable pixels of the current frame
i32 render_height();

// Swapchain clear state (persistent until changed). By default colour is
// cleared to r_clearcolor, depth to 1 and stencil to 0.
struct RenderClear {
    bool color = true;
    bool use_clearcolor_cvar = true;  // when true `color_value` is ignored
    Vec4 color_value = Vec4(0.0f, 0.0f, 0.0f, 1.0f);
    bool depth = true;
    f32 depth_value = 1.0f;
    bool stencil = true;
    u8 stencil_value = 0;
};

// The main 3D view of this frame (copied; matrices are computed with the backend depth convention). Stages read it
// through RenderFrame::view. Reset to "no view" by render_begin_frame.
void render_set_view(const RenderView& view);

// ---- Stages ----
// Modules register callbacks that render_end_frame runs in ascending `order` (ties: registration order).

enum class RenderPhase : u8 { PrePass, Main, PostPass };

// Suggested orders. Leave gaps.
inline constexpr i32 kRenderStageUploads = 0;      // PrePass: dynamic texture / buffer uploads
inline constexpr i32 kRenderStageOffscreen = 100;  // PrePass: offscreen passes
inline constexpr i32 kRenderStageWorldOpaque = 100;
inline constexpr i32 kRenderStageBrushEntities = 200;
inline constexpr i32 kRenderStageProps = 300;
inline constexpr i32 kRenderStageModels = 400;
inline constexpr i32 kRenderStageSky = 500;
inline constexpr i32 kRenderStageAlphaTest = 600;
inline constexpr i32 kRenderStageTranslucent = 700;
inline constexpr i32 kRenderStageEffects = 800;
inline constexpr i32 kRenderStageViewmodel = 900;
inline constexpr i32 kRenderStageScreenEffects = 1000;
inline constexpr i32 kRenderStageHud = 1100;  // 2D producers from here on
inline constexpr i32 kRenderStageMenu = 1200;
inline constexpr i32 kRenderStageConsole = 1300;
inline constexpr i32 kRenderStageDebugOverlay = 1400;  // r_speeds overlay
inline constexpr i32 kRenderStage2DFlush = 1500;       // built-in: submits recorded 2D

struct RenderFrame {
    u64 index = 0;
    f64 time = 0.0;  // seconds since render_init (frame start)
    f32 dt = 0.0f;   // seconds since the previous frame (clamped to 0.25)
    i32 width = 0;   // drawable pixels
    i32 height = 0;
    const RenderView* view = nullptr;  // render_set_view() of this frame, or nullptr
};

using RenderStageFn = void (*)(const RenderFrame& frame, void* user);
using RenderStageId = u32;  // 0 = invalid

inline constexpr u32 kRenderMaxStages = 48;

// `name` must have static storage (it names the stage's CPU timer in the
// r_speeds overlay). Returns 0 when the table is full.
RenderStageId render_register_stage(const char* name, i32 order, RenderStageFn fn, void* user,
                                    RenderPhase phase = RenderPhase::Main);
void render_unregister_stage(RenderStageId id);

// ---- r_speeds statistics ----
// Stages add what sokol cannot know (triangles, lights, particles); the counters sokol tracks (draws, pipeline/bindings
// applies, texture binds, uniform updates) are filled in from sg_query_stats() when the frame ends.

struct RenderStats {
    u32 draw_calls = 0;
    u32 triangles = 0;
    u32 pipeline_binds = 0;
    u32 bindings = 0;       // sg_apply_bindings calls
    u32 texture_binds = 0;  // backend texture binds after sokol's cache
    u32 uniform_updates = 0;
    u32 streamed_bytes = 0;  // dynamic geometry uploaded (StreamBuffer)
    u32 uploaded_bytes = 0;  // texture/buffer data uploaded this frame
    u32 passes = 0;
    u32 dlights = 0;    // visible dynamic lights (effects module)
    u32 particles = 0;  // visible particles (effects module)
    u32 surfaces = 0;   // visible world surfaces (world module)
    f64 cpu_ms = 0.0;   // render_begin_frame .. present
    f64 gpu_ms = 0.0;   // of a frame or so earlier; 0 unless measured (render_gpu_times)
};

// Counters of the frame being built (stages add to these).
RenderStats& render_stats();
// Final counters of the last completed frame (what the overlay shows).
const RenderStats& render_stats_last();
// GPU time of the render stages of a recent frame, in drawing order, while render_gpu_timing(true) or r_speeds 2 is on.
// Empty when the driver has no time stamps. "present" is what follows the last stage: the MSAA resolve.
struct RenderStageTime {
    const char* name = "";
    f64 ms = 0.0;
};
Span<const RenderStageTime> render_gpu_times();
void render_gpu_timing(bool on);
// Draw helper: sg_draw + triangle accounting for triangle lists.
void render_draw(i32 base_element, i32 num_elements, i32 num_instances = 1);

// ---- Misc ----

// 1 / r_gamma, for the `inv_gamma` uniform of final shaders (_common.glsl).
f32 render_inv_gamma();

// Requests a screenshot of the current frame (taken after the 2D/UI stages,
// before present). Same as the `screenshot` console command.
void render_request_screenshot();

// ---- Graphics API validation ----
// Three detectors feed one error counter.

inline constexpr int kRenderGfxStrictExitCode = 3;

u32 render_gfx_error_count();  // since process start (survives render_shutdown)
// Exit code for the app: kRenderGfxStrictExitCode in strict mode when errors
// were counted (logs a summary line), else `code`. Call after render_shutdown.
int render_gfx_exit_code(int code);

// Nested debug groups shown by RenderDoc / PIX / Nsight captures (GL KHR_debug, D3D11 user annotations; no-ops
// elsewhere). Every render stage is wrapped in a group named after it automatically. `name` is ASCII.
void render_push_debug_group(const char* name);
void render_pop_debug_group();

// Cvars owned by the render core.
extern Cvar r_vsync;            // 0/1, ARCHIVE
extern Cvar r_msaa;             // 0/2/4/8, ARCHIVE, takes effect on restart
extern Cvar r_gamma;            // 0.5..3, ARCHIVE | COMPETITIVE_LOCKED
extern Cvar r_clearcolor;       // "r g b" 0..1, developer
extern Cvar r_texture_filter;   // nearest | bilinear | trilinear (or 0/1/2), ARCHIVE
extern Cvar r_anisotropy;       // 1..16 (trilinear only), ARCHIVE
extern Cvar r_lightmap_filter;  // 0 nearest "chunky luxels", 1 bilinear, ARCHIVE
extern Cvar r_speeds;           // 0 off, 1 overlay, 2 overlay + per-stage timings
extern Cvar r_fixed_time;       // seconds, -1 = live clock, CHEAT (render_time_frozen)

}  // namespace grim

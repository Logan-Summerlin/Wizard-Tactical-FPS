# engine/platform and engine/render core — guide

`engine/platform` (target `grim_platform`) wraps SDL3 (ADR-0003): the window,
the GL context or the native handle for D3D11, input events, key names, paths.
`engine/render` (target `grim_render`) is the sokol_gfx RHI layer (ADR-0004):
frame structure and render stages, textures, buffers, 2D batching, fonts, the
console overlay, debug lines, screenshots and `r_speeds`. This note is the
contract for the modules that extend the renderer (world, models, effects,
HUD). Everything here is client-only and main-thread only unless stated.

| Header | Contents |
|---|---|
| `engine/platform/platform.h` | `platform_init`, `WindowDesc`, `window_*`, `Event`, `platform_poll_event`, mouse/text input/clipboard, user/exe dirs, message box, `vid_*` cvars |
| `engine/platform/keys.h` | `Key` codes (Quake style), `key_name`, `key_from_name` (no SDL) |
| `engine/render/render.h` | `render_init`, frame begin/end, stages, `RenderStats`, backend queries, core cvars |
| `engine/render/view.h` | `RenderView`, Hor+ FOV, viewmodel projection, depth compression |
| `engine/render/texture.h` | `texture_load` cache, `texture_create(_dynamic)`, `texture_update`, samplers |
| `engine/render/texture_codec.h` | CPU side: `.gtex` parsing, BC1/BC3/BC4 decoding, mips, PNG |
| `engine/render/buffer.h` | `gpu_buffer_create` (static), `StreamBuffer` (per-frame streaming) |
| `engine/render/draw2d.h` | 2D batcher: canvas modes, rects, lines, images, text |
| `engine/render/font.h` | TTF baking (stb_truetype), built-in font, UTF-8, colour codes |
| `engine/render/console_draw.h` | `ConsoleOverlay` (drop-down console drawing) |
| `engine/render/console_host.h` | `ConsoleHost` (console front end: platform events onto the console model and overlay) |
| `engine/render/debug_draw.h` | world-space debug lines (`debug_line/box/axes/grid/circle`) |
| `shaders/*.glsl` | sokol-shdc annotated GLSL; generated headers in `engine/render/shaders_gen/` |
| `tools/gen_shaders.py` | regenerates every shader header (`--check` for CI) |

Backend-specific files: `engine/platform/window_gl.cpp` / `window_d3d11.cpp`,
`engine/render/render_backend_gl.cpp` / `render_backend_d3d11.cpp` (filtered
by `GRIM_GFX_BACKEND`; sokol is compiled with `SOKOL_GLCORE` or `SOKOL_D3D11`).

## 1. Start-up and the frame

```cpp
platform_init();
WindowDesc wd; wd.width = vid_width.i(); wd.height = vid_height.i(); wd.msaa_samples = r_msaa.i(); wd.vsync = r_vsync.b();
window_create(wd);                     // GL: 4.1 core context made current
RenderConfig rc; rc.msaa_samples = window_msaa_samples(); rc.vsync = r_vsync.b();
render_init(rc);                       // sokol_gfx, samplers, built-in textures, fonts, 2D, debug lines
...
while (running) {
    Event e; while (platform_poll_event(&e)) { ... if (e.type == EventType::WindowResized) render_resize(e.width, e.height); }
    cbuf_execute(); fs_poll_watches();
    ...simulation ticks (PROJECT_PLAN 5.4)...
    if (render_begin_frame()) {        // false when minimised; still call end
        render_set_view(view);         // main 3D camera of the frame
        // record: draw2d_*, debug_*, texture_update(), StreamBuffer::alloc ...
    }
    render_end_frame();                // runs the stages, presents
    profile_counters_end_frame();
}
render_shutdown(); window_destroy(); platform_shutdown();
```

`render_end_frame` does, in order:

1. `textures_flush_uploads()` — `sg_copy_buffer_to_image` for every
   `texture_update` of the frame (outside any pass).
2. **PrePass** stages (outside any pass): offscreen `sg_begin_pass` work,
   other `sg_copy_*` uploads.
3. **One swapchain pass**: clear (colour from `r_clearcolor`, depth 1,
   stencil 0; change with `render_set_clear`), then every **Main** stage in
   ascending `order`. Before each stage the viewport and scissor are reset to
   the full drawable.
4. **PostPass** stages, then the screenshot readback if requested.
5. `sg_commit()`, present (GL `SDL_GL_SwapWindow`, D3D11 `Present`), and the
   frame's counters are latched into `render_stats_last()`.

## 2. Adding a pass (stages)

Register a callback once (after `render_init`), unregister on shutdown:

```cpp
static void draw_world(const RenderFrame& frame, void* user) {
    if (!frame.view) return;                               // no camera this frame
    World* w = static_cast<World*>(user);
    sg_apply_pipeline(w->pipeline);
    sg_bindings b{};
    b.vertex_buffers[0] = w->vb.buffer;
    b.index_buffer = w->ib.buffer;
    b.views[VIEW_world_albedo] = texture_view(w->albedo);           // view per texture (current sokol API)
    b.samplers[SMP_world_smp] = render_sampler(SamplerKind::World); // re-fetch every frame
    sg_apply_bindings(&b);
    world_vs_params_t vs{};
    std::memcpy(vs.view_proj, frame.view->view_proj.m, sizeof(vs.view_proj));
    sg_apply_uniforms(UB_world_vs_params, SG_RANGE(vs));
    render_draw(0, index_count);                           // sg_draw + triangle stats
    render_stats().surfaces += visible;                    // r_speeds counters you own
}
RenderStageId id = render_register_stage("world", kRenderStageWorldOpaque, draw_world, &world);
...
render_unregister_stage(id);
```

Suggested orders follow PROJECT_PLAN 6.3 (constants in `render.h`; leave gaps):

| Order | Stage | Notes |
|---:|---|---|
| 0 / 100 (PrePass) | uploads / offscreen | `kRenderStageUploads`, `kRenderStageOffscreen` |
| 100 | world opaque | `kRenderStageWorldOpaque` |
| 200 | brush entities | |
| 300 | static props | |
| 400 | characters, minions | |
| 500 | sky | |
| 600 | alpha-tested | |
| 700 | translucent (back to front) | |
| 800 | effects (decals, beams, particles, glows) | |
| 900 | viewmodel | `render_viewmodel_projection` |
| 950 | debug lines (built-in) | `kRenderStageDebug3D` |
| 1000 | screen effects | |
| 1100–1400 | 2D producers: HUD, menus, console, r_speeds overlay | record `draw2d_*` only |
| 1500 | 2D flush (built-in) | submits all recorded 2D |

`frame.view` is the `RenderView` given to `render_set_view` this frame (matrices
already computed with the backend depth convention), or null. `frame.dt`,
`frame.time`, `frame.width/height` are provided. A stage name must be a string
literal: it names the stage's `ProfileCounter` (visible with `r_speeds 2` and
`profile_counters`). `gfxinfo` lists the registered stages.

Rules for stages:

* Apply your own pipeline, bindings and uniforms; never assume state from a
  previous stage (sokol drops bindings on `sg_apply_pipeline`).
* Draw with `render_draw()` (counts triangles) or add to `render_stats()`.
  Draw calls, pipeline/binding applies, uniform updates and texture binds are
  read from `sg_query_stats()` automatically.
* No resource creation in steady-state frames: create pipelines, shaders and
  static buffers at init or map load (§6.12). sokol pools (`RenderConfig`)
  default to 512 buffers, 2048 images, 4096 views, 256 pipelines.
* Offscreen passes go in PrePass stages. Sampling an offscreen result on GL
  needs a V flip (`render_origin_top_left()` is false on GL).

## 3. Pipelines and shaders

Shaders live in `shaders/<name>.glsl` in sokol-shdc's annotated GLSL
(Vulkan-style separate `texture2D` / `sampler`, `layout(binding=N)`):

```glsl
@include _common.glsl            // shared blocks (files starting with '_' are include-only)
@vs world_vs
layout(binding=0) uniform world_vs_params { mat4 view_proj; };
in vec3 position; in vec2 texcoord0;
out vec2 uv;
void main() { gl_Position = view_proj * vec4(position, 1.0); uv = texcoord0; }
@end
@fs world_fs
@include_block gamma
layout(binding=1) uniform world_fs_params { vec4 params; };       // x = render_inv_gamma()
layout(binding=0) uniform texture2D world_albedo;
layout(binding=0) uniform sampler world_smp;
in vec2 uv; out vec4 frag_color;
void main() { vec4 c = texture(sampler2D(world_albedo, world_smp), uv);
              frag_color = vec4(grim_apply_gamma(c.rgb, params.x), c.a); }
@end
@program world world_vs world_fs
```

Run `python3 tools/gen_shaders.py` (all shaders; `--check` verifies the
committed headers are current) and commit `engine/render/shaders_gen/<name>.glsl.h`.
It runs `tools/bin/sokol-shdc --slang glsl410:hlsl5 --format sokol --ifdef
--no-log-cmdline`; the output is deterministic. Include the generated header
in exactly one `.cpp` (it defines static data), after `<sokol_gfx.h>`, and
create the shader with `sg_make_shader(<prog>_shader_desc(sg_query_backend()))`.

Conventions:

* Uniform blocks are std140 (sokol-shdc emits `SG_UNIFORMLAYOUT_STD140`): use
  `vec4`/`mat4` and arrays of `vec4`/`mat4` only; the generated
  `<block>_t` C struct has the CPU layout (`float m[16]` for `mat4`; copy a
  `grim::Mat4` with `memcpy`, it is column-major like GLSL).
* Uniform block, texture-view and sampler bindings are shared across the two
  stages; the generated `UB_*`, `VIEW_*`, `SMP_*`, `ATTR_*` constants are the
  slot indices.
* **Gamma**: Grimoire renders in gamma space. Every shader that writes final
  colours applies `grim_apply_gamma(rgb, inv_gamma)` with
  `render_inv_gamma()` (= 1 / `r_gamma`), as `ui.glsl` and `debug.glsl` do.
  A later full-screen pass may take this over; then pass 1.0.
* **Depth**: projections use `render_depth_zero_to_one()` (D3D11 0..1, GL
  -1..1); `RenderView` does this for you. Depth-tested pipelines use
  `SG_COMPAREFUNC_LESS_EQUAL`; the swapchain clears depth to 1.
* Pipelines rendering into the swapchain pass must match its formats and
  sample count. A zero-initialised `sg_pipeline_desc` already does
  (`render_color_format()`, `render_depth_format()`, `render_sample_count()`
  are the environment defaults).
* Vertex formats: `UBYTE4N` for colours, `FLOAT2/3` positions/UVs (sokol has
  no 2-byte formats).
* Keep the shader set small and variants compile-time (`--defines` is not
  used yet; add a second `@program` instead).

## 4. Views and cameras (`view.h`)

`RenderView` inputs: `origin`, `angles` (Quake conventions: +X forward, +Y
left, +Z up, positive pitch looks down), `fov_x_deg`, `znear` (4), `zfar`
(16384), `viewport` (pixels, zero = whole drawable). `render_view_compute`
(or `render_set_view`) fills `pixels`, `aspect`, `fov_y_deg`, the basis,
`view`, `proj`, `view_proj` and the world-space `frustum`.

* `render_fov_x(fov_desired, aspect)`: Hor+ from a 4:3 FOV, capped at 110°
  (90 → 90 at 4:3, 106.26 at 16:9, 110 at 21:9). Vertical FOV stays constant.
* `render_viewmodel_projection(view, viewmodel_fov)`: the viewmodel's own
  horizontal FOV, near 1 / far 512, depth compressed into the nearest 5% of the
  depth range (`render_compress_depth`), so it is drawn over the world without
  clearing depth and never clips into walls (world geometry closer than ~4
  units would share the range; the player hull keeps it further). Use
  `proj * frame.view->view`.
* `render_project_point` gives pixel coordinates (for glow sprites, name tags).

## 5. Textures and samplers (`texture.h`)

`texture_load("textures/gb_floor", flags, tag)` is name-keyed and refcounted
(`texture_release`). It tries `<name>.gtex`, then `<name>.png`/`.tga` (source
fallback with CPU mips: box filter in linear light, colour weighted by alpha),
then returns the magenta/black checker (logged once per name) unless
`TEX_NO_PLACEHOLDER`. `TEX_OPTIONAL` is for assets that may legitimately be
absent (a model's `_mp` multipurpose map, the developer `test_cube`): no
warning and an invalid handle; `tools/ci/smoke.py` fails a shipping map run
that logs any other missing texture. `TEX_CUBEMAP` loads a 6-face `.gtex` or
`<name>_ft/_bk/_lf/_rt/_up/_dn.png` (faces +X, −X, +Y, −Y, +Z, −Z of the
engine axes, uploaded as API faces 0..5 in that order; the sky shader converts
its engine-space direction into the cube lookup vector). Other flags:
`TEX_NO_MIPS` (UI), `TEX_LINEAR_DATA` (masks/normal maps: no sRGB-aware mips),
`TEX_NO_CACHE`.

* `.gtex` formats: RGBA8, R8, BC1, BC3, BC4 (sokol `BC1_RGBA`, `BC3_RGBA`,
  `BC4_R`). Every size, mip and face is validated before upload
  (`gtex_parse`); top mips above the device limit are skipped.
* Without BC sampling (`render_caps().bc_textures`, or `r_force_bc_decode 1`
  for testing) BC1/BC3 are decoded to RGBA8 and **BC4 to R8**, so shaders see
  the same channels on both paths (single-channel data in `.r`). Verified
  against Mesa's hardware path: max difference 1/255.
* GPU memory is estimated (`sg_query_surface_pitch` over all mips and faces)
  and tracked with `mem_track_external` under the tag passed in
  (`RenderTextures` default, `RenderLightmaps` for lightmaps, `UI` for font
  atlases). `texture_count()` / `texture_total_bytes()` feed `r_speeds`.
* Each texture owns an `sg_image` and its texture `sg_view`;
  `texture_view(h)` returns the placeholder's view for invalid handles, so a
  bad handle shows the checker instead of silently dropping the draw.
* `texture_create(desc)` uploads pixels from memory (RGBA8/R8, given mips or
  `generate_mips`).
* **Dynamic textures** (lightmap style pages, runtime atlases):
  `texture_create_dynamic(w, h, RGBA8|R8, name, tag)` + `texture_update(h, x,
  y, w, h, pixels, row_pitch)`. Data is written immediately into the texture's
  staging buffer (`sg_write_buffer_transient`, up to one texture's worth per
  frame) and copied before the frame's pass. Call it between
  `render_begin_frame` and `render_end_frame` (or at load time), **not from a
  Main stage** (the copies already ran). No heap allocation per update.
* **Hot reload** (dev mode, `fs_hotreload 1`): textures loaded by name watch
  `<name>.gtex` and the source image; a change rebuilds the texture in place
  (same handle, new `sg_view`; `texture_reload_count()` increments). Fetch
  `texture_view()` when you build bindings rather than caching views.
* Samplers are shared objects (`render_sampler(kind)`), recreated at
  `render_begin_frame` when `r_texture_filter`, `r_anisotropy` or
  `r_lightmap_filter` change (`render_sampler_generation()` increments):
  `World` (filter cvar + anisotropy, repeat), `WorldClamp`, `Lightmap` (0
  nearest "chunky luxels" / 1 bilinear, clamp), `LinearClamp`,
  `NearestClamp`, `LinearRepeat`, `NearestRepeat`. Anisotropy only applies
  with trilinear filtering (sokol requires linear min/mag/mip filters).

## 6. Buffers (`buffer.h`)

* `gpu_buffer_create(BufferKind::Vertex|Index, data, size, label, tag)`:
  immutable, tracked under `RenderBuffers` by default.
* `StreamBuffer` for dynamic geometry (PROJECT_PLAN 6.12: one upload per buffer
  per frame): `init(kind, capacity, label)` once; per frame
  `alloc(bytes, align)` returns CPU memory and the byte offset; the consumer's
  `flush()` uploads everything once (`sg_write_buffer_transient`) and returns
  the `sg_buffer` to bind with `vertex_buffer_offsets[] = offset`. sokol's
  write-transient rule applies: once flushed (bound) in a frame, the buffer
  cannot be written again that frame, so `alloc` fails until the next
  `render_begin_frame` (which resets all StreamBuffers). Give each producer
  that flushes at a different time its own StreamBuffer. The CPU shadow and
  `capacity × 2` (in-flight copies) are tracked.

## 7. 2D (`draw2d.h`) and fonts (`font.h`)

* Canvas: `draw2d_set_canvas_native()` (1 unit = 1 pixel, the default at
  frame start) or `draw2d_set_canvas(640, 480, mode)`: `IntegerScaled`
  (Classic HUD: largest integer scale, the canvas grows to fill the screen;
  anchor to `draw2d_canvas_size()`), `IntegerCentered` (letterboxed),
  `Stretched`.
* Primitives: `draw2d_rect`, `draw2d_rect_outline`, `draw2d_rect_gradient`,
  `draw2d_line`, `draw2d_image` (UV rect, colour, sampler kind),
  `draw2d_quad`, `draw2d_text` (top-left origin, `TEXT_COLOR_CODES`
  `^0..^9`, `TEXT_SHADOW`). `draw2d_set_blend(Alpha|Additive|Opaque)`,
  `draw2d_set_scissor`.
* Batching: everything is quads in one 24-byte-vertex stream with a static
  u16 index buffer (16384 quads / 2048 batches per flush). A batch breaks only
  on texture, sampler, blend or scissor changes; solid quads use the
  "vertex colour only" shader mode and never break a batch. Single-channel
  textures (R8, BC4) and font atlases draw as white with alpha = `.r`. Glyph
  quads snap to whole pixels.
* Order: quads draw in recording order. 2D recorded outside stages (between
  `render_begin_frame` and `render_end_frame`) comes first; then stages
  1100–1400 in order; the built-in stage at 1500 submits it all.
  `draw2d_flush()` may be called up to 4 times per frame to interleave 2D with
  later 3D work (each flush uses its own stream buffer).
* Fonts: `font_load(path, pixel_height, FONT_PIXEL?)` bakes ASCII + Latin-1 into
  an R8 atlas (stb_truetype + stb_rect_pack, 1 px padding, power-of-two sides
  up to 2048). `FONT_PIXEL` thresholds coverage and samples nearest (Classic HUD
  pixel fonts at integer scales). A missing/broken TTF logs and falls back to
  the built-in original 5x7 font (scaled by an integer to roughly the
  requested size), so the console always works. `font_text_width`,
  `font_line_height`, `font_metrics`, `font_glyph`.

## 8. Console overlay, input routing, debug lines

* `ConsoleOverlay` draws core's `ConsoleBuffer` and `ConsoleInput`: slides
  over the top half (`height_fraction`, `slide_speed`), level colours,
  wrapping, scrollback with a "more below" marker, blinking cursor, version
  string. It records 2D; register it as a Main stage at
  `kRenderStageConsole`.
* Input routing lives in `ConsoleHost` (`engine/render/console_host.cpp`,
  ≈200 lines, one front end for the client and modelview): backquote toggles
  (scancode-based, every layout),
  ENTER/TAB/history/word editing/PGUP/PGDN/wheel/CTRL+V/ESC; it swallows the
  text event of the toggle key, calls the application's `set_on_open` hook
  when opening (the client releases held binds there) and turns SDL text
  input on only while open. It registers the "console" stage and the
  `toggleconsole` / `clear` commands; `console_host()` returns the running
  one. `apps/spellstrike/app_binds.cpp` is a minimal Quake bind table (`bind`,
  `unbind`, `unbindall`, `bindlist`, `+cmd`/`-cmd`).
* `debug_line/box/cross/axes/grid/circle(…, DEBUG_NO_DEPTH)`: world-space
  lines drawn at order 950 with the frame's view (16384 lines per depth mode
  per frame). Axes: +X red, +Y green, +Z blue.

## 9. Screenshots, automation, r_speeds

* `screenshot [name]` (or `render_request_screenshot()`): the frame is read
  back after the 2D stages (GL `glReadPixels` from the back buffer, rows
  flipped; D3D11 staging-texture copy + `Map`, BGRA swizzled), encoded as PNG
  and written atomically through `fs_write_user` to
  `<user dir>/screenshots/shot_NNNN.png` (or `<name>.png`).
* Automation: `spellstrike -basedir content -userdir /tmp/u +wait 5
  +screenshot +wait 2 +quit`; `-benchframes N` measures N frames after 30
  warm-up frames, logs avg/min/max/p99 and quits.
* `r_speeds 1`: frame time, render CPU ms, draws, triangles, passes,
  pipeline/bindings/texture binds/uniform updates, streamed and uploaded
  bytes, surfaces/dlights/particles (owned by later modules), texture count
  and memory, 2D quads/batches. `r_speeds 2` adds every `ProfileCounter`
  (render stages included).
* **`r_fixed_time <s>`** (cheat, default −1) freezes the render clock for
  reproducible screenshots. While it is ≥ 0, `render_end_frame` hands every
  stage `RenderFrame::time = s` and `RenderFrame::dt = 0`, and the light
  style clock is pinned to `s` in `lights_begin_frame` and
  `render_set_lightstyle_time` (it wins over the time the game sets). Frozen
  with it: light styles, liquid warp, animated and scrolling textures,
  sprite animation, decal fade, the console cursor blink and anything else
  driven by `RenderFrame::time` / `dt`. Negative (or NaN) = live clock.
  Other modules ask `render_time_frozen(&seconds)` (`render.h`) instead of
  reading the cvar. Users:
  * the game client treats a frozen clock as a pause: the client clock
    stops, **the listen server does not tick** (it only keeps the loopback
    connection alive), no user commands are generated, and `playdemo`
    stops advancing (`timedemo` still plays one tick per frame); until the
    first snapshot arrives the camera is the free camera at the spawn
    (`game/client/cl_main.cpp`, [client.md §7](client.md));
  * `modelview` pairs it with `mv_fixed_dt` (a fixed simulation step for
    effects and animation);
  * the render tests set it in every case (`tools/ci/render_check.py`).
  Being a cheat, it needs `sv_cheats 1` on the client's listen server.
* `world_stats` (world renderer) logs the culling counters of the last frame
  as one machine-readable line ([render-world.md §11](render-world.md#11-statistics)).
* `cl_drawhud 0` (game client, `game/client/cl_hud.cpp`, archived cvar,
  default 1) hides the HUD, the free-camera status line and the
  `benchmark_world` progress line; HUD feedback timers keep running. The
  console, the `r_speeds` overlay and the viewmodel are not affected
  (`r_drawviewmodel` hides the latter).

These items, with `screenshot`, `setviewpos`, `testdlight` and the command
line options, form the render test contract that `render_check.py` and
`smoke.py` rely on: [tests/render/README.md §2](../../tests/render/README.md#2-the-render-test-contract).

## 10. Cvars and commands

| Name | Default | Meaning |
|---|---|---|
| `r_vsync` | 1 | vsync (GL swap interval; D3D11 present interval, tearing allowed when off) |
| `r_msaa` | 0 | 0/2/4/8; read at window creation (restart) |
| `r_gamma` | 1 | 0.5..3, applied in the final shaders; `COMPETITIVE_LOCKED` |
| `r_clearcolor` | "0.08 0.08 0.1" | swapchain clear colour (developer) |
| `r_texture_filter` | trilinear | nearest / bilinear / trilinear (0/1/2) |
| `r_anisotropy` | 1 | 1..16 (trilinear only) |
| `r_lightmap_filter` | 1 | 0 nearest, 1 bilinear |
| `r_speeds` | 0 | overlay 0/1/2 |
| `r_fixed_time` | −1 | cheat: render clock frozen at that many seconds, −1 live (section 9) |
| `r_force_bc_decode` | 0 | decode BC on the CPU even if supported (developer) |
| `vid_width`, `vid_height`, `vid_mode` | 1280, 720, 0 | window size and mode (0 windowed, 1 fullscreen, 2 borderless) |
| `fps_max`, `con_font_size`, `scene_textures` | 0, 16, 1 | client app (`apps/spellstrike`) |

Commands: `screenshot`, `gfxinfo`, `vid_apply` (applies `vid_*` at runtime);
`toggleconsole` and `clear` in every application that uses `ConsoleHost`
(the client and `modelview`); and in the client app `quit`/`exit`,
`version`, `bind`, `unbind`, `unbindall`, `bindlist`.

## 11. Platform layer notes

* One window. `WindowDesc { title, width, height, mode, vsync, msaa_samples,
  resizable, hidden }`. GL: 4.1 core forward-compatible context, 24/8
  depth-stencil, double-buffered, MSAA through the window's visual (retried
  without MSAA when no such visual exists, e.g. Xvfb). D3D11: plain window;
  `window_native_handle()` gives the HWND.
* Events (`platform_poll_event`): Quit, KeyDown/KeyUp (keys, mouse buttons
  MOUSE1..5, wheel notches as down+up of MWHEELUP/DOWN, `repeat` flag), Text
  (UTF-8, split at code points), MouseMotion (float `dx/dy`; raw counts in
  relative mode via `set_relative_mouse`), WindowResized (drawable pixels),
  FocusGained/FocusLost (focus loss releases every held key). `key_is_down`
  reflects the events handed out.
* Keys: printable keys are their lower-case ASCII code (layout-aware, unshifted
  keycode; US-position fallback for non-ASCII layouts); the key under Escape is
  always `KEY_BACKQUOTE`. Names: see `keys.h` (`SEMICOLON`, `DOUBLEQUOTE`,
  `BACKQUOTE`/`TILDE` aliases, case-insensitive).
* Paths: `platform_user_dir` = `SDL_GetPrefPath("", "Spellstrike")` (or
  `platform_set_user_dir_override`, e.g. `-userdir`), `platform_exe_dir`.
  `platform_message_box` for fatal errors.

## 12. Backends

**GL 4.1 core** (`render_backend_gl.cpp`): swapchain = default framebuffer 0,
RGBA8 + D24S8, sample count from the window. Native GL calls
(`glGetString`, `glReadPixels`) are loaded through `gl_get_proc_address`, so
no GL headers or loaders exist outside sokol; `sg_reset_state_cache()` follows
any native call.

**D3D11** (`render_backend_d3d11.cpp`): `D3D11CreateDevice` (hardware, FL
11_1/11_0, WARP fallback), DXGI factory from the device; swap chain
`CreateSwapChainForHwnd` with **FLIP_DISCARD** (2 buffers, BGRA8) and
`DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` when supported, falling back to the
legacy **DISCARD** model; `MakeWindowAssociation(NO_ALT_ENTER)`. Render
target view on buffer 0, D24S8 depth texture; with MSAA a multisampled colour
target (`D3D11_STANDARD_MULTISAMPLE_PATTERN`, sample count validated with
`CheckMultisampleQualityLevels`) that sokol resolves into the back buffer
(`sg_swapchain.d3d11.resolve_view`). Resize releases all views, `Flush`es and
`ResizeBuffers`. Present uses interval 1/0 and `DXGI_PRESENT_ALLOW_TEARING`
when vsync is off. Device removal is logged once. The renderer string is the
adapter description; vendor/device IDs and VRAM are in `render_vendor_string()`.
Only MinGW-syntax-checked so far (no Windows machine in Phase 0).

## 13. The client executable (`apps/spellstrike`)

The game client ([client.md](client.md)) replaced the Phase 0 bootstrap
executable. Init order: memory → console buffer (log sink) → SDL → user dir →
`fs_init` (`-basedir`, `-userdir`, `-dev`, `-game`) → `exec default.cfg /
config.cfg / autoexec.cfg` (before the window, so video cvars apply) →
`-width/-height/-fullscreen/-borderless/-windowed` → window → render → fonts
(ShareTechMono 16 px for the console, PressStart2P 8 px pixel font) → console
overlay → title scene → `render_scene_init` → `world_init` → `audio_init`
(`-nosound`: null device) → `cl_init` → `+commands`. The loop follows
PROJECT_PLAN 5.4 (events → `cbuf_execute` → `fs_poll_watches` → `cl_update`:
listen-server ticks at 64 Hz, `NetClient` → render (`cl_draw`, or the title
scene without a map) → `fps_max` limiter). On exit it writes `config.cfg`
(`unbindall`, binds, archived cvars). Without a map the title scene draws a
texture grid from `textures/*.gtex|png`, status text, an orbiting 3D
reference grid with debug lines (validates projection and depth on the GPU),
primitives and a Classic HUD sample on the integer-scaled 640x480 canvas.

## 14. Tests and verification

* `tests/client/render` (`grim_client_tests_render`, no window): BC1 (both
  modes, bit replication), BC3, BC4 (both modes) against hand-computed blocks
  and round trips through stb_dxt; `.gtex` validation (every truncation,
  header/mip corruption, 2000 random corruptions); mips (linear-light average,
  alpha weighting, odd sizes); PNG round trip and corrupt images; font atlas
  packing (no overlaps, in bounds, monospace advances, pixel thresholding,
  invalid data); UTF-8; Hor+ FOV; depth conventions; axes; frustum; viewport;
  viewmodel depth compression.
* `tests/client/platform`: key name round trips, aliases, invalid names, and
  every key bound in `content/cfg/default.cfg`.
* Under Xvfb + Mesa llvmpipe (GL 4.5 core): screenshots of the scene,
  console, r_speeds, 3D reference, gtex BC/CPU-decode comparison, hot reload,
  runtime resize. Frame time at 1280x720, vsync off (`-benchframes 500`):
  ≈5.5 ms avg / 7.0 ms p99 (≈180 fps) with the 35-texture grid, ≈2.0 ms avg
  without it (llvmpipe CPU rasteriser on a shared 4-core VM; indicative only).

## 15. Not done yet / next steps

* GL MSAA depends on a multisampled window visual (unavailable under Xvfb,
  so untested there); `r_msaa` needs a restart (no `vid_restart`).
* The D3D11 backend is compile-checked only.
* No gamma ramp / full-screen post pass yet: each final shader applies
  `r_gamma` itself.
* Cube-map face orientation for the sky is decided by the sky shader agent
  (faces are uploaded in engine order +X, −X, +Y, −Y, +Z, −Z).
* Gamepads, IME composition display and window icons are not wired.

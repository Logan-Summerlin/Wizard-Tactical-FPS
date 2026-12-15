// Render core: sokol_gfx setup and logging, frame structure, stages, stats,
// backend queries and graphics API validation (see render.h).
#include "engine/render/render.h"

#include "engine/render/lights.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <new>

#include "engine/core/cmdline.h"
#include "engine/core/fixed_array.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/platform/platform.h"
#include "engine/core/cmd.h"
#include "engine/render/debug_draw.h"
#include "engine/render/draw2d.h"
#include "engine/render/render_internal.h"
#include "engine/render/texture.h"
#include "engine/render/view.h"

namespace grim {

// ---------------------------------------------------------------------------
// Cvars
// ---------------------------------------------------------------------------

Cvar r_vsync("r_vsync", "1", CVAR_ARCHIVE, "Wait for vertical sync when presenting (0/1)", 0.0f, 1.0f);
Cvar r_msaa("r_msaa", "0", CVAR_ARCHIVE, "Multisample anti-aliasing samples: 0, 2, 4 or 8 (takes effect on restart)",
            0.0f, 8.0f);
Cvar r_gamma("r_gamma", "1", CVAR_ARCHIVE | CVAR_COMPETITIVE_LOCKED,
             "Display gamma (1 = neutral, higher = brighter); applied in the final shaders", 0.5f, 3.0f);
Cvar r_clearcolor("r_clearcolor", "0.08 0.08 0.1", CVAR_DEVELOPER, "Swapchain clear colour \"r g b\" (0..1)");
Cvar r_speeds("r_speeds", "0", CVAR_NONE, "Render statistics overlay: 0 off, 1 counters, 2 counters + stage timings",
              0.0f, 2.0f);
static Cvar r_debug_groups("r_debug_groups", "1", CVAR_NONE,
                           "Graphics debug groups around render stages for RenderDoc / PIX captures (0/1)", 0.0f, 1.0f);
Cvar r_fixed_time("r_fixed_time", "-1", CVAR_CHEAT,
                  "Freezes the render clock at <seconds> for reproducible screenshots (light styles, liquid warp, "
                  "animated and scrolling textures, sprites, decals, console cursor; frame dt 0); -1 = live",
                  -1.0f, 1000000.0f);

namespace {

using namespace render_detail;

ProfileCounter g_counter_frame("render.frame");

struct StageSlot {
    bool active = false;
    bool enabled = true;
    const char* name = "";
    i32 order = 0;
    RenderPhase phase = RenderPhase::Main;
    RenderStageFn fn = nullptr;
    void* user = nullptr;
    u32 sequence = 0;    // registration order (tie break)
    u32 generation = 0;  // bumped on unregister so stale ids fail
    alignas(ProfileCounter) unsigned char counter_storage[sizeof(ProfileCounter)];
    bool counter_live = false;

    ProfileCounter* counter() { return counter_live ? reinterpret_cast<ProfileCounter*>(counter_storage) : nullptr; }
};

struct RenderState {
    bool initialized = false;
    bool in_frame = false;
    bool frame_drawable = false;
    u64 frame_index = 0;
    i32 width = 0;
    i32 height = 0;
    i32 backend_width = 0;   // size the backend surfaces were last sized for
    i32 backend_height = 0;
    f64 init_time = 0.0;
    f64 frame_time = 0.0;
    f64 last_frame_time = 0.0;
    u64 frame_start_ns = 0;
    BackendInfo info;
    char description[512] = {};
    RenderCaps caps;
    RenderClear clear;
    RenderView view;
    bool has_view = false;
    bool debug_groups = true;  // r_debug_groups, sampled per frame so push/pop stay balanced
    u32 vsync_modified = 0;
    bool vsync = true;
    StageSlot stages[kRenderMaxStages];
    u8 sorted[kRenderMaxStages] = {};
    u32 sorted_count = 0;
    bool sort_dirty = false;
    u32 stage_sequence = 0;
    RenderStageId flush_stage = 0;
    RenderStageId overlay_stage = 0;
    RenderStats stats;
    RenderStats last_stats;
};

RenderState& rs() {
    static RenderState s;
    return s;
}

// --- graphics API validation ----------------------------------------------------

// tp_sokol gets SOKOL_DEBUG with GRIM_GFX_VALIDATION; sokol also enables it
// by itself when NDEBUG is not defined.
#if defined(GRIM_GFX_VALIDATION) || !defined(NDEBUG)
constexpr bool kSokolValidation = true;
#else
constexpr bool kSokolValidation = false;
#endif

// Lives for the whole process (render_gfx_exit_code runs after render_shutdown).
struct GfxValidation {
    std::atomic<u32> errors{0};
    bool strict = false;
    // Rate limiting of repeated messages (main thread): per key, the first
    // kGfxMaxRepeats are logged. When the table is full every message is logged.
    struct Seen {
        u64 key;
        u32 count;
    };
    Seen seen[64] = {};
    u32 seen_count = 0;
    u32 suppressed = 0;
};

GfxValidation& gv() {
    static GfxValidation v;
    return v;
}

// True when a message with `key` should be logged (and counts the repeat).
bool gfx_should_log(u64 key) {
    GfxValidation& v = gv();
    for (u32 i = 0; i < v.seen_count; ++i) {
        if (v.seen[i].key != key) continue;
        const u32 n = ++v.seen[i].count;
        if (n <= kGfxMaxRepeats) return true;
        ++v.suppressed;
        return false;
    }
    if (v.seen_count < GRIM_ARRAY_COUNT(v.seen)) v.seen[v.seen_count++] = GfxValidation::Seen{key, 1};
    return true;
}

GRIM_PRINTF_FMT(3, 0) void gfx_vreport(bool error, u64 key, const char* fmt, va_list args) {
    GfxValidation& v = gv();
    const u32 previous = error ? v.errors.fetch_add(1, std::memory_order_relaxed) : 0;
    if (!gfx_should_log(key)) return;
    char text[1024];
    std::vsnprintf(text, sizeof(text), fmt, args);
    if (!error) {
        log_warn("gfx validation warning: %s", text);
        return;
    }
    log_error("gfx validation error: %s", text);
    if (previous == 0 && v.strict) {
        log_error("gfx validation: first error above (-gfxstrict); the app exits with code %d",
                  kRenderGfxStrictExitCode);
    }
}

// --- sokol logging -----------------------------------------------------------

// Names of sokol's log items (also available in release builds, where sokol
// passes no message text).
#define _SG_LOGITEM_XMACRO(item, msg) #item,
const char* const kSgLogItemNames[] = {_SG_LOG_ITEMS};
#undef _SG_LOGITEM_XMACRO

void sokol_log(const char* tag, uint32_t level, uint32_t item, const char* message, uint32_t line, const char* file,
               void* user) {
    GRIM_UNUSED(tag);
    GRIM_UNUSED(file);
    GRIM_UNUSED(user);
    // SOKOL_DEBUG builds pass "ITEM_NAME: description"; others pass no text.
    const char* text = message ? message : (item < GRIM_ARRAY_COUNT(kSgLogItemNames) ? kSgLogItemNames[item] : "?");
    // Errors (validation layer in SOKOL_DEBUG builds, failed resource
    // creation in every build) and panics are counted validation errors.
    // tp_sokol is built with SOKOL_VALIDATE_NON_FATAL, so a failed check
    // logs its item at level 1 and sokol skips the call; a VALIDATION_FAILED
    // panic (other builds) follows an item that was already counted. Every
    // other panic is unrecoverable (sokol: continuing is undefined).
    switch (level) {
        case 0:
            if (item == SG_LOGITEM_VALIDATION_FAILED) {
                log_error("sokol_gfx: %s", text);
                break;
            }
            gfx_validation_error((u64{0x5000} << 32) | item, "sokol_gfx panic %s (sokol_gfx.h:%u)", text, line);
            log_fatal("sokol_gfx panic: %s (line %u)", text, line);
        case 1:
            gfx_validation_error((u64{0x5000} << 32) | item, "sokol_gfx %s (sokol_gfx.h:%u)", text, line);
            break;
        case 2: log_warn("sokol_gfx: %s", text); break;
        default: log_debug("sokol_gfx: %s", text); break;
    }
}

void* sokol_alloc(size_t size, void* user) {
    GRIM_UNUSED(user);
    return mem_alloc(size, kMemMinAlign, MemTag::Core);
}

void sokol_free(void* ptr, void* user) {
    GRIM_UNUSED(user);
    mem_free(ptr);
}

// --- stages -------------------------------------------------------------------

void rebuild_stage_order() {
    RenderState& s = rs();
    s.sorted_count = 0;
    for (u32 i = 0; i < kRenderMaxStages; ++i) {
        if (s.stages[i].active) s.sorted[s.sorted_count++] = static_cast<u8>(i);
    }
    // Insertion sort by (phase, order, sequence); at most 48 entries.
    for (u32 i = 1; i < s.sorted_count; ++i) {
        const u8 v = s.sorted[i];
        const StageSlot& a = s.stages[v];
        u32 j = i;
        while (j > 0) {
            const StageSlot& b = s.stages[s.sorted[j - 1]];
            const bool less = a.phase != b.phase ? a.phase < b.phase
                                                 : (a.order != b.order ? a.order < b.order : a.sequence < b.sequence);
            if (!less) break;
            s.sorted[j] = s.sorted[j - 1];
            --j;
        }
        s.sorted[j] = v;
    }
    s.sort_dirty = false;
}

StageSlot* stage_from_id(RenderStageId id) {
    if (id == 0) return nullptr;
    const u32 index = (id & 0xFFu) - 1u;
    const u32 generation = id >> 8;
    if (index >= kRenderMaxStages) return nullptr;
    StageSlot& slot = rs().stages[index];
    if (!slot.active || slot.generation != generation) return nullptr;
    return &slot;
}

void run_phase(RenderPhase phase, const RenderFrame& frame) {
    RenderState& s = rs();
    // Snapshot the order: stages may (un)register stages while running.
    u8 order[kRenderMaxStages];
    const u32 count = s.sorted_count;
    std::memcpy(order, s.sorted, count);
    for (u32 i = 0; i < count; ++i) {
        StageSlot& slot = s.stages[order[i]];
        if (!slot.active || !slot.enabled || slot.phase != phase || !slot.fn) continue;
        if (phase == RenderPhase::Main) {
            sg_apply_viewport(0, 0, frame.width, frame.height, true);
            sg_apply_scissor_rect(0, 0, frame.width, frame.height, true);
        }
        ProfileCounter* counter = slot.counter();
        // Tracy (GRIM_TRACY builds): one zone per stage, named after it.
        GRIM_PROFILE_SCOPE("render stage");
#if defined(TRACY_ENABLE)
        ZoneName(slot.name, std::strlen(slot.name));
#endif
        const u64 t0 = time_nanoseconds();
        render_push_debug_group(slot.name);
        slot.fn(frame, slot.user);
        render_pop_debug_group();
        if (counter) counter->add_nanoseconds(time_nanoseconds() - t0);
    }
}

void stage_2d_flush(const RenderFrame& frame, void* user);
void stage_overlay(const RenderFrame& frame, void* user);

// --- misc -------------------------------------------------------------------

void cmd_gfxinfo(const CmdArgs& args) {
    GRIM_UNUSED(args);
    RenderState& s = rs();
    if (!s.initialized) {
        log_info("renderer not running");
        return;
    }
    log_info("backend:   %s", s.info.name);
    log_info("renderer:  %s", s.info.renderer);
    log_info("vendor:    %s", s.info.vendor);
    log_info("version:   %s", s.info.version);
    log_info("drawable:  %dx%d, msaa %d, vsync %s, depth %s", s.width, s.height, s.caps.msaa_samples,
             s.vsync ? "on" : "off", s.info.depth_zero_to_one ? "0..1" : "-1..1");
    log_info("caps:      BC textures %s, max texture %d, max cube %d, base vertex %s",
             s.caps.bc_textures ? "yes" : "no", s.caps.max_texture_size, s.caps.max_cube_size,
             s.caps.base_vertex ? "yes" : "no");
    log_info("textures:  %u (%.2f MB estimated)", texture_count(),
             static_cast<f64>(texture_total_bytes()) / (1024.0 * 1024.0));
    log_info("validation: API %s (%s), sokol layer %s, strict %s, %u error(s)",
             backend_validation_active() ? "on" : "off", gfx_debug_requested() ? "-gfxdebug" : "-nogfxdebug",
             kSokolValidation ? "on" : "off", gv().strict ? "yes" : "no",
             render_gfx_error_count());
    u32 stages = 0;
    for (u32 i = 0; i < s.sorted_count; ++i) {
        const StageSlot& slot = s.stages[s.sorted[i]];
        static const char* const kPhase[] = {"pre", "main", "post"};
        log_info("stage %2u:  %-5s %5d %s%s", stages++, kPhase[static_cast<int>(slot.phase)], slot.order, slot.name,
                 slot.enabled ? "" : " (disabled)");
    }
}

ConCommand gfxinfo_cmd("gfxinfo", cmd_gfxinfo, "Prints the renderer, capabilities and render stages");

// r_gfx_selftest [sokol]: one deliberate validation error, so tests can prove
// that the detectors work (exit code 3 under -gfxstrict).
void cmd_gfx_selftest(const CmdArgs& args) {
    if (!rs().initialized) {
        log_warn("r_gfx_selftest: renderer not running");
        return;
    }
    const u32 before = render_gfx_error_count();
    if (str_iequal(args.argv(1), "sokol")) {
        if (!kSokolValidation) {
            log_warn("r_gfx_selftest: the sokol validation layer is not compiled in (GRIM_GFX_VALIDATION=OFF)");
            return;
        }
        // An immutable vertex buffer without initial data fails exactly one
        // check (VALIDATE_BUFFERDESC_EXPECT_DATA); the slot ends up FAILED.
        log_info("r_gfx_selftest: triggering one deliberate sokol_gfx validation error");
        sg_buffer_desc desc{};
        desc.size = 16;
        desc.label = "r_gfx_selftest";
        sg_destroy_buffer(sg_make_buffer(&desc));
    } else {
        if (!backend_validation_active()) {
            log_warn("r_gfx_selftest: API validation is off (-nogfxdebug, or no debug layer); nothing will detect "
                     "the error");
        }
        log_info("r_gfx_selftest: triggering one deliberate %s validation error", rs().info.name);
        backend_gfx_selftest();
        backend_poll_validation();
    }
    log_info("r_gfx_selftest: %u validation error(s) detected", render_gfx_error_count() - before);
}

ConCommand gfx_selftest_cmd("r_gfx_selftest", cmd_gfx_selftest,
                            "Triggers one deliberate graphics validation error: r_gfx_selftest [sokol] (tests "
                            "-gfxdebug / -gfxstrict; default: the GL / D3D11 API layer)",
                            CMD_CHEAT);

Vec4 parse_clear_color() {
    Vec4 c(0.08f, 0.08f, 0.1f, 1.0f);
    Tokenizer tok(r_clearcolor.view());
    Token t;
    f32* dst[3] = {&c.x, &c.y, &c.z};
    for (int i = 0; i < 3 && tok.next(&t); ++i) {
        f32 v = 0.0f;
        if (parse_f32(t.text, &v)) *dst[i] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    }
    return c;
}

void fill_caps() {
    RenderState& s = rs();
    const sg_features features = sg_query_features();
    const sg_limits limits = sg_query_limits();
    s.caps.bc_textures = sg_query_pixelformat(SG_PIXELFORMAT_BC1_RGBA).sample &&
                         sg_query_pixelformat(SG_PIXELFORMAT_BC3_RGBA).sample &&
                         sg_query_pixelformat(SG_PIXELFORMAT_BC4_R).sample;
    s.caps.max_texture_size = limits.max_image_size_2d;
    s.caps.max_cube_size = limits.max_image_size_cube;
    s.caps.base_vertex = features.draw_base_vertex;
    s.caps.base_instance = features.draw_base_instance;
    // sokol clamps anisotropy itself; GL reports support through the
    // extension, D3D11 FL 11_0 always has 16x.
    s.caps.anisotropic_filtering = true;
}

}  // namespace

namespace render_detail {

void gfx_validation_error(u64 key, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    gfx_vreport(true, key, fmt, args);
    va_end(args);
}

void gfx_validation_warning(u64 key, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    gfx_vreport(false, key, fmt, args);
    va_end(args);
}

const char* sg_backend_label(sg_backend backend) {
    switch (backend) {
        case SG_BACKEND_GLCORE: return "GL";
        case SG_BACKEND_GLES3: return "GLES3";
        case SG_BACKEND_D3D11: return "D3D11";
        case SG_BACKEND_METAL_MACOS: return "Metal";
        case SG_BACKEND_WGPU: return "WebGPU";
        case SG_BACKEND_VULKAN: return "Vulkan";
        case SG_BACKEND_DUMMY: return "dummy";
        default: return "?";
    }
}

void stats_add_uploaded(usize bytes) { rs().stats.uploaded_bytes += static_cast<u32>(bytes); }
void stats_add_streamed(usize bytes) { rs().stats.streamed_bytes += static_cast<u32>(bytes); }

}  // namespace render_detail

// ---------------------------------------------------------------------------
// Init / shutdown
// ---------------------------------------------------------------------------

bool render_init(const RenderConfig& config) {
    RenderState& s = rs();
    if (s.initialized) {
        log_warn("render: render_init called twice");
        return true;
    }
    if (!window_exists()) {
        log_error("render: render_init needs a window (window_create first)");
        return false;
    }

    gv().strict = cmdline_has("-gfxstrict");
    sg_environment env{};
    s.info = BackendInfo{};
    if (!backend_init(config, &env, &s.info)) return false;

    sg_desc desc{};
    desc.buffer_pool_size = config.buffer_pool;
    desc.image_pool_size = config.image_pool;
    desc.view_pool_size = config.view_pool;
    desc.sampler_pool_size = config.sampler_pool;
    desc.shader_pool_size = config.shader_pool;
    desc.pipeline_pool_size = config.pipeline_pool;
    desc.uniform_buffer_size = config.uniform_buffer_bytes;
    desc.logger.func = sokol_log;
    desc.allocator.alloc_fn = sokol_alloc;
    desc.allocator.free_fn = sokol_free;
    desc.environment = env;
    sg_setup(&desc);
    if (!sg_isvalid()) {
        log_error("render: sg_setup failed");
        backend_shutdown();
        return false;
    }
    backend_post_setup(&s.info);
    sg_enable_stats();

    s.caps = RenderCaps{};
    fill_caps();
    s.caps.msaa_samples = env.defaults.sample_count > 0 ? env.defaults.sample_count : 1;
    str_format(s.description, sizeof(s.description), "%s | %s | %s", s.info.name, s.info.renderer, s.info.version);
    log_info("render: %s", s.description);
    log_info("render: vendor %s; BC textures %s; max texture %d; msaa %d", s.info.vendor,
             s.caps.bc_textures ? "yes" : "no (CPU decode)", s.caps.max_texture_size, s.caps.msaa_samples);
    log_info("render: graphics API validation %s%s", backend_validation_active() ? "on" : "off",
             gv().strict ? ", strict (-gfxstrict)" : "");

    s.initialized = true;
    s.init_time = time_seconds();
    s.last_frame_time = s.init_time;
    s.frame_index = 0;
    s.clear = RenderClear{};
    s.vsync = config.vsync;
    s.vsync_modified = r_vsync.modified_count();
    backend_set_vsync(s.vsync);

    if (!textures_init() || !fonts_init() || !draw2d_init() || !debug_draw_init() || !screenshot_init()) {
        log_error("render: subsystem initialisation failed");
        render_shutdown();
        return false;
    }
    s.overlay_stage = render_register_stage("r_speeds", kRenderStageDebugOverlay, stage_overlay, nullptr);
    s.flush_stage = render_register_stage("2d", kRenderStage2DFlush, stage_2d_flush, nullptr);
    return true;
}

void render_shutdown() {
    RenderState& s = rs();
    if (!s.initialized) return;
    for (u32 i = 0; i < kRenderMaxStages; ++i) {
        StageSlot& slot = s.stages[i];
        if (slot.counter_live) {
            slot.counter()->~ProfileCounter();
            slot.counter_live = false;
        }
        slot.active = false;
        ++slot.generation;
    }
    s.sorted_count = 0;
    screenshot_shutdown();
    debug_draw_shutdown();
    draw2d_shutdown();
    fonts_shutdown();
    textures_shutdown();
    buffers_shutdown_all();
    sg_shutdown();
    backend_poll_validation();
    backend_shutdown();
    s.initialized = false;
    s.in_frame = false;
    const GfxValidation& v = gv();
    if (v.suppressed > 0) log_info("render: %u repeated validation message(s) were not logged", v.suppressed);
    log_info("render: shut down (%u graphics validation error(s))", render_gfx_error_count());
}

bool render_initialized() { return rs().initialized; }

void render_resize(i32 width, i32 height) {
    RenderState& s = rs();
    if (!s.initialized || width <= 0 || height <= 0) return;
    if (width == s.backend_width && height == s.backend_height) return;
    backend_resize(width, height);
    s.backend_width = width;
    s.backend_height = height;
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

const char* render_backend_name() { return rs().info.name[0] ? rs().info.name : "none"; }
const char* render_renderer_string() { return rs().info.renderer; }
const char* render_vendor_string() { return rs().info.vendor; }
const char* render_version_string() { return rs().info.version; }
const char* render_description() { return rs().description; }
bool render_depth_zero_to_one() { return rs().info.depth_zero_to_one; }
bool render_origin_top_left() { return rs().initialized && sg_query_features().origin_top_left; }
const RenderCaps& render_caps() { return rs().caps; }
i32 render_sample_count() { return rs().caps.msaa_samples; }

sg_pixel_format render_color_format() {
    return rs().initialized ? sg_query_desc().environment.defaults.color_format : SG_PIXELFORMAT_NONE;
}

sg_pixel_format render_depth_format() {
    return rs().initialized ? sg_query_desc().environment.defaults.depth_format : SG_PIXELFORMAT_NONE;
}

f32 render_inv_gamma() {
    const f32 g = r_gamma.f();
    return g > 0.01f ? 1.0f / g : 1.0f;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

bool render_begin_frame() {
    RenderState& s = rs();
    if (!s.initialized) return false;
    if (s.in_frame) {
        log_warn("render: render_begin_frame without render_end_frame");
        render_end_frame();
    }
    s.frame_start_ns = time_nanoseconds();
    s.in_frame = true;
    ++s.frame_index;
    s.has_view = false;
    s.debug_groups = r_debug_groups.b();
    s.stats = RenderStats{};

    const f64 now = time_seconds();
    s.frame_time = now;

    if (r_vsync.modified_count() != s.vsync_modified) {
        s.vsync_modified = r_vsync.modified_count();
        s.vsync = r_vsync.b();
        window_set_vsync(s.vsync);
        backend_set_vsync(s.vsync);
    }

    i32 w = 0, h = 0;
    window_drawable_size(&w, &h);
    s.width = w;
    s.height = h;
    s.frame_drawable = w > 0 && h > 0;
    if (s.frame_drawable) render_resize(w, h);

    if (s.sort_dirty) rebuild_stage_order();
    textures_begin_frame();
    buffers_begin_frame();
    f64 frozen = 0.0;
    lights_begin_frame(render_time_frozen(&frozen) ? frozen : now - s.init_time);
    draw2d_begin_frame(w, h);
    return s.frame_drawable;
}

void render_end_frame() {
    RenderState& s = rs();
    if (!s.initialized || !s.in_frame) return;
    GRIM_PROFILE_COUNTER(g_counter_frame);

    RenderFrame frame;
    frame.index = s.frame_index;
    frame.time = s.frame_time - s.init_time;
    const f64 dt = s.frame_time - s.last_frame_time;
    frame.dt = static_cast<f32>(dt < 0.0 ? 0.0 : (dt > 0.25 ? 0.25 : dt));
    if (f64 frozen = 0.0; render_time_frozen(&frozen)) {
        frame.time = frozen;  // r_fixed_time: every stage sees the same clock, nothing advances
        frame.dt = 0.0f;
    }
    s.last_frame_time = s.frame_time;
    frame.width = s.width;
    frame.height = s.height;
    frame.view = s.has_view ? &s.view : nullptr;

    if (s.sort_dirty) rebuild_stage_order();

    // Uploads queued during the frame happen outside any pass.
    textures_flush_uploads();

    sg_swapchain swapchain{};
    const bool drawable = s.frame_drawable && backend_swapchain(s.width, s.height, &swapchain);
    if (drawable) {
        run_phase(RenderPhase::PrePass, frame);

        sg_pass pass{};
        pass.swapchain = swapchain;
        pass.label = "swapchain";
        const RenderClear& c = s.clear;
        pass.action.colors[0].load_action = c.color ? SG_LOADACTION_CLEAR : SG_LOADACTION_DONTCARE;
        const Vec4 color = c.use_clearcolor_cvar ? parse_clear_color() : c.color_value;
        pass.action.colors[0].clear_value = sg_color{color.x, color.y, color.z, color.w};
        pass.action.depth.load_action = c.depth ? SG_LOADACTION_CLEAR : SG_LOADACTION_DONTCARE;
        pass.action.depth.clear_value = c.depth_value;
        pass.action.stencil.load_action = c.stencil ? SG_LOADACTION_CLEAR : SG_LOADACTION_DONTCARE;
        pass.action.stencil.clear_value = c.stencil_value;
        render_push_debug_group("swapchain pass");
        sg_begin_pass(&pass);
        run_phase(RenderPhase::Main, frame);
        sg_end_pass();
        render_pop_debug_group();

        run_phase(RenderPhase::PostPass, frame);
        if (screenshot_pending()) screenshot_capture(s.width, s.height);
    }
    sg_commit();
    if (drawable) backend_present(s.vsync);
    backend_poll_validation();

    // sokol's counters for the frame that was just committed.
    const sg_stats st = sg_query_stats();
    const sg_frame_stats& f = st.prev_frame;
    s.stats.draw_calls = f.num_draw + f.num_draw_ex;
    s.stats.pipeline_binds = f.num_apply_pipeline;
    s.stats.bindings = f.num_apply_bindings;
    s.stats.uniform_updates = f.num_apply_uniforms;
    s.stats.passes = f.num_passes;
    s.stats.texture_binds = backend_texture_binds(f);
    s.stats.cpu_ms = static_cast<f64>(time_nanoseconds() - s.frame_start_ns) * 1e-6;
    s.last_stats = s.stats;
    s.in_frame = false;
    GRIM_PROFILE_FRAME_MARK();  // Tracy frame boundary: once per presented frame
}

bool render_in_frame() { return rs().in_frame; }

bool render_time_frozen(f64* seconds) {
    const f32 t = r_fixed_time.f();
    if (!(t >= 0.0f)) return false;
    if (seconds) *seconds = static_cast<f64>(t);
    return true;
}

u64 render_frame_index() { return rs().frame_index; }
i32 render_width() { return rs().width; }
i32 render_height() { return rs().height; }

void render_set_clear(const RenderClear& clear) { rs().clear = clear; }
const RenderClear& render_clear() { return rs().clear; }

// ---------------------------------------------------------------------------
// Graphics API validation
// ---------------------------------------------------------------------------

u32 render_gfx_error_count() { return gv().errors.load(std::memory_order_relaxed); }
bool render_gfx_strict() { return gv().strict; }
bool render_gfx_debug_active() { return rs().initialized && backend_validation_active(); }

int render_gfx_exit_code(int code) {
    const u32 errors = render_gfx_error_count();
    if (!gv().strict || errors == 0) return code;
    log_error("gfx validation: %u error(s) under -gfxstrict; exit code %d", errors, kRenderGfxStrictExitCode);
    return kRenderGfxStrictExitCode;
}

void render_push_debug_group(const char* name) {
    if (!rs().initialized || !rs().debug_groups) return;
    sg_push_debug_group(name ? name : "?");  // Metal only in the pinned sokol
    backend_push_debug_group(name);
}

void render_pop_debug_group() {
    if (!rs().initialized || !rs().debug_groups) return;
    sg_pop_debug_group();
    backend_pop_debug_group();
}

void render_set_view(const RenderView& view) {
    RenderState& s = rs();
    s.view = view;
    render_view_compute(&s.view, s.width, s.height, s.info.depth_zero_to_one);
    s.has_view = true;
}

// ---------------------------------------------------------------------------
// Stages
// ---------------------------------------------------------------------------

RenderStageId render_register_stage(const char* name, i32 order, RenderStageFn fn, void* user, RenderPhase phase) {
    RenderState& s = rs();
    if (!fn) return 0;
    for (u32 i = 0; i < kRenderMaxStages; ++i) {
        StageSlot& slot = s.stages[i];
        if (slot.active) continue;
        slot.active = true;
        slot.enabled = true;
        slot.name = name ? name : "stage";
        slot.order = order;
        slot.phase = phase;
        slot.fn = fn;
        slot.user = user;
        slot.sequence = s.stage_sequence++;
        slot.generation = (slot.generation + 1) & 0xFFFFFFu;
        if (slot.generation == 0) slot.generation = 1;
        new (slot.counter_storage) ProfileCounter(slot.name);
        slot.counter_live = true;
        s.sort_dirty = true;
        if (!s.in_frame) rebuild_stage_order();
        return (i + 1) | (slot.generation << 8);
    }
    log_error("render: stage table full (%u), cannot register '%s'", kRenderMaxStages, name ? name : "?");
    return 0;
}

void render_unregister_stage(RenderStageId id) {
    StageSlot* slot = stage_from_id(id);
    if (!slot) return;
    if (slot->counter_live) {
        slot->counter()->~ProfileCounter();
        slot->counter_live = false;
    }
    slot->active = false;
    slot->fn = nullptr;
    RenderState& s = rs();
    s.sort_dirty = true;
    if (!s.in_frame) rebuild_stage_order();
}

void render_set_stage_enabled(RenderStageId id, bool enabled) {
    if (StageSlot* slot = stage_from_id(id)) slot->enabled = enabled;
}

// ---------------------------------------------------------------------------
// Stats
// ---------------------------------------------------------------------------

RenderStats& render_stats() { return rs().stats; }
const RenderStats& render_stats_last() { return rs().last_stats; }

void render_draw(i32 base_element, i32 num_elements, i32 num_instances) {
    if (num_elements <= 0 || num_instances <= 0) return;
    sg_draw(base_element, num_elements, num_instances);
    rs().stats.triangles += static_cast<u32>(num_elements / 3) * static_cast<u32>(num_instances);
}

// ---------------------------------------------------------------------------
// Built-in stages
// ---------------------------------------------------------------------------

namespace {

void stage_overlay(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    if (r_speeds.i() > 0) rspeeds_draw_overlay(frame);
}

// Submits everything recorded with draw2d_* this frame (draw2d.cpp).
void stage_2d_flush(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(frame);
    GRIM_UNUSED(user);
    draw2d_flush();
}

}  // namespace

}  // namespace grim

// GL 4.1 core backend of the render core (SOKOL_GLCORE builds): the swapchain is the window's default framebuffer
// (object 0), presentation is SDL_GL_SwapWindow, and the few native GL calls (strings, screenshot readback) go through
// function pointers from the platform layer, so no GL headers or loader are needed outside sokol_gfx.
#include <cstring>

#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/platform/platform.h"
#include "engine/render/render_internal.h"

namespace grim::render_detail {
namespace {

using GLenum = unsigned int;
using GLint = int;
using GLsizei = int;
using GLuint = unsigned int;
using GLubyte = unsigned char;
using GLchar = char;
using GLboolean = unsigned char;

#if defined(_WIN32)
#define GRIM_GLAPI __stdcall
#else
#define GRIM_GLAPI
#endif

using PfnGetString = const GLubyte*(GRIM_GLAPI*)(GLenum name);
using PfnReadPixels = void(GRIM_GLAPI*)(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* data);
using PfnPixelStorei = void(GRIM_GLAPI*)(GLenum pname, GLint param);
using PfnBindBuffer = void(GRIM_GLAPI*)(GLenum target, GLuint buffer);
using PfnBindFramebuffer = void(GRIM_GLAPI*)(GLenum target, GLuint framebuffer);
using PfnReadBuffer = void(GRIM_GLAPI*)(GLenum mode);
using PfnGetError = GLenum(GRIM_GLAPI*)();
using PfnGetIntegerv = void(GRIM_GLAPI*)(GLenum pname, GLint* data);
using PfnGetStringi = const GLubyte*(GRIM_GLAPI*)(GLenum name, GLuint index);
using PfnEnable = void(GRIM_GLAPI*)(GLenum cap);
using GlDebugProc = void(GRIM_GLAPI*)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                                      const GLchar* message, const void* user);
using PfnDebugMessageCallback = void(GRIM_GLAPI*)(GlDebugProc callback, const void* user);
using PfnDebugMessageControl = void(GRIM_GLAPI*)(GLenum source, GLenum type, GLenum severity, GLsizei count,
                                                 const GLuint* ids, GLboolean enabled);
using PfnPushDebugGroup = void(GRIM_GLAPI*)(GLenum source, GLuint id, GLsizei length, const GLchar* message);
using PfnPopDebugGroup = void(GRIM_GLAPI*)();
using PfnGenQueries = void(GRIM_GLAPI*)(GLsizei n, GLuint* ids);
using PfnQueryCounter = void(GRIM_GLAPI*)(GLuint id, GLenum target);
using PfnGetQueryObjectiv = void(GRIM_GLAPI*)(GLuint id, GLenum pname, GLint* params);
using PfnGetQueryObjectui64v = void(GRIM_GLAPI*)(GLuint id, GLenum pname, u64* params);

constexpr GLenum kGlVendor = 0x1F00;
constexpr GLenum kGlRenderer = 0x1F01;
constexpr GLenum kGlVersion = 0x1F02;
constexpr GLenum kGlRgba = 0x1908;
constexpr GLenum kGlUnsignedByte = 0x1401;
constexpr GLenum kGlPackAlignment = 0x0D05;
constexpr GLenum kGlPackRowLength = 0x0D02;
constexpr GLenum kGlPixelPackBuffer = 0x88EB;
constexpr GLenum kGlReadFramebuffer = 0x8CA8;
constexpr GLenum kGlBack = 0x0405;
constexpr GLenum kGlExtensions = 0x1F03;
constexpr GLenum kGlMajorVersion = 0x821B;
constexpr GLenum kGlMinorVersion = 0x821C;
constexpr GLenum kGlNumExtensions = 0x821D;
constexpr GLenum kGlContextFlags = 0x821E;
constexpr GLint kGlContextFlagDebugBit = 0x0002;
constexpr GLenum kGlDebugOutput = 0x92E0;
constexpr GLenum kGlTimestamp = 0x8E28;
constexpr GLenum kGlQueryResult = 0x8866;
constexpr GLenum kGlQueryResultAvailable = 0x8867;
constexpr GLenum kGlDebugOutputSynchronous = 0x8242;
constexpr GLenum kGlDontCare = 0x1100;
constexpr GLenum kGlDebugSourceApplication = 0x824A;
constexpr GLenum kGlDebugTypeError = 0x824C;
constexpr GLenum kGlDebugSeverityHigh = 0x9146;
constexpr GLenum kGlDebugSeverityMedium = 0x9147;
constexpr GLenum kGlDebugSeverityLow = 0x9148;
constexpr GLenum kGlDebugSeverityNotification = 0x826B;
// r_gfx_selftest: not a glEnable capability, so glEnable raises GL_INVALID_ENUM.
constexpr GLenum kGlSelftestInvalidCap = 0xFFFF;

// NOLINTBEGIN(readability-identifier-naming): each member is named after the gl* function it points to
struct GlFunctions {
    PfnGetString GetString = nullptr;
    PfnReadPixels ReadPixels = nullptr;
    PfnPixelStorei PixelStorei = nullptr;
    PfnBindBuffer BindBuffer = nullptr;
    PfnBindFramebuffer BindFramebuffer = nullptr;
    PfnReadBuffer ReadBuffer = nullptr;
    PfnGetError GetError = nullptr;
    PfnGetIntegerv GetIntegerv = nullptr;
    PfnGetStringi GetStringi = nullptr;
    PfnEnable Enable = nullptr;
    PfnDebugMessageCallback DebugMessageCallback = nullptr;
    PfnDebugMessageControl DebugMessageControl = nullptr;
    PfnPushDebugGroup PushDebugGroup = nullptr;
    PfnPopDebugGroup PopDebugGroup = nullptr;
    PfnGenQueries GenQueries = nullptr;
    PfnQueryCounter QueryCounter = nullptr;
    PfnGetQueryObjectiv GetQueryObjectiv = nullptr;
    PfnGetQueryObjectui64v GetQueryObjectui64v = nullptr;
};
// NOLINTEND(readability-identifier-naming)

GlFunctions g_gl;
i32 g_samples = 1;

struct GpuClock {
    GLuint queries[kGpuFrames][kMaxGpuMarks] = {};
    u32 used[kGpuFrames] = {};
    u32 ring = 0;
};
GpuClock g_clock;

enum class GlValidation : u8 {
    Off,          // -nogfxdebug
    DebugOutput,  // KHR_debug callback
    GetError,     // no KHR_debug: glGetError polled once per frame
};
GlValidation g_validation = GlValidation::Off;
bool g_debug_groups = false;  // glPush/PopDebugGroup usable

template <typename T>
void load(T* fn, const char* name) {
    *fn = reinterpret_cast<T>(gl_get_proc_address(name));
}

void copy_gl_string(GLenum name, char* out, usize cap) {
    const GLubyte* s = g_gl.GetString ? g_gl.GetString(name) : nullptr;
    str_copy(out, cap, s ? reinterpret_cast<const char*>(s) : "unknown");
}

const char* debug_source_name(GLenum source) {
    switch (source) {
        case 0x8246: return "API";
        case 0x8247: return "window system";
        case 0x8248: return "shader compiler";
        case 0x8249: return "third party";
        case 0x824A: return "application";
        default: return "other";
    }
}

const char* debug_type_name(GLenum type) {
    switch (type) {
        case 0x824C: return "error";
        case 0x824D: return "deprecated";
        case 0x824E: return "undefined behaviour";
        case 0x824F: return "portability";
        case 0x8250: return "performance";
        case 0x8268: return "marker";
        default: return "other";
    }
}

const char* debug_severity_name(GLenum severity) {
    switch (severity) {
        case kGlDebugSeverityHigh: return "high";
        case kGlDebugSeverityMedium: return "medium";
        case kGlDebugSeverityLow: return "low";
        default: return "notification";
    }
}

// KHR_debug callback. Synchronous output: runs on the main thread inside the
// offending GL call, so the log line follows the call that caused it.
void GRIM_GLAPI debug_callback(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                               const GLchar* message, const void* user) {
    GRIM_UNUSED(user);
    if (severity == kGlDebugSeverityNotification) return;
    const int len = message ? (length >= 0 ? static_cast<int>(length) : static_cast<int>(std::strlen(message))) : 0;
    const char* text = message ? message : "";
    // Rate-limit key: (source, type, id); the high bit keeps GL keys apart from sokol / D3D11 keys.
    const u64 key = (u64{1} << 63) | (static_cast<u64>(source & 0xFFFFu) << 48) |
                    (static_cast<u64>(type & 0xFFFFu) << 32) | static_cast<u64>(id);
    const bool error =
        type == kGlDebugTypeError || severity == kGlDebugSeverityHigh || severity == kGlDebugSeverityMedium;
    if (error) {
        gfx_validation_error(key, "GL %s %s id %u (%s): %.*s", debug_source_name(source), debug_type_name(type), id,
                             debug_severity_name(severity), len, text);
    } else {
        gfx_validation_warning(key, "GL %s %s id %u (%s): %.*s", debug_source_name(source), debug_type_name(type), id,
                               debug_severity_name(severity), len, text);
    }
}

bool has_extension(const char* name) {
    if (!g_gl.GetIntegerv || !g_gl.GetStringi) return false;
    GLint count = 0;
    g_gl.GetIntegerv(kGlNumExtensions, &count);
    for (GLint i = 0; i < count; ++i) {
        const GLubyte* ext = g_gl.GetStringi(kGlExtensions, static_cast<GLuint>(i));
        if (ext && std::strcmp(reinterpret_cast<const char*>(ext), name) == 0) return true;
    }
    return false;
}

// Drains the GL error flags; returns the first error (0 = none).
GLenum drain_gl_errors() {
    if (!g_gl.GetError) return 0;
    GLenum first = 0;
    for (int i = 0; i < 16; ++i) {  // bounded: a lost context may report errors forever
        const GLenum err = g_gl.GetError();
        if (err == 0) break;
        if (first == 0) first = err;
    }
    return first;
}

// Called after the context is current and before sg_setup, so sokol's own
// GL setup is validated too.
void setup_validation() {
    g_validation = GlValidation::Off;
    g_debug_groups = false;
    GLint major = 0, minor = 0, flags = 0;
    if (g_gl.GetIntegerv) {
        g_gl.GetIntegerv(kGlMajorVersion, &major);
        g_gl.GetIntegerv(kGlMinorVersion, &minor);
        g_gl.GetIntegerv(kGlContextFlags, &flags);
    }
    // Check the version / extension before trusting the function pointers:
    // GLX returns non-null addresses for any name.
    const bool khr_debug = major > 4 || (major == 4 && minor >= 3) || has_extension("GL_KHR_debug");
    if (khr_debug) {
        load(&g_gl.DebugMessageCallback, "glDebugMessageCallback");
        load(&g_gl.DebugMessageControl, "glDebugMessageControl");
        load(&g_gl.PushDebugGroup, "glPushDebugGroup");
        load(&g_gl.PopDebugGroup, "glPopDebugGroup");
    }
    g_debug_groups = g_gl.PushDebugGroup && g_gl.PopDebugGroup;
    if (!gfx_debug_requested()) return;

    const bool debug_context = (flags & kGlContextFlagDebugBit) != 0;
    if (khr_debug && g_gl.DebugMessageCallback && g_gl.DebugMessageControl && g_gl.Enable) {
        g_gl.Enable(kGlDebugOutput);
        g_gl.Enable(kGlDebugOutputSynchronous);
        g_gl.DebugMessageControl(kGlDontCare, kGlDontCare, kGlDebugSeverityNotification, 0, nullptr, 0);
        g_gl.DebugMessageCallback(debug_callback, nullptr);
        g_validation = GlValidation::DebugOutput;
        log_info("render: GL debug output on (KHR_debug, synchronous, %s context)",
                 debug_context ? "debug" : "non-debug");
    } else {
        g_validation = GlValidation::GetError;
        log_info(
            "render: GL %d.%d has no KHR_debug (e.g. macOS GL 4.1 core); -gfxdebug polls glGetError once per "
            "frame instead",
            major, minor);
    }
    drain_gl_errors();  // start clean
}

}  // namespace

bool backend_init(const RenderConfig& config, sg_environment* env, BackendInfo* info) {
    load(&g_gl.GetString, "glGetString");
    load(&g_gl.ReadPixels, "glReadPixels");
    load(&g_gl.PixelStorei, "glPixelStorei");
    load(&g_gl.BindBuffer, "glBindBuffer");
    load(&g_gl.BindFramebuffer, "glBindFramebuffer");
    load(&g_gl.ReadBuffer, "glReadBuffer");
    load(&g_gl.GetError, "glGetError");
    load(&g_gl.GetIntegerv, "glGetIntegerv");
    load(&g_gl.GetStringi, "glGetStringi");
    load(&g_gl.Enable, "glEnable");
    // OpenGL 3.3 and later
    load(&g_gl.GenQueries, "glGenQueries");
    load(&g_gl.QueryCounter, "glQueryCounter");
    load(&g_gl.GetQueryObjectiv, "glGetQueryObjectiv");
    load(&g_gl.GetQueryObjectui64v, "glGetQueryObjectui64v");
    if (!g_gl.GetString) {
        log_error("render: no current GL context (glGetString unavailable)");
        return false;
    }
    setup_validation();
    g_samples = config.msaa_samples > 1 ? config.msaa_samples : 1;
    env->defaults.color_format = SG_PIXELFORMAT_RGBA8;
    env->defaults.depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
    env->defaults.sample_count = g_samples;
    str_copy(info->name, sizeof(info->name), "GL");
    info->depth_zero_to_one = false;
    return true;
}

void backend_post_setup(BackendInfo* info) {
    copy_gl_string(kGlRenderer, info->renderer, sizeof(info->renderer));
    copy_gl_string(kGlVendor, info->vendor, sizeof(info->vendor));
    copy_gl_string(kGlVersion, info->version, sizeof(info->version));
}

void backend_shutdown() {
    if (g_validation == GlValidation::DebugOutput && g_gl.DebugMessageCallback) {
        g_gl.DebugMessageCallback(nullptr, nullptr);
    }
    g_validation = GlValidation::Off;
    g_debug_groups = false;
    g_gl = GlFunctions{};
    g_clock = GpuClock{};  // the queries go with the context
}

void backend_resize(i32 width, i32 height) {
    // The default framebuffer follows the window; nothing to recreate.
    GRIM_UNUSED(width);
    GRIM_UNUSED(height);
}

bool backend_swapchain(i32 width, i32 height, sg_swapchain* out) {
    if (width <= 0 || height <= 0) return false;
    *out = sg_swapchain{};
    out->width = width;
    out->height = height;
    out->sample_count = g_samples;
    out->color_format = SG_PIXELFORMAT_RGBA8;
    out->depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
    out->gl.framebuffer = 0;
    return true;
}

bool backend_present(bool vsync) {
    GRIM_UNUSED(vsync);  // the swap interval is set through window_set_vsync
    gl_swap_window();
    return true;
}

u32 backend_gpu_begin(u32 ring, u64 (&ns)[kMaxGpuMarks]) {
    GpuClock& c = g_clock;
    c.ring = ring;
    if (!g_gl.GenQueries || !g_gl.QueryCounter || !g_gl.GetQueryObjectiv || !g_gl.GetQueryObjectui64v) return 0;
    if (c.queries[ring][0] == 0) g_gl.GenQueries(static_cast<GLsizei>(kMaxGpuMarks), c.queries[ring]);
    const u32 count = c.used[ring];
    c.used[ring] = 0;
    if (count == 0) return 0;
    GLint ready = 0;
    g_gl.GetQueryObjectiv(c.queries[ring][count - 1], kGlQueryResultAvailable, &ready);
    if (!ready) return 0;
    for (u32 i = 0; i < count; ++i) g_gl.GetQueryObjectui64v(c.queries[ring][i], kGlQueryResult, &ns[i]);
    return count;
}

void backend_gpu_mark() {
    GpuClock& c = g_clock;
    if (c.queries[c.ring][0] == 0 || c.used[c.ring] == kMaxGpuMarks) return;
    g_gl.QueryCounter(c.queries[c.ring][c.used[c.ring]++], kGlTimestamp);
}

void backend_gpu_end() {}

void backend_set_vsync(bool vsync) { window_set_vsync(vsync); }

bool backend_read_pixels(i32 width, i32 height, u8* out) {
    if (!out || width <= 0 || height <= 0 || !g_gl.ReadPixels || !g_gl.PixelStorei) return false;
    if (g_gl.BindFramebuffer) g_gl.BindFramebuffer(kGlReadFramebuffer, 0);
    if (g_gl.ReadBuffer) g_gl.ReadBuffer(kGlBack);
    if (g_gl.BindBuffer) g_gl.BindBuffer(kGlPixelPackBuffer, 0);
    g_gl.PixelStorei(kGlPackAlignment, 1);
    g_gl.PixelStorei(kGlPackRowLength, 0);
    if (g_gl.GetError) {
        while (g_gl.GetError() != 0) {
        }
    }
    g_gl.ReadPixels(0, 0, width, height, kGlRgba, kGlUnsignedByte, out);
    const GLenum err = g_gl.GetError ? g_gl.GetError() : 0;
    g_gl.PixelStorei(kGlPackAlignment, 4);
    sg_reset_state_cache();  // we touched GL state behind sokol's back
    if (err != 0) {
        log_error("render: glReadPixels failed (GL error 0x%04x)", err);
        return false;
    }
    // GL rows are bottom-up: flip to top-first. Force opaque alpha (the back
    // buffer's alpha is whatever blending left there).
    const usize row = static_cast<usize>(width) * 4;
    u8* tmp = static_cast<u8*>(mem_alloc(row, kMemMinAlign, MemTag::Temp));
    if (!tmp) return false;
    for (i32 y = 0; y < height / 2; ++y) {
        u8* a = out + static_cast<usize>(y) * row;
        u8* b = out + static_cast<usize>(height - 1 - y) * row;
        std::memcpy(tmp, a, row);
        std::memcpy(a, b, row);
        std::memcpy(b, tmp, row);
    }
    mem_free(tmp);
    const usize total = row * static_cast<usize>(height);
    for (usize i = 3; i < total; i += 4) out[i] = 255;
    return true;
}

u32 backend_texture_binds(const sg_frame_stats& stats) { return stats.gl.num_bind_texture; }

bool backend_validation_active() { return g_validation != GlValidation::Off; }

void backend_poll_validation() {
    // With debug output the callback has reported everything already.
    if (g_validation != GlValidation::GetError) return;
    if (const GLenum err = drain_gl_errors(); err != 0) {
        gfx_validation_error(0xFFFF0000ull | err, "GL error 0x%04x (glGetError; no KHR_debug for details)", err);
    }
}

void backend_gfx_selftest() {
    if (!g_gl.Enable) return;
    g_gl.Enable(kGlSelftestInvalidCap);  // GL_INVALID_ENUM, reported by the debug callback
    backend_poll_validation();           // glGetError fallback
    drain_gl_errors();                   // never leave the error flag for sokol's debug checks
}

void backend_push_debug_group(const char* name) {
    if (g_debug_groups) g_gl.PushDebugGroup(kGlDebugSourceApplication, 0, -1, name ? name : "?");
}

void backend_pop_debug_group() {
    if (g_debug_groups) g_gl.PopDebugGroup();
}

}  // namespace grim::render_detail

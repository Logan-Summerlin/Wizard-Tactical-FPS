// GL 4.1 core backend of the render core (SOKOL_GLCORE builds): the
// swapchain is the window's default framebuffer (object 0), presentation is
// SDL_GL_SwapWindow, and the few native GL calls (strings, screenshot
// readback) go through function pointers from the platform layer, so no GL
// headers or loader are needed outside sokol_gfx.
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

struct GlFunctions {
    PfnGetString GetString = nullptr;
    PfnReadPixels ReadPixels = nullptr;
    PfnPixelStorei PixelStorei = nullptr;
    PfnBindBuffer BindBuffer = nullptr;
    PfnBindFramebuffer BindFramebuffer = nullptr;
    PfnReadBuffer ReadBuffer = nullptr;
    PfnGetError GetError = nullptr;
};

GlFunctions g_gl;
i32 g_samples = 1;

template <typename T>
void load(T* fn, const char* name) {
    *fn = reinterpret_cast<T>(gl_get_proc_address(name));
}

void copy_gl_string(GLenum name, char* out, usize cap) {
    const GLubyte* s = g_gl.GetString ? g_gl.GetString(name) : nullptr;
    str_copy(out, cap, s ? reinterpret_cast<const char*>(s) : "unknown");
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
    if (!g_gl.GetString) {
        log_error("render: no current GL context (glGetString unavailable)");
        return false;
    }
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

void backend_shutdown() { g_gl = GlFunctions{}; }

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

void backend_present(bool vsync) {
    GRIM_UNUSED(vsync);  // the swap interval is set through window_set_vsync
    gl_swap_window();
}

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

}  // namespace grim::render_detail

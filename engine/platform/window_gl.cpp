// GL backend of the platform window (SOKOL_GLCORE builds): an OpenGL 4.1
// core, forward-compatible context (ADR-0004: the floor required by the
// pinned sokol_gfx and sokol-shdc's glsl410 output) with a 24-bit depth /
// 8-bit stencil, double-buffered default framebuffer and optional MSAA.
// With -gfxdebug (gfx_debug_requested) the context is a debug context; the
// renderer installs the KHR_debug callback (render_backend_gl.cpp).
#include "engine/core/cmdline.h"
#include "engine/core/log.h"
#include "engine/platform/platform_internal.h"

namespace grim {
namespace platform_detail {
namespace {

SDL_GLContext g_context = nullptr;

}  // namespace

SDL_WindowFlags backend_window_flags() { return SDL_WINDOW_OPENGL; }

void backend_before_create(const WindowDesc& desc, i32 msaa_samples) {
    GRIM_UNUSED(desc);
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG |
                                                  (gfx_debug_requested() ? SDL_GL_CONTEXT_DEBUG_FLAG : 0));
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    // Grimoire renders in gamma space; never request an sRGB framebuffer.
    SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
    if (msaa_samples > 1) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, msaa_samples);
    } else {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    }
}

bool backend_after_create(const WindowDesc& desc, i32 msaa_samples) {
    GRIM_UNUSED(desc);
    WindowState& w = window_state();
    g_context = SDL_GL_CreateContext(w.window);
    if (!g_context) {
        log_error("platform: cannot create an OpenGL 4.1 core context%s: %s",
                  msaa_samples > 1 ? " with MSAA" : "", SDL_GetError());
        return false;
    }
    if (!SDL_GL_MakeCurrent(w.window, g_context)) {
        log_error("platform: SDL_GL_MakeCurrent failed: %s", SDL_GetError());
        SDL_GL_DestroyContext(g_context);
        g_context = nullptr;
        return false;
    }
    int major = 0, minor = 0, samples = 0;
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &major);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &minor);
    SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
    if (major < 4 || (major == 4 && minor < 1)) {
        log_error("platform: OpenGL %d.%d context; Grimoire needs 4.1 core (ADR-0004)", major, minor);
        SDL_GL_DestroyContext(g_context);
        g_context = nullptr;
        return false;
    }
    if (msaa_samples > 1 && samples < msaa_samples) {
        log_warn("platform: requested %dx MSAA, driver gave %d", msaa_samples, samples);
    }
    log_info("platform: OpenGL %d.%d core context%s", major, minor,
             gfx_debug_requested() ? " (debug context requested: -gfxdebug)" : "");
    return true;
}

void backend_destroy() {
    if (g_context) {
        SDL_GL_MakeCurrent(window_state().window, nullptr);
        SDL_GL_DestroyContext(g_context);
        g_context = nullptr;
    }
}

void backend_set_vsync(bool enabled) {
    if (!g_context) return;
    if (!SDL_GL_SetSwapInterval(enabled ? 1 : 0)) {
        // Common under Xvfb / remote X (no swap control); say it once.
        static bool warned = false;
        if (!warned) {
            warned = true;
            log_warn("platform: cannot set the swap interval (vsync %s): %s", enabled ? "on" : "off", SDL_GetError());
        }
    }
}

}  // namespace platform_detail

bool gl_swap_window() {
    SDL_Window* window = platform_detail::window_state().window;
    if (!window || !platform_detail::g_context) return false;
    return SDL_GL_SwapWindow(window);
}

void* gl_get_proc_address(const char* name) {
    if (!name || !platform_detail::g_context) return nullptr;
    return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}

bool gfx_debug_requested() {
#if defined(GRIM_GFX_VALIDATION)
    constexpr bool kDefault = true;
#else
    constexpr bool kDefault = false;
#endif
    if (cmdline_has("-nogfxdebug")) return false;
    return kDefault || cmdline_has("-gfxdebug");
}

}  // namespace grim

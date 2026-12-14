// D3D11 backend of the platform window (SOKOL_D3D11 builds). The window is a
// plain SDL window; engine/render creates the D3D11 device and the DXGI swap
// chain on window_native_handle() (render_backend_d3d11.cpp) and presents
// with the interval from window_vsync(). The GL entry points are no-ops.
// -gfxdebug (gfx_debug_requested) makes the renderer use the D3D11 debug layer.
#include "engine/core/cmdline.h"
#include "engine/platform/platform_internal.h"

namespace grim {
namespace platform_detail {

SDL_WindowFlags backend_window_flags() { return 0; }

void backend_before_create(const WindowDesc& desc, i32 msaa_samples) {
    GRIM_UNUSED(desc);
    GRIM_UNUSED(msaa_samples);
}

bool backend_after_create(const WindowDesc& desc, i32 msaa_samples) {
    GRIM_UNUSED(desc);
    GRIM_UNUSED(msaa_samples);
    return true;  // MSAA is a render target the renderer creates, never refused here
}

void backend_destroy() {}

void backend_set_vsync(bool enabled) { GRIM_UNUSED(enabled); }

}  // namespace platform_detail

bool gl_swap_window() { return false; }

void* gl_get_proc_address(const char* name) {
    GRIM_UNUSED(name);
    return nullptr;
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

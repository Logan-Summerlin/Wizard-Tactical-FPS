// Internal state shared by platform_sdl.cpp and the graphics-backend window
// files (window_gl.cpp / window_d3d11.cpp). Not part of the public API.
#pragma once

#include <SDL3/SDL.h>

#include "engine/platform/platform.h"

namespace grim::platform_detail {

struct WindowState {
    SDL_Window* window = nullptr;
    WindowMode mode = WindowMode::Windowed;
    i32 windowed_width = 1280;   // last requested windowed size (restored when leaving fullscreen)
    i32 windowed_height = 720;
    i32 msaa_samples = 1;        // obtained sample count (1 = off)
    bool vsync = true;
};

WindowState& window_state();

// --- Backend hooks (implemented once per graphics backend) ------------------

// Extra SDL_WindowFlags for the backend (SDL_WINDOW_OPENGL on GL).
SDL_WindowFlags backend_window_flags();
// Called before SDL_CreateWindow (GL: context attributes incl. MSAA).
void backend_before_create(const WindowDesc& desc, i32 msaa_samples);
// Called after SDL_CreateWindow (GL: creates the context and makes it
// current). Returns false on failure; the caller destroys the window and may
// retry without MSAA.
bool backend_after_create(const WindowDesc& desc, i32 msaa_samples);
// Called before SDL_DestroyWindow.
void backend_destroy();
// Applies the vsync preference (GL: swap interval).
void backend_set_vsync(bool enabled);

}  // namespace grim::platform_detail

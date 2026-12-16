// engine/platform: the client's window, graphics context/device handle, input
// events and user paths, implemented on SDL3 (ADR-0003). Only this module
// includes SDL headers; everything else talks to these Grimoire types.
//
// Lifetime (main thread only):
//
//   platform_init();                         // SDL video + events
//   grim::WindowDesc desc;  desc.width = 1280; ...
//   if (!grim::window_create(desc)) ...      // GL: also creates the GL 4.1
//                                            // core context and makes it current
//   render_init(...)                         // engine/render (sokol_gfx)
//   grim::Event e;
//   while (grim::platform_poll_event(&e)) { ... }
//   ...
//   gl_swap_window();                        // GL backend: called by render
//   window_destroy(); platform_shutdown();
//
// There is exactly one window. Graphics backend specifics live in
// window_gl.cpp (SOKOL_GLCORE builds: SDL_GL_* context, swap interval) and
// window_d3d11.cpp (D3D11 builds: the window is created without GL and the
// renderer builds its device and DXGI swap chain on window_native_handle()).
//
// Input model (PROJECT_PLAN 5.4, 5.9): every key, mouse button and wheel
// notch is a Key (keys.h) reported through KeyDown/KeyUp events. Mouse
// motion carries float deltas; in relative mode (set_relative_mouse(true))
// SDL3 reports raw, unaccelerated device counts, which is what
// m_yaw/m_pitch (0.022 deg/count) expect. Losing focus synthesises KeyUp for
// every held key so +commands are released.
#pragma once

#include "engine/core/cvar.h"
#include "engine/core/types.h"
#include "engine/platform/keys.h"

namespace grim {

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

// Initialises SDL (video + events). Safe to call twice. Returns false (and
// logs SDL's error) on failure.
bool platform_init();
void platform_shutdown();

// ---------------------------------------------------------------------------
// Application identity (ADR-0016)
// ---------------------------------------------------------------------------
// The engine names no game. The host application passes the identity of its
// project (game.gdf, engine/core/project.h) before it needs it; until then
// both default to kPlatformDefaultAppName.
//   app name: SDL's application name hint, the default window title and the
//             default message-box title. May be set before or after
//             platform_init().
//   user directory name: the single path segment SDL_GetPrefPath appends for
//             platform_user_dir(). Set it before calling platform_user_dir().
// Values longer than 63 bytes are truncated; nullptr or "" restores the
// default.
inline constexpr const char* kPlatformDefaultAppName = "Grimoire";
void platform_set_app_name(const char* name);
const char* platform_app_name();
void platform_set_user_dir_name(const char* name);
const char* platform_user_dir_name();

// ---------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------

enum class WindowMode : u8 {
    Windowed,    // decorated window of width x height
    Fullscreen,  // exclusive fullscreen at width x height (closest display mode)
    Borderless,  // borderless fullscreen at the desktop resolution
};

const char* window_mode_name(WindowMode mode);  // "windowed", "fullscreen", "borderless"

struct WindowDesc {
    const char* title = nullptr;  // nullptr: platform_app_name()
    i32 width = 1280;             // windowed size in screen coordinates
    i32 height = 720;
    WindowMode mode = WindowMode::Windowed;
    bool vsync = true;
    i32 msaa_samples = 0;  // 0 or 1 = off; 2, 4 or 8 (GL: default framebuffer MSAA;
                           // D3D11: the renderer creates the MSAA target)
    bool resizable = true;
    bool hidden = false;  // create without showing (tests, tools)
};

// Creates the window (and on GL the 4.1 core context, current on this
// thread). On GL, if the MSAA visual is unavailable the window is retried
// without MSAA (window_msaa_samples() reports what was obtained). Returns
// false and logs on failure.
bool window_create(const WindowDesc& desc);
void window_destroy();
bool window_exists();

// Size of the back buffer in pixels (differs from the window size on HiDPI).
// Writes 0 x 0 when there is no window or it is minimised.
void window_drawable_size(i32* width, i32* height);
bool window_is_minimized();

// Switches mode; width/height are used for Windowed (window size) and
// Fullscreen (display mode request); <= 0 keeps the current size.
bool window_set_mode(WindowMode mode, i32 width, i32 height);
bool window_has_focus();

// The sizes of the exclusive fullscreen modes of the window's display (the
// primary display before a window exists), smallest first, each size once
// (refresh rates and pixel densities folded). Writes at most `capacity` and
// returns how many were written; 0 when SDL reports no display.
struct DisplaySize {
    i32 width = 0;
    i32 height = 0;
};
u32 display_mode_sizes(DisplaySize* out, u32 capacity);

// MSAA sample count of the window's default framebuffer (GL) or the value
// requested at creation (D3D11, where the renderer owns the MSAA target).
// 1 when MSAA is off.
i32 window_msaa_samples();

// Native window handle: the HWND on Windows (needed by the D3D11 swap
// chain), nullptr on other platforms.
void* window_native_handle();

// Vsync preference. GL: applied immediately as the swap interval. D3D11:
// stored only; the renderer passes its own setting to Present.
void window_set_vsync(bool enabled);

// --- GL backend only (SOKOL_GLCORE builds; no-ops returning false/nullptr
// --- in D3D11 builds) ------------------------------------------------------
// Presents the back buffer (SDL_GL_SwapWindow).
bool gl_swap_window();
// GL function lookup for the few native calls the renderer makes
// (glGetString, glReadPixels) so no GL headers or loaders are needed outside
// sokol_gfx.
void* gl_get_proc_address(const char* name);

// Graphics API validation requested for this run: -gfxdebug / -nogfxdebug
// on the command line, default on in GRIM_GFX_VALIDATION builds. GL:
// window_create asks for a debug context and the renderer installs the
// KHR_debug callback; D3D11: the renderer creates the device with the debug
// layer (engine/render, render_gfx_error_count).
bool gfx_debug_requested();

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

enum class EventType : u8 {
    None,
    Quit,     // window closed / OS quit request
    KeyDown,  // key (incl. MOUSE1..5, MWHEELUP/DOWN); `repeat` for auto-repeat
    KeyUp,
    Text,           // UTF-8 text input (only while text_input_start() is active)
    MouseMotion,    // dx/dy: relative motion (raw counts in relative mode); x/y: cursor
    WindowResized,  // width/height: new drawable size in pixels
    FocusGained,
    FocusLost,
};

inline constexpr usize kEventTextCapacity = 32;  // bytes incl. NUL; longer input arrives as several events

struct Event {
    EventType type = EventType::None;
    Key key = KEY_NONE;   // KeyDown / KeyUp
    bool repeat = false;  // KeyDown auto-repeat
    f32 dx = 0.0f;        // MouseMotion: relative motion
    f32 dy = 0.0f;
    f32 x = 0.0f;  // MouseMotion / mouse keys: cursor position in window coordinates
    f32 y = 0.0f;
    i32 width = 0;  // WindowResized: drawable pixels
    i32 height = 0;
    char text[kEventTextCapacity] = {};  // Text: NUL-terminated UTF-8 (never split inside a code point)
};

// Returns the next pending event (false when the queue is empty). Call in a
// loop once per frame from the main thread.
bool platform_poll_event(Event* out);

// Current state of a key as seen through the events returned so far.
bool key_is_down(Key key);

// ---------------------------------------------------------------------------
// Mouse, text input, clipboard
// ---------------------------------------------------------------------------

// Relative mode hides and confines the cursor and reports raw deltas.
void set_relative_mouse(bool enabled);
bool relative_mouse();
// Relative motion as raw device counts (true, the default) or with the
// system's pointer speed and acceleration applied (false). Applies at once
// and may be called before platform_init().
void set_relative_mouse_raw(bool raw);

// Text events are produced only between start and stop (the console and chat
// fields turn it on; gameplay keeps it off so IMEs stay out of the way).
void text_input_start();
void text_input_stop();

// Copies the clipboard text (UTF-8, truncated to cap - 1) into out. Returns
// false when the clipboard is empty or unavailable.
bool clipboard_get(char* out, usize cap);

// ---------------------------------------------------------------------------
// Paths and dialogs
// ---------------------------------------------------------------------------

// Writable per-user directory without a trailing separator:
// SDL_GetPrefPath("", platform_user_dir_name()), e.g. ~/.local/share/<name>
// or %APPDATA%\<name> (created by SDL), unless an override is set.
// Returns false if it cannot be determined (or does not fit `cap`).
bool platform_user_dir(char* out, usize cap);
// Overrides platform_user_dir (e.g. from `-userdir <path>`); nullptr or ""
// clears the override. The directory is not created here (fs_init does).
void platform_set_user_dir_override(const char* dir);
// Directory of the executable without a trailing separator.
bool platform_exe_dir(char* out, usize cap);

// Blocking error dialog for fatal start-up errors (falls back to stderr when
// no dialog can be shown). Usable before platform_init(). A null title uses
// platform_app_name().
void platform_message_box(const char* title, const char* message);

// ---------------------------------------------------------------------------
// Cvars (ARCHIVE; read by the app when it creates the window)
// ---------------------------------------------------------------------------
extern Cvar vid_width;  // windowed / fullscreen width
extern Cvar vid_height;
extern Cvar vid_mode;  // 0 windowed, 1 fullscreen, 2 borderless

}  // namespace grim

// SDL3 implementation of the backend-independent platform layer: SDL init,
// window creation and modes, events and key mapping, mouse, text input,
// clipboard, paths and message boxes. Graphics-backend details are in
// window_gl.cpp / window_d3d11.cpp (see platform_internal.h).
#include <cstdio>
#include <cstring>

#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/log.h"
#include "engine/core/ring_buffer.h"
#include "engine/core/string_util.h"
#include "engine/platform/platform.h"
#include "engine/platform/platform_internal.h"

namespace grim {

Cvar vid_width("vid_width", "1280", CVAR_ARCHIVE, "Window width (windowed) or display mode width (fullscreen)", 320.0f,
               16384.0f);
Cvar vid_height("vid_height", "720", CVAR_ARCHIVE, "Window height (windowed) or display mode height (fullscreen)",
                240.0f, 16384.0f);
Cvar vid_mode("vid_mode", "0", CVAR_ARCHIVE, "Window mode: 0 windowed, 1 fullscreen, 2 borderless fullscreen", 0.0f,
              2.0f);

namespace {

void cmd_vid_apply(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (!window_exists()) {
        log_warn("vid_apply: no window");
        return;
    }
    const i32 mode = vid_mode.i();
    const WindowMode wm =
        mode == 1 ? WindowMode::Fullscreen : (mode == 2 ? WindowMode::Borderless : WindowMode::Windowed);
    if (window_set_mode(wm, vid_width.i(), vid_height.i())) {
        i32 w = 0, h = 0;
        window_drawable_size(&w, &h);
        log_info("vid_apply: %s, %d x %d pixels", window_mode_name(wm), w, h);
    }
}

ConCommand vid_apply_cmd("vid_apply", cmd_vid_apply, "Applies vid_mode, vid_width and vid_height to the window");

}  // namespace

namespace platform_detail {

WindowState& window_state() {
    static WindowState state;
    return state;
}

}  // namespace platform_detail

namespace {

struct PlatformState {
    bool initialized = false;
    bool relative_mouse = false;
    bool text_input = false;
    bool keys_down[KEY_COUNT] = {};
    // Events synthesised from one SDL event (wheel notches, split text,
    // focus-loss key releases) wait here and are returned before polling SDL.
    RingBuffer<Event, 512> pending;
    char user_dir_override[1024] = {};
    char app_name[64] = {};       // "" = kPlatformDefaultAppName
    char user_dir_name[64] = {};  // "" = kPlatformDefaultAppName
};

PlatformState& state() {
    static PlatformState s;
    return s;
}

// ---------------------------------------------------------------------------
// Key mapping
// ---------------------------------------------------------------------------

// Named keys by physical position (layout independent).
Key key_from_scancode_named(SDL_Scancode sc) {
    switch (sc) {
        case SDL_SCANCODE_GRAVE: return KEY_BACKQUOTE;  // console key on every layout
        case SDL_SCANCODE_TAB: return KEY_TAB;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_RETURN2: return KEY_ENTER;
        case SDL_SCANCODE_ESCAPE: return KEY_ESCAPE;
        case SDL_SCANCODE_SPACE: return KEY_SPACE;
        case SDL_SCANCODE_BACKSPACE: return KEY_BACKSPACE;
        case SDL_SCANCODE_UP: return KEY_UPARROW;
        case SDL_SCANCODE_DOWN: return KEY_DOWNARROW;
        case SDL_SCANCODE_LEFT: return KEY_LEFTARROW;
        case SDL_SCANCODE_RIGHT: return KEY_RIGHTARROW;
        case SDL_SCANCODE_LALT:
        case SDL_SCANCODE_RALT: return KEY_ALT;
        case SDL_SCANCODE_LCTRL:
        case SDL_SCANCODE_RCTRL: return KEY_CTRL;
        case SDL_SCANCODE_LSHIFT:
        case SDL_SCANCODE_RSHIFT: return KEY_SHIFT;
        case SDL_SCANCODE_F1: return KEY_F1;
        case SDL_SCANCODE_F2: return KEY_F2;
        case SDL_SCANCODE_F3: return KEY_F3;
        case SDL_SCANCODE_F4: return KEY_F4;
        case SDL_SCANCODE_F5: return KEY_F5;
        case SDL_SCANCODE_F6: return KEY_F6;
        case SDL_SCANCODE_F7: return KEY_F7;
        case SDL_SCANCODE_F8: return KEY_F8;
        case SDL_SCANCODE_F9: return KEY_F9;
        case SDL_SCANCODE_F10: return KEY_F10;
        case SDL_SCANCODE_F11: return KEY_F11;
        case SDL_SCANCODE_F12: return KEY_F12;
        case SDL_SCANCODE_INSERT: return KEY_INS;
        case SDL_SCANCODE_DELETE: return KEY_DEL;
        case SDL_SCANCODE_PAGEDOWN: return KEY_PGDN;
        case SDL_SCANCODE_PAGEUP: return KEY_PGUP;
        case SDL_SCANCODE_HOME: return KEY_HOME;
        case SDL_SCANCODE_END: return KEY_END;
        case SDL_SCANCODE_PAUSE: return KEY_PAUSE;
        case SDL_SCANCODE_CAPSLOCK: return KEY_CAPSLOCK;
        case SDL_SCANCODE_NUMLOCKCLEAR: return KEY_NUMLOCK;
        case SDL_SCANCODE_SCROLLLOCK: return KEY_SCROLLLOCK;
        case SDL_SCANCODE_PRINTSCREEN: return KEY_PRINTSCREEN;
        case SDL_SCANCODE_APPLICATION: return KEY_MENU;
        case SDL_SCANCODE_KP_7: return KEY_KP_HOME;
        case SDL_SCANCODE_KP_8: return KEY_KP_UPARROW;
        case SDL_SCANCODE_KP_9: return KEY_KP_PGUP;
        case SDL_SCANCODE_KP_4: return KEY_KP_LEFTARROW;
        case SDL_SCANCODE_KP_5: return KEY_KP_5;
        case SDL_SCANCODE_KP_6: return KEY_KP_RIGHTARROW;
        case SDL_SCANCODE_KP_1: return KEY_KP_END;
        case SDL_SCANCODE_KP_2: return KEY_KP_DOWNARROW;
        case SDL_SCANCODE_KP_3: return KEY_KP_PGDN;
        case SDL_SCANCODE_KP_ENTER: return KEY_KP_ENTER;
        case SDL_SCANCODE_KP_0: return KEY_KP_INS;
        case SDL_SCANCODE_KP_PERIOD: return KEY_KP_DEL;
        case SDL_SCANCODE_KP_DIVIDE: return KEY_KP_SLASH;
        case SDL_SCANCODE_KP_MINUS: return KEY_KP_MINUS;
        case SDL_SCANCODE_KP_PLUS: return KEY_KP_PLUS;
        case SDL_SCANCODE_KP_MULTIPLY: return KEY_KP_MULTIPLY;
        case SDL_SCANCODE_KP_EQUALS: return KEY_KP_EQUALS;
        default: return KEY_NONE;
    }
}

// US-layout character of a physical key, used when the active layout yields
// a keycode outside printable ASCII (e.g. an accented letter).
Key key_from_scancode_us(SDL_Scancode sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return static_cast<Key>('a' + (sc - SDL_SCANCODE_A));
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return static_cast<Key>('1' + (sc - SDL_SCANCODE_1));
    switch (sc) {
        case SDL_SCANCODE_0: return static_cast<Key>('0');
        case SDL_SCANCODE_MINUS: return KEY_MINUS;
        case SDL_SCANCODE_EQUALS: return KEY_EQUALS;
        case SDL_SCANCODE_LEFTBRACKET: return KEY_LEFTBRACKET;
        case SDL_SCANCODE_RIGHTBRACKET: return KEY_RIGHTBRACKET;
        case SDL_SCANCODE_BACKSLASH:
        case SDL_SCANCODE_NONUSBACKSLASH:
        case SDL_SCANCODE_NONUSHASH: return KEY_BACKSLASH;
        case SDL_SCANCODE_SEMICOLON: return KEY_SEMICOLON;
        case SDL_SCANCODE_APOSTROPHE: return KEY_APOSTROPHE;
        case SDL_SCANCODE_COMMA: return KEY_COMMA;
        case SDL_SCANCODE_PERIOD: return KEY_PERIOD;
        case SDL_SCANCODE_SLASH: return KEY_SLASH;
        default: return KEY_NONE;
    }
}

Key map_key(SDL_Scancode sc) {
    if (Key named = key_from_scancode_named(sc); named != KEY_NONE) return named;
    // Layout-aware character, unaffected by Shift (SDL_HINT_KEYCODE_OPTIONS
    // still applies: French number row and non-Latin layouts give 1..0/a..z).
    const SDL_Keycode kc = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, true);
    if (kc >= 33 && kc <= 126) return key_from_char(static_cast<char>(kc));
    return key_from_scancode_us(sc);
}

Key mouse_button_key(u8 button) {
    switch (button) {
        case SDL_BUTTON_LEFT: return KEY_MOUSE1;
        case SDL_BUTTON_RIGHT: return KEY_MOUSE2;
        case SDL_BUTTON_MIDDLE: return KEY_MOUSE3;
        case SDL_BUTTON_X1: return KEY_MOUSE4;
        case SDL_BUTTON_X2: return KEY_MOUSE5;
        default: return KEY_NONE;
    }
}

// ---------------------------------------------------------------------------
// Event helpers
// ---------------------------------------------------------------------------

void push_pending(const Event& e) {
    if (!state().pending.push_back(e)) {
        // 512 synthesised events in one frame means something is badly wrong
        // (a stuck wheel driver); dropping is better than blocking.
        static bool warned = false;
        if (!warned) {
            warned = true;
            log_warn("platform: event queue overflow, dropping synthesised events");
        }
    }
}

Event make_key_event(Key key, bool down, bool repeat) {
    Event e;
    e.type = down ? EventType::KeyDown : EventType::KeyUp;
    e.key = key;
    e.repeat = repeat;
    return e;
}

// Releases every held key (focus loss), so +commands do not stick.
void release_all_keys() {
    PlatformState& s = state();
    for (u32 k = 1; k < KEY_COUNT; ++k) {
        if (s.keys_down[k]) push_pending(make_key_event(static_cast<Key>(k), false, false));
    }
}

// Splits UTF-8 text into events of at most kEventTextCapacity - 1 bytes,
// never inside a code point.
void push_text(const char* text) {
    if (!text) return;
    usize len = std::strlen(text);
    const char* p = text;
    while (len > 0) {
        usize n = len < kEventTextCapacity - 1 ? len : kEventTextCapacity - 1;
        if (n < len) {
            // Back up to the start of a code point (continuation bytes are 10xxxxxx).
            while (n > 0 && (static_cast<u8>(p[n]) & 0xC0u) == 0x80u) --n;
            if (n == 0) n = len < kEventTextCapacity - 1 ? len : kEventTextCapacity - 1;  // malformed; split anyway
        }
        Event e;
        e.type = EventType::Text;
        std::memcpy(e.text, p, n);
        e.text[n] = '\0';
        push_pending(e);
        p += n;
        len -= n;
    }
}

// Converts one SDL event into zero or more pending Grimoire events.
void translate_event(const SDL_Event& ev) {
    PlatformState& s = state();
    switch (ev.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: {
            Event e;
            e.type = EventType::Quit;
            push_pending(e);
            break;
        }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const Key key = map_key(ev.key.scancode);
            if (key == KEY_NONE) break;
            push_pending(make_key_event(key, ev.key.down, ev.key.repeat));
            break;
        }
        case SDL_EVENT_TEXT_INPUT:
            if (s.text_input) push_text(ev.text.text);
            break;
        case SDL_EVENT_MOUSE_MOTION: {
            Event e;
            e.type = EventType::MouseMotion;
            e.dx = ev.motion.xrel;
            e.dy = ev.motion.yrel;
            e.x = ev.motion.x;
            e.y = ev.motion.y;
            push_pending(e);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const Key key = mouse_button_key(ev.button.button);
            if (key == KEY_NONE) break;
            Event e = make_key_event(key, ev.button.down, false);
            e.x = ev.button.x;
            e.y = ev.button.y;
            push_pending(e);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            // integer_y accumulates fractional (smooth) scrolling into whole
            // notches; each notch becomes a down + up pair.
            i32 notches = ev.wheel.integer_y;
            if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) notches = -notches;
            const Key key = notches > 0 ? KEY_MWHEELUP : KEY_MWHEELDOWN;
            i32 count = notches < 0 ? -notches : notches;
            if (count > 16) count = 16;  // clamp bursts
            for (i32 i = 0; i < count; ++i) {
                Event down = make_key_event(key, true, false);
                down.x = ev.wheel.mouse_x;
                down.y = ev.wheel.mouse_y;
                push_pending(down);
                Event up = down;
                up.type = EventType::KeyUp;
                push_pending(up);
            }
            break;
        }
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
            Event e;
            e.type = EventType::WindowResized;
            e.width = ev.window.data1;
            e.height = ev.window.data2;
            push_pending(e);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED: {
            Event e;
            e.type = EventType::FocusGained;
            push_pending(e);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_LOST: {
            release_all_keys();
            Event e;
            e.type = EventType::FocusLost;
            push_pending(e);
            break;
        }
        default: break;
    }
}

bool copy_path_without_trailing_separator(const char* path, char* out, usize cap) {
    if (!path || !out || cap == 0) return false;
    usize len = std::strlen(path);
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\')) --len;
    if (len + 1 > cap) {
        out[0] = '\0';
        return false;
    }
    std::memcpy(out, path, len);
    out[len] = '\0';
    // Forward slashes everywhere (fs accepts both; logs read better).
    for (usize i = 0; i < len; ++i) {
        if (out[i] == '\\') out[i] = '/';
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

bool platform_init() {
    PlatformState& s = state();
    if (s.initialized) return true;
    SDL_SetHint(SDL_HINT_APP_NAME, platform_app_name());
    SDL_SetHint(SDL_HINT_TIMER_RESOLUTION, "1");  // 1 ms sleeps on Windows (fps_max limiter)
    // Keep the window when alt-tabbing out of fullscreen (competitive players
    // tab out between rounds); the OS still minimises exclusive modes when needed.
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        log_error("platform: SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    const int version = SDL_GetVersion();
    log_info("platform: SDL %d.%d.%d, video driver '%s'", SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version),
             SDL_VERSIONNUM_MICRO(version), SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?");
    s.initialized = true;
    return true;
}

void platform_shutdown() {
    PlatformState& s = state();
    if (!s.initialized) return;
    window_destroy();
    SDL_Quit();
    s.initialized = false;
    s.relative_mouse = false;
    s.text_input = false;
    std::memset(s.keys_down, 0, sizeof(s.keys_down));
    s.pending.clear();
}

// ---------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------

const char* window_mode_name(WindowMode mode) {
    switch (mode) {
        case WindowMode::Windowed: return "windowed";
        case WindowMode::Fullscreen: return "fullscreen";
        case WindowMode::Borderless: return "borderless";
    }
    return "?";
}

namespace {

// Picks the display mode closest to width x height for exclusive fullscreen.
bool apply_fullscreen_mode(SDL_Window* window, i32 width, i32 height) {
    SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    if (display == 0) display = SDL_GetPrimaryDisplay();
    SDL_DisplayMode closest;
    if (SDL_GetClosestFullscreenDisplayMode(display, width, height, 0.0f, true, &closest)) {
        if (!SDL_SetWindowFullscreenMode(window, &closest)) {
            log_warn("platform: SDL_SetWindowFullscreenMode failed: %s", SDL_GetError());
            return false;
        }
        return true;
    }
    log_warn("platform: no fullscreen mode near %dx%d (%s); using the desktop mode", width, height, SDL_GetError());
    return SDL_SetWindowFullscreenMode(window, nullptr);
}

}  // namespace

u32 display_mode_sizes(DisplaySize* out, u32 capacity) {
    SDL_Window* window = platform_detail::window_state().window;
    SDL_DisplayID display = window ? SDL_GetDisplayForWindow(window) : 0;
    if (display == 0) display = SDL_GetPrimaryDisplay();
    if (display == 0) return 0;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &count);
    if (!modes) return 0;
    u32 n = 0;
    // Insertion into the sorted output (a display has a few dozen modes).
    for (int i = 0; i < count; ++i) {
        const DisplaySize size{modes[i]->w, modes[i]->h};
        u32 at = 0;
        while (at < n &&
               (out[at].width < size.width || (out[at].width == size.width && out[at].height < size.height))) {
            ++at;
        }
        const bool known = at < n && out[at].width == size.width && out[at].height == size.height;
        if (known || n >= capacity) continue;
        for (u32 j = n; j > at; --j) out[j] = out[j - 1];
        out[at] = size;
        ++n;
    }
    SDL_free(static_cast<void*>(modes));
    return n;
}

bool window_create(const WindowDesc& desc) {
    using namespace platform_detail;
    if (!platform_init()) return false;
    WindowState& w = window_state();
    if (w.window) {
        log_warn("platform: window_create called twice; destroying the old window");
        window_destroy();
    }

    const i32 width = desc.width > 0 ? desc.width : 1280;
    const i32 height = desc.height > 0 ? desc.height : 720;
    i32 msaa = desc.msaa_samples > 1 ? desc.msaa_samples : 1;
    if (msaa != 1 && msaa != 2 && msaa != 4 && msaa != 8) {
        log_warn("platform: unsupported MSAA sample count %d, using 4", msaa);
        msaa = 4;
    }

    SDL_WindowFlags flags = backend_window_flags() | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    if (desc.resizable) flags |= SDL_WINDOW_RESIZABLE;

    // Try with the requested MSAA first, then without (some GL drivers have
    // no multisampled visual for the default framebuffer).
    for (int attempt = 0; attempt < 2; ++attempt) {
        backend_before_create(desc, msaa);
        SDL_Window* window = SDL_CreateWindow(desc.title ? desc.title : platform_app_name(), width, height, flags);
        if (!window) {
            if (msaa > 1) {
                log_warn("platform: no %dx MSAA window (%s); retrying without MSAA", msaa, SDL_GetError());
                msaa = 1;
                continue;
            }
            log_error("platform: SDL_CreateWindow(%dx%d) failed: %s", width, height, SDL_GetError());
            return false;
        }
        w.window = window;
        if (!backend_after_create(desc, msaa)) {
            SDL_DestroyWindow(window);
            w.window = nullptr;
            if (msaa > 1) {
                log_warn("platform: retrying without MSAA");
                msaa = 1;
                continue;
            }
            return false;
        }
        break;
    }
    if (!w.window) return false;

    w.msaa_samples = msaa;
    w.windowed_width = width;
    w.windowed_height = height;
    w.mode = WindowMode::Windowed;
    window_set_vsync(desc.vsync);
    if (desc.mode != WindowMode::Windowed) window_set_mode(desc.mode, width, height);
    if (!desc.hidden) {
        SDL_ShowWindow(w.window);
        SDL_RaiseWindow(w.window);
    }
    SDL_SyncWindow(w.window);

    i32 dw = 0, dh = 0;
    window_drawable_size(&dw, &dh);
    log_info("platform: window %dx%d (%d x %d pixels), %s, msaa %d, vsync %s", width, height, dw, dh,
             window_mode_name(w.mode), msaa, w.vsync ? "on" : "off");
    return true;
}

void window_destroy() {
    using namespace platform_detail;
    WindowState& w = window_state();
    if (!w.window) return;
    if (state().text_input) SDL_StopTextInput(w.window);
    state().text_input = false;
    state().relative_mouse = false;
    backend_destroy();
    SDL_DestroyWindow(w.window);
    w.window = nullptr;
}

bool window_exists() { return platform_detail::window_state().window != nullptr; }

void window_drawable_size(i32* width, i32* height) {
    int w = 0, h = 0;
    SDL_Window* window = platform_detail::window_state().window;
    if (window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
        if (!SDL_GetWindowSizeInPixels(window, &w, &h)) w = h = 0;
    }
    if (width) *width = w;
    if (height) *height = h;
}

bool window_is_minimized() {
    SDL_Window* window = platform_detail::window_state().window;
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0;
}

bool window_set_mode(WindowMode mode, i32 width, i32 height) {
    using namespace platform_detail;
    WindowState& w = window_state();
    if (!w.window) return false;
    if (width > 0 && height > 0) {
        w.windowed_width = width;
        w.windowed_height = height;
    }
    bool ok = true;
    switch (mode) {
        case WindowMode::Windowed:
            ok = SDL_SetWindowFullscreen(w.window, false);
            SDL_SetWindowBordered(w.window, true);
            SDL_SetWindowSize(w.window, w.windowed_width, w.windowed_height);
            SDL_SetWindowPosition(w.window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            break;
        case WindowMode::Fullscreen:
            ok = apply_fullscreen_mode(w.window, w.windowed_width, w.windowed_height) &&
                 SDL_SetWindowFullscreen(w.window, true);
            break;
        case WindowMode::Borderless:
            // A null mode is SDL3's "fullscreen desktop" (borderless, no mode change).
            ok = SDL_SetWindowFullscreenMode(w.window, nullptr) && SDL_SetWindowFullscreen(w.window, true);
            break;
    }
    if (!ok) {
        log_warn("platform: switching to %s failed: %s", window_mode_name(mode), SDL_GetError());
        return false;
    }
    SDL_SyncWindow(w.window);
    w.mode = mode;
    return true;
}

bool window_has_focus() {
    SDL_Window* window = platform_detail::window_state().window;
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

i32 window_msaa_samples() { return platform_detail::window_state().msaa_samples; }

void* window_native_handle() {
    SDL_Window* window = platform_detail::window_state().window;
    if (!window) return nullptr;
    // Null on non-Windows platforms (the property is only set by the Win32 driver).
    return SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
}

void window_set_vsync(bool enabled) {
    platform_detail::window_state().vsync = enabled;
    if (platform_detail::window_state().window) platform_detail::backend_set_vsync(enabled);
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

bool platform_poll_event(Event* out) {
    PlatformState& s = state();
    if (!out || !s.initialized) return false;
    for (;;) {
        Event e;
        if (s.pending.pop_front(&e)) {
            // Track key state from what is handed out, so key_is_down agrees
            // with the event stream (repeats keep the key down).
            if (e.type == EventType::KeyDown) {
                s.keys_down[e.key] = true;
            } else if (e.type == EventType::KeyUp) {
                if (!s.keys_down[e.key]) {
                    // Spurious release (key was pressed before we had focus,
                    // or already released by focus loss): drop it.
                    continue;
                }
                s.keys_down[e.key] = false;
            }
            *out = e;
            return true;
        }
        SDL_Event ev;
        if (!SDL_PollEvent(&ev)) return false;
        translate_event(ev);
    }
}

bool key_is_down(Key key) { return key < KEY_COUNT && state().keys_down[key]; }

// ---------------------------------------------------------------------------
// Mouse, text input, clipboard
// ---------------------------------------------------------------------------

void set_relative_mouse(bool enabled) {
    PlatformState& s = state();
    SDL_Window* window = platform_detail::window_state().window;
    if (!window) {
        s.relative_mouse = false;
        return;
    }
    if (s.relative_mouse == enabled) return;
    if (!SDL_SetWindowRelativeMouseMode(window, enabled)) {
        log_warn("platform: relative mouse mode %s failed: %s", enabled ? "on" : "off", SDL_GetError());
        return;
    }
    s.relative_mouse = enabled;
}

bool relative_mouse() { return state().relative_mouse; }

void set_relative_mouse_raw(bool raw) { SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, raw ? "0" : "1"); }

void text_input_start() {
    PlatformState& s = state();
    SDL_Window* window = platform_detail::window_state().window;
    if (!window || s.text_input) return;
    if (SDL_StartTextInput(window)) s.text_input = true;
}

void text_input_stop() {
    PlatformState& s = state();
    SDL_Window* window = platform_detail::window_state().window;
    if (!window || !s.text_input) return;
    SDL_StopTextInput(window);
    s.text_input = false;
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

bool clipboard_get(char* out, usize cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!state().initialized || !SDL_HasClipboardText()) return false;
    char* text = SDL_GetClipboardText();
    if (!text) return false;
    str_copy(out, cap, text);
    // Do not cut a UTF-8 sequence in half when truncating.
    usize len = std::strlen(out);
    if (len == cap - 1) {
        while (len > 0 && (static_cast<u8>(out[len - 1]) & 0xC0u) == 0x80u) --len;
        if (len > 0 && (static_cast<u8>(out[len - 1]) & 0xC0u) == 0xC0u) --len;
        out[len] = '\0';
    }
    SDL_free(text);
    return out[0] != '\0';
}

// ---------------------------------------------------------------------------
// Paths and dialogs
// ---------------------------------------------------------------------------

void platform_set_app_name(const char* name) {
    PlatformState& s = state();
    str_copy(s.app_name, sizeof(s.app_name), name ? name : "");
    if (s.initialized) SDL_SetHint(SDL_HINT_APP_NAME, platform_app_name());
}

const char* platform_app_name() {
    const PlatformState& s = state();
    return s.app_name[0] ? s.app_name : kPlatformDefaultAppName;
}

void platform_set_user_dir_name(const char* name) {
    str_copy(state().user_dir_name, sizeof(state().user_dir_name), name ? name : "");
}

const char* platform_user_dir_name() {
    const PlatformState& s = state();
    return s.user_dir_name[0] ? s.user_dir_name : kPlatformDefaultAppName;
}

bool platform_user_dir(char* out, usize cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    PlatformState& s = state();
    if (s.user_dir_override[0]) return copy_path_without_trailing_separator(s.user_dir_override, out, cap);
    char* pref = SDL_GetPrefPath("", platform_user_dir_name());
    if (!pref) {
        log_warn("platform: SDL_GetPrefPath failed: %s", SDL_GetError());
        return false;
    }
    const bool ok = copy_path_without_trailing_separator(pref, out, cap);
    SDL_free(pref);
    return ok;
}

void platform_set_user_dir_override(const char* dir) {
    str_copy(state().user_dir_override, sizeof(state().user_dir_override), dir ? dir : "");
}

bool platform_exe_dir(char* out, usize cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    const char* base = SDL_GetBasePath();  // owned by SDL, trailing separator
    if (!base) return false;
    return copy_path_without_trailing_separator(base, out, cap);
}

void platform_message_box(const char* title, const char* message) {
    const char* t = title ? title : platform_app_name();
    const char* m = message ? message : "";
    std::fprintf(stderr, "%s: %s\n", t, m);
    SDL_Window* window = platform_detail::window_state().window;
    if (window) set_relative_mouse(false);
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, t, m, window)) {
        std::fprintf(stderr, "(message box unavailable: %s)\n", SDL_GetError());
    }
}

}  // namespace grim

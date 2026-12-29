// The game client. One process-wide client: a listen server (game/server's host driven at 64 Hz, NetServer over an
// in-process LoopbackTransport) and a NetClient on the other end of the loopback, with prediction, reconciliation,
// interpolation and events, exactly as a remote client sees a dedicated server (`connect <address>` uses ENet instead).
#pragma once

#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/platform/keys.h"
#include "engine/render/font.h"

namespace game {

using grim::f32;
using grim::f64;
using grim::i32;
using grim::u32;

struct ClientConfig {
    grim::FontHandle ui_font;        // console-style font (status lines, net_graph)
    grim::FontHandle hud_font;       // HUD numbers (Classic pixel font)
    bool audio = true;               // audio_init succeeded (sounds are played)
    grim::FixedString<64> title;     // the game's name (menus)
    grim::FixedString<128> version;  // name, version and build id (menu corner)
};

bool cl_init(const ClientConfig& config);
void cl_shutdown();

// Input routing (console closed). Relative mouse counts.
void cl_mouse_motion(f32 dx, f32 dy);
// A key (or mouse button) before the binds see it: the game's own menus (the menus of cl_menu.h, the buy menu) take
// what they use. `x`, `y`: the cursor in window coordinates. Returns true when consumed (the bind does not run).
bool cl_key_event(grim::Key key, bool down, f32 x, f32 y);
// The cursor position while relative mode is off (menus).
void cl_mouse_position(f32 x, f32 y);
// The window gained or lost the keyboard: held keys are released, `snd_mute_unfocused` takes effect.
void cl_focus_changed(bool focused);
// Once per frame, also without a map (menu music) or while nothing is drawn (a minimised window).
void cl_update_audio();
// True when the client wants relative mouse mode (a map is shown, no demo, no open menu or buy menu).
bool cl_wants_mouse();

// Simulation and networking for one frame of `dt` seconds (before rendering).
void cl_update(f64 dt);
// True when the client has a world to draw (else the app shows its title scene).
bool cl_has_world();
// Draws the frame: view, entities, viewmodel, effects, HUD. Between
// render_begin_frame and render_end_frame.
void cl_draw(i32 width, i32 height, f64 smoothed_ms);
// Draws the open menu over the game or the title scene (after cl_draw or the scene).
void cl_draw_menu(i32 width, i32 height);
// After render_end_frame and profile_counters_end_frame.
void cl_end_frame(f64 frame_ms);

// The app should exit (a command-line benchmark or timedemo finished).
bool cl_quit_requested();
// Process exit code the client asks for (0, or 1 after a failed command-line timedemo).
int cl_exit_code();
// -benchmap <name> [-benchseconds N].
void cl_queue_cmdline_benchmark(const char* map, f32 seconds);

}  // namespace game

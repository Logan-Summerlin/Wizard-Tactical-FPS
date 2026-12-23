// Free camera and world benchmark of the game client. The free camera is a noclip spectator view detached from the
// local player: it moves with the movement buttons (+forward ... +jump up, +duck down, +walk slow) at viewer_speed and
// turns with the mouse. No viewmodel is drawn in the free camera.
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/font.h"

namespace game {

using grim::f32;
using grim::f64;
using grim::i32;
using grim::u32;

void freecam_init(grim::FontHandle hud_font);
void freecam_shutdown();

// The client loaded a map into the world renderer (`map` is the client's BspMap, alive until freecam_map_unloaded).
// Places the camera at the spawn and deactivates the explicit free camera.
void freecam_map_loaded(const grim::BspMap& map, const char* name, f64 load_ms);
void freecam_map_unloaded();

// Cheats were taken away (a remote server without sv_cheats): turns off the free camera, the test lights, a frozen
// light style clock and a console benchmark (a -benchmap one is local and keeps running).
void freecam_revoke_cheats();

// Explicit free camera (setviewpos, `freecam 1`, a running benchmark).
bool freecam_active();
void freecam_set_active(bool active);

// Mouse look of the free camera (raw counts).
void freecam_mouse_motion(f32 dx, f32 dy);
// Moves the camera (buttons or the benchmark path) and adds the test lights.
// Call once per frame while a map is loaded, before the view is set.
void freecam_update(f32 dt);
void freecam_add_lights();
grim::Vec3 freecam_origin();
grim::Angles freecam_angles();
void freecam_set_view(grim::Vec3 origin, const grim::Angles& angles);

// Light style clock: lightstyle_time freezes it (-1 = live, the caller's clock).
// Returns the time to pass to render_set_lightstyle_time.
f64 freecam_lightstyle_time(f64 live_seconds);

// Status line (map, position, frame time) while the free camera is active,
// and the benchmark progress line. Draws nothing when cl_drawhud is 0.
void freecam_draw_status(i32 width, i32 height, f64 smoothed_ms);

// After render_end_frame (and profile_counters_end_frame): benchmark sample.
void freecam_end_frame(f64 frame_ms);
// True once a command-line benchmark finished.
bool freecam_quit_requested();
// -benchmap <name> [-benchseconds N]: loads the map, runs the benchmark and
// requests quit when done.
void freecam_queue_cmdline_benchmark(const char* map, f32 seconds);

}  // namespace game

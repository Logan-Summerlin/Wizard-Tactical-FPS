// Free camera and world benchmark of the game client (formerly the Spike A
// map viewer of the bootstrap executable; PROJECT_PLAN 19.1 Spike A).
//
// The free camera is a noclip spectator view detached from the local
// player: it moves with the movement buttons (+forward ... +jump up, +duck
// down, +walk slow) at viewer_speed and turns with the mouse. The client
// renders from it while it is active (setviewpos, `freecam 1`,
// benchmark_world) and while it has no player view yet (the camera then sits
// at the map's first info_player_* spawn, eye 28 above its origin), so the
// render test contract (tests/render/README.md section 2) keeps its meaning.
// No viewmodel is drawn in the free camera.
//
// Commands:
// Every command below except viewpos is a cheat (sv_cheats 1 on the listen
// server, or a remote server that allows cheats): they change what the
// player can see.
//   setviewpos x y z [pitch yaw]  places and activates the free camera (cheat)
//   viewpos                       prints "x y z pitch yaw" of the current view
//   freecam [0|1]                 toggles / sets the free camera (cheat while connected to a
//                                 remote server; a listen server grants it with sv_cheats 1)
//   testdlight [r g b] [radius]   adds a persistent dynamic light 64 units in front of the
//                                 camera (default orange 1 0.55 0.2, radius 300); `testdlight clear`
//   lightstyle_time <seconds>     freezes the light style clock (-1 = live)
//   lightstyle <n> [pattern]      shows or sets a light style pattern ('a'..'z')
//   model_offset <n> x y z [yaw] [hide]  moves / hides brush entity *n (render test; the
//                                 client's mover updates skip a brush model moved this way)
//   benchmark_world [seconds]     flies the benchmark path (see below), vsync off,
//                                 writes <userdir>/benchmarks/<map>.json
// Cvars: viewer_speed (400), benchmark_speed (400).
//
// Benchmark path: every info_player_* spawn point (eye height) and every
// light / light_spot entity of the map, ordered greedily by nearest
// neighbour from the first spawn (deterministic), flown at
// benchmark_speed (400 u/s) looking 256 units ahead, looping.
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

// The client loaded a map into the world renderer (`map` is the client's
// BspMap, alive until freecam_map_unloaded). Places the camera at the spawn
// and deactivates the explicit free camera.
void freecam_map_loaded(const grim::BspMap& map, const char* name, f64 load_ms);
void freecam_map_unloaded();

// Cheats were taken away (a remote server without sv_cheats): turns off the
// free camera, the test lights, a frozen light style clock and a console
// benchmark (a -benchmap one is local and keeps running).
void freecam_revoke_cheats();

// Explicit free camera (setviewpos, `freecam 1`, a running benchmark).
bool freecam_active();
void freecam_set_active(bool active);
bool freecam_benchmark_active();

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

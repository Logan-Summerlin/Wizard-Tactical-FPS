// Spike A map viewer and world benchmark for the bootstrap client
// (PROJECT_PLAN 19.1 Spike A: SDL3 + sokol_gfx rendering a TrenchBroom map
// compiled by ericw-tools, with lightmaps and PVS). Lifted into game/client
// later; kept self-contained here.
//
// Commands:
//   map <name>                 loads maps/<name>.gbsp through the VFS and spawns
//                              at the first info_player_start (eye 28 above its origin)
//   disconnect                 unloads the map (back to the bootstrap scene)
//   viewpos                    prints "x y z pitch yaw"
//   setviewpos x y z [pitch yaw]
//   testdlight [r g b] [radius]   adds a persistent dynamic light 64 units in front of
//                              the camera (default orange 1 0.55 0.2, radius 300);
//                              `testdlight clear` removes them
//   lightstyle_time <seconds>  freezes the light style clock (-1 = live)
//   lightstyle <n> [pattern]   shows or sets a light style pattern ('a'..'z')
//   model_offset <n> x y z [yaw] [hide]  moves / hides brush entity *n (test)
//   benchmark_world [seconds]  flies the benchmark path (see below), vsync off,
//                              writes <userdir>/benchmarks/<map>.json
//   +forward +back +moveleft +moveright +jump (up) +duck (down) +walk (slow)
//                              free-fly (noclip) movement, bound in default.cfg
// Cvars: viewer_speed (400), sensitivity / m_yaw / m_pitch (shared with the
// game client: looked up by name, created when missing), fov_desired,
// cl_drawhud (0 hides the status line; render test contract, tests/render).
//
// Benchmark path: every info_player_* spawn point (eye height) and every
// light / light_spot entity of the map, ordered greedily by nearest
// neighbour from the first spawn (deterministic), flown at
// benchmark_speed (400 u/s) looking 256 units ahead, looping.
#pragma once

#include "engine/core/types.h"
#include "engine/render/font.h"

namespace app {

using grim::f32;
using grim::f64;
using grim::i32;
using grim::u32;

void viewer_init(grim::FontHandle hud_font);
void viewer_shutdown();
bool viewer_map_loaded();

// Relative mouse motion (raw counts) while the console is closed.
void viewer_mouse_motion(f32 dx, f32 dy);
// Per frame, between a successful render_begin_frame and render_end_frame:
// moves the camera, sets the view, adds the test lights, records the HUD.
void viewer_frame(f32 dt, i32 width, i32 height, f64 smoothed_ms);
// After render_end_frame (and profile_counters_end_frame): benchmark sample.
void viewer_end_frame(f64 frame_ms);
// True once a command-line benchmark finished.
bool viewer_quit_requested();
// -benchmap <name> [-benchseconds N]: loads the map, runs the benchmark and
// requests quit when done.
void viewer_queue_cmdline_benchmark(const char* map, f32 seconds);

}  // namespace app

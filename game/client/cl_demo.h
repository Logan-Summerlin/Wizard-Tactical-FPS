// Demo playback of the game client: playdemo / timedemo (see cl_demo.cpp).
#pragma once

#include <string_view>

#include "game/client/cl_local.h"
#include "game/server/game_world.h"

namespace game {

// Registers timedemo / stopdemo and installs the client's viewer for
// game/server's `playdemo` (sv_set_demo_viewer).
void demo_init();
void demo_shutdown();
// Starts playing demos/<name>.gdem (timedemo: one tick per frame, report at
// the end). quit_when_done: request the app to exit at the end.
bool demo_start(std::string_view name, bool timedemo, bool quit_when_done);
void demo_stop();
bool demo_active();
bool demo_quit_requested();
// 1 when a command-line timedemo could not start (missing or refused demo), else 0.
int demo_exit_code();
// The tick demo_jump <text> asks for at tick `now`: "90" (seconds from the start), "+30", "-10". At least 1.
bool demo_jump_target(std::string_view text, u32 now, u32* out);
// The playback world (map binding of the world renderer), or nullptr.
const GameWorld* demo_world();
// Advances playback by dt (playdemo, unless paused) or by one tick (timedemo).
void demo_update(f64 dt, bool paused);
// Fills the frame to draw. False when no demo is active.
bool demo_frame(ClientFrame* frame);
// After render_end_frame: timedemo frame-time sample.
void demo_end_frame(f64 frame_ms);
// HUD status line ("" when no demo).
std::string_view demo_status();

}  // namespace game

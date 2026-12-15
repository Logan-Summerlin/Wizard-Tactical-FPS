// HUD cvars shared by the game client's files (the HUD itself: cl_local.h,
// cl_hud.cpp; layout per PROJECT_PLAN 13.1).
#pragma once

#include "engine/core/cvar.h"

namespace game {

// Render test contract (tests/render/README.md section 2): 0 hides every HUD
// element (the free camera's status line included); reference screenshots use 0.
extern grim::Cvar cl_drawhud;
// net_graph 0..3 (PROJECT_PLAN 8.11).
extern grim::Cvar net_graph;
// Speed readout under the crosshair (movement practice).
extern grim::Cvar cl_showspeed;
// Frame rate readout (top right).
extern grim::Cvar cl_showfps;

}  // namespace game

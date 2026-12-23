// HUD cvars shared by the game client's files (the HUD itself: cl_local.h, cl_hud.cpp).
#pragma once

#include "engine/core/cvar.h"

namespace game {

// Render test contract: 0 hides every HUD element (the free camera's status line included); reference screenshots use
// 0.
extern grim::Cvar cl_drawhud;
// net_graph 0..3.
extern grim::Cvar net_graph;
// Speed readout under the crosshair (movement practice).
extern grim::Cvar cl_showspeed;
// Frame rate readout (top right).
extern grim::Cvar cl_showfps;

}  // namespace game

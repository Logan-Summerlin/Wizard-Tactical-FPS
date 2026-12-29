// Debug views of the simulation in the running game: they draw the server's state, not what the client was told, so they
// work in local games (with sv_cheats 1) and in demos.
#pragma once

#include <string_view>

#include "engine/render/view.h"
#include "game/client/cl_local.h"

namespace game {

enum DebugView : u32 {
    kDebugHitboxes = 1u << 0,  // the boxes shots are tested against
    kDebugLagcomp = 1u << 1,   // the boxes where the last shot saw them
    kDebugShots = 1u << 2,     // the lines of the last shots
    kDebugTriggers = 1u << 3,  // triggers, buy zones, Nexus sites and other volumes
    kDebugNavmesh = 1u << 4,
    kDebugBots = 1u << 5,    // paths and goals
    kDebugEntity = 1u << 6,  // what is known about the entity under the crosshair
};

// The views named in `text`, separated by spaces or commas. The first unknown word goes to `unknown`.
u32 debug_views_of(std::string_view text, std::string_view* unknown);

// Records the 3D views of cl_debug. Before render_end_frame.
void debug_draw_views(const ClientFrame& frame, const grim::RenderView& view);
// Draws the text of the entity view.
void debug_draw_text();

}  // namespace game

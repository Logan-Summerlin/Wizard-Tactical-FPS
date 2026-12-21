// Ways across the navmesh other than the shortest (docs/design/bots.md 2 and 5).
//
// The Covenant's routes to a site: the shortest way from its spawn and the
// other lanes of the map that lead there. The Covenant's round plans send
// groups along different routes (bot_director.h); a bot on a route walks to
// the route's `via` point first.
//
//   BotSite site = ...;                       // letter, box and centre set
//   bot_derive_routes(world, covenant_spawn, &site);
//   for (u32 i = 0; i < site.route_count; ++i) use(site.route[i]);   // route[0]: the shortest
//
// A detour: the way around a character that stands on a bot's path and does
// not move (the navmesh does not know characters).
//
// Both make many path queries: routes once per map load, a detour only when
// a bot is stuck. Not for every tick.
#pragma once

#include "game/server/bot_annotations.h"

namespace game {

// Fills site->route and site->route_count (at least 1: without a path from `spawn` the one
// route stands at the spawn). `spawn`: the Covenant's spawn centre on the mesh.
void bot_derive_routes(const GameWorld& w, Vec3 spawn, BotSite* site);

// The way from `from` to `goal` around a character at `blocker`. `via` receives the point to
// walk to first: of the walks through one navmesh polygon centre near `from` that stay clear of
// the blocker, the shortest. False when there is none (the blocker stands in the only way).
bool bot_find_detour(const grim::NavMesh& nav, Vec3 from, Vec3 goal, Vec3 blocker, Vec3* via);
// As bot_find_detour, around something `clear` units wide (a wall across a corridor); `length`
// receives the walk's length.
bool bot_find_detour_clear(const grim::NavMesh& nav, Vec3 from, Vec3 goal, Vec3 blocker, f32 clear, Vec3* via,
                           f32* length);

}  // namespace game

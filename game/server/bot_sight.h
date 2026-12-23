// Bot sight (docs/design/bots.md 3 and 5): whether a bot sees an enemy, and which part of it.
// A character is looked for at three points: the eye, the chest and the shins.
//
//   if (bot_can_see(world, me, slot)) ...                       // the director's sight, ~10 Hz per bot
//   look_at(eye, bot_aim_point(world, me, slot, aim_head));     // the brain, while it fights
//
// A call traces up to four shots: not for every pair of players every tick.
#pragma once

#include "game/server/game_world.h"

namespace game {

// Whether `viewer` sees the player in `target_slot` now (bots.md 3): field of view, distance,
// blindness, a clear line to the head, the chest or the shins.
bool bot_can_see(const GameWorld& world, const PlayerComponent& viewer, u32 target_slot);
// Where a bot fighting `target_slot` aims (bots.md 5): the head (`head`) or the chest while that
// point is in clear sight of `viewer`'s eye, else the first of the points bot_can_see looks for
// (head, chest, shins) that is: a target behind low cover is shot where it shows. With none in
// sight (the target has just stepped out of view), the point asked for.
Vec3 bot_aim_point(const GameWorld& world, const PlayerComponent& viewer, u32 target_slot, bool head);

}  // namespace game

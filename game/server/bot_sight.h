// Bot sight: whether a bot sees an enemy, and which part of it. A character is looked for at three points: the eye, the
// chest and the shins.
#pragma once

#include "game/server/game_world.h"

namespace game {

// Whether `viewer` sees the player in `target_slot` now: field of view, distance, blindness, a clear line to the head,
// the chest or the shins.
bool bot_can_see(const GameWorld& world, const PlayerComponent& viewer, u32 target_slot);
// Where a bot fighting `target_slot` aims: the head (`head`) or the chest while that point is in clear sight of
// `viewer`'s eye, else the first of the points bot_can_see looks for (head, chest, shins) that is: a target behind low
// cover is shot where it shows.
Vec3 bot_aim_point(const GameWorld& world, const PlayerComponent& viewer, u32 target_slot, bool head);

}  // namespace game

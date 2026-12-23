// Cover for a Sunder bot under fire: the nearest place on the navmesh that the enemies in sight cannot see.
#pragma once

#include "game/server/bot_annotations.h"

namespace game {

// Where a bot standing at `feet` can stand out of sight of every point of `threats` (enemies' eyes) and still see
// `watch` (what it defends, at standing eye height): of the navmesh polygon centres within kCoverRange that queries use
// (NavMesh::poly_usable), that no threat sees at standing eye or waist height, that see `watch` and that lie no closer
// to any threat than the bot does, the one with the shortest walk (at most kCoverWalk).
bool bot_find_cover(const GameWorld& w, Vec3 feet, const Vec3* threats, u32 count, Vec3 watch, Vec3* cover);

inline constexpr f32 kCoverRange = 640.0f;  // straight distance a cover point lies within
inline constexpr f32 kCoverWalk = 800.0f;   // ... and walking distance

}  // namespace game

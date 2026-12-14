// world_collision: the one glue function between engine/bsp and
// engine/collision. engine/collision never includes engine/bsp (it takes
// spans of the .gbsp collision lumps), so the game builds its
// CollisionWorld from a loaded BspMap here.
//
//   grim::BspMap map;            GRIM_TRY(map.load(bytes));
//   grim::CollisionWorld world;  GRIM_TRY(game::build_world_collision(map, world));
//   game::CollisionPmoveWorld pworld(&world);
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/collision/collision.h"
#include "engine/core/memory.h"
#include "engine/core/result.h"

namespace game {

// View of the map's Planes, Brushes, BrushSides and Models lumps. Valid while
// `map` stays loaded.
grim::CollisionData collision_data_from_bsp(const grim::BspMap& map);

// Builds `world` from the map's collision lumps (validates them again, adds
// bevels, builds the BVHs; see docs/design/collision.md). Load-time only.
// Fails with ErrorCode::InvalidArgument if the map is not loaded.
grim::Status build_world_collision(const grim::BspMap& map, grim::CollisionWorld& world,
                                   grim::MemTag tag = grim::MemTag::Map);

}  // namespace game

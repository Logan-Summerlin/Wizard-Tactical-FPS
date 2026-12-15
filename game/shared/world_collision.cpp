// world_collision: CollisionWorld from a loaded BspMap (see world_collision.h).
#include "game/shared/world_collision.h"

namespace game {

grim::CollisionData collision_data_from_bsp(const grim::BspMap& map) {
    grim::CollisionData data;
    data.planes = map.planes();
    data.brushes = map.brushes();
    data.sides = map.brush_sides();
    data.models = map.models();
    return data;
}

grim::Status build_world_collision(const grim::BspMap& map, grim::CollisionWorld& world, grim::MemTag tag) {
    if (!map.loaded())
        return grim::make_error(grim::ErrorCode::InvalidArgument, "build_world_collision: map not loaded");
    const grim::Status st = world.build(collision_data_from_bsp(map), tag);
    if (!st) return grim::error_with_context(st.error(), "world collision");
    return {};
}

}  // namespace game

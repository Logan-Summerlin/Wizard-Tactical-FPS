// Collision brushes from the .map source (ericw-tools v0.18.1 writes an empty BRUSHLIST, so the bridge rebuilds brushes
// from the map). Axial bevel planes (kSideBevel) are added at the bounds for every axis direction that has no face
// plane.
#pragma once

#include <string>
#include <vector>

#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace grimc {

enum class EntityRole {
    World,            // worldspawn
    MergedIntoWorld,  // func_group / func_detail*: brushes join model 0
    SubModel,         // any other entity with brushes: model "*N"
    Point,            // no brushes
};
EntityRole entity_role(const MapEntity& e, size_t index);

struct CollisionSide {
    DPlane plane;
    bool bevel = false;
};

struct CollisionBrush {
    std::vector<CollisionSide> sides;
    DBounds bounds;
    u32 contents = 0;
    int entity = 0;  // source entity index
    int brush = 0;   // brush index inside the entity
    int line = 0;
};

struct CollisionModel {
    int entity = 0;  // source entity index (0 = worldspawn)
    std::string classname;
    std::vector<CollisionBrush> brushes;
    DBounds source_bounds;    // every valid brush incl. non-colliding ones (pairing check)
    bool has_origin = false;  // an origin brush was present
    DVec3 origin;             // centre of the origin brush
};

struct CollisionBuild {
    std::vector<CollisionModel> models;  // [0] = world, [k] = "*k" (qbsp numbering)
    int source_brushes = 0;
    int degenerate = 0;
    int excluded = 0;  // valid brushes that do not collide (hint, skip, origin, illusionary, ...)
    int bevels = 0;
};

// Polytope of a brush given its (outward) planes. Returns false when the
// brush is degenerate. `faces` receives the planes that bound a real face.
bool build_brush_polytope(const std::vector<DPlane>& planes, std::vector<DPlane>* faces, DBounds* bounds);

// Adds axial bevels (sides flagged bevel) for axis directions without a face.
int add_axial_bevels(CollisionBrush& brush);

// Collision contents of one brush from its textures (0 for "not a collision
// brush"); *is_origin is set for origin brushes.
u32 brush_texture_contents(const MapBrush& brush, const MaterialDb& materials, bool* is_origin);

CollisionBuild build_collision(const MapFile& map, const MaterialDb& materials);

}  // namespace grimc

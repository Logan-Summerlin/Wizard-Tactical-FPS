// Bot routes: content/maps/<map>.route.gdf (docs/design/game.md 11).
//
//   // lab_movement.route.gdf
//   route bhop {
//       description "Bunny-hop strip, lane 0, west to east"
//       loop        false
//       item        dagger           // item the bot holds (fastest: 250 u/s)
//       point  -384     0   0        // x y z [radius] [flags...]
//       point  -384 -1280   0  64 run
//       point  4400 -1280   0  96
//   }
//
// A point is a position on the floor: z is the FEET height (the floor the
// bot stands on), not the hull centre. radius (default 48) is the horizontal
// distance at which the point counts as reached. Flags: `run` (do not
// bunny-hop toward this point: doorways, stairs, tight turns), `jump` (jump
// when reaching it), `crouch` (crouch-jump: hold duck while airborne toward
// it), `walk` (walk toward it), `precise` (stop and settle on it).
//
// Parsing allocates (load time); a parsed RouteSet is fixed-size data.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "game/shared/game_types.h"

namespace game {

using grim::Vec3;

inline constexpr u32 kMaxRoutes = 16;
inline constexpr u32 kMaxRoutePoints = 128;
inline constexpr f32 kRouteDefaultRadius = 48.0f;

enum RoutePointFlags : u8 {
    kRouteRun = 1u << 0,
    kRouteJump = 1u << 1,
    kRouteCrouch = 1u << 2,
    kRouteWalk = 1u << 3,
    kRoutePrecise = 1u << 4,
};

struct RoutePoint {
    Vec3 pos;                           // feet position
    f32 radius = kRouteDefaultRadius;   // reach radius (horizontal)
    u8 flags = 0;                       // RoutePointFlags
};

struct Route {
    grim::FixedString<32> name;
    grim::FixedString<128> description;
    grim::FixedString<32> item;         // item to hold ("" = dagger)
    bool loop = false;
    u32 count = 0;
    RoutePoint points[kMaxRoutePoints];
};

class RouteSet {
public:
    // Parses route.gdf text. Malformed points are errors (with file:line);
    // more than kMaxRoutes routes or kMaxRoutePoints points are errors too.
    grim::Status parse(std::string_view text, const char* source_name);
    void clear() { count_ = 0; }
    u32 count() const { return count_; }
    const Route& at(u32 i) const { return routes_[i < count_ ? i : 0]; }
    const Route* find(std::string_view name) const;

private:
    Route routes_[kMaxRoutes];
    u32 count_ = 0;
};

}  // namespace game

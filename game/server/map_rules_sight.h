// Internal to the map rules (map_rules.cpp, map_rules_contact.cpp, map_rules_sight.cpp): route
// timing shared by the rule groups, and the groups the other two files add to a report.
// Callers use map_rules.h.
#pragma once

#include "game/server/map_rules.h"

namespace game {

inline constexpr u32 kMaxRouteCorners = 128;

// What a route query needs: the world, the annotations (choke hints) and the timed gates.
struct MapRouteContext {
    const GameWorld* w = nullptr;
    const BotAnnotations* a = nullptr;
    MapGate gates[kMaxMapGates];
    u32 gate_count = 0;
};

// Seconds along the direct navmesh path at `speed`, with the gates' waits; negative: no path.
f32 map_direct_seconds(const MapRouteContext& rc, Vec3 from, Vec3 to, f32 speed);
// The fastest of the direct path and the paths through each choke hint; negative: no path.
f32 map_fastest_seconds(const MapRouteContext& rc, Vec3 from, Vec3 to, f32 speed);

// The contested mid choke: the choke hint nearest to the middle between the two spawns (the
// annotations' mid point when the map has no choke hints).
Vec3 map_contested_choke(const BotAnnotations& a);

// first_contact_s, early_engagement_areas, engagement_areas, mid_detour_a_s, mid_detour_b_s.
void add_contact_checks(MapRulesReport& r, const MapRouteContext& rc, const MapRuleLimits& lim);
// longest_sightline_u, and long_sightline_lanes when lim.lanes_rule.
void add_sightline_checks(MapRulesReport& r, const GameWorld& w, const MapRuleLimits& lim);
// envelope_long_u, envelope_short_u.
void add_envelope_checks(MapRulesReport& r, const GameWorld& w, const MapRuleLimits& lim);
// spawn_sight_buy_zones, spawn_sight_early_reach.
void add_spawn_sight_checks(MapRulesReport& r, const MapRouteContext& rc, const MapRuleLimits& lim);

}  // namespace game

// SPELLSTRIKE's map rules (PROJECT_PLAN 14.1, 14.7; MVP_PLAN 4.4): the game's
// own checks of a compiled map, measured through the engine's loader and the
// map's navmesh. grimc validate checks what any project's map needs (budgets,
// light floor, entities); these rules know sites, spawns and rounds, so they
// are game code (docs/design/map-rules.md).
//
//   GameWorld w;  w.load_map("ashford_keep", cfg);
//   const MapRulesReport r = map_rules_check(w);
//   for (u32 i = 0; i < r.count; ++i) print(r.checks[i]);   // r.failures == 0: the map passes
//
// Timings are path lengths on the navmesh at MapRuleLimits::run_speed from a
// team's spawn centre to a site's centre, the fastest of the direct path and
// the paths through each choke hint. The contested mid choke is the choke hint
// nearest to the middle between the two spawns. A route that crosses a timed portcullis
// waits at it until the gate has risen far enough for a standing player
// (open_delay after the freeze time ends, then pass_height / speed).
// Runs once on a loaded map (tests, tools): it allocates nothing but does many
// traces (the sightline check), so it is not for the tick.
#pragma once

#include "engine/core/fixed_string.h"
#include "game/server/bot_annotations.h"
#include "game/server/game_world.h"

namespace game {

struct MapRuleLimits {
    f32 run_speed = 240.0f;                          // u/s: the plan's timings are at a rifle's run (PROJECT_PLAN 14.1)
    f32 covenant_min = 18.0f, covenant_max = 24.0f;  // Covenant spawn -> each Nexus (s)
    f32 warden_min = 7.0f, warden_max = 12.0f;       // Warden spawn -> each Nexus (s)
    f32 rotation_min = 12.0f, rotation_max = 18.0f;  // Nexus A <-> Nexus B (s)
    f32 mid_lead_min = 2.0f, mid_lead_max = 4.0f;    // the Wardens reach the mid choke this much earlier (s)
    f32 max_sightline = 4000.0f;                     // longest clear line between two standing eyes (u)
    f32 sightline_from = 2400.0f;                    // only pairs of points farther apart are traced
    f32 eye_height = 64.0f;                          // above the navmesh
    f32 pass_height = 72.0f;                         // a rising gate lets a standing player through
    f32 gate_margin = 24.0f;                         // the agent radius: a path this close to a gate is at it
};

inline constexpr u32 kMaxMapRuleChecks = 32;

struct MapRuleCheck {
    grim::FixedString<48> name;  // "covenant -> A (s)"
    f32 value = 0.0f;
    f32 lo = 0.0f;
    f32 hi = 0.0f;
    bool ok = false;
};

struct MapRulesReport {
    MapRuleCheck checks[kMaxMapRuleChecks];
    u32 count = 0;
    u32 failures = 0;
    Vec3 sightline_from;  // the ends of the longest sightline (eye positions)
    Vec3 sightline_to;
    // Adds a check: ok when lo <= value <= hi.
    void add(const char* name, f32 value, f32 lo, f32 hi);
    const MapRuleCheck* find(std::string_view name) const;
};

// A timed portcullis as the routes see it: where it stands closed and when it lets a player through.
struct MapGate {
    grim::Bounds box;         // closed, grown by MapRuleLimits::gate_margin
    f32 open_seconds = 0.0f;  // after the freeze time ends
};
inline constexpr u32 kMaxMapGates = 8;

// The timed portcullises of the map (func_portcullis without "starts open"). Returns the count.
u32 map_rule_gates(const GameWorld& w, const MapRuleLimits& lim, MapGate* out, u32 capacity);

// Seconds to walk the polyline `corners` at run speed, starting when the freeze time ends,
// waiting at every gate it crosses until the gate lets it through.
f32 map_route_seconds(const Vec3* corners, u32 count, const MapGate* gates, u32 gate_count, f32 run_speed);

// Every rule of the map (the world must be loaded, with a navmesh).
MapRulesReport map_rules_check(const GameWorld& w, const MapRuleLimits& lim = MapRuleLimits{});

}  // namespace game

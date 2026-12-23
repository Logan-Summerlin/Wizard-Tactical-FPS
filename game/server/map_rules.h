// SPELLSTRIKE's map rules (PREALPHA_PLAN 4.2, PROJECT_PLAN 14.7; MVP_PLAN
// 4.4): the game's own checks of a compiled map, measured through the
// engine's loader and the map's navmesh. grimc validate checks what any
// project's map needs (budgets, light floor, entities); these rules know
// sites, spawns and rounds, so they are game code (docs/design/map-rules.md).
//
//   GameWorld w;  w.load_map("ashford_keep", cfg);
//   const MapRulesReport r = map_rules_check(w, map_rule_limits(MapRuleSet::Prealpha));
//   map_rules_write(r, "ashford_keep", "prealpha", emit, user);   // one line per rule; r.failures == 0: pass
//
// Timings are path lengths on the navmesh at MapRuleLimits::run_speed from a
// team's spawn centre to a site's centre, the fastest of the direct path and
// the paths through each choke hint. The contested mid choke is the choke hint
// nearest to the middle between the two spawns. A route that crosses a timed
// portcullis waits at it until the gate has risen far enough for a standing
// player (open_delay after the freeze time ends, then pass_height / speed).
// The rush: with both teams running from the end of the freeze time, the first moment a player of
// each can see the other, and the separate areas in which the rushes meet (map_rules_contact.cpp).
// Sight is traced between standing eyes (eye_height above the navmesh);
// MapSight says which brushes a player sees through (gratings, windows,
// bars, doors that can open).
// Runs once on a loaded map (tests, tools, the `map_rules` command): it
// allocates a little (one byte per brush) and does many traces and path
// queries, so it is not for the tick.
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "game/server/bot_annotations.h"
#include "game/server/game_world.h"

namespace game {

// A closed range a measured value must lie in.
struct MapRuleBand {
    f32 lo = 0.0f;
    f32 hi = 0.0f;
};

// The named sets of limits. Prealpha: the five pre-alpha maps (PREALPHA_PLAN 4.2,
// compact since 2026-12-23), the default.
// Mvp: the MVP's numbers (PROJECT_PLAN 14.1) without the rules the pre-alpha added, for the MVP
// layout that stays in the tree as a test map.
enum class MapRuleSet : u8 { Prealpha, Mvp };

// What the rules measure and the bands they accept. The member defaults are the pre-alpha set;
// map_rule_limits() derives the others from it, so every value is written once.
struct MapRuleLimits {
    // How routes and sight are measured.
    f32 run_speed = 240.0f;        // u/s: the plan's timings are at a rifle's run (PROJECT_PLAN 14.1)
    f32 bhop_cap = 1.20f;          // sv_bhop_cap: both sides bunny-hop at run_speed x bhop_cap (288 u/s)
    f32 eye_height = 64.0f;        // above the navmesh
    f32 pass_height = 72.0f;       // a rising gate lets a standing player through
    f32 gate_margin = 24.0f;       // the agent radius: a path this close to a gate is at it
    f32 sightline_from = 1800.0f;  // only pairs of points farther apart are traced
    // Timings (s).
    MapRuleBand covenant{12.0f, 18.0f};  // Covenant spawn -> each Nexus
    MapRuleBand warden{5.0f, 10.0f};     // Warden spawn -> each Nexus
    MapRuleBand rotation{7.0f, 14.0f};   // Nexus A <-> Nexus B
    MapRuleBand mid_lead{0.0f, 2.5f};    // the Wardens reach the contested mid choke this much earlier
    // Sightlines (u).
    f32 max_sightline = 2800.0f;  // longest clear line between two standing eyes
    // Rules the MVP set leaves out.
    bool contact_rule = true;                  // where and when two rushing teams meet (map_rules_contact.cpp)
    MapRuleBand contact{7.0f, 10.0f};          // s: the first contact, and that of an early engagement area
    u32 min_early_areas = 2;                   // engagement areas whose contact lies in `contact`
    f32 contact_window_seconds = 15.0f;        // areas with a contact this early count ...
    MapRuleBand engagement_areas{3.0f, 5.0f};  // ... and this many of them there are
    f32 max_mid_detour = 4.0f;                 // s: a way to a site through the mid choke costs at most this much more
    bool bhop_rule = true;                     // the mid lead at run_speed x bhop_cap
    f32 bhop_lead_min = 0.0f;                  // s
    bool lanes_rule = true;                    // long sightlines that are distinct lanes
    f32 lane_from = 2200.0f;                   // u: a sightline this long is a long lane
    u32 max_lanes = 2;                         // distinct long lanes allowed
    f32 lane_radius = 512.0f;                  // u: both ends this close to a counted lane: the same lane
    bool envelope_rule = true;                 // the bounds of the playable navmesh
    MapRuleBand envelope_long{2800.0f, 4200.0f};   // u
    MapRuleBand envelope_short{2200.0f, 3500.0f};  // u
    bool spawn_sight_rule = true;                  // no sight between the spawns
    f32 early_reach_seconds = 7.0f;                // what the other team reaches this early is guarded
    f32 buy_zone_grid = 128.0f;                    // u: sample spacing inside a buy zone (at least)
};

MapRuleLimits map_rule_limits(MapRuleSet set);
// "prealpha" / "mvp".
const char* map_rule_set_name(MapRuleSet set);
// Parses a set name ("" is the default set); false when unknown.
bool map_rule_set_parse(std::string_view name, MapRuleSet* out);

inline constexpr u32 kMaxMapRuleChecks = 56;
inline constexpr f32 kMapRuleNoLimit = 1e9f;  // an upper bound that is no limit ("inf" in the report)

// Room for the coordinates of every engagement area.
using MapRuleDetail = grim::FixedString<384>;

struct MapRuleCheck {
    grim::FixedString<40> key;  // stable, machine-readable: "covenant_to_a_s"
    f32 value = 0.0f;
    f32 lo = 0.0f;
    f32 hi = 0.0f;
    bool ok = false;
    MapRuleDetail detail;  // where to look: coordinates of the offending pair, a sightline's ends
};

struct MapRulesReport {
    MapRuleCheck checks[kMaxMapRuleChecks];
    u32 count = 0;
    u32 failures = 0;
    // Adds a check: ok when lo <= value <= hi. Returns it (to add a detail), or nullptr when full.
    MapRuleCheck* add(const char* key, f32 value, f32 lo, f32 hi);
    MapRuleCheck* add(const char* key, f32 value, MapRuleBand band) { return add(key, value, band.lo, band.hi); }
    const MapRuleCheck* find(std::string_view key) const;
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

// Line of sight as a player has it at the start of a round. A brush is see-through when:
//   * any of its faces is alpha-tested ('{' textures: gratings, fences, leaded windows), or
//   * it belongs to a func_wall (windows, grates, walls toggled away), a func_portcullis (bars),
//     a func_breakable of material Glass, or a func_door that a player can open (touch or +use:
//     no targetname). A door with a targetname opens only when the map triggers it and counts
//     as closed.
// Everything else of the collision world (kMaskShot) blocks sight.
class MapSight {
public:
    explicit MapSight(const GameWorld& w);
    // True when nothing opaque lies between a and b.
    bool clear(Vec3 a, Vec3 b) const;
    // Whether brush `brush` (the .gbsp Brushes lump index) is see-through.
    bool see_through(i32 brush) const;

private:
    const GameWorld* w_;
    grim::Array<u8> open_;  // per brush: 1 = see-through
};

// Every rule of the map (the world must be loaded, with a navmesh).
MapRulesReport map_rules_check(const GameWorld& w, const MapRuleLimits& lim = MapRuleLimits{});

// The report as lines (no trailing newline), the format docs/design/map-rules.md 3 documents:
//   map_rules: map <map> limits <set>
//   map_rules: <key> = <value> [<lo>..<hi>] PASS|FAIL
//   map_rules: <key> detail: <text>
//   map_rules: PASS | map_rules: FAIL (<n> rule(s))
using MapRulesLineFn = void (*)(const char* line, void* user);
void map_rules_write(const MapRulesReport& r, std::string_view map, const char* set_name, MapRulesLineFn emit,
                     void* user);

// The pace of two rushes, for a picture (tools/ci/map_report.py): when each team can stand at each
// sampled place, and the engagement areas with the places from which the teams first see each other.
//   map_pace: place <x> <y> <z> covenant <s> wardens <s>
//   map_pace: area <x> <y> <z> contact <s> from <x> <y> <z> to <x> <y> <z>
void map_pace_write(const GameWorld& w, const MapRuleLimits& lim, MapRulesLineFn emit, void* user);

}  // namespace game

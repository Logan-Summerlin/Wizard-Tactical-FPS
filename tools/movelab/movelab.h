// movelab: Spike B movement lab (PROJECT_PLAN 7.8, 19.1 Phase 0 "Spike B:
// pmove in a box map"). Runs scripted pmove scenarios on a compiled map (or
// the built-in replica of lab_movement) and reports the movement metrics of
// docs/design/movement-metrics.md as Markdown.
//
//   movelab <map.gbsp> [--scenario all|jump|crouchjump|ledges|bhop|strafe|stairs|surf|ladder|water|accel|stop|slopes]
//           [--report out.md] [--item <speed>]
//   movelab --builtin [...]          (CollisionBuilder replica of lab_movement, no map needed)
//
// Map kinds (see MapKind): the entity lump decides. lab_movement is
// recognised by its worldspawn "message" ("lab_movement ...") or, failing
// that, by an info_teleport_destination named gap_start plus a func_ladder;
// its features are then placed from the layout constants (movelab::lab,
// mirroring tools/content_gen/mapgen/layouts/lab_movement.py) and every
// feature is verified by probing the collision world before it is used.
// gb_box is recognised by its "message" ("gb_box ..."); its ledges, ramps
// and stairs use gb_box.py's coordinates. Any other map runs the generic
// scenarios (jump, crouchjump, accel, stop, bhop) from its first
// info_player_start.
#pragma once

#include <string>
#include <vector>

#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"

namespace movelab {

enum class MapKind { Lab, Box, Generic };

struct LabContext {
    const game::PmoveWorld* world = nullptr;
    MapKind kind = MapKind::Generic;
    grim::Vec3 spawn;          // info_player_start origin (hull centre, 40 above the floor)
    float spawn_yaw = 0.0f;
    std::string map_name;      // for the report header
    game::MoveVars vars;       // defaults unless overridden
    float item_speed = 250.0f; // Dagger
};

// Scenario names accepted by run_scenarios ("all" = every one that applies).
const std::vector<std::string>& scenario_names();

// Runs the named scenarios and appends Markdown sections to `out`. Returns
// the number of scenarios that could not run (feature missing on the map).
int run_scenarios(const LabContext& ctx, const std::vector<std::string>& names, std::string& out);

// Classifies a map from its entity text and fills spawn/yaw.
MapKind classify_map(const char* entity_text, grim::Vec3* spawn, float* spawn_yaw);

}  // namespace movelab

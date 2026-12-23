// movelab: Spike B movement lab. Runs scripted pmove scenarios on a compiled map (or the built-in replica of
// lab_movement) and reports the movement metrics as Markdown.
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
    grim::Vec3 spawn;  // info_player_start origin (hull centre, 40 above the floor)
    float spawn_yaw = 0.0f;
    std::string map_name;       // for the report header
    game::MoveVars vars;        // defaults unless overridden
    float item_speed = 250.0f;  // Dagger
};

// Scenario names accepted by run_scenarios ("all" = every one that applies).
const std::vector<std::string>& scenario_names();

// Runs the named scenarios and appends Markdown sections to `out`. Returns
// the number of scenarios that could not run (feature missing on the map).
int run_scenarios(const LabContext& ctx, const std::vector<std::string>& names, std::string& out);

// Classifies a map from its entity text and fills spawn/yaw.
MapKind classify_map(const char* entity_text, grim::Vec3* spawn, float* spawn_yaw);

}  // namespace movelab

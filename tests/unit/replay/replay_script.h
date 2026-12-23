// Scripted replay scenarios: data files instead of code ("Scripted scenarios"). Every
// tests/data/replay/<name>.replay.gdf is a scenario with the goldens tests/golden/replay/<name>.gdem / .checkpoints,
// verified like the programmatic ones (replay_golden_test.cpp).
#pragma once

#include <string>
#include <vector>

#include "replay_scenarios.h"

namespace rtest {

// Appends a Scenario for every script in tests/data/replay. The scripts stay
// loaded for the life of the process (the Scenario strings point into them).
void scripted_scenarios_append(std::vector<Scenario>& out);
// Problems found while loading ("<file>:<line>: <message>").
const std::vector<std::string>& scripted_scenario_errors();
// Parses one script; `errors` receives its problems. Exposed for the format's tests.
bool scripted_scenario_parse(const std::string& text, const std::string& file, Scenario* out,
                             std::vector<std::string>* errors);

}  // namespace rtest

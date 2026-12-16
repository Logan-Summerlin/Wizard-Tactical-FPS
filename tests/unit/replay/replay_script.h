// Scripted replay scenarios: data files instead of code
// (tests/golden/replay/README.md, "Scripted scenarios").
//
// Every tests/data/replay/<name>.replay.gdf is a scenario with the goldens
// tests/golden/replay/<name>.gdem / .checkpoints, verified like the
// programmatic ones (replay_golden_test.cpp). One statement per line:
//
//   scenario sunder_drop_pickup          // = the file stem
//   covers   "one line for the README and the logs"
//   map      sunder                      // scenario_maps(): corridor collisions movers spells drift sunder arsenal
//   config   plant                       // optional, scenario_configs(): sunder plant seal flow arsenal
//   spells   content                     // optional: content/defs/items.gdf instead of the built-in spells
//   ticks    480                         // <= 960 (15 s)
//
//   player carrier covenant              // players in slot order: <name> none|covenant|wardens [bot]
//   player keeper wardens
//
//   // Inputs at a tick, for a player (or `world`), in file order within a tick:
//   at 0   carrier cmd yaw 0 forward 127            // the player's command from this tick on (held)
//   at 40  carrier cmd toward -150 0 stop 24 buttons use
//                                                   //   keys: yaw pitch forward side up (-127..127)
//                                                   //   buttons <name>[+<name>...]: attack attack2 jump duck
//                                                   //   walk use reload inspect drop; toward <x> <y> aims
//                                                   //   the yaw at a point every tick, stop <r> ends the
//                                                   //   movement within r units of it
//   at 60  carrier select objective                 // one-tick item selection: a slot name, or next/prev/last
//   at 64  keeper  action buy ward                  // give / drop / buy / sell / ready / unready [item]
//   at 300 keeper  kill                             // console kill
//   at 90  world   fire door1                       // console ent_fire
//
//   // Coverage: what the scenario must still do (checked on every live run).
//   expect event seed_dropped == 1                  // game events (kill, damage_taken, ...) and mode
//                                                   // events (planted, seed_taken, bought, ...) counted
//                                                   // over the run
//   expect at 479 keeper alive == 1                 // a player's value at the end of a tick: alive health
//                                                   // ward gold kills deaths x y z
//
// Operators: == != < <= > >=. Errors name the file and line; a script with an
// error is not run (the test "replay: scripted scenarios load" fails).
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

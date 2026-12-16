// Replay golden scenarios (tests/golden/replay/README.md): programmatic
// in-memory maps plus input drivers (route bots, scripted players, console
// inputs). A driver produces the inputs of a live run; the run is recorded
// as a GDEM demo through the normal DemoRecorder, and the committed demo is
// what the regression test replays.
#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "replay_test_util.h"

namespace rtest {

// One purpose of a scenario, checked on the live run (a scenario that no
// longer exercises what it is meant to must be redesigned, not re-recorded).
struct Coverage {
    std::string what;
    bool ok = false;
    std::string detail;
};

class Driver {
public:
    virtual ~Driver() = default;
    // Tick 0, before the recorder attaches: add the players the demo header lists.
    virtual void start(game::GameWorld& w) = 0;
    // Inputs of the tick about to run (w.tick()): commands, joins, leaves, console actions.
    virtual void inputs(game::GameWorld& w) = 0;
    // After each run_tick: watch events and state for coverage.
    virtual void observe(const game::GameWorld& w) = 0;
    virtual void coverage(std::vector<Coverage>& out) const = 0;
};

struct Scenario {
    const char* name;      // golden file stem (tests/golden/replay/<name>.gdem / .checkpoints)
    const char* map_name;  // in-memory map name recorded in the demo
    const char* covers;    // one line for the README / logs
    u32 ticks;             // <= 15 s (960 ticks)
    std::vector<u8> (*build_map)();
    std::function<std::unique_ptr<Driver>()> make_driver;
    // The world configuration (rules, item table) when not the defaults: the
    // Sunder scenarios run their mode with short timers. The settings-drift
    // check compares the recording with this, not with GameRules().
    game::GameWorldConfig (*config)() = nullptr;
    // Spell definitions when not the built-in ones (the arsenal replays content/defs/items.gdf).
    std::string_view (*spell_defs)() = nullptr;
    // The script of a scripted scenario ("tests/data/replay/<name>.replay.gdf"; replay_script.h), else nullptr.
    const char* script = nullptr;
};

// Installs the scenario's spell definitions for the worlds loaded during its
// lifetime (ReplayEnvironment installs the built-in ones).
class ScenarioDefinitions {
public:
    explicit ScenarioDefinitions(const Scenario& s);
    ~ScenarioDefinitions();
    ScenarioDefinitions(const ScenarioDefinitions&) = delete;
    ScenarioDefinitions& operator=(const ScenarioDefinitions&) = delete;

private:
    bool active_ = false;
};

// Every scenario: the programmatic ones of replay_scenarios.cpp, then the
// scripted ones of tests/data/replay/*.replay.gdf (replay_script.h).
const std::vector<Scenario>& scenarios();

// The maps, world configurations and spell definitions a scripted scenario
// may name (`map`, `config`, `spells`), from replay_scenarios.cpp.
struct NamedMap {
    const char* name;      // as scripts name it ("sunder")
    const char* map_name;  // in-memory map name recorded in the demo ("replay_sunder")
    std::vector<u8> (*build)();
};
struct NamedConfig {
    const char* name;
    game::GameWorldConfig (*config)();
};
struct NamedSpellDefs {
    const char* name;
    std::string_view (*defs)();
};
std::span<const NamedMap> scenario_maps();
std::span<const NamedConfig> scenario_configs();
std::span<const NamedSpellDefs> scenario_spell_defs();
// The scenario's world configuration (GameWorldConfig() when it has none).
game::GameWorldConfig scenario_config(const Scenario& s);
const Scenario* find_scenario(const std::string& name);

}  // namespace rtest

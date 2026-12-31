// The replay golden scenarios: scripted matches on small in-memory maps that together exercise movement, player
// collisions, movers and triggers, every item, the utilities, signatures, minions and the Sunder rules. A driver decides
// every input from the world state only, so a live run is as deterministic as the recorded demo.
#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "game/server/game_world.h"

namespace rtest {

class Driver {
public:
    virtual ~Driver() = default;
    // Tick 0, before the recorder attaches: adds the players the demo header lists.
    virtual void start(game::GameWorld& w) = 0;
    // The inputs of the tick about to run (w.tick()): commands, joins, leaves, console actions.
    virtual void inputs(game::GameWorld& w) = 0;
    // After each tick: watches events and state for check_coverage.
    virtual void observe(const game::GameWorld& w) = 0;
    // The run showed what the scenario is for (doctest checks).
    virtual void check_coverage() const = 0;

protected:
    void add(game::GameWorld& w, const char* name, grim::u8 team = 0, bool bot = false);
    // Numbers `c` like a client and sends it (nothing while the slot is empty).
    void send(game::GameWorld& w, grim::u32 slot, game::UserCmd c);
    grim::u32 behind_[4] = {};  // ticks between the world and what the player's client shows

private:
    grim::u32 number_[4] = {};
};

struct Scenario {
    const char* name;      // golden file stem (tests/golden/replay/<name>.gdem, .checkpoints)
    const char* map_name;  // recorded in the demo
    grim::u32 ticks;
    std::vector<grim::u8> (*build_map)();
    std::unique_ptr<Driver> (*make_driver)();
    game::GameWorldConfig (*config)();  // rules and item table
    std::string_view (*spell_defs)();   // nullptr: the built-in ones
};

std::span<const Scenario> scenarios();
const Scenario& find_scenario(std::string_view name);

}  // namespace rtest

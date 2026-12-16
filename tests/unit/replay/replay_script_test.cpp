// The scripted replay scenario format (replay_script.h): what parses, and the errors that name a line.
#include <doctest.h>

#include <string>
#include <vector>

#include "replay_script.h"

using namespace rtest;

namespace {

constexpr const char* kHeader =
    "scenario s\n"
    "covers \"a test\"\n"
    "map sunder\n"
    "ticks 100\n"
    "player a covenant\n"
    "player b wardens bot\n";

// The errors of parsing kHeader + `body` (empty: it parsed).
std::vector<std::string> errors_of(const std::string& body) {
    Scenario s;
    std::vector<std::string> errors;
    const bool ok = scripted_scenario_parse(std::string(kHeader) + body, "t.replay.gdf", &s, &errors);
    CHECK(ok == errors.empty());
    return errors;
}

bool has_error(const std::string& body, const std::string& part) {
    for (const std::string& e : errors_of(body)) {
        if (e.find(part) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("replay script: a valid script becomes a scenario") {
    Scenario s;
    std::vector<std::string> errors;
    const std::string text = std::string(kHeader) +
                             "config plant\n"
                             "at 0 a cmd yaw 90 pitch -10 forward 127 side -50 buttons jump+use\n"
                             "at 5 a cmd toward 10 -20 stop 16\n"
                             "at 6 a select objective\n"
                             "at 7 b action buy ward\n"
                             "at 8 b action drop\n"
                             "at 9 b kill\n"
                             "at 10 world fire door\n"
                             "expect event planted >= 1\n"
                             "expect at 99 a gold != 0\n";
    REQUIRE(scripted_scenario_parse(text, "t.replay.gdf", &s, &errors));
    CHECK(errors.empty());
    CHECK(std::string(s.name) == "s");
    CHECK(std::string(s.map_name) == "replay_sunder");
    CHECK(std::string(s.script) == "t.replay.gdf");
    CHECK(s.ticks == 100);
    CHECK(s.config != nullptr);
    CHECK(s.build_map != nullptr);
    CHECK(s.make_driver() != nullptr);
}

TEST_CASE("replay script: errors name the file and line") {
    const std::vector<std::string> e = errors_of("at 5 nobody kill\nexpect event x == 1\n");
    REQUIRE(e.size() == 1);
    CHECK(e[0].starts_with("t.replay.gdf:7: "));
    CHECK(e[0].find("no player 'nobody'") != std::string::npos);

    CHECK(has_error("at 100 a kill\nexpect event x == 1\n", "is not below `ticks`"));
    CHECK(has_error("at 1 a cmd yaw\nexpect event x == 1\n", "needs a value"));
    CHECK(has_error("at 1 a cmd forward 300\nexpect event x == 1\n", "-127..127"));
    CHECK(has_error("at 1 a cmd buttons jump+fly\nexpect event x == 1\n", "unknown button 'fly'"));
    CHECK(has_error("at 1 a cmd wobble 1\nexpect event x == 1\n", "unknown cmd key"));
    CHECK(has_error("at 1 a select pocket\nexpect event x == 1\n", "unknown item slot"));
    CHECK(has_error("at 1 a action juggle\nexpect event x == 1\n", "unknown action"));
    CHECK(has_error("at 1 world kill\nexpect event x == 1\n", "needs a player"));
    CHECK(has_error("at 1 a fire door\nexpect event x == 1\n", "unknown input"));
    CHECK(has_error("expect event x ~ 1\n", "unknown operator"));
    CHECK(has_error("expect at 5 a mood == 1\n", "unknown player field"));
    CHECK(has_error("player a none\nexpect event x == 1\n", "declared twice"));
    CHECK(has_error("map nowhere\nexpect event x == 1\n", "unknown map"));
    CHECK(has_error("dance 1\nexpect event x == 1\n", "unknown statement"));
    CHECK(has_error("", "needs at least one expect"));
}

TEST_CASE("replay script: the settings come first") {
    Scenario s;
    std::vector<std::string> errors;
    CHECK_FALSE(scripted_scenario_parse("player a none\nat 0 a kill\n", "u.replay.gdf", &s, &errors));
    bool ticks_first = false, needs_settings = false;
    for (const std::string& e : errors) {
        ticks_first = ticks_first || e.find("'ticks' must come before") != std::string::npos;
        needs_settings = needs_settings || e.find("needs scenario, covers, map and ticks") != std::string::npos;
    }
    CHECK(ticks_first);
    CHECK(needs_settings);
}

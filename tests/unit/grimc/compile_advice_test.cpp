// The explanations of the usual compile failures (tools/grimc/compile_advice.h), on the fixture map
// tests/data/maps/test_room.map.
#include <doctest.h>

#include "test_support.h"
#include "tools/grimc/bridge.h"
#include "tools/grimc/compile_advice.h"

using namespace grimc;

namespace {

struct Room {
    MapFile map = load_map(grim_test::data_path("maps/test_room.map"));
    MaterialDb materials;

    MapEntity& add(const char* classname, const char* origin) {
        MapEntity e;
        e.set("classname", classname);
        e.set("origin", origin);
        map.entities.push_back(e);
        return map.entities.back();
    }
    CompileAdvice advice() const { return {map, materials}; }
};

bool has(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST_CASE("compile advice: a light inside a wall is named with its brush, one at the surface is not") {
    Room room;
    CHECK(room.advice().lights_in_solid().empty());
    room.add("light", "-740 0 100");          // in the envelope's wall
    room.add("info_bot_hint", "-740 0 100");  // not a light
    const std::vector<std::string> bad = room.advice().lights_in_solid();
    REQUIRE(bad.size() == 1);
    CHECK(has(bad[0], "light at (-740 0 100)"));
    CHECK(has(bad[0], "is inside brush ("));
    CHECK(has(bad[0], "of worldspawn, line "));
    // The light tool moves a light by up to 2 units itself: the floor is at z = 0.
    room.map.entities.resize(room.map.entities.size() - 2);
    room.add("light", "-416 0 -1");
    CHECK(room.advice().lights_in_solid().empty());
    room.map.entities.back().set("origin", "-416 0 -3");
    CHECK(room.advice().lights_in_solid().size() == 1);
}

TEST_CASE("compile advice: too many light styles name the brush once, with the lights' styles") {
    Room room;
    for (const char* style : {"1", "2", "5", "6"}) room.add("light", "-416 0 120").set("style", style);
    const std::vector<std::string> warnings = unexpected_warnings(
        "light",
        "WARNING: Too many light styles on a face\n         lightmap point near (-416 0 1)\n"
        "0....1...\nWARNING: Too many light styles on a face\n         lightmap point near (-400 16 1)\n");
    REQUIRE(warnings.size() == 2);
    CHECK(has(warnings[0], "lightmap point near (-416 0 1)"));
    const std::vector<std::string> told = room.advice().explain(warnings);
    REQUIRE(told.size() == 1);
    CHECK(has(told[0], "too many light styles on brush ("));
    CHECK(has(told[0], "1 (119 u), 2 (119 u), 5 (119 u), 6 (119 u)"));
}

TEST_CASE("compile advice: slivers and unknown warnings") {
    const Room room;
    const std::vector<std::string> told = room.advice().explain(
        {"qbsp: *** WARNING 13: New portal was clipped away in CutNodePortals_r near (-416.000 0.000 0.500)",
         "vis: WARNING: something new"});
    REQUIRE(told.size() == 2);
    CHECK(has(told[0], "a sliver at (-416 0 "));
    CHECK(has(told[0], "beside brush ("));
    CHECK(told[1] == "vis: WARNING: something new");
}

TEST_CASE("compile advice: a leak names the entity and the place where the way out leaves the map") {
    Room room;
    const char* const qbsp = "*** WARNING 10: Reached occupant at (-416 0 40), no filling performed.\n";
    const std::string hole = room.advice().explain_leak(qbsp, "-416 0 40\n-416 0 20\n-416 0 -5000\n-416 0 -6000\n");
    CHECK(has(hole, "the void reaches the info_player_start at (-416 0 40), line "));
    CHECK(has(hole, "the way out leaves the map near (-416 0 -5000)"));
    room.add("info_bot_hint", "9000 0 0");
    const std::string outside =
        room.advice().explain_leak("*** WARNING 10: Reached occupant at (9000 0 0), no filling performed.\n", "");
    CHECK(has(outside, "the info_bot_hint at (9000 0 0)"));
    CHECK(has(outside, "outside the walls"));
}

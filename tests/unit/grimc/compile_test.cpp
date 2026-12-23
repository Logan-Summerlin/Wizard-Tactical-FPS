// grimc: what surrounds a run of the ericw-tools: child processes, the explanations of the usual compile failures
// (compile_advice.h), the steps that --reuse takes over from the last compile (compile_cache.h) and the entity checks.
#include <doctest.h>

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"
#include "engine/formats/gbsp.h"
#include "tools/grimc/bridge.h"
#include "tools/grimc/compile_advice.h"
#include "tools/grimc/compile_cache.h"
#include "tools/grimc/entity_check.h"
#include "tools/grimc/process.h"
#include "unit/grimc/grimc_test_util.h"
#include "unit/tool_test_util.h"

using namespace grimc;
using namespace grimc_test;
using grim_test::contains;
using grim_test::source_path;
using grim_test::TempDir;

namespace {

struct Room {
    MapFile map = test_room();
    MaterialDb materials;

    MapEntity& add(const char* classname, const char* origin) {
        return map.entities.emplace_back(point_entity(classname, origin));
    }
    MapEntity& first(std::string_view classname) {
        for (MapEntity& e : map.entities) {
            if (e.classname() == classname) return e;
        }
        FAIL("the fixture has no " << std::string(classname));
        return map.entities[0];
    }
    CompileAdvice advice() const { return {map, materials}; }
    CompileRecord record(const std::vector<u8>& wad = {1, 2, 3}, const ToolSetup& setup = {}) const {
        return make_compile_record(map, wad, setup);
    }
};

ReusableSteps reusable(const CompileRecord& before, const CompileRecord& after) {
    static const Bsp2File kept = load_bsp2(grim_test::data_path("maps/test_room.bsp"));
    return reusable_steps(before, after, kept);
}

struct ShippedSchema : grim::EntitySchema {
    ShippedSchema() : grim::EntitySchema(grim::MemTag::Temp) {
        load_entity_schema(source_path("content/defs/entities.gdf"), *this);
    }
};

}  // namespace

#if !defined(_WIN32)
TEST_CASE("process: output, exit codes, environment and working directory") {
    const TempDir dir("process");
    ProcessResult r = run_process({"/bin/sh", "-c", "echo out; echo err 1>&2; pwd; echo \"$GRIMC_TEST_VAR\"; exit 3"},
                                  dir.path(), {{"GRIMC_TEST_VAR", "hello"}});
    REQUIRE(r.started);
    CHECK(r.exit_code == 3);
    for (const std::string& part :
         {std::string("out\n"), std::string("err\n"), std::string("hello"), fs::canonical(dir.path()).string()}) {
        CHECK_MESSAGE(contains(r.output, part), part);
    }
    CHECK(run_process({"/bin/sh", "-c", "kill -9 $$"}, {}, {}).exit_code == 128 + 9);
    r = run_process({"/nonexistent/grimc_no_such_tool"}, {}, {});
    CHECK_FALSE(r.started);
    CHECK(contains(r.error, "cannot run"));
    CHECK_FALSE(run_process({"/bin/true"}, "/nonexistent_dir_for_grimc", {}).started);
    CHECK(executable_name("qbsp") == "qbsp");
}
#endif

TEST_CASE("compile advice: a light inside a wall is named with its brush, one at the surface is not") {
    Room room;
    CHECK(room.advice().lights_in_solid().empty());
    room.add("info_bot_hint", "-740 0 100");  // in the envelope's wall, but not a light
    room.add("light", "-740 0 100");
    const std::vector<std::string> bad = room.advice().lights_in_solid();
    REQUIRE(bad.size() == 1);
    CHECK(contains(bad[0], "light at (-740 0 100)"));
    CHECK(contains(bad[0], "is inside brush ("));
    CHECK(contains(bad[0], "of worldspawn, line "));
    // The light tool moves a light by up to 2 units itself: the floor is at z = 0.
    room.map.entities.back().set("origin", "-416 0 -1");
    CHECK(room.advice().lights_in_solid().empty());
    room.map.entities.back().set("origin", "-416 0 -3");
    CHECK(room.advice().lights_in_solid().size() == 1);
}

TEST_CASE("compile advice: warnings of the tools name the brushes and lights behind them") {
    Room room;
    for (const char* style : {"1", "2", "5", "6"}) room.add("light", "-416 0 120").set("style", style);
    const std::vector<std::string> warnings = unexpected_warnings(
        "light",
        "WARNING: Too many light styles on a face\n         lightmap point near (-416 0 1)\n"
        "0....1...\nWARNING: Too many light styles on a face\n         lightmap point near (-400 16 1)\n");
    REQUIRE(warnings.size() == 2);
    CHECK(contains(warnings[0], "lightmap point near (-416 0 1)"));
    std::vector<std::string> told = room.advice().explain(warnings);
    REQUIRE(told.size() == 1);  // the brush once
    CHECK(contains(told[0], "too many light styles on brush ("));
    CHECK(contains(told[0], "1 (119 u), 2 (119 u), 5 (119 u), 6 (119 u)"));

    told = room.advice().explain(
        {"qbsp: *** WARNING 13: New portal was clipped away in CutNodePortals_r near (-416.000 0.000 0.500)",
         "vis: WARNING: something new"});
    REQUIRE(told.size() == 2);
    CHECK(contains(told[0], "a sliver at (-416 0 "));
    CHECK(contains(told[0], "beside brush ("));
    CHECK(told[1] == "vis: WARNING: something new");

    CHECK(unexpected_warnings("qbsp", "foo\nWARNING: Multiple info_player_start entities\nWARNING: something bad\n") ==
          std::vector<std::string>{"WARNING: something bad"});
    CHECK(unexpected_warnings("light", "all good\nError: oops\n").size() == 1);
    CHECK(unexpected_warnings("vis", "ok\n").empty());
}

TEST_CASE("compile advice: a leak names the entity and the place where the way out leaves the map") {
    Room room;
    const std::string hole =
        room.advice().explain_leak("*** WARNING 10: Reached occupant at (-416 0 40), no filling performed.\n",
                                   "-416 0 40\n-416 0 20\n-416 0 -5000\n-416 0 -6000\n");
    CHECK(contains(hole, "the void reaches the info_player_start at (-416 0 40), line "));
    CHECK(contains(hole, "the way out leaves the map near (-416 0 -5000)"));
    room.add("info_bot_hint", "9000 0 0");
    const std::string outside =
        room.advice().explain_leak("*** WARNING 10: Reached occupant at (9000 0 0), no filling performed.\n", "");
    CHECK(contains(outside, "the info_bot_hint at (9000 0 0)"));
    CHECK(contains(outside, "outside the walls"));
}

TEST_CASE("reuse: a change repeats only the steps that read it") {
    Room before;
    before.add("light", "-416 0 200").set("target", "aim");
    before.add("info_null", "-416 64 40").set("targetname", "aim");
    using Edit = void (*)(Room&);
    const struct {
        ReusableSteps steps;
        Edit edit;
    } cases[] = {
        {ReusableSteps::All, [](Room&) {}},
        {ReusableSteps::All, [](Room& r) { r.add("info_bot_hint", "-416 32 40"); }},
        {ReusableSteps::All, [](Room& r) { r.first("info_player_start").set("angle", "123"); }},
        // A light, its target or the sun needs light again.
        {ReusableSteps::QbspAndVis, [](Room& r) { r.first("light").set("light", "777"); }},
        {ReusableSteps::QbspAndVis, [](Room& r) { r.first("info_null").set("origin", "-416 -64 40"); }},
        {ReusableSteps::QbspAndVis, [](Room& r) { r.first("worldspawn").set("_sunlight", "200"); }},
        // A brush or a brush entity compiles everything, and so does an entity moved into a wall or out of the map: it
        // could be a leak.
        {ReusableSteps::None, [](Room& r) { r.map.entities[0].brushes[0].faces[0].texture = "gb_wall"; }},
        {ReusableSteps::None, [](Room& r) { r.map.entities[0].brushes.pop_back(); }},
        {ReusableSteps::None, [](Room& r) { r.first("func_door").set("_shadow", "1"); }},
        {ReusableSteps::None, [](Room& r) { r.add("info_bot_hint", "-740 0 100"); }},
        {ReusableSteps::None, [](Room& r) { r.add("info_bot_hint", "9000 0 0"); }},
    };
    for (size_t i = 0; i < std::size(cases); ++i) {
        CAPTURE(i);
        Room after = before;
        cases[i].edit(after);
        CHECK(reusable(before.record(), after.record()) == cases[i].steps);
        CHECK(reusable(after.record(), after.record()) == ReusableSteps::All);
    }
    ToolSetup fast;
    fast.fast = true;
    CHECK(reusable(before.record(), before.record({1, 2, 4})) == ReusableSteps::None);  // a texture's size
    CHECK(reusable(before.record(), before.record({1, 2, 3}, fast)) == ReusableSteps::None);
}

TEST_CASE("reuse: the record survives its file, and a damaged file is refused") {
    CompileRecord record;
    record.geometry = 0x0123456789abcdefull;
    record.light = 0xfedcba9876543210ull;
    record.origins = {DVec3(-416, 0.125, 40), DVec3(1.0 / 3.0, -2, 0)};
    CompileRecord read;
    REQUIRE(parse_compile_record(write_compile_record(record), &read));
    CHECK(read.geometry == record.geometry);
    CHECK(read.light == record.light);
    REQUIRE(read.origins.size() == 2);
    CHECK(read.origins[1].x == record.origins[1].x);
    for (const char* bad : {"", "geometry 12", "geometry 1 light 2 origin 1 2", "geometry 1 light 2 place 1 2 3"}) {
        CHECK_FALSE(parse_compile_record(bad, &read));
    }
}

// Needs the ericw-tools (python3 tools/fetch_tools.py), which the unit test jobs of CI do not fetch.
TEST_CASE("reuse: the .gbsp is the one a full compile writes") {
    BridgeOptions o;
    o.ericw_dir = source_path("tools/bin/ericw-tools");
    if (!fs::exists(o.ericw_dir)) {
        MESSAGE("skipped: no ericw-tools in tools/bin");
        return;
    }
    const TempDir dir("compile_cache");
    o.textures_dir = source_path("content/textures");
    o.map_path = dir.path() / "room.map";
    o.threads = 1;  // with more, two full compiles can differ in the last bit of a luxel (the order of the bounces)
    set_quiet(true);
    const auto compile = [&](const MapFile& map, const char* work, bool reuse) {
        write_file(o.map_path, write_map(map));
        o.work_dir = dir.path() / work;
        o.out_path = dir.path() / (std::string(work) + ".gbsp");
        o.reuse = reuse;
        run_bridge(o);
        std::vector<u8> file = read_file(o.out_path);
        // A kept .bsp has the old entity text, so its checksum differs.
        std::memset(file.data() + offsetof(grim::gbsp::Header, source_checksum), 0, sizeof(u64));
        return file;
    };
    Room room;
    std::vector<u8> last;
    const auto check_same = [&] {
        const std::vector<u8> file = compile(room.map, "kept", true);
        CHECK((file != last));
        CHECK((file == compile(room.map, "full", false)));
        last = file;
    };
    check_same();
    room.add("info_bot_hint", "-416 32 40");
    check_same();
    room.first("light").set("light", "777");
    check_same();
    set_quiet(false);
}

TEST_CASE("entity check: every map in the source tree passes the shipped schema") {
    const ShippedSchema schema;
    std::vector<fs::path> maps = {grim_test::data_path("maps/test_room.map")};
    // The content build generates most of these: a clean checkout has none.
    for (const auto& e : fs::directory_iterator(source_path("content/maps"))) {
        if (e.path().extension() == ".map") maps.push_back(e.path());
    }
    for (const fs::path& path : maps) {
        const std::string name = path.generic_string();
        CAPTURE(name);
        const MapFile map = load_map(path);
        const EntityCheckResult r = check_entities(schema, MapEntitySource(map), name);
        for (const std::string& line : r.lines) MESSAGE(line);
        CHECK(r.counts.errors == 0);
        CHECK(r.counts.warnings == 0);
    }
}

TEST_CASE("entity check: findings name the line of a .map or the index in an entity lump") {
    const ShippedSchema schema;
    const MapFile map = parse_map(
        "{\n\"classname\" \"worldspawn\"\n}\n"
        "{\n\"classname\" \"info_target_dummy\"\n\"origin\" \"0 0 40\"\n\"ward\" \"9\"\n}\n"
        "{\n\"classname\" \"trigger_teleport\"\n\"target\" \"nowhere\"\n}\n",
        "bad.map");
    EntityCheckResult r = check_entities(schema, MapEntitySource(map), "bad.map");
    CHECK(r.lines ==
          std::vector<std::string>{"bad.map:4: error: info_target_dummy: ward: \"9\" is not one of the 3 choices",
                                   "bad.map:9: error: trigger_teleport: target: target \"nowhere\" names no entity"});
    CHECK(r.counts.errors == 2);
    grim::EntityList list;
    REQUIRE(list.parse("{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"func_door\"\n\"model\" \"*1\"\n"
                       "\"speed\" \"fast\"\n}\n",
                       grim::MemTag::Temp)
                .ok());
    r = check_entities(schema, grim::EntityListSource(list), "x.gbsp");
    CHECK(r.lines ==
          std::vector<std::string>{"x.gbsp: entity 1: error: func_door: speed: expects an integer, got \"fast\""});

    const TempDir dir("schema");
    grim_test::write_file(dir.sub("bad.gdf"), "schema 1\nclass x what { }\n");
    grim::EntitySchema broken(grim::MemTag::Temp);
    CHECK_THROWS_WITH_AS(load_entity_schema(dir.path() / "bad.gdf", broken), doctest::Contains("kind must be"), Error);
}

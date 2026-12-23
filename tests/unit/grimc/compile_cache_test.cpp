// grimc bridge --reuse: what a compile may take over from the last one in the same work directory
// (tools/grimc/compile_cache.h), and that the result is the file a full compile writes.
#include <doctest.h>

#include <cstddef>
#include <cstring>
#include <filesystem>

#include "engine/formats/gbsp.h"
#include "test_support.h"
#include "tools/grimc/bridge.h"
#include "tools/grimc/compile_cache.h"

using namespace grimc;

namespace {

const std::vector<u8> kWad = {1, 2, 3};

MapFile test_room() { return load_map(grim_test::data_path("maps/test_room.map")); }

const Bsp2File& kept_bsp() {
    static const Bsp2File bsp = load_bsp2(grim_test::data_path("maps/test_room.bsp"));
    return bsp;
}

ReusableSteps after_change(const MapFile& before, const MapFile& after) {
    const ToolSetup setup;
    return reusable_steps(make_compile_record(before, kWad, setup), make_compile_record(after, kWad, setup),
                          kept_bsp());
}

MapEntity point_entity(const char* classname, const char* origin) {
    MapEntity e;
    e.set("classname", classname);
    e.set("origin", origin);
    return e;
}

MapEntity& first_of(MapFile& map, std::string_view classname) {
    for (MapEntity& e : map.entities) {
        if (e.classname() == classname) return e;
    }
    FAIL("the fixture has no " << std::string(classname));
    return map.entities[0];
}

}  // namespace

TEST_CASE("reuse: entities that no tool reads leave every step standing") {
    const MapFile before = test_room();
    CHECK(after_change(before, before) == ReusableSteps::All);
    MapFile after = before;
    after.entities.push_back(point_entity("info_bot_hint", "-416 32 40"));
    CHECK(after_change(before, after) == ReusableSteps::All);
    first_of(after, "info_player_start").set("angle", "123");
    CHECK(after_change(before, after) == ReusableSteps::All);
}

TEST_CASE("reuse: a light, its target or the sun needs light again") {
    MapFile before = test_room();
    MapEntity spot = point_entity("light", "-416 0 200");
    spot.set("target", "aim");
    before.entities.push_back(spot);
    MapEntity aim = point_entity("info_null", "-416 64 40");
    aim.set("targetname", "aim");
    before.entities.push_back(aim);

    MapFile after = before;
    first_of(after, "light").set("light", "777");
    CHECK(after_change(before, after) == ReusableSteps::QbspAndVis);
    after = before;
    after.entities.back().set("origin", "-416 -64 40");
    CHECK(after_change(before, after) == ReusableSteps::QbspAndVis);
    after = before;
    after.entities[0].set("_sunlight", "200");
    CHECK(after_change(before, after) == ReusableSteps::QbspAndVis);
}

TEST_CASE("reuse: a brush, a brush entity, a texture size or an option compiles everything") {
    const MapFile before = test_room();
    MapFile after = before;
    after.entities[0].brushes[0].faces[0].texture = "gb_wall";
    CHECK(after_change(before, after) == ReusableSteps::None);
    after = before;
    after.entities[0].brushes.pop_back();
    CHECK(after_change(before, after) == ReusableSteps::None);
    after = before;
    for (size_t i = 1; i < after.entities.size(); ++i) {
        if (!after.entities[i].brushes.empty()) after.entities[i].set("_shadow", "1");
    }
    CHECK(after_change(before, after) == ReusableSteps::None);

    const CompileRecord last = make_compile_record(before, kWad, {});
    CHECK(reusable_steps(last, make_compile_record(before, {1, 2, 4}, {}), kept_bsp()) == ReusableSteps::None);
    ToolSetup fast;
    fast.fast = true;
    CHECK(reusable_steps(last, make_compile_record(before, kWad, fast), kept_bsp()) == ReusableSteps::None);
}

TEST_CASE("reuse: an entity moved into a wall or out of the map compiles everything, so that a leak is found") {
    const MapFile before = test_room();
    for (const char* origin : {"-740 0 100", "9000 0 0"}) {
        MapFile after = before;
        after.entities.push_back(point_entity("info_bot_hint", origin));
        CHECK(after_change(before, after) == ReusableSteps::None);
        CHECK(after_change(after, after) == ReusableSteps::All);  // it was there when the map compiled
    }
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
    o.ericw_dir = fs::path(GRIM_SOURCE_DIR) / "tools/bin/ericw-tools";
    if (!fs::exists(o.ericw_dir)) {
        MESSAGE("skipped: no ericw-tools in tools/bin");
        return;
    }
    const fs::path dir = fs::temp_directory_path() / "grim_compile_cache_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    o.textures_dir = fs::path(GRIM_SOURCE_DIR) / "content/textures";
    o.map_path = dir / "room.map";
    o.threads = 1;  // with more, two full compiles can differ in the last bit of a luxel (the order of the bounces)
    set_quiet(true);
    // The file without the checksum of its .bsp: a kept .bsp has the old entity text.
    const auto compile = [&](const MapFile& map, const char* work, bool reuse) {
        write_file(o.map_path, write_map(map));
        o.work_dir = dir / work;
        o.out_path = dir / (std::string(work) + ".gbsp");
        o.reuse = reuse;
        run_bridge(o);
        std::vector<u8> file = read_file(o.out_path);
        std::memset(file.data() + offsetof(grim::gbsp::Header, source_checksum), 0, sizeof(u64));
        return file;
    };
    MapFile map = test_room();
    const std::vector<u8> first = compile(map, "kept", true);
    CHECK((first == compile(map, "full", false)));
    map.entities.push_back(point_entity("info_bot_hint", "-416 32 40"));
    const std::vector<u8> hint = compile(map, "kept", true);
    CHECK((hint != first));
    CHECK((hint == compile(map, "full", false)));
    first_of(map, "light").set("light", "777");
    const std::vector<u8> lit = compile(map, "kept", true);
    CHECK((lit != hint));
    CHECK((lit == compile(map, "full", false)));
    set_quiet(false);
    fs::remove_all(dir);
}

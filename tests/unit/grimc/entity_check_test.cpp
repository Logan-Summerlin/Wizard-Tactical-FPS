// grimc entity checks (tools/grimc/entity_check.h): .map sources and entity
// lumps against the entity schema. Every map in the repository must pass the
// shipped schema with no errors and no warnings.
#include <doctest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"
#include "tools/grimc/entity_check.h"
#include "tools/grimc/map_file.h"

namespace {

namespace stdfs = std::filesystem;

void load_shipped_schema(grim::EntitySchema& schema) {
    grimc::load_entity_schema(stdfs::path(GRIM_SOURCE_DIR) / "content/defs/entities.gdf", schema);
}

}  // namespace

TEST_CASE("grimc entities: every map in the repository passes the shipped schema") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_shipped_schema(schema);
    const stdfs::path root = GRIM_SOURCE_DIR;
    std::vector<stdfs::path> maps;
    for (const char* dir : {"content/maps", "tests/data/maps", "tests/data/maps/render"}) {
        for (const auto& e : stdfs::directory_iterator(root / dir)) {
            if (e.path().extension() == ".map") maps.push_back(e.path());
        }
    }
    REQUIRE(maps.size() >= 5);
    for (const stdfs::path& p : maps) {
        CAPTURE(p.generic_string());
        const grimc::MapFile map = grimc::load_map(p);
        const grimc::EntityCheckResult r =
            grimc::check_entities(schema, grimc::MapEntitySource(map), p.generic_string());
        for (const std::string& line : r.lines) MESSAGE(line);
        CHECK(r.counts.errors == 0);
        CHECK(r.counts.warnings == 0);
    }
}

TEST_CASE("grimc entities: findings carry the source line") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_shipped_schema(schema);
    const grimc::MapFile map = grimc::parse_map(
        "{\n\"classname\" \"worldspawn\"\n}\n"
        "{\n\"classname\" \"info_target_dummy\"\n\"origin\" \"0 0 40\"\n\"ward\" \"9\"\n}\n"
        "{\n\"classname\" \"trigger_teleport\"\n\"target\" \"nowhere\"\n}\n",
        "bad.map");
    const grimc::EntityCheckResult r = grimc::check_entities(schema, grimc::MapEntitySource(map), "bad.map");
    REQUIRE(r.lines.size() == 2);
    CHECK(r.lines[0] == "bad.map:4: error: info_target_dummy: ward: \"9\" is not one of the 3 choices");
    CHECK(r.lines[1] == "bad.map:9: error: trigger_teleport: target: target \"nowhere\" names no entity");
    CHECK(r.counts.errors == 2);
}

TEST_CASE("grimc entities: compiled entity lumps name the entity index") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_shipped_schema(schema);
    grim::EntityList list;
    REQUIRE(list.parse("{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"func_door\"\n\"model\" \"*1\"\n"
                       "\"speed\" \"fast\"\n}\n",
                       grim::MemTag::Temp)
                .ok());
    const grimc::EntityCheckResult r = grimc::check_entities(schema, grim::EntityListSource(list), "x.gbsp");
    REQUIRE(r.lines.size() == 1);
    CHECK(r.lines[0] == "x.gbsp: entity 1: error: func_door: speed: expects an integer, got \"fast\"");
}

TEST_CASE("grimc entities: a broken schema is a tool error") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    const stdfs::path bad = stdfs::temp_directory_path() / "grimc_bad_schema_test.gdf";
    {
        FILE* f = std::fopen(bad.string().c_str(), "wb");
        REQUIRE(f);
        std::fputs("schema 1\nclass x what { }\n", f);
        std::fclose(f);
    }
    CHECK_THROWS_WITH_AS(grimc::load_entity_schema(bad, schema), doctest::Contains("kind must be"), grimc::Error);
    std::filesystem::remove(bad);
}

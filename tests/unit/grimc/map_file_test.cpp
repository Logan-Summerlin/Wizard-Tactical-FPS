// grimc: the .map parser and writer, the translation of entities for the ericw-tools, WAD2 and the materials.
#include <doctest.h>

#include <cstring>

#include "engine/formats/gbsp.h"
#include "tools/grimc/bridge.h"
#include "tools/grimc/bridge_translate.h"
#include "unit/grimc/grimc_test_util.h"

using namespace grimc;
namespace gb = grim::gbsp;

namespace {

const char* const kValveMap = R"(// Game: Spellstrike
// Format: Valve
// entity 0
{
"classname" "worldspawn"
"mapversion" "220"
"wad" "old.wad"
// brush 0
{
( -64 -64 -16 ) ( 64 -64 -16 ) ( 64 64 -16 ) gb_floor [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1
( 64 64 0 ) ( 64 -64 0 ) ( -64 -64 0 ) gb_floor [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1
( 64 -64 0 ) ( 64 -64 -16 ) ( -64 -64 -16 ) {grate1 [ 1 0 0 0.5 ] [ 0 0 -1 0 ] 0 1 1
( -64 64 -16 ) ( 64 64 -16 ) ( 64 64 0 ) water1 [ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1
( -64 -64 -16 ) ( -64 64 -16 ) ( -64 64 0 ) gb_floor [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1
( 64 64 0 ) ( 64 64 -16 ) ( 64 -64 -16 ) gb_floor [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1
}
}
{
"classname" "light_environment"
"origin" "0 0 128"
"angle" "225"
"pitch" "-65"
"_light" "180"
"_color" "165 175 255"
"_ambient" "110"
"_ambient_color" "120 130 200"
}
{
"classname" "light_spot"
"origin" "0 0 100"
"angle" "45"
"_cone" "60"
"light" "250"
}
{
"classname" "light_spot"
"origin" "0 0 90"
"mangle" "90 -45 0"
}
{
"classname" "light_style_controller"
"origin" "0 0 0"
"style" "33"
}
{
"classname" "info_player_start"
"origin" "0 0 40"
}
)";

const char* const kQuakeMap = R"(
{
"classname" "worldspawn"
{
( 0 0 0 ) ( 0 64 0 ) ( 64 64 0 ) GROUND1_6 0 0 0 1.000000 1.000000
( 0 0 64 ) ( 64 0 64 ) ( 64 64 64 ) ground1_6 16 -8 90 0.5 0.5
( 0 0 0 ) ( 64 0 0 ) ( 64 0 64 ) *slime0 0 0 0 1 1 0 0 0
(0 64 0) (0 64 64) (64 64 64) sky4 0 0 0 1 1
( 0 0 0 ) ( 0 0 64 ) ( 0 64 64 ) +0button 0 0 0 1 1
( 64 0 0 ) ( 64 64 0 ) ( 64 64 64 ) "quoted_tex" 0 0 0 1 1
}
}
)";

MapFile valve_map() { return parse_map(kValveMap, "valve.map"); }

bool near(const DPlane& p, DVec3 normal, double dist) {
    return length(p.normal - normal) < 1e-9 && std::fabs(p.dist - dist) < 1e-9;
}

}  // namespace

TEST_CASE("map: Valve 220 and Quake formats parse, and the writer round-trips") {
    const MapFile m = valve_map();
    CHECK(m.format == MapFormat::Valve220);
    REQUIRE(m.entities.size() == 6);
    CHECK(m.entities[0].get("wad") == "old.wad");
    REQUIRE(m.entities[0].brushes.size() == 1);
    const std::vector<MapFace>& faces = m.entities[0].brushes[0].faces;
    REQUIRE(faces.size() == 6);
    CHECK(faces[2].texture == "{grate1");
    CHECK(faces[2].tail == "[ 1 0 0 0.5 ] [ 0 0 -1 0 ] 0 1 1");
    CHECK(faces[0].valve);
    CHECK(faces[0].point_text[0] == "-64 -64 -16");
    CHECK(faces[0].line == 10);
    CHECK(near(faces[0].plane(), DVec3(0, 0, -1), 16));  // normals point out of the brush
    CHECK(near(faces[1].plane(), DVec3(0, 0, 1), 0));
    CHECK(near(faces[2].plane(), DVec3(0, -1, 0), 64));

    const MapFile quake = parse_map(kQuakeMap, "quake.map");
    CHECK(quake.format == MapFormat::Quake);
    const std::vector<MapFace>& q = quake.entities.at(0).brushes.at(0).faces;
    REQUIRE(q.size() == 6);
    CHECK_FALSE(q[0].valve);
    CHECK(q[0].texture == "GROUND1_6");
    CHECK(near(q[0].plane(), DVec3(0, 0, 1), 0));
    CHECK(q[1].tail == "16 -8 90 0.5 0.5");
    CHECK(q[2].texture == "*slime0");
    CHECK(q[2].tail == "0 0 0 1 1 0 0 0");   // the extra numbers of Quake 2
    CHECK(q[3].point_text[1] == "0 64 64");  // points glued to their parentheses
    CHECK(q[4].texture == "+0button");
    CHECK(q[5].texture == "quoted_tex");

    const std::string text = write_map(m, "round trip");
    CHECK(text.find("// Format: Valve") != std::string::npos);
    CHECK(write_map(parse_map(text, "again.map"), "round trip") == text);
    for (const MapEntity& e : m.entities) {
        for (const auto& [key, value] : e.keys) {
            CHECK(text.find("\"" + key + "\" \"" + value + "\"") != std::string::npos);
        }
    }
    for (const MapFace& f : faces) {
        CHECK(text.find("( " + f.point_text[0] + " ) ( " + f.point_text[1] + " ) ( " + f.point_text[2] + " ) " +
                        f.texture + " " + f.tail) != std::string::npos);
    }
}

TEST_CASE("map: entity key helpers") {
    MapEntity e;
    e.keys = {{"a", "1"}, {"b", "2"}, {"a", "3"}};
    CHECK(e.get("a") == "3");  // the last one wins
    CHECK(e.get("zz", "fb") == "fb");
    e.set("a", "9");
    CHECK(e.keys.size() == 2);
    CHECK(e.get("a") == "9");
    e.set("c", "x");
    CHECK(e.keys.back().first == "c");
    e.remove("b");
    CHECK_FALSE(e.has("b"));
}

TEST_CASE("map: malformed input is rejected with a line number") {
    for (const char* bad : {
             "{ \"classname\" \"worldspawn\" ",                           // unterminated entity
             "\"classname\" \"worldspawn\"",                              // no brace
             "{ \"classname\" \"worldspawn\" { ( 0 0 0 ) ( 1 1 1 ) } }",  // truncated face
             "{ \"classname\" \"worldspawn\" { patchDef2 { } } }",
             "{ \"classname\" \"worldspawn\" { ( 0 0 0 ) ( 0 1 0 ) ( 1 1 0 ) tex [ 1 0 0 0 ] 0 1 1 } }",  // one axis
             "{ \"classname\" \"worldspawn\" { ( 0 0 x ) ( 0 1 0 ) ( 1 1 0 ) tex 0 0 0 1 1 } }",
             "{ \"classname\" \"info_null\" }",  // the first entity is not worldspawn
             "{ classname \"worldspawn\" }",     // unquoted key
             "",
         }) {
        CHECK_THROWS_WITH_AS(parse_map(bad, "bad.map"), doctest::Contains("bad.map:"), Error);
    }
}

TEST_CASE("bridge: entity translation for the ericw-tools") {
    MapFile m = valve_map();
    MaterialDb materials;
    materials.add(MaterialDef{"*water1", 0, ""});
    const TranslateResult r = translate_for_ericw(m, materials);
    // light_environment became keys of the world, the controller is gone and the spots are lights.
    using Keys = std::vector<std::pair<std::string, std::string>>;
    const auto check_keys = [&](size_t entity, const Keys& keys) {
        for (const auto& [key, value] : keys) CHECK_MESSAGE(m.entities[entity].get(key) == value, key);
    };
    REQUIRE(m.entities.size() == 4);
    CHECK_FALSE(m.entities[0].has("wad"));
    check_keys(0, {{"_wad", kBridgeWadName},
                   {"_sunlight", "180"},
                   {"_sun_mangle", "225 -65 0"},
                   {"_sunlight_color", "165 175 255"},
                   {"_sunlight2", "110"},
                   {"_sunlight2_color", "120 130 200"}});
    // _cone becomes angle (the yaw is dropped); the default is a cone of 40 degrees pointing down.
    check_keys(1, {{"classname", "light"}, {"angle", "60"}, {"mangle", "0 -90 0"}});
    CHECK_FALSE(m.entities[1].has("_cone"));
    check_keys(2, {{"classname", "light"}, {"angle", "40"}, {"mangle", "90 -45 0"}});
    CHECK(m.entities[0].brushes[0].faces[3].texture == "*water1");  // the alias of a liquid
    CHECK(r.renamed_faces == 1);
    CHECK(r.textures == std::vector<std::string>{"*water1", "gb_floor", "{grate1"});

    m = valve_map();
    m.entities[1].set("_light", "255 128 64 300");
    m.entities[1].remove("_color");
    m.entities[1].set("mangle", "10 -30 0");
    translate_for_ericw(m, materials);
    check_keys(0, {{"_sunlight", "300"}, {"_sunlight_color", "255 128 64"}, {"_sun_mangle", "10 -30 0"}});

    using Edit = void (*)(MapFile&);
    for (const Edit edit :
         {Edit([](MapFile& map) { map.entities.push_back(MapEntity(map.entities[1])); }),  // two suns
          Edit([](MapFile& map) { map.entities[1].set("_light", "1 2"); }),
          Edit([](MapFile& map) { map.entities[0].brushes[0].faces[0].texture = "Upper_Case"; }),
          Edit([](MapFile& map) { map.entities[0].brushes[0].faces[0].texture = "longer_than_15_ch"; })}) {
        m = valve_map();
        edit(m);
        CHECK_THROWS_AS(translate_for_ericw(m, materials), Error);
    }
}

TEST_CASE("bridge: names-only WAD2 layout") {
    std::map<std::string, std::pair<u32, u32>> sizes = {
        {"gb_floor", {128, 128}}, {"skip", {64, 64}}, {"{grate1", {64, 32}}};
    const std::vector<u8> wad = build_names_only_wad(sizes);
    REQUIRE(wad.size() == 12 + 3 * 40 + 3 * 32);
    const auto u32_at = [&](size_t at) {
        u32 v = 0;
        std::memcpy(&v, wad.data() + at, 4);
        return v;
    };
    const auto text_at = [&](size_t at) { return std::string(reinterpret_cast<const char*>(wad.data() + at)); };
    CHECK(std::memcmp(wad.data(), "WAD2", 4) == 0);
    CHECK(u32_at(4) == 3);
    REQUIRE(u32_at(8) == 12 + 120);
    const size_t entry = 12 + 120 + 2 * 32;  // the directory entry of {grate1, the third name
    CHECK(wad[entry + 12] == 0x44);
    CHECK(text_at(entry + 16) == "{grate1");
    const size_t lump = u32_at(entry);
    CHECK(text_at(lump) == "{grate1");
    CHECK(u32_at(lump + 16) == 64);
    CHECK(u32_at(lump + 20) == 32);
    sizes["this_name_is_too_long"] = {1, 1};
    CHECK_THROWS_AS(build_names_only_wad(sizes), Error);
}

TEST_CASE("materials: names, flags and aliases") {
    const MaterialDb db = grimc_test::shipped_materials();
    CHECK(db.canonical_name("water1") == "*water1");
    CHECK(db.canonical_name("WATER1") == "*water1");
    CHECK(db.canonical_name("gb_floor") == "gb_floor");
    CHECK((db.material_flags("rune_glow1") & gb::kMatFullbright));
    CHECK((db.material_flags("{grate1") & gb::kMatAlphaTest));
    CHECK((db.material_flags("*water1") & gb::kMatLiquid));
    CHECK((db.material_flags("sky_dusk") & gb::kMatSky));
    CHECK((db.material_flags("clip") & gb::kMatNoDraw));
    CHECK((db.material_flags("+0torch") & gb::kMatAnimated));
    CHECK(db.material_flags("gb_floor") == 0);
    CHECK(texture_file_stem("*water1") == "water1");
    CHECK(texture_file_stem("{grate1") == "{grate1");
    CHECK(liquid_contents("*slime0") == gb::kContentsSlime);
    CHECK(liquid_contents("*lava1") == gb::kContentsLava);
    CHECK(liquid_contents("*water1") == gb::kContentsWater);
    u32 w = 0, h = 0;
    const fs::path textures = grim_test::source_path("content/textures");
    CHECK(png_texture_size(textures, "gb_floor", &w, &h));
    CHECK(w > 0);
    CHECK_FALSE(png_texture_size(textures, "no_such_texture", &w, &h));
}

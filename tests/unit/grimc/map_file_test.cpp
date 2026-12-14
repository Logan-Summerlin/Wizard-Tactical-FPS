// grimc: .map parser/writer, entity translation for ericw-tools, WAD2.
#include <doctest.h>

#include <cstring>

#include "engine/formats/gbsp.h"
#include "tools/grimc/bridge.h"
#include "tools/grimc/bridge_translate.h"
#include "tools/grimc/map_file.h"

using namespace grimc;

namespace {

const char* kValveMap = R"(// Game: Spellstrike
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

const char* kQuakeMap = R"(
{
"classname" "worldspawn"
{
( 0 0 0 ) ( 0 64 0 ) ( 64 64 0 ) GROUND1_6 0 0 0 1.000000 1.000000
( 0 0 64 ) ( 64 0 64 ) ( 64 64 64 ) ground1_6 16 -8 90 0.5 0.5
( 0 0 0 ) ( 64 0 0 ) ( 64 0 64 ) *slime0 0 0 0 1 1 0 0 0
( 0 64 0 ) ( 0 64 64 ) ( 64 64 64 ) sky4 0 0 0 1 1
( 0 0 0 ) ( 0 0 64 ) ( 0 64 64 ) +0button 0 0 0 1 1
( 64 0 0 ) ( 64 64 0 ) ( 64 64 64 ) "quoted_tex" 0 0 0 1 1
}
}
{
"classname" "func_door"
"angle" "-1"
{
(0 0 0) (0 64 0) (64 64 0) metal 0 0 0 1 1
(0 0 64) (64 0 64) (64 64 64) metal 0 0 0 1 1
(0 0 0) (64 0 0) (64 0 64) metal 0 0 0 1 1
(0 64 0) (0 64 64) (64 64 64) metal 0 0 0 1 1
(0 0 0) (0 0 64) (0 64 64) metal 0 0 0 1 1
(64 0 0) (64 64 0) (64 64 64) metal 0 0 0 1 1
}
}
)";

}  // namespace

TEST_CASE("map: Valve 220 parse") {
    const MapFile m = parse_map(kValveMap, "valve.map");
    CHECK(m.format == MapFormat::Valve220);
    REQUIRE(m.entities.size() == 6);
    const MapEntity& w = m.entities[0];
    CHECK(w.classname() == "worldspawn");
    CHECK(w.get("wad") == "old.wad");
    REQUIRE(w.brushes.size() == 1);
    const MapBrush& b = w.brushes[0];
    REQUIRE(b.faces.size() == 6);
    CHECK(b.faces[2].texture == "{grate1");
    CHECK(b.faces[3].texture == "water1");
    CHECK(b.faces[0].valve);
    CHECK(b.faces[2].tail == "[ 1 0 0 0.5 ] [ 0 0 -1 0 ] 0 1 1");
    CHECK(b.faces[0].point_text[0] == "-64 -64 -16");
    CHECK(b.faces[0].line == 10);
    // Plane orientation: outward normals.
    const DPlane bottom = b.faces[0].plane();
    CHECK(bottom.normal.z == doctest::Approx(-1.0));
    CHECK(bottom.dist == doctest::Approx(16.0));
    const DPlane top = b.faces[1].plane();
    CHECK(top.normal.z == doctest::Approx(1.0));
    CHECK(top.dist == doctest::Approx(0.0));
    const DPlane south = b.faces[2].plane();
    CHECK(south.normal.y == doctest::Approx(-1.0));
    CHECK(south.dist == doctest::Approx(64.0));
}

TEST_CASE("map: Quake standard format parse") {
    const MapFile m = parse_map(kQuakeMap, "quake.map");
    CHECK(m.format == MapFormat::Quake);
    REQUIRE(m.entities.size() == 2);
    const MapBrush& b = m.entities[0].brushes[0];
    REQUIRE(b.faces.size() == 6);
    CHECK_FALSE(b.faces[0].valve);
    CHECK(b.faces[0].texture == "GROUND1_6");
    CHECK(b.faces[1].tail == "16 -8 90 0.5 0.5");
    CHECK(b.faces[2].texture == "*slime0");
    CHECK(b.faces[2].tail == "0 0 0 1 1 0 0 0");  // Quake 2 style extras
    CHECK(b.faces[4].texture == "+0button");
    CHECK(b.faces[5].texture == "quoted_tex");
    // Points glued to parentheses parse too.
    const MapBrush& door = m.entities[1].brushes[0];
    REQUIRE(door.faces.size() == 6);
    CHECK(door.faces[0].points[1].y == 64.0);
    CHECK(door.faces[0].point_text[1] == "0 64 0");
    // normal = normalize(cross(p0 - p1, p2 - p1)): (0 0 0) (0 64 0) (64 64 0) gives +Z.
    CHECK(door.faces[0].plane().normal.z == doctest::Approx(1.0));
    CHECK(door.faces[0].plane().dist == doctest::Approx(0.0));
}

TEST_CASE("map: writer round trip") {
    const MapFile m = parse_map(kValveMap, "valve.map");
    const std::string text = write_map(m, "round trip");
    const MapFile again = parse_map(text, "again.map");
    REQUIRE(again.entities.size() == m.entities.size());
    for (size_t i = 0; i < m.entities.size(); ++i) {
        CHECK(again.entities[i].keys == m.entities[i].keys);
        REQUIRE(again.entities[i].brushes.size() == m.entities[i].brushes.size());
        for (size_t b = 0; b < m.entities[i].brushes.size(); ++b) {
            const auto& fa = again.entities[i].brushes[b].faces;
            const auto& fb = m.entities[i].brushes[b].faces;
            REQUIRE(fa.size() == fb.size());
            for (size_t f = 0; f < fa.size(); ++f) {
                CHECK(fa[f].texture == fb[f].texture);
                CHECK(fa[f].tail == fb[f].tail);
                for (int k = 0; k < 3; ++k) CHECK(fa[f].point_text[k] == fb[f].point_text[k]);
            }
        }
    }
    CHECK(text.find("// Format: Valve") != std::string::npos);
}

TEST_CASE("map: entity key helpers") {
    MapEntity e;
    e.keys = {{"a", "1"}, {"b", "2"}, {"a", "3"}};
    CHECK(e.get("a") == "3");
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
    const char* bad[] = {
        "{ \"classname\" \"worldspawn\" ",                                        // unterminated entity
        "\"classname\" \"worldspawn\"",                                           // no brace
        "{ \"classname\" \"worldspawn\" { ( 0 0 0 ) ( 1 1 1 ) } }",               // truncated face
        "{ \"classname\" \"worldspawn\" { patchDef2 { } } }",                     // patch
        "{ \"classname\" \"worldspawn\" { ( 0 0 0 ) ( 0 1 0 ) ( 1 1 0 ) tex [ 1 0 0 0 ] 0 1 1 } }",  // bad axes
        "{ \"classname\" \"worldspawn\" { ( 0 0 x ) ( 0 1 0 ) ( 1 1 0 ) tex 0 0 0 1 1 } }",  // bad number
        "{ \"classname\" \"info_null\" }",                                        // first entity not worldspawn
        "{ classname \"worldspawn\" }",                                           // unquoted key
        "",                                                                       // empty
    };
    for (const char* t : bad) {
        CHECK_THROWS_AS(parse_map(t, "bad.map"), Error);
    }
    try {
        parse_map("{\n\"classname\" \"worldspawn\"\n{\n( 0 0 0 ) ( 1 1 1 )\n}\n}\n", "lines.map");
        FAIL("expected an error");
    } catch (const Error& e) {
        CHECK(std::string(e.what()).find("lines.map:") != std::string::npos);
    }
}

TEST_CASE("bridge: entity translation for ericw-tools") {
    MapFile m = parse_map(kValveMap, "valve.map");
    MaterialDb mats;
    mats.add(MaterialDef{"*water1", 0, ""});
    const TranslateResult r = translate_for_ericw(m, mats);
    const MapEntity& w = m.entities[0];
    CHECK_FALSE(w.has("wad"));
    CHECK(w.get("_wad") == kBridgeWadName);
    CHECK(w.get("_sunlight") == "180");
    CHECK(w.get("_sun_mangle") == "225 -65 0");
    CHECK(w.get("_sunlight_color") == "165 175 255");
    CHECK(w.get("_sunlight2") == "110");
    CHECK(w.get("_sunlight2_color") == "120 130 200");
    // light_environment and light_style_controller are gone; spots became lights.
    for (const MapEntity& e : m.entities) {
        CHECK(e.classname() != "light_environment");
        CHECK(e.classname() != "light_style_controller");
        CHECK(e.classname() != "light_spot");
    }
    REQUIRE(m.entities.size() == 4);
    CHECK(m.entities[1].classname() == "light");
    CHECK(m.entities[1].get("angle") == "60");       // _cone -> angle; the yaw "angle" is dropped
    CHECK(m.entities[1].get("mangle") == "0 -90 0");  // default spot direction
    CHECK_FALSE(m.entities[1].has("_cone"));
    CHECK(m.entities[2].get("angle") == "40");       // default cone
    CHECK(m.entities[2].get("mangle") == "90 -45 0");
    // Liquid alias.
    CHECK(m.entities[0].brushes[0].faces[3].texture == "*water1");
    CHECK(r.renamed_faces == 1);
    CHECK(r.textures == std::vector<std::string>{"*water1", "gb_floor", "{grate1"});
}

TEST_CASE("bridge: translation errors and sun variants") {
    MaterialDb mats;
    {
        MapFile m = parse_map(kValveMap, "valve.map");
        m.entities.push_back(m.entities[1]);  // second light_environment
        CHECK_THROWS_AS(translate_for_ericw(m, mats), Error);
    }
    {
        MapFile m = parse_map(kValveMap, "valve.map");
        m.entities[1].set("_light", "1 2");
        CHECK_THROWS_AS(translate_for_ericw(m, mats), Error);
    }
    {
        MapFile m = parse_map(kValveMap, "valve.map");
        m.entities[1].set("_light", "255 128 64 300");
        m.entities[1].remove("_color");
        m.entities[1].set("mangle", "10 -30 0");
        translate_for_ericw(m, mats);
        CHECK(m.entities[0].get("_sunlight") == "300");
        CHECK(m.entities[0].get("_sunlight_color") == "255 128 64");
        CHECK(m.entities[0].get("_sun_mangle") == "10 -30 0");
    }
    {
        MapFile m = parse_map(kValveMap, "valve.map");
        m.entities[0].brushes[0].faces[0].texture = "Upper_Case";
        CHECK_THROWS_AS(translate_for_ericw(m, mats), Error);
    }
    {
        MapFile m = parse_map(kValveMap, "valve.map");
        m.entities[0].brushes[0].faces[0].texture = "a_very_long_texture_name";
        CHECK_THROWS_AS(translate_for_ericw(m, mats), Error);
    }
}

TEST_CASE("bridge: names-only WAD2 layout") {
    std::map<std::string, std::pair<u32, u32>> sizes = {{"gb_floor", {128, 128}}, {"{grate1", {64, 32}}, {"skip", {64, 64}}};
    const std::vector<u8> wad = build_names_only_wad(sizes);
    REQUIRE(wad.size() == 12 + 3 * 40 + 3 * 32);
    CHECK(std::memcmp(wad.data(), "WAD2", 4) == 0);
    i32 count, dir;
    std::memcpy(&count, wad.data() + 4, 4);
    std::memcpy(&dir, wad.data() + 8, 4);
    CHECK(count == 3);
    CHECK(dir == 12 + 120);
    // Directory entry 1 ('{grate1', sorted after 'gb_floor'? std::map order: "gb_floor" < "skip" < "{grate1").
    const u8* e = wad.data() + dir + 2 * 32;
    i32 filepos;
    std::memcpy(&filepos, e, 4);
    CHECK(e[12] == 0x44);
    CHECK(std::strcmp(reinterpret_cast<const char*>(e + 16), "{grate1") == 0);
    const u8* lump = wad.data() + filepos;
    CHECK(std::strcmp(reinterpret_cast<const char*>(lump), "{grate1") == 0);
    u32 w, h;
    std::memcpy(&w, lump + 16, 4);
    std::memcpy(&h, lump + 20, 4);
    CHECK(w == 64);
    CHECK(h == 32);
    sizes["this_name_is_too_long"] = {1, 1};
    CHECK_THROWS_AS(build_names_only_wad(sizes), Error);
}

TEST_CASE("bridge: unexpected tool warnings") {
    const std::string qbsp = "foo\nWARNING: Multiple info_player_start entities\nWARNING: something bad\n";
    const auto w = unexpected_warnings("qbsp", qbsp);
    REQUIRE(w.size() == 1);
    CHECK(w[0] == "WARNING: something bad");
    CHECK(unexpected_warnings("light", "all good\nError: oops\n").size() == 1);
    CHECK(unexpected_warnings("vis", "ok\n").empty());
}

TEST_CASE("materials: names, flags and aliases") {
    MaterialDb db;
    db.load(fs::path(GRIM_SOURCE_DIR) / "content/defs/materials.gdf");
    CHECK(db.size() > 10);
    CHECK(db.canonical_name("water1") == "*water1");
    CHECK(db.canonical_name("WATER1") == "*water1");
    CHECK(db.canonical_name("gb_floor") == "gb_floor");
    namespace gb = grim::gbsp;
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
    const fs::path textures = fs::path(GRIM_SOURCE_DIR) / "content/textures";
    if (fs::exists(textures / "gb_floor.png")) {
        CHECK(png_texture_size(textures, "gb_floor", &w, &h));
        CHECK(w > 0);
    }
    CHECK_FALSE(png_texture_size(textures, "no_such_texture", &w, &h));
}

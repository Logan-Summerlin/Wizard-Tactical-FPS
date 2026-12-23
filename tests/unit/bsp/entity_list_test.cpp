// engine/bsp: EntityList parsing.
#include <doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "engine/bsp/entity_list.h"

using namespace grim;

TEST_CASE("entities: parse and typed lookups") {
    EntityList ents;
    const Status st = ents.parse(R"ENT(// leading comment
{
"classname" "worldspawn"
"message" "Ashford Keep (gray-box v0)"
"_minlight" "32"
}
{
    "classname"
    "info_player_warden"
    "origin"
    "128 -64.5 40"
    "angle"
    "90"
}
{
    "classname"
    "info_player_warden"
    "origin"
    "0 0 40"
    "angles"
    "10 270 5"
}
{
    "classname"
    "func_door"
    "model"
    "*3"
    "angle"
    "-1"
    "speed"
    "bogus"
    "speed"
    "64"
    "empty"
    ""
}
{
"classname" "light"
"model" "*x"
"_color" "255 128"
}
)ENT");
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    REQUIRE(ents.count() == 5);
    CHECK(ents.classname(0) == "worldspawn");
    CHECK(ents.value(0, "message") == "Ashford Keep (gray-box v0)");
    CHECK(ents.value_i32(0, "_minlight") == 32);
    CHECK(ents.value_f32(0, "missing", 7.0f) == 7.0f);
    CHECK(ents.pair_count(0) == 3);
    CHECK(ents.key(0, 1) == "message");
    CHECK(ents.value_at(0, 2) == "32");
    CHECK(ents.key(0, 3).empty());
    CHECK(ents.key(9, 0).empty());

    CHECK(ents.origin(1) == Vec3(128.0f, -64.5f, 40.0f));
    CHECK(ents.value_angles(1) == Angles(0.0f, 90.0f, 0.0f));
    CHECK(ents.value_angles(2) == Angles(10.0f, 270.0f, 5.0f));
    CHECK(ents.value_angles(0, Angles(1, 2, 3)) == Angles(1, 2, 3));
    CHECK(ents.value_angles(3) == Angles(0.0f, -1.0f, 0.0f));  // the "up" special value is left to callers

    CHECK(ents.find_first("info_player_warden") == 1);
    CHECK(ents.find_first("nope") == -1);
    std::vector<u32> wardens;
    ents.for_each_class("info_player_warden", [&](u32 i) { wardens.push_back(i); });
    CHECK(wardens == std::vector<u32>{1, 2});

    CHECK(ents.model_index(3) == 3);
    CHECK(ents.model_index(4) == -1);  // "*x"
    CHECK(ents.model_index(0) == -1);
    CHECK(ents.value_i32(3, "speed") == 64);  // the last value wins
    CHECK(ents.has(3, "empty"));
    CHECK(ents.value_vec3(4, "_color", Vec3(1, 1, 1)) == Vec3(1, 1, 1));  // only two numbers
    CHECK(ents.value_i32(4, "classname", -3) == -3);

    EntityList moved;
    moved = EntityList(std::move(ents));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK(ents.count() == 0);
    CHECK(moved.classname(0) == "worldspawn");
    moved.clear();
    CHECK(moved.classname(0).empty());
}

TEST_CASE("entities: empty and malformed text") {
    EntityList e;
    CHECK(e.parse(std::string_view()));  // regression: memcpy from a null view
    CHECK(e.parse("  // nothing \n"));
    CHECK(e.empty());
    const std::string bad[] = {
        "\"classname\" \"worldspawn\"",    // no braces
        "{ \"classname\" \"worldspawn\"",  // unterminated entity
        "{ \"classname\" }",               // key without value
        "{ \"classname\" { }",             // nested brace
        "{ \"classname\" \"world",         // unterminated string
        "{ \"a\" \"b\" } }",               // stray brace
        "{ \"\" \"b\" }",                  // empty key
        "{ \"a\nb\" \"c\" }",              // newline in string
        "{ /* unterminated comment",
        "{ \"k\" \"" + std::string(5000, 'x') + "\" }",  // too long
    };
    for (const std::string& text : bad) {
        CHECK_MESSAGE(!e.parse(text).ok(), text);
        CHECK(e.count() == 0);
    }
}

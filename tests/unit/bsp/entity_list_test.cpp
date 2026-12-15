// engine/bsp: EntityList parsing.
#include <doctest.h>

#include <string>

#include "engine/bsp/entity_list.h"
#include "engine/core/rng.h"

using namespace grim;

TEST_CASE("entities: basic parse and lookups") {
    const char* text =
        "// leading comment\n"
        "{\n"
        "\"classname\" \"worldspawn\"\n"
        "\"message\" \"Ashford Keep (gray-box v0)\"\n"
        "\"_minlight\" \"32\"\n"
        "}\n"
        "{\n"
        "\"classname\" \"info_player_warden\"\n"
        "\"origin\" \"128 -64.5 40\"\n"
        "\"angle\" \"90\"\n"
        "}\n"
        "{ \"classname\" \"info_player_warden\" \"origin\" \"0 0 40\" \"angles\" \"10 270 5\" }\n"
        "{\n"
        "\"classname\" \"func_door\"\n"
        "\"model\" \"*3\"\n"
        "\"angle\" \"-1\"\n"
        "\"speed\" \"bogus\"\n"
        "\"speed\" \"64\"\n"
        "\"empty\" \"\"\n"
        "}\n"
        "{\n"
        "\"classname\" \"light\"\n"
        "\"model\" \"*x\"\n"
        "\"_color\" \"255 128\"\n"
        "}\n";
    EntityList ents;
    const Status st = ents.parse(text);
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
    REQUIRE(ents.count() == 5);
    CHECK(ents.classname(0) == "worldspawn");
    CHECK(ents.value(0, "message") == "Ashford Keep (gray-box v0)");
    CHECK(ents.value_i32(0, "_minlight") == 32);
    CHECK(ents.value_f32(0, "_minlight") == doctest::Approx(32.0f));
    CHECK(ents.value(0, "missing").empty());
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
    CHECK(ents.value_angles(3) == Angles(0.0f, -1.0f, 0.0f));  // Quake "up" special left to callers

    CHECK(ents.find_first("info_player_warden") == 1);
    CHECK(ents.find_first("nope") == -1);
    int wardens = 0;
    ents.for_each_class("info_player_warden", [&](u32 i) {
        CHECK((i == 1 || i == 2));
        ++wardens;
    });
    CHECK(wardens == 2);

    CHECK(ents.model_index(3) == 3);
    CHECK(ents.model_index(4) == -1);  // "*x"
    CHECK(ents.model_index(0) == -1);
    CHECK(ents.value_i32(3, "speed") == 64);  // last value wins
    CHECK(ents.has(3, "empty"));
    CHECK(ents.value(3, "empty").empty());
    Vec3 v;
    CHECK_FALSE(ents.try_value_vec3(4, "_color", &v));  // only two numbers
    CHECK(ents.value_vec3(4, "_color", Vec3(1, 1, 1)) == Vec3(1, 1, 1));
    CHECK(ents.value_i32(4, "classname", -3) == -3);
}

TEST_CASE("entities: move and clear") {
    EntityList a;
    REQUIRE(a.parse("{ \"classname\" \"worldspawn\" }").ok());
    EntityList b(std::move(a));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK(a.count() == 0);
    CHECK(b.classname(0) == "worldspawn");
    EntityList c;
    c = std::move(b);
    CHECK(c.count() == 1);
    c.clear();
    CHECK(c.empty());
    CHECK(c.classname(0).empty());
    // Empty text is an empty list.
    CHECK(c.parse("").ok());
    CHECK(c.count() == 0);
    CHECK(c.parse("  // nothing \n").ok());
}

TEST_CASE("entities: malformed input fails cleanly") {
    const char* bad[] = {
        "\"classname\" \"worldspawn\"",              // no braces
        "{ \"classname\" \"worldspawn\"",            // unterminated entity
        "{ \"classname\" }",                         // key without value
        "{ \"classname\" { }",                       // nested brace
        "{ \"classname\" \"world",                   // unterminated string
        "{ \"a\" \"b\" } }",                         // stray brace
        "{ \"\" \"b\" }",                            // empty key
        "{ \"a\nb\" \"c\" }",                        // newline in string
        "{ /* unterminated comment",
    };
    for (const char* t : bad) {
        EntityList e;
        const Status st = e.parse(t);
        CHECK_MESSAGE(!st.ok(), t);
        CHECK(e.count() == 0);
    }
    // Too long value.
    std::string longv = "{ \"k\" \"" + std::string(5000, 'x') + "\" }";
    EntityList e;
    CHECK_FALSE(e.parse(longv).ok());
}

TEST_CASE("entities: random text never crashes") {
    Rng rng(4242);
    const char alphabet[] = "{}\" \n\tabc019*/-_";
    for (int iter = 0; iter < 2000; ++iter) {
        std::string s;
        const int len = static_cast<int>(rng.range_i32(0, 200));
        for (int i = 0; i < len; ++i) s += alphabet[rng.range_i32(0, static_cast<i32>(sizeof(alphabet)) - 2)];
        EntityList e;
        if (e.parse(s).ok()) {
            for (u32 i = 0; i < e.count(); ++i) {
                (void)e.classname(i);
                (void)e.origin(i);
                (void)e.model_index(i);
                for (u32 k = 0; k < e.pair_count(i); ++k) CHECK(!e.key(i, k).empty());
            }
        }
    }
}

// Tests for engine/core/gdf.h, including the PROJECT_PLAN examples verbatim.
#include <doctest.h>

#include <string>
#include <vector>

#include "engine/core/gdf.h"

using namespace grim;

namespace {

// PROJECT_PLAN section 10.2, verbatim.
const char* const kItemExample = R"GDF(item stormcaller_staff {
    display_name    "Stormcaller Staff"
    slot            primary
    school          storm
    side            covenant
    cost            2700
    kill_reward     300
    spellbook_pages 4
    move_speed      221
    viewmodel       "models/v_staff_storm.gmdl"
    worldmodel      "models/w_staff_storm.gmdl"

    resource { type charges   charges 30   reserve 90   recharge_time 2.5 }

    primary_cast {
        delivery        hitscan
        interval        0.100
        automatic       true
        damage          36
        falloff         0.98 per 500
        headshot_mult   4.0
        ward_pen        0.775
        penetration     2
        spread          { stand 0.30  crouch 0.20  walk 1.10  run 6.0  air 14.0 }
        first_cast      { idle_time 0.4  spread 0.0 }
        drift           "drift/storm_arc_v1"
        on_hit          [ status shock 0.10   decal scorch_small   fx bolt_impact ]
        on_water        [ electrify radius 96 damage 15 ]
        cast_fx         storm_cast
        cast_sound      { sound "storm/cast"  audible 2600  far_layer "storm/cast_far" }
        dlight          { color 0.55 0.65 1.0  radius 180  time 0.06 }
        tracer          { beam storm_bolt  segments 12  noise 6 }
    }
}
)GDF";

// PROJECT_PLAN section 6.5, verbatim.
const char* const kMaterialExample = R"GDF(material "castle/stone_wall_03" {
    albedo        "textures/castle/stone_wall_03.png"
    detail        "textures/detail/stone_grain.png"   scale 8   // Medium and up
    surface       stone          // footsteps, impact effects, penetration resistance
    normal        "textures/castle/stone_wall_03_n.png"         // High only, dynamic lights
    multipurpose  "textures/castle/stone_wall_03_mp.png"        // reflection and self-illum masks
    lightmap_scale 16
}
)GDF";

std::vector<std::string> values_of(const GdfNode* node) {
    std::vector<std::string> out;
    if (node) {
        for (std::string_view v : node->values) out.emplace_back(v);
    }
    return out;
}

std::vector<std::string> list_of(const GdfNode* node) {
    std::vector<std::string> out;
    if (node) {
        for (std::string_view v : node->list) out.emplace_back(v);
    }
    return out;
}

using Strings = std::vector<std::string>;

}  // namespace

TEST_CASE("GDF parses the section 10.2 item example as intended") {
    GdfDocument doc;
    const Status status = gdf_parse(kItemExample, "items.gdf", doc);
    REQUIRE_MESSAGE(status.ok(), (status.ok() ? "" : status.error().message));
    REQUIRE(doc.root().child_count == 1);

    const GdfNode* item = doc.root().find("item");
    REQUIRE(item);
    CHECK(values_of(item) == Strings{"stormcaller_staff"});
    CHECK(item->has_block);
    CHECK(item->line == 1);
    CHECK(item->get_str("display_name") == "Stormcaller Staff");
    CHECK(item->get_str("slot") == "primary");
    CHECK(item->get_str("school") == "storm");
    CHECK(item->get_str("side") == "covenant");
    CHECK(item->get_i32("cost", 0) == 2700);
    CHECK(item->get_i32("kill_reward", 0) == 300);
    CHECK(item->get_i32("spellbook_pages", 0) == 4);
    CHECK(item->get_f32("move_speed", 0) == 221.0f);
    CHECK(item->get_str("viewmodel") == "models/v_staff_storm.gmdl");
    CHECK(item->get_str("worldmodel") == "models/w_staff_storm.gmdl");

    // Single-line block rule.
    const GdfNode* resource = item->find("resource");
    REQUIRE(resource);
    CHECK(resource->child_count == 4);
    CHECK(values_of(resource->find("type")) == Strings{"charges"});
    CHECK(resource->get_i32("charges", 0) == 30);
    CHECK(resource->get_i32("reserve", 0) == 90);
    CHECK(resource->get_f32("recharge_time", 0) == 2.5f);

    const GdfNode* cast = item->find("primary_cast");
    REQUIRE(cast);
    CHECK(cast->get_str("delivery") == "hitscan");
    CHECK(cast->get_f32("interval", 0) == doctest::Approx(0.1f));
    CHECK(cast->get_bool("automatic", false));
    CHECK(cast->get_i32("damage", 0) == 36);
    // A statement on its own line keeps every token.
    CHECK(values_of(cast->find("falloff")) == Strings{"0.98", "per", "500"});
    CHECK(cast->get_f32("headshot_mult", 0) == 4.0f);
    CHECK(cast->get_f32("ward_pen", 0) == doctest::Approx(0.775f));
    CHECK(cast->get_i32("penetration", 0) == 2);

    const GdfNode* spread = cast->find("spread");
    REQUIRE(spread);
    CHECK(spread->values.empty());
    CHECK(spread->child_count == 5);
    CHECK(spread->get_f32("stand", 0) == doctest::Approx(0.30f));
    CHECK(spread->get_f32("crouch", 0) == doctest::Approx(0.20f));
    CHECK(spread->get_f32("walk", 0) == doctest::Approx(1.10f));
    CHECK(spread->get_f32("run", 0) == doctest::Approx(6.0f));
    CHECK(spread->get_f32("air", 0) == doctest::Approx(14.0f));

    const GdfNode* first_cast = cast->find("first_cast");
    REQUIRE(first_cast);
    CHECK(first_cast->get_f32("idle_time", 0) == doctest::Approx(0.4f));
    CHECK(first_cast->get_f32("spread", -1) == 0.0f);

    CHECK(cast->get_str("drift") == "drift/storm_arc_v1");
    const GdfNode* on_hit = cast->find("on_hit");
    REQUIRE(on_hit);
    CHECK(on_hit->has_list);
    CHECK(on_hit->values.empty());
    CHECK(list_of(on_hit) == Strings{"status", "shock", "0.10", "decal", "scorch_small", "fx", "bolt_impact"});
    CHECK(list_of(cast->find("on_water")) == Strings{"electrify", "radius", "96", "damage", "15"});
    CHECK(cast->get_str("cast_fx") == "storm_cast");

    const GdfNode* sound = cast->find("cast_sound");
    REQUIRE(sound);
    CHECK(sound->get_str("sound") == "storm/cast");
    CHECK(sound->get_i32("audible", 0) == 2600);
    CHECK(sound->get_str("far_layer") == "storm/cast_far");

    const GdfNode* dlight = cast->find("dlight");
    REQUIRE(dlight);
    const Vec3 color = dlight->get_vec3("color", Vec3());
    CHECK(color.x == doctest::Approx(0.55f));
    CHECK(color.y == doctest::Approx(0.65f));
    CHECK(color.z == doctest::Approx(1.0f));
    CHECK(dlight->get_i32("radius", 0) == 180);
    CHECK(dlight->get_f32("time", 0) == doctest::Approx(0.06f));

    const GdfNode* tracer = cast->find("tracer");
    REQUIRE(tracer);
    CHECK(tracer->get_str("beam") == "storm_bolt");
    CHECK(tracer->get_i32("segments", 0) == 12);
    CHECK(tracer->get_i32("noise", 0) == 6);
    CHECK(cast->child_count == 17);
}

TEST_CASE("GDF parses the section 6.5 material example as intended") {
    GdfDocument doc;
    const Status status = gdf_parse(kMaterialExample, "materials.gdf", doc);
    REQUIRE_MESSAGE(status.ok(), (status.ok() ? "" : status.error().message));
    const GdfNode* material = doc.root().find("material");
    REQUIRE(material);
    CHECK(values_of(material) == Strings{"castle/stone_wall_03"});
    CHECK(material->get_str("albedo") == "textures/castle/stone_wall_03.png");
    // Multi-line block: the whole line belongs to the statement; comments end it.
    CHECK(values_of(material->find("detail")) == Strings{"textures/detail/stone_grain.png", "scale", "8"});
    CHECK(material->get_str("surface") == "stone");
    CHECK(material->get_str("normal") == "textures/castle/stone_wall_03_n.png");
    CHECK(material->get_str("multipurpose") == "textures/castle/stone_wall_03_mp.png");
    CHECK(material->get_i32("lightmap_scale", 0) == 16);
    CHECK(material->child_count == 6);
    CHECK(material->find("lightmap_scale")->line == 7);
}

TEST_CASE("GDF structure: siblings, Allman braces, comments, escapes") {
    const char* text = R"GDF(
/* block comment
   spanning lines */
spell fireball { speed 1200 }
spell frostshard
{
    speed 1800
    tags [ frost
           projectile ]   // list spanning lines
    name "Frost \"Shard\""
}
empty {}
flag
negative -5 +3 .5
)GDF";
    GdfDocument doc;
    const Status status = gdf_parse(text, "spells.gdf", doc);
    REQUIRE_MESSAGE(status.ok(), (status.ok() ? "" : status.error().message));
    CHECK(doc.root().count("spell") == 2);
    const GdfNode* first = doc.root().find("spell");
    REQUIRE(first);
    CHECK(first->line == 4);
    CHECK(first->get_i32("speed", 0) == 1200);
    const GdfNode* second = doc.root().find_next(first, "spell");
    REQUIRE(second);
    CHECK(values_of(second) == Strings{"frostshard"});
    CHECK(second->has_block);
    CHECK(second->get_i32("speed", 0) == 1800);
    CHECK(list_of(second->find("tags")) == Strings{"frost", "projectile"});
    CHECK(second->get_str("name") == "Frost \"Shard\"");
    CHECK(doc.root().find_next(second, "spell") == nullptr);
    const GdfNode* empty = doc.root().find("empty");
    REQUIRE(empty);
    CHECK(empty->has_block);
    CHECK(empty->child_count == 0);
    const GdfNode* flag = doc.root().find("flag");
    REQUIRE(flag);
    CHECK(flag->values.empty());
    CHECK_FALSE(flag->has_block);
    CHECK(values_of(doc.root().find("negative")) == Strings{"-5", "+3", ".5"});
    CHECK(doc.root().find("negative")->value_f32(2, 0) == 0.5f);

    int children = 0;
    for (const GdfNode& c : doc.root().children()) {
        CHECK_FALSE(c.key.empty());
        ++children;
    }
    CHECK(children == 5);
    CHECK(doc.node_count() > 5);
}

TEST_CASE("GDF single-line rule details") {
    GdfDocument doc;
    // Quoted strings and numbers never start a statement; an identifier
    // after the first value does.
    REQUIRE(gdf_parse("x { a \"q r\" \"s\" 1 b c d }\n", "t", doc).ok());
    const GdfNode* x = doc.root().find("x");
    REQUIRE(x);
    CHECK(values_of(x->find("a")) == Strings{"q r", "s", "1"});
    CHECK(values_of(x->find("b")) == Strings{"c"});
    CHECK(x->find("d") != nullptr);
    CHECK(x->find("d")->values.empty());

    // Mixed: the first line is inline, the next line is a normal statement.
    REQUIRE(gdf_parse("s { stand 0.3 crouch 0.2\n  walk 1.1 run fast }\n", "t", doc).ok());
    const GdfNode* s = doc.root().find("s");
    REQUIRE(s);
    CHECK(s->get_f32("crouch", 0) == doctest::Approx(0.2f));
    CHECK(values_of(s->find("walk")) == Strings{"1.1", "run", "fast"});

    // Nested inline blocks on one line, followed by another statement.
    REQUIRE(gdf_parse("o { inner { k 1 } after 2 }\n", "t", doc).ok());
    const GdfNode* o = doc.root().find("o");
    REQUIRE(o);
    CHECK(o->find("inner")->get_i32("k", 0) == 1);
    CHECK(o->get_i32("after", 0) == 2);

    // Accessor fallbacks.
    CHECK(o->get_i32("missing", -7) == -7);
    CHECK(o->get_str("missing", "dflt") == "dflt");
    CHECK(o->find("inner")->get_f32("k", 0) == 1.0f);
    CHECK(o->get_vec3("after", Vec3(1, 2, 3)) == Vec3(1, 2, 3));  // too few values
    CHECK(o->get_bool("after", true) == true);                    // "2" is not a bool
}

TEST_CASE("GDF errors report source and line") {
    struct Case {
        const char* text;
        const char* expected;
    };
    const Case cases[] = {
        {"a {\n  b 1\n", "t.gdf:1: unterminated block"},
        {"a 1\n}\n", "t.gdf:2: unexpected '}'"},
        {"a [ x y\n\n", "t.gdf:1: unterminated list"},
        {"a [ x { ]\n", "t.gdf:1: unexpected '{' inside a list"},
        {"a \"open\n", "t.gdf:1: newline in quoted string"},
        {"a 1\n/* never closed\n", "t.gdf:2: unterminated /* comment"},
        {"\n\n{ x 1 }\n", "t.gdf:3: unexpected '{'"},
        {"\"quoted\" key\n", "t.gdf:1: expected a key"},
        {"a [ 1 ] [ 2 ]\n", "t.gdf:1: a statement may have only one"},
        {"a 1 ]\n", "t.gdf:1: unexpected ']'"},
    };
    for (const Case& c : cases) {
        GdfDocument doc;
        const Status status = gdf_parse(c.text, "t.gdf", doc);
        REQUIRE_FALSE(status.ok());
        CHECK(status.error().code == ErrorCode::Corrupt);
        const std::string message = status.error().message;
        CHECK_MESSAGE(message.find(c.expected) == 0, message, " (expected prefix ", c.expected, ")");
        CHECK(doc.root().child_count == 0);  // cleared on error
    }

    // Excessive nesting is rejected instead of overflowing the stack.
    std::string deep;
    for (int i = 0; i < 100; ++i) deep += "a {\n";
    for (int i = 0; i < 100; ++i) deep += "}\n";
    GdfDocument doc;
    const Status status = gdf_parse(deep, "deep.gdf", doc);
    REQUIRE_FALSE(status.ok());
    CHECK(std::string(status.error().message).find("nested deeper") != std::string::npos);
}

TEST_CASE("GdfDocument is movable and reusable") {
    GdfDocument doc;
    REQUIRE(gdf_parse("a 1\nb 2\n", "first", doc).ok());
    GdfDocument moved = std::move(doc);
    CHECK(moved.root().get_i32("b", 0) == 2);
    CHECK(std::string(moved.source_name()) == "first");
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK(doc.root().child_count == 0);
    REQUIRE(gdf_parse("c 3\n", "second", moved).ok());
    CHECK(moved.root().find("a") == nullptr);
    CHECK(moved.root().get_i32("c", 0) == 3);
    REQUIRE(gdf_parse("", "empty", moved).ok());
    CHECK(moved.root().child_count == 0);
}

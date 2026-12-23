// Tests for engine/core/entity_schema.h: the schema format (strict parsing, inheritance) and entity_schema_validate.
#include <doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "core_test_util.h"
#include "engine/core/entity_schema.h"
#include "test_support.h"

using namespace grim;

namespace {

const char* const kSchema = R"GDF(schema 1
note "Header line"
note ""
asset sky {
    file "{}_ft.png" "{}_bk.png"
}
asset sound {
    defined_in "sounds/sounds.gdf" sound
}
section "Bases"
base Targetname {
    field targetname target_source { label "Name" }
}
base Target {
    field target target_destination { label "Target" }
}
base Hull {
    size -16 -16 -36 16 16 36
    field angle integer { label "Yaw"  default 0 }
    flag 1 "Base flag"
}
section "Things"
class worldspawn solid {
    field message string { label "Title" }
    field mapversion integer { label "Format"  hidden true }
}
class thing point {
    base    Targetname Hull
    color   10 20 30
    help    "A thing."
    field health integer { label "Health"  default 100  min 1  max 1000 }
    field speed float { label "Speed"  default "2.5" }
    field mode choices {
        label   "Mode"
        default "A"
        choice "A" "Alpha"
        choice 7 "Seven"
    }
    field tint color255 { label "Tint"  default "255 128 0" }
    field sprite sprite { label "Sprite" }
    field angle integer { label "Own yaw"  default 90 }
    flag 2 "Own flag" on
}
class door solid {
    base    Targetname Target
    field noise sound { label "Sound"  required true }
    field on_hit string {
        label "On hit"
        refers sound after sound noise
        refers sky after mesh
    }
}
class alias point {
    hidden  true
}
)GDF";

using Pairs = std::vector<std::pair<std::string, std::string>>;

// Entity i has line number 10 * i.
class TestSource final : public EntitySource {
public:
    explicit TestSource(std::vector<Pairs> entities) : ents(std::move(entities)) {}
    u32 entity_count() const override { return static_cast<u32>(ents.size()); }
    u32 pair_count(u32 e) const override { return static_cast<u32>(ents[e].size()); }
    std::string_view key(u32 e, u32 p) const override { return ents[e][p].first; }
    std::string_view value(u32 e, u32 p) const override { return ents[e][p].second; }
    u32 line(u32 e) const override { return e * 10; }
    std::vector<Pairs> ents;
};

// A schema that must parse.
struct Schema : EntitySchema {
    explicit Schema(const std::string& text = kSchema) : EntitySchema(MemTag::Temp) {
        const Status st = parse(text, "t.gdf");
        REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    }
};

std::string error_of(const std::string& text) {
    EntitySchema s(MemTag::Temp);
    const Status st = s.parse(text, "t.gdf");
    return st ? std::string() : std::string(st.error().message);
}

const SchemaField& field_of(const EntitySchema& s, const char* cls, const char* name) {
    const SchemaClass* c = s.find_class(cls);
    REQUIRE(c);
    const SchemaField* f = s.find_field(*c, name);
    REQUIRE(f);
    return *f;
}

}  // namespace

TEST_CASE("entity schema: parses classes, bases, fields, choices, flags and assets") {
    const Schema s;
    REQUIRE(s.notes().size() == 2);
    CHECK(s.notes()[0] == "Header line");
    CHECK(s.classes().size() == 7);
    CHECK(s.find_class("Targetname")->section == "Bases");
    CHECK(s.find_class("worldspawn")->section == "Things");
    CHECK(s.find_class("alias")->hidden);

    const SchemaClass& thing = *s.find_class("thing");
    CHECK(thing.kind == SchemaClassKind::Point);
    CHECK(thing.help == "A thing.");
    CHECK(thing.color[2] == "30");
    CHECK_FALSE(thing.has_size);  // only the base has one
    REQUIRE(s.bases(thing).size() == 2);
    CHECK(s.class_at(s.bases(thing)[0]).name == "Targetname");
    CHECK(s.fields(thing).size() == 6);
    CHECK(s.flags(thing)[0].on);
    CHECK(s.flag_mask(thing) == 3u);

    // Own fields override base fields; inherited ones resolve through the bases.
    CHECK(field_of(s, "thing", "angle").default_value == "90");
    CHECK(field_of(s, "thing", "targetname").type == SchemaFieldType::TargetSource);
    CHECK(s.find_field(thing, "nothing") == nullptr);
    std::vector<std::string> names;  // own first, each name once, then bases in order
    s.for_each_field(thing, [&](const SchemaField& f) { names.emplace_back(f.name); });
    CHECK(names == std::vector<std::string>{"health", "speed", "mode", "tint", "sprite", "angle", "targetname"});
    const SchemaField& mode = field_of(s, "thing", "mode");
    REQUIRE(s.choices(mode).size() == 2);
    CHECK(s.choices(mode)[1].value == "7");
    CHECK(s.choices(mode)[1].label == "Seven");
    CHECK(field_of(s, "thing", "health").has_min);
    CHECK(field_of(s, "thing", "health").max == 1000.0);

    REQUIRE(s.find_asset("sky"));
    REQUIRE(s.asset_files(*s.find_asset("sky")).size() == 2);
    CHECK(s.asset_files(*s.find_asset("sky"))[1] == "{}_bk.png");
    CHECK(s.find_asset("sound")->defined_in == "sounds/sounds.gdf");
    CHECK(s.find_asset("sound")->statement == "sound");
    const SchemaField& on_hit = field_of(s, "door", "on_hit");
    REQUIRE(s.refs(on_hit).size() == 2);
    CHECK(s.assets()[s.refs(on_hit)[1].asset].name == "sky");
    REQUIRE(s.ref_words(s.refs(on_hit)[0]).size() == 2);
    CHECK(s.ref_words(s.refs(on_hit)[0])[1] == "noise");
}

TEST_CASE("entity schema: the shipped content/defs/entities.gdf parses") {
    CHECK(Schema(grim_test::read_source_text("content/defs/entities.gdf")).find_class("info_player_start"));
}

TEST_CASE("entity schema: format errors name the line") {
    grim_test::check_errors(error_of, {{"class a point { }\n", "must come first"},
                                       {"note \"x\"\n", "missing 'schema"},
                                       {"schema 2\n", "newer"},
                                       {"schema 1\nschema 1\n", "t.gdf:2: schema: repeated key"},
                                       {"schema 1\nwhat 3\n", "t.gdf:2: what: unknown top-level key"},
                                       {"schema 1\nsection \"A\"\n", "no class after it"},
                                       {"schema 1\nsection \"A\"\nsection \"B\"\n", "two sections"},
                                       {"schema 1\nclass a thing { }\n", "point' or 'solid"},
                                       {"schema 1\nclass a-b point { }\n", "name must be"},
                                       {"schema 1\nclass a point { }\nclass a solid { }\n", "defined twice"},
                                       {"schema 1\nbase B {\n hidden true\n}\n", "never offered"}});
    const auto in_class = [](const std::string& body) {
        return error_of("schema 1\nbase B { }\nclass b point { }\nclass a point {\n" + body + "\n}\n");
    };
    grim_test::check_errors(in_class, {{"base Nope", "t.gdf:5: base: names a base not defined above"},
                                       {"base b", "not defined above"},  // a class is not a base
                                       {"base B B", "twice"},
                                       {"color 1 2 300", "0-255"},
                                       {"size 1 2 3 4 5", "six integers"},
                                       {"help \"say \\\"hi\\\"\"", "without quotes"},
                                       {"editor_model \"f(x)\"", "parentheses"},
                                       {"colour 1 2 3", "unknown key"},
                                       {"field x integer", "expects 'field"},
                                       {"field x vector { label \"X\" }", "unknown type"},
                                       {"field origin string { label \"O\" }", "implicit"},
                                       {"field x integer { help \"h\" }", "missing label"},
                                       {"field x string { label X }\nfield x string { label X }", "twice"},
                                       {"flag 3 \"Two bits\"", "power of two"},
                                       {"flag 0 \"None\"", "power of two"},
                                       {"flag 4 \"A\"\nflag 4 \"B\"", "declared twice"},
                                       {"flag 4 \"A\" maybe", "on or off"},
                                       {"flag 4 \"A\" off", ""}});

    // A failed parse leaves the schema empty.
    Schema s;
    CHECK_FALSE(s.parse("schema 1\nbogus\n", "t.gdf").ok());
    CHECK(s.classes().empty());
}

TEST_CASE("entity schema: field and asset errors") {
    const auto field = [](const std::string& body) {
        return error_of("schema 1\nasset m {\n file \"{}\"\n}\nclass a point {\nfield x " + body + "\n}\n}\n");
    };
    grim_test::check_errors(field, {{"integer {\n label X\n default 1.5", "default: expects an integer"},
                                    {"integer {\n label X\n default 9\n max 5", "outside"},
                                    {"integer {\n label X\n min 5\n max 1", "min is greater"},
                                    {"string {\n label X\n min 1", "only integer and float"},
                                    {"integer {\n label X\n hidden maybe", "true or false"},
                                    {"integer {\n label X\n bogus 1", "unknown key"},
                                    {"integer {\n label X\n choice 1 One", "only choices fields"},
                                    {"choices {\n label X", "without choices"},
                                    {"choices {\n label X\n default 3\n choice 1 One", "not one of the 1 choices"},
                                    {"choices {\n label X\n choice 1 One\n choice 1 Uno", "listed twice"},
                                    {"choices {\n label X\n default \"\"\n choice 1 One", "empty default"},
                                    {"color255 {\n label X\n default \"1 2\"", "r g b"},
                                    {"sprite {\n label X\n default \"..\\\\a\"", "resource path"},
                                    {"integer {\n label X\n default \"\"", "empty default"},
                                    {"float {\n label X\n default \"\"", "empty default"},
                                    {"color255 {\n label X\n default \"\"", "empty default"},
                                    {"string {\n label X\n default \"\"", ""},  // text-like fields may be empty
                                    {"target_destination {\n label X\n default \"\"", ""},
                                    {"studio {\n label X\n default \"\"", ""},
                                    {"string {\n label X\n refers nothing", "not declared above"},
                                    {"integer {\n label X\n refers m", "only string, sprite, sound and studio"},
                                    {"string {\n label X\n refers m before x", "refers <asset> [after"},
                                    {"string {\n label X\n refers m\n refers m", "same asset kind twice"}});
    const auto asset = [](const std::string& body) { return error_of("schema 1\nasset a {\n" + body + "\n}\n"); };
    grim_test::check_errors(asset, {{"help \"x\"", "either file patterns or defined_in"},
                                    {"file \"x.png\"", "holds {}"},
                                    {"file \"../{}.png\"", "holds {}"},
                                    {"file \"{}.png\"\ndefined_in \"x.gdf\" s", "either"},
                                    {"file \"{}\"\n}\nasset a {\nfile \"{}\"", "defined twice"},
                                    {"colour 1", "unknown key"}});
}

TEST_CASE("entity schema: a valid map has no findings") {
    const TestSource src({{{"classname", "worldspawn"}, {"message", "Hi"}, {"mapversion", "220"}, {"_tb_def", "x"}},
                          {{"classname", "thing"},
                           {"origin", "1 -2 3.5"},
                           {"targetname", "t1"},
                           {"health", "100"},
                           {"speed", "-1e2"},
                           {"mode", "7"},
                           {"tint", "255 0 12.5"},
                           {"sprite", "sprites/glow"},
                           {"angle", "-90"},
                           {"spawnflags", "3"}},
                          {{"classname", "door"}, {"model", "*1"}, {"target", "t1"}, {"noise", "world/door"}},
                          // An empty target names nothing, a present but empty required key counts.
                          {{"classname", "door"}, {"model", "*2"}, {"noise", ""}, {"target", ""}},
                          {{"classname", "alias"}, {"origin", "0 0 0"}}});
    const SchemaValidation v = entity_schema_validate(Schema(), src, nullptr, nullptr);
    CHECK(v.errors == 0);
    CHECK(v.warnings == 0);
}

TEST_CASE("entity schema: every rule reports the entity, its line and the key") {
    const TestSource src({{{"message", "no class"}},
                          {{"classname", "monster"}},
                          {{"classname", "Hull"}},
                          {{"classname", "thing"},
                           {"origin", "1 2"},
                           {"health", "1.5"},
                           {"speed", "fast"},
                           {"mode", "B"},
                           {"tint", "300 0 0"},
                           {"sprite", "../x"},
                           {"helth", "5"},
                           {"spawnflags", "12"}},
                          {{"classname", "thing"}, {"health", "0"}, {"health", "5000"}, {"spawnflags", "-1"}},
                          {{"classname", "door"}, {"target", "nobody"}}});
    struct Expected {
        u32 entity;
        SchemaSeverity severity;
        const char* key;
        const char* text;
    };
    constexpr SchemaSeverity kError = SchemaSeverity::Error, kWarning = SchemaSeverity::Warning;
    std::vector<Expected> missing = {{0, kError, "", "no classname"},
                                     {1, kError, "", "unknown entity class"},
                                     {2, kError, "", "base class"},
                                     {3, kError, "origin", "three numbers"},
                                     {3, kError, "health", "expects an integer"},
                                     {3, kError, "speed", "expects a number"},
                                     {3, kError, "mode", "not one of the 2 choices"},
                                     {3, kError, "tint", "0-255"},
                                     {3, kError, "sprite", "resource path"},
                                     {3, kWarning, "helth", "not part of the class"},
                                     {3, kWarning, "spawnflags", "0xc"},
                                     {4, kWarning, "health", "repeated"},
                                     {4, kWarning, "health", "outside 1..1000"},  // once per value
                                     {4, kWarning, "health", "outside 1..1000"},
                                     {4, kError, "spawnflags", "non-negative"},
                                     {5, kError, "target", "\"nobody\" names no entity"},
                                     {5, kError, "noise", "required key is missing"}};
    const auto match = [](const SchemaDiagnostic& d, void* user) {
        auto& left = *static_cast<std::vector<Expected>*>(user);
        CHECK(d.line == d.entity * 10);
        for (auto e = left.begin(); e != left.end(); ++e) {
            if (e->entity == d.entity && e->severity == d.severity && e->key == d.key &&
                std::string_view(d.message).find(e->text) != std::string_view::npos) {
                left.erase(e);
                return;
            }
        }
        FAIL_CHECK("unexpected finding: ", d.entity, " ", std::string(d.key), ": ", std::string(d.message));
    };
    const SchemaValidation v = entity_schema_validate(Schema(), src, match, &missing);
    for (const Expected& e : missing) FAIL_CHECK("not reported: ", e.entity, " ", e.key, ": ", e.text);
    CHECK(v.errors == 12);
    CHECK(v.warnings == 5);
}

TEST_CASE("entity schema: entity_schema_check_value") {
    const Schema s;
    const struct {
        const char* field;
        const char* value;
        bool ok, out_of_range;
    } cases[] = {
        {"mode", "07", true, false},  // numeric match
        {"health", "1000", true, false},
        {"health", "1001", true, true},
        {"tint", "1 2 3 4", false, false},
        {"sprite", "", true, false},
        {"sprite", "/abs", false, false},
        {"sprite", "c:x", false, false},
        {"speed", "nan", false, false},
        // Integers may be written as whole floats, as the game reads them.
        {"angle", "90.0", true, false},
        {"angle", " -2 ", true, false},
        {"angle", "2147483647", true, false},
        {"angle", "22.5", false, false},
        {"angle", "3e9", false, false},
        {"angle", "", false, false},
        {"angle", "inf", false, false},
    };
    for (const auto& c : cases) {
        CAPTURE(c.field);
        CAPTURE(c.value);
        char why[192];
        bool out_of_range = false;
        CHECK(entity_schema_check_value(s, field_of(s, "thing", c.field), c.value, why, sizeof(why), &out_of_range) ==
              c.ok);
        CHECK(out_of_range == c.out_of_range);
    }
}

TEST_CASE("entity schema: diamond-shaped base graphs resolve in linear time") {
    // 40 levels: L<i+1>a and L<i+1>b both derive from L<i>a and L<i>b, 2^40 paths without de-duplication.
    std::string text = "schema 1\nbase L0a {\n field deep integer { label Deep }\n flag 1 Deep\n}\nbase L0b { }\n";
    for (int i = 1; i <= 40; ++i) {
        const std::string below = std::to_string(i - 1);
        for (const char* side : {"a", "b"}) {
            text += "base L" + std::to_string(i) + side + " {\n base L" + below + "a L" + below + "b\n}\n";
        }
    }
    const Schema s(text + "class top point {\n base L40a L40b\n}\n");
    const SchemaClass& top = *s.find_class("top");
    REQUIRE(s.ancestors(top).size() == 82);  // every base once, depth-first in declaration order
    CHECK(s.class_at(s.ancestors(top)[0]).name == "L40a");
    CHECK(s.class_at(s.ancestors(top)[1]).name == "L39a");
    CHECK(s.find_field(top, "deep"));
    CHECK(s.find_field(top, "missing") == nullptr);
    CHECK(s.flag_mask(top) == 1u);
}

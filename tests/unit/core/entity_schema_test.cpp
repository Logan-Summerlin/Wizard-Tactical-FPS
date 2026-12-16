// Tests for engine/core/entity_schema.h: the schema format (strict parsing,
// inheritance) and entity_schema_validate (every rule of the header).
#include <doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "engine/core/entity_schema.h"

using namespace grim;

namespace {

const char* const kSchema = R"GDF(schema 1
note "Header line"
note ""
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
}
class alias point {
    hidden  true
}
)GDF";

struct Pairs {
    std::vector<std::pair<std::string, std::string>> kv;
    unsigned line = 0;
};

class TestSource final : public EntitySource {
public:
    std::vector<Pairs> ents;
    u32 entity_count() const override { return static_cast<u32>(ents.size()); }
    u32 pair_count(u32 e) const override { return static_cast<u32>(ents[e].kv.size()); }
    std::string_view key(u32 e, u32 p) const override { return ents[e].kv[p].first; }
    std::string_view value(u32 e, u32 p) const override { return ents[e].kv[p].second; }
    u32 line(u32 e) const override { return ents[e].line; }
    void add(std::vector<std::pair<std::string, std::string>> kv, unsigned line = 0) {
        ents.push_back(Pairs{std::move(kv), line});
    }
};

struct Finding {
    SchemaSeverity severity;
    u32 entity;
    u32 line;
    std::string key;
    std::string message;
};

void collect(const SchemaDiagnostic& d, void* user) {
    static_cast<std::vector<Finding>*>(user)->push_back(
        Finding{d.severity, d.entity, d.line, std::string(d.key), std::string(d.message)});
}

std::vector<Finding> validate(const EntitySchema& s, const TestSource& src, SchemaValidation* counts = nullptr) {
    std::vector<Finding> out;
    const SchemaValidation v = entity_schema_validate(s, src, &collect, &out);
    if (counts) *counts = v;
    return out;
}

std::string parse_error(const std::string& text) {
    EntitySchema s(MemTag::Temp);
    const Status st = s.parse(text, "t.gdf");
    return st ? std::string() : std::string(st.error().message);
}

bool has(const std::vector<Finding>& f, SchemaSeverity sev, const char* key, const char* text) {
    for (const Finding& x : f) {
        if (x.severity == sev && x.key == key && x.message.find(text) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("entity schema: parses classes, bases, fields, choices and flags") {
    EntitySchema s(MemTag::Temp);
    const Status st = s.parse(kSchema, "t.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    REQUIRE(s.notes().size() == 2);
    CHECK(s.notes()[0] == "Header line");
    CHECK(s.notes()[1].empty());
    CHECK(s.classes().size() == 7);

    const SchemaClass* thing = s.find_class("thing");
    REQUIRE(thing);
    CHECK(thing->kind == SchemaClassKind::Point);
    CHECK(thing->help == "A thing.");
    CHECK(thing->has_color);
    CHECK(thing->color[2] == "30");
    CHECK_FALSE(thing->has_size);  // only the base has one
    REQUIRE(s.bases(*thing).size() == 2);
    CHECK(s.class_at(s.bases(*thing)[0]).name == "Targetname");
    CHECK(s.fields(*thing).size() == 6);
    CHECK(s.flags(*thing).size() == 1);
    CHECK(s.flags(*thing)[0].on);
    CHECK(s.flag_mask(*thing) == 3u);

    // Own fields override base fields; inherited ones resolve through the bases.
    const SchemaField* angle = s.find_field(*thing, "angle");
    REQUIRE(angle);
    CHECK(angle->default_value == "90");
    const SchemaField* name = s.find_field(*thing, "targetname");
    REQUIRE(name);
    CHECK(name->type == SchemaFieldType::TargetSource);
    CHECK(s.find_field(*thing, "nothing") == nullptr);

    const SchemaField* mode = s.find_field(*thing, "mode");
    REQUIRE(mode);
    REQUIRE(s.choices(*mode).size() == 2);
    CHECK(s.choices(*mode)[1].value == "7");
    CHECK(s.choices(*mode)[1].label == "Seven");

    const SchemaField* health = s.find_field(*thing, "health");
    REQUIRE(health);
    CHECK(health->has_min);
    CHECK(health->min == 1.0);
    CHECK(health->max == 1000.0);

    // for_each_field: own first, each name once, then bases in order.
    std::vector<std::string> names;
    s.for_each_field(*thing, [&](const SchemaField& f) { names.emplace_back(f.name); });
    CHECK(names == std::vector<std::string>{"health", "speed", "mode", "tint", "sprite", "angle", "targetname"});

    CHECK(s.find_class("Targetname")->section == "Bases");
    CHECK(s.find_class("worldspawn")->section == "Things");
    CHECK(s.find_class("alias")->hidden);
    CHECK(schema_field_type_name(SchemaFieldType::TargetDestination) == std::string("target_destination"));
    CHECK(schema_class_kind_fgd(SchemaClassKind::Solid) == std::string("SolidClass"));
}

TEST_CASE("entity schema: format errors name the line") {
    CHECK(parse_error("class a point { }\n").find("must come first") != std::string::npos);
    CHECK(parse_error("note \"x\"\n").find("missing 'schema") != std::string::npos);
    CHECK(parse_error("schema 2\n").find("newer") != std::string::npos);
    CHECK(parse_error("schema 1\nschema 1\n").find("t.gdf:2: schema: repeated key") != std::string::npos);
    CHECK(parse_error("schema 1\nwhat 3\n").find("t.gdf:2: what: unknown top-level key") != std::string::npos);
    CHECK(parse_error("schema 1\nsection \"A\"\n").find("no class after it") != std::string::npos);
    CHECK(parse_error("schema 1\nsection \"A\"\nsection \"B\"\n").find("two sections") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a thing { }\n").find("point' or 'solid") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a-b point { }\n").find("name must be") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a point { }\nclass a solid { }\n").find("defined twice") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a point {\n    base Nope\n}\n")
              .find("t.gdf:3: base: names a base not defined above") != std::string::npos);
    CHECK(parse_error("schema 1\nclass b point { }\nclass a point {\n    base b\n}\n").find("not defined above") !=
          std::string::npos);  // a class is not a base
    CHECK(parse_error("schema 1\nbase B { }\nclass a point {\n    base B B\n}\n").find("twice") != std::string::npos);
    CHECK(parse_error("schema 1\nbase B {\n    hidden true\n}\n").find("never offered") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a point {\n    color 1 2 300\n}\n").find("0-255") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a point {\n    size 1 2 3 4 5\n}\n").find("six integers") != std::string::npos);
    CHECK(parse_error("schema 1\nclass a point {\n    help \"say \\\"hi\\\"\"\n}\n").find("without quotes") !=
          std::string::npos);
    CHECK(parse_error("schema 1\nclass a point {\n    editor_model \"f(x)\"\n}\n").find("parentheses") !=
          std::string::npos);
    CHECK(parse_error("schema 1\nclass a point {\n    colour 1 2 3\n}\n").find("unknown key") != std::string::npos);
}

TEST_CASE("entity schema: field and flag errors") {
    const auto field = [](const char* body) {
        return parse_error(std::string("schema 1\nclass a point {\n") + body + "\n}\n");
    };
    CHECK(field("    field x integer").find("expects 'field") != std::string::npos);
    CHECK(field("    field x vector { label \"X\" }").find("unknown type") != std::string::npos);
    CHECK(field("    field origin string { label \"O\" }").find("implicit") != std::string::npos);
    CHECK(field("    field x integer { help \"h\" }").find("missing label") != std::string::npos);
    CHECK(field("    field x integer { label \"X\" }\n    field x integer { label \"X\" }").find("twice") !=
          std::string::npos);
    CHECK(field("    field x integer { label \"X\"  default 1.5 }").find("default: expects an integer") !=
          std::string::npos);
    CHECK(field("    field x integer { label \"X\"  default 9  max 5 }").find("outside") != std::string::npos);
    CHECK(field("    field x integer { label \"X\"  min 5  max 1 }").find("min is greater") != std::string::npos);
    CHECK(field("    field x string { label \"X\"  min 1 }").find("only integer and float") != std::string::npos);
    CHECK(field("    field x choices { label \"X\" }").find("without choices") != std::string::npos);
    CHECK(field("    field x integer {\n        label \"X\"\n        choice 1 \"One\"\n    }")
              .find("only choices fields") != std::string::npos);
    CHECK(field("    field x choices {\n        label \"X\"\n        default 3\n        choice 1 \"One\"\n    }")
              .find("not one of the 1 choices") != std::string::npos);
    CHECK(field("    field x choices {\n        label \"X\"\n        choice 1 \"One\"\n        choice 1 \"Uno\"\n    }")
              .find("listed twice") != std::string::npos);
    CHECK(field("    field x color255 { label \"X\"  default \"1 2\" }").find("r g b") != std::string::npos);
    CHECK(field("    field x sprite { label \"X\"  default \"..\\\\a\" }").find("resource path") != std::string::npos);
    CHECK(field("    field x integer { label \"X\"  hidden maybe }").find("true or false") != std::string::npos);
    CHECK(field("    field x integer { label \"X\"  bogus 1 }").find("unknown key") != std::string::npos);
    CHECK(field("    flag 3 \"Two bits\"").find("power of two") != std::string::npos);
    CHECK(field("    flag 0 \"None\"").find("power of two") != std::string::npos);
    CHECK(field("    flag 4 \"A\"\n    flag 4 \"B\"").find("declared twice") != std::string::npos);
    CHECK(field("    flag 4 \"A\" maybe").find("on or off") != std::string::npos);
    CHECK(field("    flag 4 \"A\" off").empty());

    // A failed parse leaves the schema empty.
    EntitySchema s(MemTag::Temp);
    REQUIRE(s.parse(kSchema, "t.gdf").ok());
    CHECK_FALSE(s.parse("schema 1\nbogus\n", "t.gdf").ok());
    CHECK(s.classes().empty());
    CHECK(s.find_class("thing") == nullptr);
}

TEST_CASE("entity schema: asset kinds and field references") {
    EntitySchema s(MemTag::Temp);
    REQUIRE(s.parse(R"GDF(schema 1
asset model {
    help "A model"
    file "{}.gltf"
}
asset sky {
    file "{}_ft.png" "{}_bk.png"
}
asset sound {
    defined_in "sounds/sounds.gdf" sound
}
class thing point {
    field model studio {
        label "Model"
        refers model
    }
    field on_hit string {
        label "On hit"
        refers sound after sound noise
        refers model after mesh
    }
    field plain string { label "Plain" }
}
)GDF",
                    "t.gdf")
                .ok());
    REQUIRE(s.assets().size() == 3);
    const SchemaAsset* sky = s.find_asset("sky");
    REQUIRE(sky);
    REQUIRE(s.asset_files(*sky).size() == 2);
    CHECK(s.asset_files(*sky)[1] == "{}_bk.png");
    const SchemaAsset* sound = s.find_asset("sound");
    REQUIRE(sound);
    CHECK(sound->defined_in == "sounds/sounds.gdf");
    CHECK(sound->statement == "sound");
    CHECK(s.find_asset("texture") == nullptr);
    const SchemaClass* thing = s.find_class("thing");
    REQUIRE(thing);
    const SchemaField* model = s.find_field(*thing, "model");
    REQUIRE(model);
    REQUIRE(s.refs(*model).size() == 1);
    CHECK(s.assets()[s.refs(*model)[0].asset].name == "model");
    CHECK(s.ref_words(s.refs(*model)[0]).empty());
    const SchemaField* on_hit = s.find_field(*thing, "on_hit");
    REQUIRE(on_hit);
    REQUIRE(s.refs(*on_hit).size() == 2);
    REQUIRE(s.ref_words(s.refs(*on_hit)[0]).size() == 2);
    CHECK(s.ref_words(s.refs(*on_hit)[0])[1] == "noise");
    CHECK(s.refs(*s.find_field(*thing, "plain")).empty());

    const auto bad = [](const char* text) { return parse_error(std::string("schema 1\n") + text); };
    CHECK(bad("asset a {\n    help \"x\"\n}\n").find("either file patterns or defined_in") != std::string::npos);
    CHECK(bad("asset a {\n    file \"x.png\"\n}\n").find("holds {}") != std::string::npos);
    CHECK(bad("asset a {\n    file \"../{}.png\"\n}\n").find("holds {}") != std::string::npos);
    CHECK(bad("asset a {\n    file \"{}.png\"\n    defined_in \"x.gdf\" s\n}\n").find("either") != std::string::npos);
    CHECK(bad("asset a {\n    file \"{}\"\n}\nasset a {\n    file \"{}\"\n}\n").find("defined twice") !=
          std::string::npos);
    CHECK(bad("asset a {\n    colour 1\n}\n").find("unknown key") != std::string::npos);
    const std::string field_head = "asset m {\n    file \"{}\"\n}\nclass c point {\n    field f ";
    CHECK(bad((field_head + "string {\n        label \"F\"\n        refers nothing\n    }\n}\n").c_str())
              .find("not declared above") != std::string::npos);
    CHECK(bad((field_head + "integer {\n        label \"F\"\n        refers m\n    }\n}\n").c_str())
              .find("only string, sprite, sound and studio") != std::string::npos);
    CHECK(bad((field_head + "string {\n        label \"F\"\n        refers m before x\n    }\n}\n").c_str())
              .find("refers <asset> [after") != std::string::npos);
    CHECK(bad((field_head + "string {\n        label \"F\"\n        refers m\n        refers m\n    }\n}\n").c_str())
              .find("same asset kind twice") != std::string::npos);
    CHECK(parse_error("asset m {\n    file \"{}\"\n}\n").find("'schema <version>' must come first") !=
          std::string::npos);
}

TEST_CASE("entity schema: a valid map has no findings") {
    EntitySchema s(MemTag::Temp);
    REQUIRE(s.parse(kSchema, "t.gdf").ok());
    TestSource src;
    src.add({{"classname", "worldspawn"}, {"message", "Hi"}, {"mapversion", "220"}, {"_tb_def", "x"}});
    src.add({{"classname", "thing"},
             {"origin", "1 -2 3.5"},
             {"targetname", "t1"},
             {"health", "100"},
             {"speed", "-1e2"},
             {"mode", "7"},
             {"tint", "255 0 12.5"},
             {"sprite", "sprites/glow"},
             {"angle", "-90"},
             {"spawnflags", "3"}});
    src.add({{"classname", "door"}, {"model", "*1"}, {"target", "t1"}, {"noise", "world/door"}, {"spawnflags", "0"}});
    src.add({{"classname", "alias"}, {"origin", "0 0 0"}});
    SchemaValidation v;
    const std::vector<Finding> f = validate(s, src, &v);
    for (const Finding& x : f) MESSAGE(x.key << ": " << x.message);
    CHECK(f.empty());
    CHECK(v.ok());
    CHECK(v.warnings == 0);
}

TEST_CASE("entity schema: every rule reports") {
    EntitySchema s(MemTag::Temp);
    REQUIRE(s.parse(kSchema, "t.gdf").ok());
    TestSource src;
    src.add({{"message", "no class"}}, 3);   // 0
    src.add({{"classname", "monster"}}, 7);  // 1
    src.add({{"classname", "Hull"}});        // 2
    src.add({{"classname", "thing"},         // 3
             {"origin", "1 2"},
             {"health", "1.5"},
             {"speed", "fast"},
             {"mode", "B"},
             {"tint", "300 0 0"},
             {"sprite", "../x"},
             {"helth", "5"},
             {"spawnflags", "12"}},
            11);
    src.add({{"classname", "thing"}, {"health", "0"}, {"health", "5000"}, {"spawnflags", "-1"}});  // 4
    src.add({{"classname", "door"}, {"target", "nobody"}});                                        // 5
    src.add({{"classname", "door"}, {"model", "*2"}, {"noise", ""}, {"target", ""}});              // 6
    SchemaValidation v;
    const std::vector<Finding> f = validate(s, src, &v);

    CHECK(has(f, SchemaSeverity::Error, "", "no classname"));
    CHECK(has(f, SchemaSeverity::Error, "", "unknown entity class"));
    CHECK(has(f, SchemaSeverity::Error, "", "base class"));
    CHECK(has(f, SchemaSeverity::Error, "origin", "three numbers"));
    CHECK(has(f, SchemaSeverity::Error, "health", "expects an integer"));
    CHECK(has(f, SchemaSeverity::Error, "speed", "expects a number"));
    CHECK(has(f, SchemaSeverity::Error, "mode", "not one of the 2 choices"));
    CHECK(has(f, SchemaSeverity::Error, "tint", "0-255"));
    CHECK(has(f, SchemaSeverity::Error, "sprite", "resource path"));
    CHECK(has(f, SchemaSeverity::Warning, "helth", "not part of the class"));
    CHECK(has(f, SchemaSeverity::Warning, "spawnflags", "0xc"));
    CHECK(has(f, SchemaSeverity::Warning, "health", "repeated"));
    CHECK(has(f, SchemaSeverity::Warning, "health", "outside 1..1000"));
    CHECK(has(f, SchemaSeverity::Error, "spawnflags", "non-negative"));
    CHECK(has(f, SchemaSeverity::Error, "target", "\"nobody\" names no entity"));
    CHECK(has(f, SchemaSeverity::Error, "noise", "required key is missing"));

    // Line numbers and entity indices come from the source; entity 6 is clean
    // (an empty target names nothing, a present but empty required key counts).
    for (const Finding& x : f) {
        CHECK(x.entity != 6);
        if (x.entity == 1) CHECK(x.line == 7);
        if (x.entity == 3) CHECK(x.line == 11);
    }
    CHECK(v.errors == 12);   // 3 entity-level, 6 in entity 3, 1 in entity 4, 2 in entity 5
    CHECK(v.warnings == 5);  // 2 in entity 3, 3 in entity 4

    // Deterministic, and the callback is optional.
    CHECK(validate(s, src).size() == f.size());
    const SchemaValidation quiet = entity_schema_validate(s, src, nullptr, nullptr);
    CHECK(quiet.errors == v.errors);
    CHECK(quiet.warnings == v.warnings);
}

TEST_CASE("entity schema: entity_schema_check_value") {
    EntitySchema s(MemTag::Temp);
    REQUIRE(s.parse(kSchema, "t.gdf").ok());
    const SchemaClass& thing = *s.find_class("thing");
    char why[192];
    bool oor = false;
    CHECK(entity_schema_check_value(s, *s.find_field(thing, "mode"), "07", why, sizeof(why), &oor));  // numeric match
    CHECK(entity_schema_check_value(s, *s.find_field(thing, "health"), "1000", why, sizeof(why), &oor));
    CHECK_FALSE(oor);
    CHECK(entity_schema_check_value(s, *s.find_field(thing, "health"), "1001", why, sizeof(why), &oor));
    CHECK(oor);
    CHECK_FALSE(entity_schema_check_value(s, *s.find_field(thing, "tint"), "1 2 3 4", why, sizeof(why), &oor));
    CHECK(entity_schema_check_value(s, *s.find_field(thing, "sprite"), "", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, *s.find_field(thing, "sprite"), "/abs", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, *s.find_field(thing, "sprite"), "c:x", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, *s.find_field(thing, "speed"), "nan", why, sizeof(why), &oor));
}

TEST_CASE("entity schema: the shipped content/defs/entities.gdf parses") {
    std::string text;
    {
        FILE* f = std::fopen(GRIM_SOURCE_DIR "/content/defs/entities.gdf", "rb");
        REQUIRE(f);
        char buf[4096];
        size_t n = 0;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
        std::fclose(f);
    }
    EntitySchema s(MemTag::Temp);
    const Status st = s.parse(text, "content/defs/entities.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    CHECK(s.find_class("worldspawn"));
    CHECK(s.find_class("info_player_start"));
}

namespace {

// 40 levels of diamonds: L<i+1>a and L<i+1>b both derive from L<i>a and L<i>b.
// A walk without de-duplication visits 2^40 bases.
std::string diamond_schema() {
    std::string s =
        "schema 1\nbase L0a {\n    field deep integer { label \"Deep\"  default 1 }\n    flag 1 \"Deep\"\n}\n"
        "base L0b {\n    flag 2 \"Other\"\n}\n";
    for (int i = 1; i <= 40; ++i) {
        for (const char* side : {"a", "b"}) {
            s += "base L" + std::to_string(i) + side + " {\n    base L" + std::to_string(i - 1) + "a L" +
                 std::to_string(i - 1) + "b\n}\n";
        }
    }
    s += "class top point {\n    base L40a L40b\n}\n";
    return s;
}

}  // namespace

TEST_CASE("entity schema: diamond-shaped base graphs resolve in linear time") {
    EntitySchema s(MemTag::Temp);
    const Status st = s.parse(diamond_schema(), "deep.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    const SchemaClass& top = *s.find_class("top");
    CHECK(s.ancestors(top).size() == 82);  // every base once
    REQUIRE(s.find_field(top, "deep"));
    CHECK(s.find_field(top, "missing") == nullptr);  // the worst case: every ancestor searched
    CHECK(s.flag_mask(top) == 3u);
    int n = 0;
    s.for_each_field(top, [&](const SchemaField&) { ++n; });
    CHECK(n == 1);
    // Ancestors: depth-first in declaration order, first occurrence kept.
    CHECK(s.class_at(s.ancestors(top)[0]).name == "L40a");
    CHECK(s.class_at(s.ancestors(top)[1]).name == "L39a");

    TestSource src;
    src.add({{"classname", "top"}, {"origin", "0 0 0"}, {"deep", "2"}, {"nope", "1"}, {"spawnflags", "7"}});
    SchemaValidation v;
    validate(s, src, &v);
    CHECK(v.errors == 0);
    CHECK(v.warnings == 2);  // unknown key, undeclared bit 4
}

TEST_CASE("entity schema: integers may be written as whole floats, as the game reads them") {
    EntitySchema s(MemTag::Temp);
    REQUIRE(s.parse(kSchema, "t.gdf").ok());
    const SchemaField& angle = *s.find_field(*s.find_class("thing"), "angle");
    char why[192];
    bool oor = false;
    CHECK(entity_schema_check_value(s, angle, "90.0", why, sizeof(why), &oor));
    CHECK(entity_schema_check_value(s, angle, " -2 ", why, sizeof(why), &oor));
    CHECK(entity_schema_check_value(s, angle, "2147483647", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, angle, "22.5", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, angle, "3e9", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, angle, "", why, sizeof(why), &oor));
    CHECK_FALSE(entity_schema_check_value(s, angle, "inf", why, sizeof(why), &oor));
}

TEST_CASE("entity schema: empty defaults only for text-like fields") {
    for (const char* type : {"integer", "float", "color255"}) {
        CAPTURE(type);
        CHECK(parse_error(std::string("schema 1\nclass a point {\n    field x ") + type +
                          " { label \"X\"  default \"\" }\n}\n")
                  .find("empty default") != std::string::npos);
    }
    CHECK(parse_error("schema 1\nclass a point {\n    field x choices {\n        label \"X\"\n        default \"\"\n"
                      "        choice 1 \"One\"\n    }\n}\n")
              .find("empty default") != std::string::npos);
    for (const char* type : {"string", "target_source", "target_destination", "sprite", "sound", "studio"}) {
        CAPTURE(type);
        CHECK(parse_error(std::string("schema 1\nclass a point {\n    field x ") + type +
                          " { label \"X\"  default \"\" }\n}\n")
                  .empty());
    }
}

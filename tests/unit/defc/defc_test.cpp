// defc: FGD generation from the entity schema, the --check drift mode, manifest and definition checks and argument
// errors, through defc::run. The shipped FGD must be up to date with content/defs/entities.gdf.
#include <doctest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "test_support.h"
#include "tools/defc/defc.h"
#include "unit/tool_test_util.h"

namespace {

using grim_test::contains;
using grim_test::read_file;
using grim_test::TempDir;
using grim_test::write_file;

grim_test::ToolResult run(const std::vector<std::string>& args) { return grim_test::run_tool(defc::run, args); }

void check_contains_all(const std::string& text, const std::vector<std::string>& parts) {
    CAPTURE(text);
    for (const std::string& part : parts) CHECK_MESSAGE(contains(text, part), part);
}

const char* const kSchema = R"GDF(schema 1
note "demo.fgd -- test"
note ""
note " * indented"
section "Bases"
base Named {
    field targetname target_source { label "Name"  help "Name." }
}
base Box {
    size -8 -8 0 8 8 16
}
section "Things"
class thing point {
    base    Named Box
    color   1 2 3
    help    "A thing."
    field count integer { label "Count"  default 3  min 0  max 9 }
    field ratio float { label "Ratio"  default "0.5"  help "Fraction." }
    field site choices {
        label   "Site"
        default "A"
        choice "A" "Site A"
        choice 2 "Two"
    }
    field secret string { label "Secret"  hidden true }
    flag 1 "Off by default"
    flag 4 "On by default" on
}
class plain solid {
    help    "Nothing to set."
}
class quiet point {
    hidden  true
}
class prop point {
    editor_model "{ \"path\": model }"
    field model studio { label "Model"  default "" }
}
)GDF";

const char* const kExpectedFgd = R"FGD(// demo.fgd -- test
//
//  * indented
//
// GENERATED from schema.gdf by `defc fgd`: edit the schema, not this
// file (`python3 tools/dev.py validate --fix` regenerates it).

// ---------------------------------------------------------------------------
// Bases
// ---------------------------------------------------------------------------

@BaseClass = Named
[
	targetname(target_source) : "Name" : : "Name."
]

@BaseClass size(-8 -8 0, 8 8 16) = Box []

// ---------------------------------------------------------------------------
// Things
// ---------------------------------------------------------------------------

@PointClass base(Named, Box) color(1 2 3) = thing : "A thing."
[
	count(integer) : "Count" : 3
	ratio(float) : "Ratio" : "0.5" : "Fraction."
	site(choices) : "Site" : "A" =
	[
		"A" : "Site A"
		2 : "Two"
	]
	spawnflags(flags) =
	[
		1 : "Off by default" : 0
		4 : "On by default" : 1
	]
]

@SolidClass = plain : "Nothing to set." []

@PointClass model({ "path": model }) = prop
[
	model(studio) : "Model" : ""
]
)FGD";

}  // namespace

TEST_CASE("defc: the FGD follows the documented layout, and --check detects drift") {
    grim::EntitySchema s(grim::MemTag::Temp);
    REQUIRE(s.parse(kSchema, "schema.gdf").ok());
    CHECK(defc::fgd_text(s, "schema.gdf") == kExpectedFgd);

    TempDir dir("defc");
    const std::string schema = dir.sub("schema.gdf");
    write_file(schema, kSchema);
    CHECK(contains(run({"check", schema}).out, "OK (4 classes, 1 hidden, 2 bases)"));
    const std::string fgd = dir.sub("out/demo.fgd");
    const std::vector<std::string> check = {"fgd", schema, "-o", fgd, "--check"};
    CHECK(contains(run(check).err, "is missing"));
    CHECK(contains(run({"fgd", schema, "-o", fgd}).out, "wrote"));
    CHECK(contains(run(check).out, "up to date"));

    std::string crlf;  // the line ends of a Windows checkout are not drift
    for (const char c : read_file(fgd)) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    write_file(fgd, crlf);
    CHECK(run(check).code == defc::kExitOk);
    write_file(fgd, crlf + "// hand edit\n");
    const auto r = run(check);
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "stale:"));
}

TEST_CASE("defc: schema, manifest and usage errors") {
    TempDir dir("defc");
    const std::string schema = dir.sub("bad.gdf");
    write_file(schema, "schema 1\nclass x thing { }\n");
    auto r = run({"check", schema});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "bad.gdf:2: class: kind must be"));
    CHECK(run({"check", dir.sub("missing.gdf")}).code == defc::kExitError);

    const std::string manifest = dir.sub("game.gdf");
    write_file(manifest, "manifest 1\nproject demo {\n    name \"Demo\"\n    version \"1\"\n    engine_api 1\n}\n");
    CHECK(contains(run({"manifest", manifest, "--id", "demo"}).out, "OK (project demo"));
    r = run({"manifest", manifest, "--id", "other"});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "'demo'"));
    write_file(manifest, "manifest 1\nproject demo {\n    name \"Demo\"\n}\n");
    r = run({"manifest", manifest});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "missing required key 'version'"));

    const std::vector<std::vector<std::string>> bad = {
        {},        {"frobnicate"},      {"fgd", "a.gdf"},  // no -o
        {"check"}, {"check", "a", "b"}, {"check", "a", "--bogus"}, {"manifest", "a", "--check"}, {"defs", schema}};
    for (const std::vector<std::string>& args : bad) CHECK(run(args).code == defc::kExitUsage);
}

TEST_CASE("defc: defs checks definition files against a typed schema") {
    TempDir dir("defc");
    const std::string schema = dir.sub("defschema.gdf");
    const std::string defs = dir.sub("defs.gdf");
    write_file(schema, R"(schema 1
class thing point {
    field label_text string { label "Label" required true }
    field size float { label "Size" min 0 max 10 }
    field mode choices { label "Mode" choice fast "Fast" choice slow "Slow" }
}
base Part {
    field count integer { label "Count" min 1 max 4 }
}
class thing__part point { base Part }
base Part__inner {
    field speed float { label "Speed" }
}
)");
    write_file(defs, "thing a { label_text \"A\" size 2 3 mode fast part { count 2 inner { speed 1 } } }\n");
    CHECK(contains(run({"defs", schema, defs}).out, "1 statements, 0 errors, 0 warnings"));

    write_file(defs,
               "thing b {\n size big\n size 12\n mode medium\n colour 1\n part { count 9 }\n widget { }\n}\n"
               "thing__part c { }\nother d { }\n");
    const auto r = run({"defs", schema, defs});
    CHECK(r.code == defc::kExitError);
    check_contains_all(
        r.err, {":1: error: thing b: label_text: required key missing", ":2: error: thing b: size: expects a number",
                ":3: warning: thing b: size:", ":4: error: thing b: mode:", ":5: error: thing b: colour: unknown key",
                ":6: warning: thing b: part: count:", ":7: error: thing b: widget: unknown block",
                ":9: error: thing__part c: unknown statement", ":10: error: other d: unknown statement"});
    write_file(defs, "thing c { label_text x size 99 }\n");  // a warning alone passes, unless --werror
    CHECK(run({"defs", schema, defs}).code == defc::kExitOk);
    CHECK(run({"defs", schema, defs, "--werror"}).code == defc::kExitError);
}

TEST_CASE("defc: defs --content reports every referenced asset that does not exist") {
    TempDir dir("defc");
    const std::string content = dir.sub("content");
    write_file(content + "/models/staff.glb", "{}");
    for (const char* face : {"ft", "bk"}) write_file(content + "/sky/dusk_" + face + ".png", "");
    write_file(content + "/sounds.gdf", "sound \"spells/cast\" { file \"x.wav\" }\n");
    const std::string schema = dir.sub("schema.gdf");
    write_file(schema, R"(schema 1
asset model {
    file "{}.glb"
}
asset skybox {
    file "{}_ft.png" "{}_bk.png"
}
asset sound {
    defined_in "sounds.gdf" sound
}
class thing point {
    field model studio { label "Model" refers model }
    field sky string { label "Sky" refers skybox }
    field noise sound { label "Noise" refers sound }
    field on_hit string {
        label  "On hit"
        refers sound after sound
    }
}
)");
    const std::string defs = dir.sub("defs.gdf");
    write_file(defs,
               "thing a {\n model \"models/staff\"\n sky \"sky/dusk\"\n noise \"spells/cast\"\n"
               " on_hit [ status burn 3 sound spells/cast ]\n}\nthing b {\n model \"\"\n}\n");
    auto r = run({"defs", schema, defs, "--content", content});
    // model, sky, noise and the on_hit sound; the empty model refers to nothing.
    CHECK_MESSAGE(contains(r.out, "2 statements, 0 errors, 0 warnings, 4 asset references"), r.err);

    write_file(defs,
               "thing c {\n model \"models/axe\"\n sky \"sky/dawn\"\n noise \"spells/hum\"\n"
               " on_hit [ sound spells/none burn ]\n}\n");
    r = run({"defs", schema, defs, "--content", content});
    CHECK(r.code == defc::kExitError);
    check_contains_all(r.err, {":2: error: thing c: model: no model 'models/axe' (" + content + "/models/axe.glb)",
                               ":3: error: thing c: sky: no skybox 'sky/dawn' (" + content + "/sky/dawn_ft.png)",
                               ":4: error: thing c: noise: no sound 'spells/hum' in " + content + "/sounds.gdf",
                               ":5: error: thing c: on_hit: no sound 'spells/none'"});
    CHECK_FALSE(contains(r.err, "'burn'"));                    // only the value after `sound`
    CHECK(run({"defs", schema, defs}).code == defc::kExitOk);  // references are not checked without --content
}

TEST_CASE("defc: the shipped FGD is generated from the shipped schema, and the shipped definitions pass theirs") {
    const char* const source = "content/defs/entities.gdf";
    grim::EntitySchema s(grim::MemTag::Temp);
    REQUIRE(s.parse(grim_test::read_source_text(source), source).ok());
    std::string fgd = grim_test::read_source_text("editor/trenchbroom/spellstrike.fgd");
    std::erase(fgd, '\r');
    CHECK_MESSAGE(defc::fgd_text(s, source) == fgd, "stale FGD: python3 tools/dev.py validate --fix");

    // Every definition file, so that a new one cannot be forgotten.
    std::vector<std::string> args = {"defs", grim_test::source_path("content/defs/defschema.gdf")};
    for (const auto& e : std::filesystem::directory_iterator(grim_test::source_path("content/defs"))) {
        const std::string name = e.path().filename().string();
        if (name != "defschema.gdf" && name != "entities.gdf") args.push_back(e.path().generic_string());
    }
    CHECK(args.size() >= 14);
    args.insert(args.end(), {"--werror", "--content", grim_test::source_path("content")});
    const auto defs = run(args);
    CHECK_MESSAGE(defs.code == defc::kExitOk, defs.err);
    CHECK(contains(defs.out, "asset references"));
}

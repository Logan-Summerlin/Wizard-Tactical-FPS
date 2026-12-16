// defc: FGD and catalogue generation from the entity schema, the --check
// drift mode, manifest checks and argument errors, through defc::run. The
// shipped FGD and catalogue must be up to date with content/defs/entities.gdf.
#include <doctest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "tools/defc/defc.h"

namespace {

namespace stdfs = std::filesystem;

struct RunResult {
    int code;
    std::string out;
    std::string err;
};

RunResult run(std::vector<std::string> args) {
    args.insert(args.begin(), "defc");
    std::vector<const char*> argv;
    for (const std::string& a : args) argv.push_back(a.c_str());
    std::ostringstream out;
    std::ostringstream err;
    const int code = defc::run(static_cast<int>(argv.size()), argv.data(), out, err);
    return {code, out.str(), err.str()};
}

bool contains(const std::string& s, const std::string& needle) { return s.find(needle) != std::string::npos; }

// Line ends normalised to LF (a Windows checkout may convert them).
std::string read(const stdfs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string s = ss.str();
    std::erase(s, '\r');
    return s;
}

void write(const stdfs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

struct TempDir {
    stdfs::path path;
    TempDir() {
        path = stdfs::temp_directory_path() / ("grim_defc_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)) +
                                               "_" + std::to_string(std::rand()));
        stdfs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        stdfs::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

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

TEST_CASE("defc: FGD text follows the documented layout") {
    grim::EntitySchema s(grim::MemTag::Temp);
    REQUIRE(s.parse(kSchema, "schema.gdf").ok());
    CHECK(defc::fgd_text(s, "schema.gdf") == kExpectedFgd);
}

TEST_CASE("defc: catalogue lists every class with inherited keys") {
    grim::EntitySchema s(grim::MemTag::Temp);
    REQUIRE(s.parse(kSchema, "schema.gdf").ok());
    const std::string md = defc::catalogue_text(s, "schema.gdf");
    CHECK(contains(md, "# Entity catalogue"));
    CHECK(contains(md, "| [`thing`](#thing) | point | A thing. |"));
    CHECK(contains(md, "| [`quiet`](#quiet) | point, hidden |"));
    CHECK_FALSE(contains(md, "[`Named`]"));  // bases are not entities
    CHECK(contains(md, "## Things"));
    CHECK(contains(md, "| `count` | integer | `3` | 0 .. 9 | Count |  |"));
    CHECK(contains(md, "| `site` | choices | `A` | `A` Site A<br>`2` Two | Site |  |"));
    CHECK(contains(md, "| `secret` | string |  |  | Secret | hidden |"));
    CHECK(contains(md, "| `targetname` | target_source |  |  | Name: Name. | from Named |"));
    CHECK(contains(md, "| 4 | On by default | on | thing |"));
    CHECK(contains(md, "editor box: -8 -8 0 to 8 8 16") == false);  // the box belongs to the base, not the class
    CHECK(contains(md, "| `model` | studio | `\"\"` |"));
}

TEST_CASE("defc: fgd / catalogue write, then --check detects drift") {
    TempDir dir;
    const std::string schema = (dir.path / "schema.gdf").string();
    write(schema, kSchema);
    const std::string fgd = (dir.path / "out" / "demo.fgd").string();
    RunResult r = run({"fgd", schema, "-o", fgd});
    REQUIRE_MESSAGE(r.code == defc::kExitOk, r.err);
    CHECK(contains(r.out, "wrote"));
    CHECK(contains(read(fgd), "@PointClass base(Named, Box)"));

    r = run({"fgd", schema, "-o", fgd, "--check"});
    CHECK(r.code == defc::kExitOk);
    CHECK(contains(r.out, "up to date"));

    // CRLF line ends (core.autocrlf on Windows) are not drift.
    std::string crlf;
    for (const char c : read(fgd)) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    write(fgd, crlf);
    r = run({"fgd", schema, "-o", fgd, "--check"});
    CHECK_MESSAGE(r.code == defc::kExitOk, r.err);

    write(fgd, read(fgd) + "// hand edit\n");
    r = run({"fgd", schema, "-o", fgd, "--check"});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "stale:"));

    const std::string md = (dir.path / "cat.md").string();
    r = run({"catalogue", schema, "-o", md, "--check"});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "is missing"));
    CHECK(run({"catalogue", schema, "-o", md}).code == defc::kExitOk);
    CHECK(run({"catalogue", schema, "-o", md, "--check"}).code == defc::kExitOk);

    r = run({"check", schema});
    CHECK(r.code == defc::kExitOk);
    CHECK(contains(r.out, "OK (3 classes") == false);
    CHECK(contains(r.out, "OK (4 classes, 1 hidden, 2 bases)"));
}

TEST_CASE("defc: catalogue of a diamond-shaped base graph lists each inherited key and flag once") {
    std::string text = "schema 1\nbase R {\n    field k integer { label \"K\"  default 1 }\n    flag 1 \"F\"\n}\n";
    std::string prev = "R";
    for (int i = 0; i < 30; ++i) {  // 2^30 paths to R without de-duplication
        const std::string a = "A" + std::to_string(i);
        const std::string b = "B" + std::to_string(i);
        text += "base " + a + " {\n    base " + prev + "\n}\nbase " + b + " {\n    base " + prev + "\n}\n";
        text += "base J" + std::to_string(i) + " {\n    base " + a + " " + b + "\n}\n";
        prev = "J" + std::to_string(i);
    }
    text += "class top point {\n    base " + prev + "\n}\n";
    grim::EntitySchema s(grim::MemTag::Temp);
    const grim::Status st = s.parse(text, "deep.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    const std::string md = defc::catalogue_text(s, "deep.gdf");
    const auto count = [&](const std::string& needle) {
        size_t n = 0;
        for (size_t at = md.find(needle); at != std::string::npos; at = md.find(needle, at + 1)) ++n;
        return n;
    };
    CHECK(count("| `k` | integer |") == 1);
    CHECK(count("| 1 | F | off | R |") == 1);
}

TEST_CASE("defc: schema and manifest errors") {
    TempDir dir;
    const std::string bad = (dir.path / "bad.gdf").string();
    write(bad, "schema 1\nclass x thing { }\n");
    RunResult r = run({"check", bad});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "bad.gdf:2: class: kind must be"));
    CHECK(run({"check", (dir.path / "missing.gdf").string()}).code == defc::kExitError);

    const std::string manifest = (dir.path / "game.gdf").string();
    write(manifest, "manifest 1\nproject demo {\n    name \"Demo\"\n    version \"1\"\n    engine_api 1\n}\n");
    r = run({"manifest", manifest});
    CHECK(r.code == defc::kExitOk);
    CHECK(contains(r.out, "OK (project demo"));
    CHECK(run({"manifest", manifest, "--id", "demo"}).code == defc::kExitOk);
    r = run({"manifest", manifest, "--id", "other"});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "'demo'"));
    write(manifest, "manifest 1\nproject demo {\n    name \"Demo\"\n}\n");
    r = run({"manifest", manifest});
    CHECK(r.code == defc::kExitError);
    CHECK(contains(r.err, "missing required key 'version'"));
}

TEST_CASE("defc: usage errors") {
    CHECK(run({}).code == defc::kExitUsage);
    CHECK(run({"frobnicate"}).code == defc::kExitUsage);
    CHECK(run({"fgd", "a.gdf"}).code == defc::kExitUsage);  // no -o
    CHECK(run({"check"}).code == defc::kExitUsage);
    CHECK(run({"check", "a", "b"}).code == defc::kExitUsage);
    CHECK(run({"check", "a", "--bogus"}).code == defc::kExitUsage);
    CHECK(run({"manifest", "a", "--check"}).code == defc::kExitUsage);
}

TEST_CASE("defc: the shipped FGD and catalogue are generated from the shipped schema") {
    const stdfs::path root = GRIM_SOURCE_DIR;
    const std::string text = read(root / "content/defs/entities.gdf");
    grim::EntitySchema s(grim::MemTag::Temp);
    const grim::Status st = s.parse(text, "content/defs/entities.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    CHECK_MESSAGE(defc::fgd_text(s, "content/defs/entities.gdf") == read(root / "editor/trenchbroom/spellstrike.fgd"),
                  "stale FGD: python3 tools/dev.py validate --fix");
    CHECK_MESSAGE(
        defc::catalogue_text(s, "content/defs/entities.gdf") == read(root / "docs/design/entity-catalogue.md"),
        "stale catalogue: python3 tools/dev.py validate --fix");
}

TEST_CASE("defc: defs checks definition files against a typed schema") {
    const stdfs::path dir = stdfs::temp_directory_path() / "grim_defc_defs_test";
    stdfs::create_directories(dir);
    const stdfs::path schema = dir / "defschema.gdf";
    const stdfs::path good = dir / "good.gdf";
    const stdfs::path bad = dir / "bad.gdf";
    {
        std::ofstream(schema) << R"(schema 1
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
)";
        std::ofstream(good) << "thing a { label_text \"A\" size 2 3 mode fast part { count 2 inner { speed 1 } } }\n";
        std::ofstream(bad) << "thing b {\n size big\n size 12\n mode medium\n colour 1\n part { count 9 }\n"
                              " widget { }\n}\nthing__part c { }\nother d { }\n";
    }
    RunResult r = run({"defs", schema.string(), good.string()});
    CHECK(r.code == 0);
    CHECK(contains(r.out, "1 statements, 0 errors, 0 warnings"));
    r = run({"defs", schema.string(), bad.string()});
    CHECK(r.code == 1);
    for (const char* expected :
         {":2: error: thing b: size: expects a number",
          ":3: warning: thing b: size:", ":4: error: thing b: mode:", ":5: error: thing b: colour: unknown key",
          ":6: warning: thing b: part: count:", ":7: error: thing b: widget: unknown block",
          ":1: error: thing b: label_text: required key missing", ":9: error: thing__part c: unknown statement",
          ":10: error: other d: unknown statement"}) {
        INFO(std::string(expected));
        CHECK(contains(r.err, expected));
    }
    // Warnings alone pass, unless --werror.
    std::ofstream(bad, std::ios::trunc) << "thing c { label_text x size 99 }\n";
    CHECK(run({"defs", schema.string(), bad.string()}).code == 0);
    CHECK(run({"defs", schema.string(), bad.string(), "--werror"}).code == 1);
    CHECK(run({"defs", schema.string()}).code == 2);
    stdfs::remove_all(dir);
}

TEST_CASE("defc: defs --content reports every referenced asset that does not exist") {
    TempDir t;
    const stdfs::path content = t.path / "content";
    stdfs::create_directories(content / "models");
    stdfs::create_directories(content / "sky");
    write(content / "models" / "staff.gltf", "{}");
    for (const char* face : {"ft", "bk"}) write(content / "sky" / (std::string("dusk_") + face + ".png"), "");
    write(content / "sounds.gdf", "sound \"spells/cast\" { file \"x.wav\" }\n");
    write(t.path / "schema.gdf", R"(schema 1
asset model {
    file "{}.gltf"
}
asset skybox {
    file "{}_ft.png" "{}_bk.png"
}
asset sound {
    defined_in "sounds.gdf" sound
}
class thing point {
    field model studio {
        label "Model"
        refers model
    }
    field sky string {
        label "Sky"
        refers skybox
    }
    field noise sound {
        label "Noise"
        refers sound
    }
    field on_hit string {
        label "On hit"
        refers sound after sound
    }
}
)");
    write(t.path / "good.gdf",
          "thing a {\n model \"models/staff\"\n sky \"sky/dusk\"\n noise \"spells/cast\"\n"
          " on_hit [ status burn 3 sound spells/cast ]\n}\nthing b {\n model \"\"\n}\n");
    write(t.path / "bad.gdf",
          "thing c {\n model \"models/axe\"\n sky \"sky/dawn\"\n noise \"spells/hum\"\n"
          " on_hit [ sound spells/none burn ]\n}\n");
    RunResult r =
        run({"defs", (t.path / "schema.gdf").string(), (t.path / "good.gdf").string(), "--content", content.string()});
    INFO(r.err);
    CHECK(r.code == 0);
    // model, sky, noise, the on_hit sound; the empty model refers to nothing.
    CHECK(contains(r.out, "2 statements, 0 errors, 0 warnings, 4 asset references"));
    r = run({"defs", (t.path / "schema.gdf").string(), (t.path / "bad.gdf").string(), "--content", content.string()});
    CHECK(r.code == 1);
    for (const std::string& expected :
         {":2: error: thing c: model: no model 'models/axe' (" + content.string() + "/models/axe.gltf)",
          ":3: error: thing c: sky: no skybox 'sky/dawn' (" + content.string() + "/sky/dawn_ft.png)",
          ":4: error: thing c: noise: no sound 'spells/hum' in " + content.string() + "/sounds.gdf",
          std::string(":5: error: thing c: on_hit: no sound 'spells/none'")}) {
        INFO(expected);
        CHECK(contains(r.err, expected));
    }
    CHECK_FALSE(contains(r.err, "'burn'"));  // only the value after `sound`
    // Without --content the references are not checked.
    CHECK(run({"defs", (t.path / "schema.gdf").string(), (t.path / "bad.gdf").string()}).code == 0);
}

TEST_CASE("defc: the shipped item, effect and material definitions pass the shipped definition schema") {
    const stdfs::path root = GRIM_SOURCE_DIR;
    const RunResult r =
        run({"defs", (root / "content/defs/defschema.gdf").string(), (root / "content/defs/items.gdf").string(),
             (root / "content/defs/fx.gdf").string(), (root / "content/defs/materials.gdf").string(), "--werror",
             "--content", (root / "content").string()});
    INFO(r.err);
    CHECK(r.code == 0);
    CHECK(contains(r.out, "asset references"));
}

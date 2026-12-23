// Tests for engine/core/project.h: game.gdf parsing, validation and the host
// compatibility check. The shipped content/game.gdf must parse and fit the
// SPELLSTRIKE hosts.
#include <doctest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "engine/core/project.h"

using namespace grim;

namespace {

const char* const kMinimal = R"GDF(manifest 1
project sandbox {
    name        "Grimoire Sandbox"
    version     "1.2.3-dev"
    engine_api  1
}
)GDF";

std::string with_line(const char* line) {
    std::string s = "manifest 1\nproject demo {\n    name \"Demo\"\n    version \"1\"\n    engine_api 1\n";
    s += "    ";
    s += line;
    s += "\n}\n";
    return s;
}

// Parses `text` and returns the error message ("" on success).
std::string error_of(const std::string& text) {
    const Result<ProjectManifest> m = project_manifest_parse(text, "t.gdf");
    return m ? std::string() : std::string(m.error().message);
}

}  // namespace

TEST_CASE("project: minimal manifest gets the documented defaults") {
    const Result<ProjectManifest> m = project_manifest_parse(kMinimal, "game.gdf");
    REQUIRE(m.ok());
    CHECK(m->id.view() == "sandbox");
    CHECK(m->name.view() == "Grimoire Sandbox");
    CHECK(m->version.view() == "1.2.3-dev");
    CHECK(m->engine_api == 1);
    CHECK(m->content_version == 1);
    CHECK(m->user_dir.view() == "Grimoire Sandbox");  // defaults to the name
    CHECK(m->start_map.empty());
    CHECK(m->tick_rate == static_cast<u32>(kTickRate));
    CHECK(m->budget_profile.empty());
}

TEST_CASE("project: every key is read") {
    const Result<ProjectManifest> m = project_manifest_parse(R"GDF(
// comment
manifest 1
project arena_fps
{
    name            "Arena"
    version         "2.0"
    engine_api      1
    content_version 7
    user_dir        "ArenaData"
    start_map       dm-box_2
    tick_rate       64
    budget_profile  low_end
}
)GDF",
                                                             "game.gdf");
    REQUIRE(m.ok());
    CHECK(m->id.view() == "arena_fps");
    CHECK(m->content_version == 7);
    CHECK(m->user_dir.view() == "ArenaData");
    CHECK(m->start_map.view() == "dm-box_2");
    CHECK(m->budget_profile.view() == "low_end");
}

TEST_CASE("project: the shipped content/game.gdf is valid for the SPELLSTRIKE hosts") {
    std::ifstream in(GRIM_SOURCE_DIR "/content/game.gdf", std::ios::binary);
    REQUIRE(in.good());
    std::stringstream ss;
    ss << in.rdbuf();
    const Result<ProjectManifest> m = project_manifest_parse(ss.str(), "content/game.gdf");
    REQUIRE_MESSAGE(m.ok(), (m ? "" : m.error().message));
    CHECK(m->id.view() == "spellstrike");
    CHECK(m->user_dir.view() == "Spellstrike");  // existing installs keep their settings
    ProjectHost host;
    host.expected_id = "spellstrike";
    CHECK(project_manifest_check_host(*m, host).ok());
}

TEST_CASE("project: structural errors name the line") {
    CHECK(error_of("project x { name \"X\" version \"1\" engine_api 1 }\n").find("missing 'manifest") !=
          std::string::npos);
    CHECK(error_of("manifest 1\n").find("t.gdf:1: missing 'project") != std::string::npos);
    CHECK(error_of("manifest 1\nmanifest 1\n").find("t.gdf:2: manifest: repeated key") != std::string::npos);
    CHECK(error_of("manifest 1\nextra 3\n").find("t.gdf:2: extra: unknown top-level key") != std::string::npos);
    CHECK(error_of("manifest x\n").find("expects one positive integer") != std::string::npos);
    CHECK(error_of(std::string(kMinimal) + "project other {\n}\n").find("only one project") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a b { }\n").find("expects 'project <id>") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a\n").find("expects 'project <id>") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a [ x ] { }\n").find("expects 'project <id>") != std::string::npos);
    CHECK(error_of("manifest 1\nproject {\n").size() > 0);  // GDF syntax error
}

TEST_CASE("project: a newer manifest version is Unsupported") {
    const Result<ProjectManifest> m = project_manifest_parse("manifest 2\nproject a { }\n", "t.gdf");
    REQUIRE_FALSE(m.ok());
    CHECK(m.code() == ErrorCode::Unsupported);
}

TEST_CASE("project: required keys") {
    CHECK(error_of("manifest 1\nproject a {\n    version \"1\"\n    engine_api 1\n}\n").find("'name'") !=
          std::string::npos);
    CHECK(error_of("manifest 1\nproject a {\n    name \"A\"\n    engine_api 1\n}\n").find("'version'") !=
          std::string::npos);
    CHECK(error_of("manifest 1\nproject a {\n    name \"A\"\n    version \"1\"\n}\n").find("'engine_api'") !=
          std::string::npos);
    // A name that cannot be a directory needs an explicit user_dir.
    CHECK(error_of("manifest 1\nproject a {\n    name \"A/B\"\n    version \"1\"\n    engine_api 1\n}\n")
              .find("set user_dir") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a {\n    name \"A/B\"\n    version \"1\"\n    engine_api 1\n"
                   "    user_dir AB\n}\n")
              .empty());
}

TEST_CASE("project: unknown, repeated and malformed keys") {
    CHECK(error_of(with_line("nmae \"x\"")).find("t.gdf:6: nmae: unknown key") != std::string::npos);
    CHECK(error_of(with_line("name \"again\"")).find("t.gdf:6: name: repeated key") != std::string::npos);
    CHECK(error_of(with_line("tick_rate 64 128")).find("exactly one value") != std::string::npos);
    CHECK(error_of(with_line("tick_rate 64 { }")).find("exactly one value") != std::string::npos);
    CHECK(error_of(with_line("tick_rate [ 64 ]")).find("exactly one value") != std::string::npos);
    CHECK(error_of(with_line("user_dir")).find("exactly one value") != std::string::npos);
}

TEST_CASE("project: value validation") {
    // ids
    CHECK(error_of("manifest 1\nproject Bad { }\n").find("id must be") != std::string::npos);
    CHECK(error_of("manifest 1\nproject 9lives { }\n").find("id must be") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a-b { }\n").find("id must be") != std::string::npos);
    CHECK(error_of("manifest 1\nproject abcdefghijabcdefghijabcdefghij12 { }\n").find("id must be") !=
          std::string::npos);  // 32 characters
    // integers
    CHECK(error_of(with_line("tick_rate 0")).find("1..1000") != std::string::npos);
    CHECK(error_of(with_line("tick_rate 1001")).find("1..1000") != std::string::npos);
    CHECK(error_of(with_line("tick_rate -64")).find("1..1000") != std::string::npos);
    CHECK(error_of(with_line("tick_rate 64.0")).find("1..1000") != std::string::npos);
    CHECK(error_of(with_line("tick_rate 99999999999")).find("1..1000") != std::string::npos);
    CHECK(error_of(with_line("content_version 0")).find(">= 1") != std::string::npos);
    CHECK(error_of(with_line("tick_rate 1000")).empty());
    // user_dir: one portable path segment
    for (const char* bad : {"\"a/b\"", "\"a\\\\b\"", "\"c:\"", "\"..\"", "\".\"", "\"x.\"", "\"x \"", "\" x\"",
                            "\"a*\"", "\"a?\"", "\"a|b\"", "\"<a>\"", "\"\""}) {
        CAPTURE(bad);
        CHECK(error_of(with_line((std::string("user_dir ") + bad).c_str())).find("path segment") != std::string::npos);
    }
    CHECK(error_of(with_line("user_dir \"My Game 2\"")).empty());
    // Windows reserved device names, any case, with or without an extension.
    for (const char* dev : {"CON", "con", "Prn", "aux", "NUL", "COM1", "com9", "LPT1", "lpt9", "aux.txt", "Con.dat"}) {
        CAPTURE(dev);
        CHECK(error_of(with_line((std::string("user_dir \"") + dev + "\"").c_str())).find("path segment") !=
              std::string::npos);
    }
    for (const char* ok : {"CONSOLE", "COM0", "COM10", "LPT", "auxiliary", "nul_data", "xcon"}) {
        CAPTURE(ok);
        CHECK(error_of(with_line((std::string("user_dir \"") + ok + "\"").c_str())).empty());
    }
    // start_map
    CHECK(error_of(with_line("start_map \"maps/x\"")).find("map name") != std::string::npos);
    CHECK(error_of(with_line("start_map \"a b\"")).find("map name") != std::string::npos);
    CHECK(error_of(with_line("start_map \"\"")).empty());
    // budget profile
    CHECK(error_of(with_line("budget_profile Low")).find("identifier") != std::string::npos);
    CHECK(error_of(with_line("budget_profile \"\"")).empty());
    // name and version
    CHECK(error_of("manifest 1\nproject a {\n    name \" A\"\n    version \"1\"\n    engine_api 1\n}\n")
              .find("printable") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a {\n    name \"A\"\n    version \"v1\"\n    engine_api 1\n}\n")
              .find("start with a digit") != std::string::npos);
    CHECK(error_of("manifest 1\nproject a {\n    name \"A\"\n    version \"1 2\"\n    engine_api 1\n}\n")
              .find("start with a digit") != std::string::npos);
}

TEST_CASE("project: host compatibility") {
    Result<ProjectManifest> m = project_manifest_parse(kMinimal, "game.gdf");
    REQUIRE(m.ok());
    ProjectHost any;
    CHECK(project_manifest_check_host(*m, any).ok());

    ProjectHost other;
    other.expected_id = "spellstrike";
    const Status wrong_id = project_manifest_check_host(*m, other);
    REQUIRE_FALSE(wrong_id.ok());
    CHECK(wrong_id.code() == ErrorCode::Unsupported);
    CHECK(std::string(wrong_id.error().message).find("'sandbox'") != std::string::npos);

    ProjectManifest future = *m;
    future.engine_api = kEngineApiVersion + 1;
    CHECK(project_manifest_check_host(future, any).code() == ErrorCode::Unsupported);
    ProjectManifest past = *m;
    past.engine_api = kEngineApiMinSupported - 1;
    CHECK(project_manifest_check_host(past, any).code() == ErrorCode::Unsupported);

    ProjectManifest fast = *m;
    fast.tick_rate = 128;
    CHECK(project_manifest_check_host(fast, any).code() == ErrorCode::Unsupported);
    ProjectHost fast_host;
    fast_host.tick_rate = 128;
    CHECK(project_manifest_check_host(fast, fast_host).ok());
    // tick_rate 0: a host that runs whatever rate the manifest asks for.
    ProjectHost any_rate;
    any_rate.tick_rate = 0;
    CHECK(project_manifest_check_host(fast, any_rate).ok());
    CHECK(project_manifest_check_host(*m, any_rate).ok());
}

TEST_CASE("project: fallback identity of an engine tool (no expected id)") {
    const ProjectManifest m = project_manifest_fallback("", "Grimoire");
    CHECK(m.id.view() == "unnamed");
    CHECK(project_is_identifier(m.id.view(), 31));
    CHECK(m.user_dir.view() == "Grimoire");
}

TEST_CASE("project: fallback identity") {
    const ProjectManifest m = project_manifest_fallback("spellstrike", "Spellstrike");
    CHECK(m.id.view() == "spellstrike");
    CHECK(m.name.view() == "Spellstrike");
    CHECK(m.user_dir.view() == "Spellstrike");
    ProjectHost host;
    host.expected_id = "spellstrike";
    CHECK(project_manifest_check_host(m, host).ok());
}

TEST_CASE("project: shared validators") {
    CHECK(project_is_identifier("a_1", 8));
    CHECK_FALSE(project_is_identifier("", 8));
    CHECK_FALSE(project_is_identifier("_a", 8));
    CHECK_FALSE(project_is_identifier("abcdefghi", 8));
    CHECK(project_is_map_name("gb_box-2", 16));
    CHECK_FALSE(project_is_map_name("x.gbsp", 16));
    CHECK(project_is_path_segment("Spellstrike", 63));
    CHECK_FALSE(project_is_path_segment("a\tb", 63));
}

TEST_CASE("project: the nav block and budget profiles (MVP M5)") {
    const char* const text = R"GDF(manifest 1
project demo {
    name            "Demo"
    version         "1"
    engine_api      1
    budget_profile  small
    nav {
        agent_radius    20
        agent_height    80
        agent_climb     24
        agent_max_slope 40
        cell_size       6
        cell_height     3
    }
}
budget big {
    map_memory_mb    96
}
budget small {
    map_memory_mb    16
    lightmap_pages   4
    entities         256
    max_dark_percent 2
}
)GDF";
    const Result<ProjectManifest> m = project_manifest_parse(text, "game.gdf");
    REQUIRE_MESSAGE(m.ok(), (m ? "" : m.error().message));
    CHECK(m->nav.enabled);
    CHECK(m->nav.agent_radius == 20);
    CHECK(m->nav.agent_height == 80);
    CHECK(m->nav.agent_climb == 24);
    CHECK(m->nav.agent_max_slope == 40);
    CHECK(m->nav.cell_size == 6);
    CHECK(m->nav.cell_height == 3);
    CHECK(m->budget.defined);  // the profile budget_profile names
    CHECK(m->budget.map_memory_mb == 16);
    CHECK(m->budget.lightmap_pages == 4);
    CHECK(m->budget.entities == 256);
    CHECK(m->budget.max_dark_percent == 2);

    // Without the blocks: no navmesh, default budget numbers, not defined.
    const Result<ProjectManifest> plain = project_manifest_parse(kMinimal, "game.gdf");
    REQUIRE(plain.ok());
    CHECK_FALSE(plain->nav.enabled);
    CHECK_FALSE(plain->budget.defined);
    CHECK(plain->budget.map_memory_mb == 48);

    // The shipped manifest bakes for the player hull and defines its profile.
    std::ifstream in(GRIM_SOURCE_DIR "/content/game.gdf", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const Result<ProjectManifest> shipped = project_manifest_parse(ss.str(), "content/game.gdf");
    REQUIRE(shipped.ok());
    CHECK(shipped->nav.enabled);
    CHECK(shipped->nav.agent_radius == 24);
    CHECK(shipped->nav.agent_height == 72);
    CHECK(shipped->budget.defined);
    // PREALPHA_PLAN 6: shipped maps at the 22% light floor; the gray-box and test maps keep 12%.
    CHECK(shipped->budget.light_floor_percent == 22);
    CHECK(project_budget_for_map(*shipped, "gb_box").light_floor_percent == 12);
    CHECK(project_budget_for_map(*shipped, "gb_box").map_memory_mb == shipped->budget.map_memory_mb);
    CHECK(project_budget_for_map(*shipped, "mirewood_abbey").light_floor_percent == 22);
}

TEST_CASE("project: budget profiles for named maps, with a base") {
    const std::string text = with_line("budget_profile ship") + R"GDF(budget ship {
    map_memory_mb       64
    entities            600
    light_floor_percent 22
}
budget tests {
    light_floor_percent 12
    base                ship
    maps [ "gb_box" "lab-2" ]
}
budget plain {
    entities 5
}
)GDF";
    const Result<ProjectManifest> m = project_manifest_parse(text, "game.gdf");
    REQUIRE_MESSAGE(m.ok(), (m ? "" : m.error().message));
    CHECK(m->budget.id.view() == "ship");
    CHECK(m->budget.light_floor_percent == 22);
    REQUIRE(m->map_budget_count == 1);  // only the profiles that list maps
    const ProjectBudget& t = project_budget_for_map(*m, "lab-2");
    CHECK(t.id.view() == "tests");
    CHECK(t.light_floor_percent == 12);  // its own value, wherever `base` stands
    CHECK(t.map_memory_mb == 64);        // the base's
    CHECK(t.entities == 600);
    CHECK(t.max_dark_percent == 1);  // the default, as in the base
    CHECK(&project_budget_for_map(*m, "other") == &m->budget);
    CHECK(&project_budget_for_map(*m, "gb_box") == &m->map_budgets[0]);
    // Without a light floor the profile keeps the engine's default.
    CHECK(project_manifest_parse(with_line("budget_profile a") + "budget a {\n    entities 9\n}\n", "g")
              ->budget.light_floor_percent == 12);
}

TEST_CASE("project: budget profile map list errors") {
    const std::string head = with_line("budget_profile a") + "budget a {\n    entities 9\n}\n";
    CHECK(error_of(head + "budget b {\n    base zz\n}\n").find("base: names no earlier budget profile") !=
          std::string::npos);
    CHECK(error_of(with_line("budget_profile a") + "budget b {\n    base a\n}\nbudget a {\n}\n")
              .find("names no earlier budget profile") != std::string::npos);
    CHECK(error_of(head + "budget b {\n    maps gb_box\n}\n").find("expects 'maps [ ... ]'") != std::string::npos);
    CHECK(error_of(head + "budget b {\n    maps [ \"a/b\" ]\n}\n").find("expects map names") != std::string::npos);
    CHECK(error_of(head + "budget b {\n    maps [ x ]\n    maps [ y ]\n}\n").find("maps: repeated key") !=
          std::string::npos);
    CHECK(error_of(head + "budget b {\n    maps [ x ]\n}\nbudget c {\n    maps [ y x ]\n}\n")
              .find("map 'x' is listed twice") != std::string::npos);
    CHECK(error_of(head + "budget b {\n    light_floor_percent 101\n}\n")
              .find("light_floor_percent: value out of range") != std::string::npos);
    std::string many = head;
    for (int i = 0; i < 8; ++i) many += "budget p" + std::to_string(i) + " {\n}\n";
    CHECK(error_of(many).find("too many budget profiles") != std::string::npos);
}

TEST_CASE("project: nav and budget errors") {
    CHECK(error_of(with_line("nav {\n        agent_radius 0\n    }")).find("agent_radius: value out of range") !=
          std::string::npos);
    CHECK(error_of(with_line("nav {\n        agent_slope 40\n    }")).find("agent_slope: unknown key") !=
          std::string::npos);
    CHECK(error_of(with_line("nav {\n        agent_height 30\n        agent_climb 30\n    }"))
              .find("agent_climb must be below agent_height") != std::string::npos);
    CHECK(error_of(with_line("nav {\n    }\n    nav {\n    }")).find("nav: repeated key") != std::string::npos);
    CHECK(error_of(with_line("nav 3")).find("expects 'nav { ... }'") != std::string::npos);
    // A budget_profile must name a defined profile once the manifest defines any.
    CHECK(error_of(with_line("budget_profile big") + "budget small {\n    entities 10\n}\n")
              .find("names no budget block") != std::string::npos);
    CHECK(error_of(with_line("budget_profile small") + "budget small {\n    entities 10\n}\nbudget small {\n}\n")
              .find("repeated budget profile") != std::string::npos);
    CHECK(
        error_of(with_line("budget_profile small") + "budget small {\n    pages 10\n}\n").find("pages: unknown key") !=
        std::string::npos);
    CHECK(error_of(with_line("budget_profile small") + "budget Small {\n}\n").find("id must be") != std::string::npos);
    // Naming a profile that no block defines is fine when the manifest defines none (tool defaults).
    CHECK(error_of(with_line("budget_profile anything")).empty());
}

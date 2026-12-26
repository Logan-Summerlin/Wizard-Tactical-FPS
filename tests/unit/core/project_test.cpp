// Tests for engine/core/project.h: game.gdf parsing, validation and the host compatibility check.
#include <doctest.h>

#include <string>

#include "core_test_util.h"
#include "engine/core/project.h"
#include "test_support.h"

using namespace grim;

namespace {

// A valid manifest with one more statement in the project block (line 6) and `more` after it.
std::string with_line(const std::string& line, const std::string& more = "") {
    return "manifest 1\nproject demo {\n    name \"Demo\"\n    version \"1.2.3-dev\"\n    engine_api 1\n    " + line +
           "\n}\n" + more;
}

std::string error_of(const std::string& text) {
    const Result<ProjectManifest> m = project_manifest_parse(text, "t.gdf");
    return m ? std::string() : std::string(m.error().message);
}

ProjectManifest parsed(const std::string& text) {
    const Result<ProjectManifest> m = project_manifest_parse(text, "t.gdf");
    REQUIRE_MESSAGE(m.ok(), (m ? "" : m.error().message));
    return *m;
}

}  // namespace

TEST_CASE("project: a minimal manifest gets the documented defaults") {
    const ProjectManifest m = parsed(with_line(""));
    CHECK(m.id.view() == "demo");
    CHECK(m.name.view() == "Demo");
    CHECK(m.version.view() == "1.2.3-dev");
    CHECK(m.engine_api == 1);
    CHECK(m.content_version == 1);
    CHECK(m.user_dir.view() == "Demo");  // defaults to the name
    CHECK(m.start_map.empty());
    CHECK(m.tick_rate == static_cast<u32>(kTickRate));
    CHECK_FALSE(m.nav.enabled);
    CHECK_FALSE(m.budget.defined);
    CHECK(m.budget.map_memory_mb == 48);
}

TEST_CASE("project: every key is read") {
    const ProjectManifest m = parsed(with_line(R"GDF(
    content_version 7
    user_dir        "DemoData"
    start_map       dm-box_2
    tick_rate       100
    budget_profile  small
    nav {
        agent_radius    20
        agent_height    80
        agent_climb     24
        agent_max_slope 40
        cell_size       6
        cell_height     3
    })GDF",
                                               R"GDF(
budget big {
    map_memory_mb 96
}
budget small {
    map_memory_mb       16
    lightmap_pages      4
    entities            256
    max_dark_percent    2
    light_floor_percent 22
}
budget tests {
    light_floor_percent 15
    base                small
    maps [ "gb_box" "lab-2" ]
}
)GDF"));
    CHECK(m.content_version == 7);
    CHECK(m.user_dir.view() == "DemoData");
    CHECK(m.start_map.view() == "dm-box_2");
    CHECK(m.tick_rate == 100);
    CHECK(m.budget_profile.view() == "small");
    CHECK(m.nav.enabled);
    CHECK(m.nav.agent_radius == 20);
    CHECK(m.nav.agent_height == 80);
    CHECK(m.nav.agent_climb == 24);
    CHECK(m.nav.agent_max_slope == 40);
    CHECK(m.nav.cell_size == 6);
    CHECK(m.nav.cell_height == 3);
    CHECK(m.budget.defined);  // the profile budget_profile names
    CHECK(m.budget.map_memory_mb == 16);
    CHECK(m.budget.lightmap_pages == 4);
    CHECK(m.budget.entities == 256);
    CHECK(m.budget.max_dark_percent == 2);

    // A profile for named maps: its own values, wherever `base` stands, and the base's.
    CHECK(m.map_budget_count == 1);
    const ProjectBudget& t = project_budget_for_map(m, "lab-2");
    CHECK(t.id.view() == "tests");
    CHECK(t.light_floor_percent == 15);
    CHECK(t.map_memory_mb == 16);
    CHECK(&project_budget_for_map(m, "gb_box") == &t);
    CHECK(&project_budget_for_map(m, "other") == &m.budget);
}

TEST_CASE("project: the shipped content/game.gdf is valid for the SPELLSTRIKE hosts") {
    const ProjectManifest m = parsed(grim_test::read_source_text("content/game.gdf"));
    CHECK(m.user_dir.view() == "Spellstrike");  // existing installs keep their settings
    ProjectHost host;
    host.expected_id = "spellstrike";
    CHECK(project_manifest_check_host(m, host).ok());
    CHECK(m.nav.agent_height == 72);
    CHECK(project_budget_for_map(m, "rt_light").light_floor_percent == 12);  // the render tests' rooms are dark
    for (const char* played : {"mirewood_abbey", "ashford_mvp", "gb_box"}) {
        CHECK(project_budget_for_map(m, played).light_floor_percent == 22);
    }
}

TEST_CASE("project: structural and value errors name the line") {
    const std::string head = "manifest 1\n";
    grim_test::check_errors(
        error_of, {{"project x { name \"X\" version \"1\" engine_api 1 }\n", "missing 'manifest"},
                   {head, "t.gdf:1: missing 'project"},
                   {head + head, "t.gdf:2: manifest: repeated key"},
                   {head + "extra 3\n", "t.gdf:2: extra: unknown top-level key"},
                   {"manifest x\n", "expects one positive integer"},
                   {"manifest 2\nproject a { }\n", "manifest"},
                   {with_line("") + "project other {\n}\n", "only one project"},
                   {head + "project a b { }\n", "expects 'project <id>"},
                   {head + "project a\n", "expects 'project <id>"},
                   {head + "project a [ x ] { }\n", "expects 'project <id>"},
                   {head + "project {\n", "unterminated block"},
                   {head + "project Bad { }\n", "id must be"},
                   {head + "project 9lives { }\n", "id must be"},
                   {head + "project a-b { }\n", "id must be"},
                   {head + "project abcdefghijabcdefghijabcdefghij12 { }\n", "id must be"},  // 32 characters
                   {head + "project a {\n version \"1\"\n engine_api 1\n}\n", "'name'"},
                   {head + "project a {\n name \"A\"\n engine_api 1\n}\n", "'version'"},
                   {head + "project a {\n name \"A\"\n version \"1\"\n}\n", "'engine_api'"},
                   {head + "project a {\n name \" A\"\n version \"1\"\n engine_api 1\n}\n", "printable"},
                   {head + "project a {\n name \"A\"\n version \"v1\"\n engine_api 1\n}\n", "start with a digit"},
                   {head + "project a {\n name \"A\"\n version \"1 2\"\n engine_api 1\n}\n", "start with a digit"},
                   // A name that cannot be a directory needs an explicit user_dir.
                   {head + "project a {\n name \"A/B\"\n version \"1\"\n engine_api 1\n}\n", "set user_dir"},
                   {head + "project a {\n name \"A/B\"\n version \"1\"\n engine_api 1\n user_dir AB\n}\n", ""},
                   {with_line("nmae \"x\""), "t.gdf:6: nmae: unknown key"},
                   {with_line("name \"again\""), "t.gdf:6: name: repeated key"},
                   {with_line("tick_rate 64 128"), "exactly one value"},
                   {with_line("tick_rate 64 { }"), "exactly one value"},
                   {with_line("tick_rate [ 64 ]"), "exactly one value"},
                   {with_line("user_dir"), "exactly one value"},
                   {with_line("tick_rate 0"), "1..1000"},
                   {with_line("tick_rate 1000"), ""},
                   {with_line("tick_rate 1001"), "1..1000"},
                   {with_line("tick_rate 64.0"), "1..1000"},
                   {with_line("tick_rate 99999999999"), "1..1000"},
                   {with_line("content_version 0"), ">= 1"},
                   {with_line("start_map \"maps/x\""), "map name"},
                   {with_line("start_map \"\""), ""},
                   {with_line("budget_profile Low"), "identifier"},
                   {with_line("budget_profile \"\""), ""}});
}

TEST_CASE("project: user_dir is one portable path segment") {
    const auto user_dir = [](const std::string& value) { return error_of(with_line("user_dir \"" + value + "\"")); };
    // Including the Windows reserved device names, any case, with or without an extension.
    for (const char* bad : {"a/b", "a\\\\b", "c:",  "..",  ".",   "x.",  "x ",   " x",   "a*",   "a?",     "a|b",
                            "<a>", "",       "CON", "Prn", "aux", "NUL", "COM1", "com9", "lpt9", "aux.txt"}) {
        CHECK_MESSAGE(user_dir(bad).find("path segment") != std::string::npos, bad);
    }
    for (const char* ok : {"My Game 2", "CONSOLE", "COM0", "COM10", "LPT", "auxiliary", "nul_data", "xcon"}) {
        CHECK_MESSAGE(user_dir(ok).empty(), ok);
    }
}

TEST_CASE("project: nav and budget errors") {
    const std::string a = with_line("budget_profile a") + "budget a {\n entities 9\n}\n";
    std::string many = a;
    for (int i = 0; i < 8; ++i) many += "budget p" + std::to_string(i) + " {\n}\n";
    grim_test::check_errors(
        error_of,
        {{with_line("nav {\n agent_radius 0\n }"), "agent_radius: value out of range"},
         {with_line("nav {\n agent_slope 40\n }"), "agent_slope: unknown key"},
         {with_line("nav {\n agent_height 30\n agent_climb 30\n }"), "agent_climb must be below agent_height"},
         {with_line("nav {\n }\n nav {\n }"), "nav: repeated key"},
         {with_line("nav 3"), "expects 'nav { ... }'"},
         // A budget_profile must name a defined profile once the manifest defines any.
         {with_line("budget_profile anything"), ""},
         {with_line("budget_profile big") + "budget small {\n}\n", "names no budget block"},
         {a + "budget a {\n}\n", "repeated budget profile"},
         {a + "budget b {\n pages 10\n}\n", "pages: unknown key"},
         {a + "budget Small {\n}\n", "id must be"},
         {a + "budget b {\n base zz\n}\n", "base: names no earlier budget profile"},
         {with_line("budget_profile a") + "budget b {\n base a\n}\nbudget a {\n}\n", "names no earlier budget profile"},
         {a + "budget b {\n maps gb_box\n}\n", "expects 'maps [ ... ]'"},
         {a + "budget b {\n maps [ \"a/b\" ]\n}\n", "expects map names"},
         {a + "budget b {\n maps [ x ]\n maps [ y ]\n}\n", "maps: repeated key"},
         {a + "budget b {\n maps [ x ]\n}\nbudget c {\n maps [ y x ]\n}\n", "map 'x' is listed twice"},
         {a + "budget b {\n light_floor_percent 101\n}\n", "light_floor_percent: value out of range"},
         {many, "too many budget profiles"}});
}

TEST_CASE("project: host compatibility") {
    const ProjectManifest m = parsed(with_line(""));
    ProjectHost any;
    CHECK(project_manifest_check_host(m, any).ok());
    ProjectHost other;
    other.expected_id = "spellstrike";
    const Status wrong_id = project_manifest_check_host(m, other);
    CHECK(wrong_id.code() == ErrorCode::Unsupported);
    CHECK(std::string(wrong_id.error().message).find("'demo'") != std::string::npos);

    for (const u32 api : {kEngineApiVersion + 1, kEngineApiMinSupported - 1}) {
        ProjectManifest changed = m;
        changed.engine_api = api;
        CHECK(project_manifest_check_host(changed, any).code() == ErrorCode::Unsupported);
    }
    CHECK(project_manifest_parse("manifest 2\nproject a { }\n", "t.gdf").code() == ErrorCode::Unsupported);

    ProjectManifest fast = m;
    fast.tick_rate = 128;
    CHECK(project_manifest_check_host(fast, any).code() == ErrorCode::Unsupported);
    any.tick_rate = 0;  // a host that runs whatever rate the manifest asks for
    CHECK(project_manifest_check_host(fast, any).ok());
}

TEST_CASE("project: fallback identity") {
    const ProjectManifest tool = project_manifest_fallback("", "Grimoire");  // an engine tool: no expected id
    CHECK(tool.id.view() == "unnamed");
    CHECK(tool.user_dir.view() == "Grimoire");
    const ProjectManifest game = project_manifest_fallback("spellstrike", "Spellstrike");
    CHECK(game.name.view() == "Spellstrike");
    ProjectHost host;
    host.expected_id = "spellstrike";
    CHECK(project_manifest_check_host(game, host).ok());
}

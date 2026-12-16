// SPELLSTRIKE's map rules (game/server/map_rules.h, docs/design/map-rules.md):
// route timing with a timed portcullis, the checks on a small baked map, and
// the shipped map ashford_keep when its compiled .gbsp is available.
//
// The shipped-map case reads <base>/maps/ashford_keep.gbsp from
// $GRIM_MAP_RULES_BASE (dev.py validate and the CI content job set it), else
// from build/<preset>/base of the usual presets; without one it is skipped
// with a message, unless $GRIM_MAP_RULES_REQUIRED is set (CI): then it fails.
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "bot_test_util.h"
#include "game/server/map_rules.h"

using namespace game;
using stest::MapBuilder;

namespace {

constexpr f32 kGateDelay = 5.0f;
constexpr f32 kGateSpeed = 144.0f;  // 72 units up in 0.5 s

// The bots' test map with a timed portcullis in the spawn door (x = -1200).
std::vector<u8> gated_map() {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(btest::kPartitionX - 32, -1024, 0), Vec3(btest::kPartitionX + 32, -btest::kDoorHalf, 384));
    b.world_box(Vec3(btest::kPartitionX - 32, btest::kDoorHalf, 0), Vec3(btest::kPartitionX + 32, 1024, 384));
    const u32 gate = b.model_box(Vec3(btest::kPartitionX - 8, -btest::kDoorHalf, 0),
                                 Vec3(btest::kPartitionX + 8, btest::kDoorHalf, 160));
    const u32 cov_zone = b.model_box(Vec3(-2048, -1024, 0), Vec3(-1500, 1024, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(1500, -1024, 0), Vec3(2048, 1024, 128), grim::gbsp::kContentsBuyZone);
    const Vec3 h(btest::kNexusHalf, btest::kNexusHalf, 0.0f);
    const u32 nexus_a =
        b.model_box(btest::kNexusA - h, btest::kNexusA + h + Vec3(0, 0, 128), grim::gbsp::kContentsNexus);
    const u32 nexus_b =
        b.model_box(btest::kNexusB - h, btest::kNexusB + h + Vec3(0, 0, 128), grim::gbsp::kContentsNexus);
    const auto kv = MapBuilder::kv;
    b.entity(kv("classname", "func_portcullis") + kv("model", "*" + std::to_string(gate)) + kv("open_delay", "5") +
             kv("speed", "144") + kv("lip", "8"));
    b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(cov_zone)) + kv("team", "1"));
    b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(war_zone)) + kv("team", "2"));
    b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(nexus_a)) + kv("site", "A"));
    b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(nexus_b)) + kv("site", "B"));
    for (int i = 0; i < 5; ++i) {
        const f32 y = -400.0f + 200.0f * static_cast<f32>(i);
        b.entity(kv("classname", "info_player_covenant") + kv("origin", MapBuilder::vec(Vec3(-1800, y, 40))) +
                 kv("angle", "0"));
        b.entity(kv("classname", "info_player_warden") + kv("origin", MapBuilder::vec(Vec3(1800, y, 40))) +
                 kv("angle", "180"));
    }
    // Hints: a plant spot per site, holds, a Covenant post-plant spot, retakes, a choke, a sniper spot.
    const auto hint = [&](int kind, int team, Vec3 at) {
        b.entity(kv("classname", "info_nav_hint") + kv("origin", MapBuilder::vec(at)) +
                 kv("hint", std::to_string(kind)) + kv("team", std::to_string(team)));
    };
    for (const Vec3 site : {btest::kNexusA, btest::kNexusB}) {
        hint(3, 0, site + Vec3(0, 0, 8));
        hint(0, 2, site + Vec3(300, 120, 8));
        hint(0, 2, site + Vec3(300, -120, 8));
        hint(0, 1, site + Vec3(-400, 0, 8));
        hint(4, 2, site + Vec3(500, 0, 8));
    }
    hint(2, 0, Vec3(btest::kPartitionX + 100, 0, 8));
    hint(1, 0, Vec3(-1700, 800, 8));
    const std::vector<u8> bytes = b.build("map_rules_test", 0x3A95);
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Tools).ok());
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    o.agent.agent_radius = 24;
    o.spawn_classes = {"info_player_covenant", "info_player_warden"};
    o.blocker_classes = {"func_wall"};
    const grimc::NavBakeResult r = grimc::bake_navmesh(map, o);
    REQUIRE(!r.lump.empty());
    return grimc::gbsp_with_lump(bytes, grim::gbsp::kLumpNavMesh, r.lump);
}

void print_report(const char* map, const MapRulesReport& r) {
    for (u32 i = 0; i < r.count; ++i) {
        const MapRuleCheck& c = r.checks[i];
        MESSAGE(std::string(map) << ": " << (c.ok ? "ok  " : "FAIL") << " " << std::string(c.name.view()) << " = "
                                 << c.value << " [" << c.lo << ", " << (c.hi >= 1e8f ? -1.0f : c.hi) << "]");
    }
    MESSAGE(std::string(map) << ": longest sightline from (" << r.sightline_from.x << " " << r.sightline_from.y << " "
                             << r.sightline_from.z << ") to (" << r.sightline_to.x << " " << r.sightline_to.y << " "
                             << r.sightline_to.z << ")");
}

bool read_file(const std::string& path, std::vector<u8>* out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    u8 buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) out->insert(out->end(), buf, buf + n);
    std::fclose(f);
    return !out->empty();
}

// <base>/maps/<map>.gbsp from $GRIM_MAP_RULES_BASE or a build tree ("" when none).
std::string find_compiled_map(const char* map) {
    std::vector<std::string> bases;
    if (const char* env = std::getenv("GRIM_MAP_RULES_BASE")) bases.emplace_back(env);
    for (const char* preset : {"linux-gcc", "linux-clang", "linux-server", "dev", "linux-release", "bsp"}) {
        bases.push_back(grim_test::source_path("build/") + preset + "/base");
    }
    for (const std::string& base : bases) {
        const std::string path = base + "/maps/" + map + ".gbsp";
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
            std::fclose(f);
            return path;
        }
    }
    return std::string();
}

}  // namespace

TEST_CASE("map rules: a route waits at a timed gate until it lets a standing player through") {
    MapGate gate;
    gate.box = grim::Bounds(Vec3(-16, -100, 0), Vec3(16, 100, 200));
    gate.open_seconds = 5.0f;
    const Vec3 line[] = {Vec3(-480, 0, 0), Vec3(480, 0, 0)};
    // 464 units to the gate (1.93 s at 240), wait until 5 s, then 496 units (2.07 s).
    CHECK(map_route_seconds(line, 2, &gate, 1, 240.0f) == doctest::Approx(5.0f + 496.0f / 240.0f));
    // No gate, or a gate already open on arrival: just the walk.
    CHECK(map_route_seconds(line, 2, nullptr, 0, 240.0f) == doctest::Approx(4.0f));
    gate.open_seconds = 1.0f;
    CHECK(map_route_seconds(line, 2, &gate, 1, 240.0f) == doctest::Approx(4.0f));
    // A route that passes beside the gate does not wait.
    gate.open_seconds = 5.0f;
    const Vec3 beside[] = {Vec3(-480, 300, 0), Vec3(480, 300, 0)};
    CHECK(map_route_seconds(beside, 2, &gate, 1, 240.0f) == doctest::Approx(4.0f));
}

TEST_CASE("map rules: the checks of a small map, with the portcullis in the spawn door") {
    const std::unique_ptr<GameWorld> w = stest::make_world(gated_map(), GameWorldConfig(), "map_rules_test");
    REQUIRE(w->nav().loaded());
    MapRuleLimits lim;
    MapGate gates[kMaxMapGates];
    REQUIRE(map_rule_gates(*w, lim, gates, kMaxMapGates) == 1);
    CHECK(gates[0].open_seconds == doctest::Approx(kGateDelay + lim.pass_height / kGateSpeed));
    const MapRulesReport r = map_rules_check(*w, lim);
    print_report("map_rules_test", r);
    // A small map: the structure checks pass, the timings are the map's own.
    for (const char* name :
         {"navmesh", "sites on the navmesh", "spawns on one connected mesh", "spawns outside their buy zone",
          "A plant spot hints", "B plant spot hints", "A plant spots outside the Nexus", "A Warden hold hints",
          "B Covenant post-plant hints", "choke hints", "sniper spot hints", "hints off the navmesh",
          "hints unreachable from a spawn"}) {
        const MapRuleCheck* c = r.find(name);
        REQUIRE_MESSAGE(c, name);
        CHECK_MESSAGE(c->ok, name << " = " << c->value);
    }
    // Every Covenant route goes through the gate: it arrives after the gate opens.
    const MapRuleCheck* to_a = r.find("covenant -> A (s)");
    REQUIRE(to_a);
    const f32 walk = w->nav().path_length(Vec3(-1800, 0, 0), btest::kNexusA) / lim.run_speed;
    CHECK(to_a->value > gates[0].open_seconds);
    CHECK(to_a->value > walk);
    // The Wardens' side has no gate.
    const MapRuleCheck* war_a = r.find("wardens -> A (s)");
    REQUIRE(war_a);
    CHECK(war_a->value < to_a->value);
    // A 4096-unit room has sight lines past 2,400 units.
    const MapRuleCheck* sight = r.find("longest sightline (u)");
    REQUIRE(sight);
    CHECK(sight->value > 2400.0f);
}

TEST_CASE("map rules: ashford_keep passes every rule (needs the compiled map)") {
    const std::string path = find_compiled_map("ashford_keep");
    if (path.empty()) {
        if (std::getenv("GRIM_MAP_RULES_REQUIRED")) FAIL("no compiled ashford_keep.gbsp (set GRIM_MAP_RULES_BASE)");
        MESSAGE("skipping: no compiled ashford_keep.gbsp (tools/build_content.py, or set GRIM_MAP_RULES_BASE)");
        return;
    }
    std::vector<u8> bytes;
    REQUIRE(read_file(path, &bytes));
    const std::unique_ptr<GameWorld> w = stest::make_world(bytes, GameWorldConfig(), "ashford_keep");
    REQUIRE(w->nav().loaded());
    const MapRulesReport r = map_rules_check(*w);
    print_report("ashford_keep", r);
    for (u32 i = 0; i < r.count; ++i)
        CHECK_MESSAGE(r.checks[i].ok, std::string(r.checks[i].name.view()) << " = " << r.checks[i].value);
    CHECK(r.failures == 0);
}

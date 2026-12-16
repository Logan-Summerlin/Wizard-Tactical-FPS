// Route bots: a bot completes a route in a programmatic world (bunny-hopping,
// deterministic), wander bots stay sane, and the shipped routes work on the
// compiled maps (skipped with a message when build/bsp output is missing).
#include <doctest.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "game/server/bot.h"
#include "game/shared/route.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

bool read_file(const std::string& path, std::vector<grim::u8>* out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out->resize(size > 0 ? static_cast<size_t>(size) : 0);
    const size_t n = out->empty() ? 0 : std::fread(out->data(), 1, out->size(), f);
    std::fclose(f);
    return n == out->size();
}

std::vector<grim::u8> corridor_map() {
    MapBuilder b;
    b.room(Vec3(-256, -512, 0), Vec3(3072, 512, 256));
    b.world_box(Vec3(1200, -512, 0), Vec3(1232, 512, 16));   // a step across the corridor
    b.world_box(Vec3(1800, -512, 0), Vec3(1900, -100, 64));  // a block on the right
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "0 0 40") +
             MapBuilder::kv("angle", "0"));
    return b.build("corridor", 0x42);
}

const char* const kCorridorRoutes =
    "route out_and_back {\n"
    "  item dagger\n"
    "  point 300 0 0 64 run\n"
    "  point 2800 0 0\n"
    "  point 2800 300 0 64 run\n"
    "  point 200 300 0\n"
    "}\n"
    "route loop_lap {\n"
    "  loop true\n"
    "  point 300 0 0 64 run\n"
    "  point 2800 0 0\n"
    "  point 2800 300 0 64 run\n"
    "  point 200 300 0\n"
    "}\n";

struct BotRun {
    BotStats stats;
    bool finished = false;
    u32 finish_tick = 0;
    u64 hash = 0;
};

BotRun run_route(const std::vector<grim::u8>& map, const char* map_name, const Route& route, u32 ticks,
                 bool stop_when_finished) {
    auto w = gtest::make_world(map, GameWorldConfig(), map_name);
    BotRun r;
    const i32 slot = w->add_player("runner", kTeamNone, true);
    REQUIRE(slot == 0);
    BotBrain brain;
    REQUIRE(brain.set_route(route));
    for (u32 t = 0; t < ticks; ++t) {
        w->set_player_cmd(0, brain.think(*w, 0));
        w->run_tick();
        if (brain.finished() && !r.finished) {
            r.finished = true;
            r.finish_tick = w->tick();
            if (stop_when_finished) break;
        }
    }
    r.stats = brain.stats();
    r.hash = w->state_hash();
    return r;
}

}  // namespace

TEST_CASE("bot: a route bot completes a route in a test world by bunny-hopping") {
    const std::vector<grim::u8> map = corridor_map();
    RouteSet routes;
    REQUIRE(routes.parse(kCorridorRoutes, "corridor.route.gdf").ok());
    const Route* route = routes.find("out_and_back");
    REQUIRE(route);
    const BotRun a = run_route(map, "corridor", *route, 64 * 40, false);
    CHECK(a.finished);
    CHECK(a.finish_tick < 64 * 30);
    CHECK(a.stats.waypoints_reached == 4);
    CHECK(a.stats.skipped_waypoints == 0);
    CHECK(a.stats.jumps >= 5);          // it hops on the long legs
    CHECK(a.stats.max_speed > 260.0f);  // air strafing gains speed beyond the dagger's 250
    CHECK(a.stats.air_ticks > a.stats.ground_ticks / 2);
    MESSAGE("route finished at tick " << a.finish_tick << ", jumps " << a.stats.jumps << ", max speed "
                                      << a.stats.max_speed << ", air " << a.stats.air_ticks << "/"
                                      << a.stats.air_ticks + a.stats.ground_ticks);
    // Bots are deterministic: the same run gives the same world.
    const BotRun b = run_route(map, "corridor", *route, 64 * 40, false);
    CHECK(b.hash == a.hash);
    CHECK(b.finish_tick == a.finish_tick);
}

TEST_CASE("bot: a looping route keeps lapping") {
    const std::vector<grim::u8> map = corridor_map();
    RouteSet routes;
    REQUIRE(routes.parse(kCorridorRoutes, "corridor.route.gdf").ok());
    const BotRun r = run_route(map, "corridor", *routes.find("loop_lap"), 64 * 60, false);
    CHECK_FALSE(r.finished);
    CHECK(r.stats.laps >= 2);
    CHECK(r.stats.skipped_waypoints == 0);
}

TEST_CASE("bot: a looping route is joined at the nearest point in sight") {
    const std::vector<grim::u8> map = corridor_map();
    RouteSet routes;
    REQUIRE(routes
                .parse("route join { loop true\n point 2800 0 0\n point 2800 300 0\n point 200 300 0 64 run\n"
                       " point 300 -300 0 }\n"
                       "route hidden { loop true\n point 1850 -300 0\n point 2800 -300 0 }\n",
                       "join.route.gdf")
                .ok());
    auto w = gtest::make_world(map, GameWorldConfig(), "corridor");
    REQUIRE(w->add_player("a", kTeamNone, true) == 0);
    REQUIRE(w->add_player("b", kTeamNone, true) == 1);
    gtest::place(*w, 1, Vec3(1850, -60, 40));  // north of the block: route 'hidden' starts behind it
    w->player(1)->spawn_tick = 1;              // make the brain see a fresh spawn
    BotBrain a, b;
    REQUIRE(a.set_route(*routes.find("join")));
    REQUIRE(b.set_route(*routes.find("hidden")));
    w->set_player_cmd(0, a.think(*w, 0));
    w->set_player_cmd(1, b.think(*w, 1));
    CHECK(a.waypoint() == 2);  // (200, 300) is the nearest visible point
    CHECK_FALSE(a.joining());
    // (1850, -300) is behind the block but (2800, -300) is in sight past its end.
    CHECK(b.waypoint() == 1);
    w->run_tick();
    // Laps count when the bot is back at the point it joined.
    for (u32 t = 0; t < 64 * 45; ++t) {
        w->set_player_cmd(0, a.think(*w, 0));
        w->run_tick();
    }
    CHECK(a.stats().laps >= 1);
    CHECK(a.stats().skipped_waypoints == 0);
}

TEST_CASE("bot: wander and idle bots are deterministic and stay in the world") {
    const std::vector<grim::u8> map = corridor_map();
    u64 hashes[2] = {};
    for (u64& hash : hashes) {
        auto w = gtest::make_world(map, GameWorldConfig(), "corridor");
        BotBrain brains[4];
        for (u32 i = 0; i < 4; ++i) {
            REQUIRE(w->add_player("bot", kTeamNone, true) == static_cast<i32>(i));
            if (i == 3) {
                brains[i].set_idle();
            } else {
                brains[i].set_wander(1000 + i);
            }
        }
        for (u32 t = 0; t < 64 * 30; ++t) {
            for (u32 i = 0; i < 4; ++i) w->set_player_cmd(i, brains[i].think(*w, i));
            w->run_tick();
        }
        for (u32 i = 0; i < 3; ++i) {
            const Vec3 o = w->player(i)->pm.origin;
            CHECK(o.x > -256.0f);
            CHECK(o.x < 3072.0f);
            CHECK(o.y > -512.0f);
            CHECK(o.y < 512.0f);
            CHECK(o.z > 0.0f);
            CHECK(brains[i].stats().distance > 500.0f);
        }
        CHECK(brains[3].stats().distance < 1.0f);
        hash = w->state_hash();
    }
    CHECK(hashes[0] == hashes[1]);
}

// Regression: a route set in the middle of a match (bot_goto) skipped its first waypoint at once,
// because the progress windows started at tick 0 ("no progress for 10 s").
TEST_CASE("bot: a goto set late in a match runs to its point and stays") {
    auto w = gtest::make_world(corridor_map(), GameWorldConfig(), "corridor");
    REQUIRE(w->add_player("walker", kTeamNone, true) == 0);
    BotBrain brain;
    brain.set_idle();
    for (u32 t = 0; t < 64 * 12; ++t) {
        w->set_player_cmd(0, brain.think(*w, 0));
        w->run_tick();
    }
    const Vec3 target(600.0f, 100.0f, 0.0f);
    brain.set_goto(target, "goto test");
    CHECK(brain.behavior() == BotBehavior::Route);
    for (u32 t = 0; t < 64 * 6; ++t) {
        w->set_player_cmd(0, brain.think(*w, 0));
        w->run_tick();
    }
    CHECK(brain.finished());
    CHECK(brain.stats().skipped_waypoints == 0);
    CHECK(brain.stats().jumps == 0);  // runs, no bunny hops
    const Vec3 o = w->player(0)->pm.origin;
    CHECK(grim::length2d(o - target) < 48.0f);
}

TEST_CASE("bot: use holds +use standing still, the objective item in hand") {
    ItemTable items;
    REQUIRE(items
                .load_gdf("item dagger { display_name \"Dagger\" slot melee side both move_speed 250 }\n"
                          "item rift_seed { display_name \"Rift Seed\" slot objective side both move_speed 250 }\n",
                          "bot test items")
                .ok());
    GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    cfg.items = &items;
    auto w = gtest::make_world(corridor_map(), cfg, "corridor");
    REQUIRE(w->add_player("planter", kTeamNone, true) == 0);
    BotBrain brain;
    brain.set_goto(Vec3(900.0f, 0.0f, 0.0f), "goto test");
    brain.set_use(true);
    CHECK(brain.use());
    REQUIRE(w->player_action(0, PlayerAction::Give, static_cast<u16>(items.find_id("dagger") + 1)));
    // Standing still with use held, although a goto is set.
    UserCmd c = brain.think(*w, 0);
    CHECK(c.buttons == kButtonUse);
    CHECK(c.forward == 0);
    CHECK(c.side == 0);
    CHECK(c.item_select == 0);
    // The objective item, not in hand, is taken in hand first.
    REQUIRE(w->player_action(0, PlayerAction::Give, static_cast<u16>(items.find_id("rift_seed") + 1)));
    REQUIRE(w->player_action(0, PlayerAction::Give, static_cast<u16>(items.find_id("dagger") + 1)));
    c = brain.think(*w, 0);
    CHECK(c.buttons == 0);
    CHECK(c.item_select != 0);
    w->set_player_cmd(0, c);
    for (u32 t = 0; t < 32; ++t) {
        w->run_tick();
        w->set_player_cmd(0, brain.think(*w, 0));
    }
    const PlayerComponent* p = w->player(0);
    REQUIRE(p->held_index < p->inventory_count);
    CHECK(items.at(p->inventory[p->held_index]).slot == ItemSlot::Objective);
    CHECK(brain.think(*w, 0).buttons == kButtonUse);
    brain.set_use(false);
    CHECK(brain.think(*w, 0).forward != 0);  // back to the goto
}

TEST_CASE("bot: shipped route files parse") {
    for (const char* name : {"lab_movement", "ashford_gb", "ashford_keep"}) {
        std::vector<grim::u8> text;
        const std::string path = std::string(GRIM_SOURCE_DIR) + "/content/maps/" + name + ".route.gdf";
        REQUIRE(read_file(path, &text));
        RouteSet routes;
        const grim::Status st =
            routes.parse(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), path.c_str());
        CHECK_MESSAGE(st.ok(), (st ? "" : st.error().message));
        CHECK(routes.find("bhop") != nullptr);
    }
}

TEST_CASE("bot: shipped bhop routes complete laps on the compiled maps") {
    struct Case {
        const char* map;
        const char* route;
        u32 min_laps;
    };
    const Case cases[] = {{"lab_movement", "bhop", 1}, {"lab_movement", "run", 1},  {"ashford_gb", "bhop", 1},
                          {"ashford_gb", "rotate", 1}, {"ashford_keep", "bhop", 1}, {"ashford_keep", "rotate", 1}};
    for (const Case& c : cases) {
        std::vector<grim::u8> map;
        const std::string map_path = std::string(GRIM_SOURCE_DIR) + "/build/bsp/base/maps/" + c.map + ".gbsp";
        if (!read_file(map_path, &map)) {
            MESSAGE("skipping " << std::string(c.map) << ": " << map_path << " not built (run tools/build_content.py)");
            continue;
        }
        std::vector<grim::u8> text;
        REQUIRE(read_file(std::string(GRIM_SOURCE_DIR) + "/content/maps/" + c.map + ".route.gdf", &text));
        RouteSet routes;
        REQUIRE(routes.parse(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), c.map).ok());
        const Route* route = routes.find(c.route);
        REQUIRE(route);
        const BotRun r = run_route(map, c.map, *route, 64 * 60, false);
        const std::string label = std::string(c.map) + " " + c.route;
        CAPTURE(label);
        CHECK(r.stats.laps >= c.min_laps);
        CHECK(r.stats.skipped_waypoints == 0);
        MESSAGE(label << ": " << r.stats.waypoints_reached << " waypoints, " << r.stats.laps << " laps, "
                      << r.stats.jumps << " jumps, stuck " << r.stats.stuck_events << ", max speed "
                      << r.stats.max_speed);
    }
}

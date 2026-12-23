// The server host (sv_init, sv_map, sv_frame) over a VFS with two generated maps, and the route bots it runs.
#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/fs/fs.h"
#include "game/server/bot.h"
#include "game/server/sv_main.h"
#include "game/server/sv_spell.h"
#include "game/shared/route.h"
#include "game_test_util.h"
#include "test_support.h"

using namespace game;
using gtest::MapBuilder;

namespace {

// A corridor with a step across it and a block on its right.
std::vector<u8> corridor_map() {
    MapBuilder b;
    b.room(Vec3(-256, -512, 0), Vec3(3072, 512, 256));
    b.world_box(Vec3(1200, -512, 0), Vec3(1232, 512, 16));
    b.world_box(Vec3(1800, -512, 0), Vec3(1900, -100, 64));
    b.spawn(Vec3(0, 0, 40));
    return b.build("corridor");
}

const char* const kCorridorRoutes =
    "route out_and_back {\n item dagger\n point 300 0 0 64 run\n point 2800 0 0\n point 2800 300 0 64 run\n"
    " point 200 300 0\n}\n"
    "route lap {\n loop true\n point 300 0 0 64 run\n point 2800 0 0\n point 2800 300 0 64 run\n point 200 300 0\n}\n"
    "route join {\n loop true\n point 2800 0 0\n point 2800 300 0\n point 200 300 0 64 run\n point 300 -300 0\n}\n";

// A world with one bot on the corridor map.
struct BotRun {
    std::unique_ptr<GameWorld> w;
    BotBrain brain;
    explicit BotRun(const GameWorldConfig& cfg = GameWorldConfig()) : w(gtest::make_world(corridor_map(), cfg)) {
        REQUIRE(w->add_player("bot", kTeamNone, true) == 0);
    }
    explicit BotRun(const char* route) : BotRun() {
        RouteSet routes;
        REQUIRE(routes.parse(kCorridorRoutes, "corridor.route.gdf").ok());
        REQUIRE(brain.set_route(*routes.find(route)));
    }
    void run(u32 seconds) {
        for (u32 t = 0; t < 64 * seconds; ++t) {
            w->set_player_cmd(0, brain.think(*w, 0));
            w->run_tick();
        }
    }
    Vec3 at() const { return w->player(0)->pm.origin; }
};

}  // namespace

TEST_CASE("route bot: completes a route by bunny-hopping, laps a loop, joins one at the nearest point") {
    BotRun a("out_and_back");
    a.run(30);
    CHECK(a.brain.finished());
    const BotStats& s = a.brain.stats();
    CHECK(s.waypoints_reached == 4);
    CHECK(s.skipped_waypoints == 0);
    CHECK(s.jumps >= 5);
    CHECK(s.max_speed > 260.0f);  // air strafing gains speed beyond the dagger's 250
    CHECK(s.air_ticks > s.ground_ticks / 2);
    BotRun again("out_and_back");
    again.run(30);
    CHECK(again.w->state_hash() == a.w->state_hash());

    BotRun lap("lap");
    lap.run(60);
    CHECK_FALSE(lap.brain.finished());
    CHECK(lap.brain.stats().laps >= 2);
    CHECK(lap.brain.stats().skipped_waypoints == 0);

    BotRun join("join");
    join.brain.think(*join.w, 0);
    CHECK(join.brain.waypoint() == 2);  // (200, 300) is the nearest point in sight
    CHECK_FALSE(join.brain.joining());
    join.run(45);
    CHECK(join.brain.stats().laps >= 1);  // back at the point it joined
}

TEST_CASE("route bot: wanders, idles, and runs to a goto set late in a match") {
    BotRun b;
    b.brain.set_wander(1000);
    b.run(30);
    CHECK(b.brain.stats().distance > 500.0f);
    CHECK_FALSE(b.brain.finished());
    b.brain.set_idle();
    const Vec3 rest = b.at();
    b.run(12);
    CHECK(grim::length2d(b.at() - rest) < 64.0f);
    // Its first waypoint once counted as "no progress for 10 s" at once.
    const Vec3 target(600.0f, 100.0f, 0.0f);
    b.brain.set_goto(target, "goto test");
    CHECK(b.brain.behavior() == BotBehavior::Route);
    b.run(15);
    CHECK(b.brain.finished());
    CHECK(b.brain.stats().skipped_waypoints == 0);
    CHECK(b.brain.stats().jumps == 0);  // runs, no bunny hops
    CHECK(grim::length2d(b.at() - target) < 48.0f);
}

TEST_CASE("route bot: use holds +use standing still, the objective item in hand") {
    ItemTable items;
    REQUIRE(items
                .load_gdf("item dagger { slot melee side both move_speed 250 }\n"
                          "item rift_seed { slot objective side both move_speed 250 }\n",
                          "bot test items")
                .ok());
    GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    cfg.items = &items;
    BotRun b(cfg);
    auto give = [&](const char* item) {
        REQUIRE(b.w->player_action(0, PlayerAction::Give, static_cast<u16>(items.find_id(item) + 1)));
    };
    b.brain.set_goto(Vec3(900.0f, 0.0f, 0.0f), "goto test");
    b.brain.set_use(true);
    give("dagger");
    UserCmd c = b.brain.think(*b.w, 0);
    CHECK(c.buttons == kButtonUse);
    CHECK(c.forward == 0);
    CHECK(c.side == 0);
    CHECK(c.item_select == 0);
    // The objective item, not in hand, is taken in hand first.
    give("rift_seed");
    give("dagger");
    c = b.brain.think(*b.w, 0);
    CHECK(c.buttons == 0);
    CHECK(c.item_select != 0);
    b.run(1);
    CHECK(b.w->held_item(0)->slot == ItemSlot::Objective);
    CHECK(b.brain.think(*b.w, 0).buttons == kButtonUse);
    b.brain.set_use(false);
    CHECK(b.brain.think(*b.w, 0).forward != 0);  // back to the goto
}

TEST_CASE("route bot: the shipped route files parse") {
    for (const char* map : {"lab_movement", "ashford_gb", "ashford_mvp"}) {
        CAPTURE(std::string(map));
        const std::string path = std::string("content/maps/") + map + ".route.gdf";
        RouteSet routes;
        CHECK(routes.parse(grim_test::read_source_text(path.c_str()), path.c_str()).ok());
        CHECK(routes.find("bhop") != nullptr);
    }
}

namespace {

namespace fsys = std::filesystem;

// A server on a temporary game directory with the maps cyc_a (which has routes) and cyc_b.
struct ServerHost {
    fsys::path base = fsys::temp_directory_path() / "grim_server_test";
    std::string base_text = base.string();
    ServerHost() {
        fsys::remove_all(base);
        fsys::create_directories(base / "maps");
        for (const char* name : {"cyc_a", "cyc_b"}) {
            MapBuilder b;
            b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 256));
            b.world_box(Vec3(-100, -100, 0), Vec3(100, 100, 64));
            for (int i = 0; i < 8; ++i) b.spawn(Vec3(-800.0f + 200.0f * static_cast<f32>(i), -600, 40));
            const std::vector<u8> bytes = b.build(name);
            std::ofstream(base / "maps" / (std::string(name) + ".gbsp"), std::ios::binary)
                .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        std::ofstream(base / "maps" / "cyc_a.route.gdf") << "route loop { loop true\n point -600 -600 0\n point 600 "
                                                            "-600 0\n point 600 600 0\n point -600 600 0\n}\n";
        grim::FsConfig fc;
        fc.base_dir = base_text.c_str();
        REQUIRE(grim::fs_init(fc).ok());
        REQUIRE(sv_init(ServerConfig()));
        REQUIRE(sv_map("cyc_a").ok());
    }
    ~ServerHost() {
        sv_shutdown();
        sv_spells_shutdown();
        grim::fs_shutdown();
        fsys::remove_all(base);
    }
    ServerHost(const ServerHost&) = delete;
    ServerHost& operator=(const ServerHost&) = delete;
};

// Bots on the server that follow a route (all bots: `any`).
u32 count_bots(bool any) {
    u32 n = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const BotBrain* b = sv_bot(s);
        n += b && (any || b->behavior() == BotBehavior::Route) ? 1u : 0u;
    }
    return n;
}

}  // namespace

TEST_CASE("server: map changes keep the bots and their routes and leave no memory behind") {
    const ServerHost host;
    for (int i = 0; i < 6; ++i) {
        REQUIRE(sv_add_bot("bot" + std::to_string(i), i < 3 ? "loop" : "wander", kTeamNone) >= 0);
    }
    CHECK(count_bots(false) == 3);
    grim::usize heap[2] = {};
    for (int cycle = 0; cycle < 12; ++cycle) {
        CAPTURE(cycle);
        const int map = cycle % 2;  // cyc_b has no route: its route bots wander there
        REQUIRE(sv_map(map ? "cyc_a" : "cyc_b").ok());
        for (int t = 0; t < 64; ++t) sv_frame();
        CHECK(sv_world()->tick() == 64);
        CHECK(sv_world()->player_count() == 6);
        CHECK(count_bots(true) == 6);
        CHECK(count_bots(false) == (map ? 3u : 0u));
        if (cycle >= 4) CHECK(grim::mem_total_current() == heap[map]);
        heap[map] = grim::mem_total_current();
    }
}

TEST_CASE("server: jointeam replaces a bot in warmup, keeps 5v5, follows a friend and refuses a live switch") {
    const ServerHost host;
    GameWorld& w = *sv_world();
    GameRules rules = w.rules();
    rules.mode = static_cast<u32>(GameMode::Sunder);
    w.set_rules(rules);
    w.sunder().phase = MatchPhase::Warmup;
    REQUIRE(w.add_player("human", kTeamCovenant, false) == 0);
    grim::Cvar* fill = grim::cvar_find("mp_bots");
    fill->set("1");
    sv_bots_balance();
    CHECK(w.player_count() == 10);
    CHECK(sv_player_command(0, "jointeam wardens"));
    CHECK(w.player(0)->team == kTeamWardens);
    CHECK(w.player_count() == 10);
    u32 wardens = 0;
    for (u32 i = 0; i < kMaxPlayers; ++i) wardens += w.player(i) && w.player(i)->team == kTeamWardens ? 1u : 0u;
    CHECK(wardens == 5);
    // `auto` keeps the side the server chose, and follows a friend once there is one.
    CHECK(sv_player_command(0, "jointeam auto"));
    CHECK(w.player(0)->team == kTeamWardens);
    sv_bots_make_room(kTeamCovenant);
    const i32 mate = w.add_player("friend", kTeamCovenant, false);
    REQUIRE(mate >= 0);
    CHECK(sv_player_command(static_cast<u32>(mate), "jointeam auto"));
    CHECK(w.player(static_cast<u32>(mate))->team == kTeamWardens);
    CHECK(w.player_count() == 10);
    w.sunder().phase = MatchPhase::Live;
    w.player(0)->alive = true;
    CHECK_FALSE(sv_player_command(0, "jointeam covenant"));
    CHECK(w.player(0)->team == kTeamWardens);
    fill->reset();
}

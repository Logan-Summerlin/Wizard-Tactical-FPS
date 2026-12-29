// The server host (sv_init, sv_map, sv_frame) over a VFS with two generated maps, and the route bots it runs.
#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/fs/fs.h"
#include "game/server/bot.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_main.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_net.h"
#include "game/server/sv_spell.h"
#include "game/shared/route.h"
#include "game_test_util.h"
#include "test_support.h"
#include "unit/core/core_test_util.h"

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
    // `defs`: whether the shipped definition files are there from the start.
    explicit ServerHost(bool defs = false) {
        fsys::remove_all(base);
        fsys::create_directories(base / "maps");
        if (defs) fsys::copy(grim_test::source_path("content/defs"), base / "defs", fsys::copy_options::recursive);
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
    // Replaces the first `from` in defs/<file>.
    void edit(const char* file, const std::string& from, const std::string& to) const {
        const fsys::path path = base / "defs" / file;
        std::stringstream text;
        text << std::ifstream(path, std::ios::binary).rdbuf();
        std::string s = text.str();
        REQUIRE_MESSAGE(s.find(from) != std::string::npos, from);
        s.replace(s.find(from), from.size(), to);
        std::ofstream(path, std::ios::binary) << s;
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

namespace {

// Sets cvars for one test.
struct CvarsOf {
    std::vector<grim::Cvar*> set;
    CvarsOf(std::initializer_list<std::pair<const char*, const char*>> values) {
        for (const auto& [name, value] : values) {
            grim::Cvar* c = grim::cvar_find(name);
            REQUIRE_MESSAGE(c, name);
            c->set(value);
            set.push_back(c);
        }
    }
    ~CvarsOf() {
        for (grim::Cvar* c : set) c->reset();
    }
    CvarsOf(const CvarsOf&) = delete;
    CvarsOf& operator=(const CvarsOf&) = delete;
};

}  // namespace

TEST_CASE("server: the shipped definitions load without a warning, and a typing mistake in any of them warns") {
    const CvarsOf sunder{{"mp_mode", "sunder"}};
    {
        const grim_test::LogCapture log;
        const ServerHost host(true);
        // The generated test map has no definitions of its own to complain about.
        for (const char* what : {"unknown key", "needs", "outside", "no item", "unknown item"}) {
            CAPTURE(what);
            CHECK_FALSE(log.contains(what));
        }
        CHECK(sv_world()->rules().sunder.round_time == 115.0f);
        CHECK(sv_buy_menu().count == 4);
    }
    const ServerHost host(true);
    struct Typo {
        const char *file, *from, *to, *warning;
    };
    for (const Typo& t : {Typo{"modes.gdf", "round_time   ", "round_tme    ", "mode sunder: unknown key 'round_tme'"},
                          Typo{"modes.gdf", "area 0.5", "aera 0.5", "friendly_fire: unknown key 'aera'"},
                          Typo{"modes.gdf", "[ hex_wand ", "[ hex_wnd ", "buy menu secondary: no item 'hex_wnd'"},
                          Typo{"modes.gdf", "plant_time              3.2", "plant_time              3,2",
                               "'plant_time' needs a number"},
                          Typo{"modes.gdf", "seal_time               10", "seal_time               1000",
                               "'seal_time' 1000 is outside"},
                          Typo{"economy.gdf", "win_seal ", "win_sael ", "economy sunder: unknown key 'win_sael'"},
                          Typo{"economy.gdf", "[ 1400 ", "[ ", "'loss_bonus' needs 5 value(s), not 4"},
                          Typo{"bots.gdf", "reaction     0.55", "reacton      0.55", "skill: unknown key 'reacton'"},
                          Typo{"archetypes.gdf", "limit_per_team", "limit_per_taem", "archetype_rules: unknown key"},
                          Typo{"items.gdf", "health          60", "helth           60", "unknown key 'helth'"}}) {
        CAPTURE(t.to);
        host.edit(t.file, t.from, t.to);
        const grim_test::LogCapture log;
        REQUIRE(sv_map("cyc_a").ok());
        CHECK(log.contains(t.warning));
    }
}

TEST_CASE("server: a rule comes from the files, a cvar that is set overrides it, also with its default value") {
    const CvarsOf sunder{{"mp_mode", "sunder"}};
    const ServerHost host(true);
    host.edit("modes.gdf", "round_time              115", "round_time              60");
    REQUIRE(sv_map("cyc_a").ok());
    CHECK(sv_world()->rules().sunder.round_time == 60.0f);
    {
        const CvarsOf set{{"mp_roundtime", "115"}};  // the cvar's default: still somebody's choice
        sv_frame();
        CHECK(sv_world()->rules().sunder.round_time == 115.0f);
    }
    sv_frame();  // reset: the file again
    CHECK(sv_world()->rules().sunder.round_time == 60.0f);
}

TEST_CASE("server: map and map_restart read the definitions again, new items included") {
    const CvarsOf sunder{{"mp_mode", "sunder"}};
    const ServerHost host(true);
    const u32 items = sv_items().count();
    const u32 version = sv_definitions_version();
    std::ofstream(host.base / "defs" / "items.gdf", std::ios::app)
        << "\nitem test_blade {\n display_name \"Test Blade\"\n slot melee\n move_speed 200\n"
           " primary_cast {\n delivery melee\n damage 7\n }\n}\n";
    host.edit("economy.gdf", "start_gold              800", "start_gold              999");
    host.edit("bots.gdf", "reaction     0.55", "reaction     0.75");
    CHECK_FALSE(sv_reload_definitions().ok());  // another list of items needs a new world
    CHECK(sv_items().count() == items);
    CHECK(sv_world()->rules().sunder.start_money == 800);
    CHECK(sv_definitions_version() == version);

    REQUIRE(sv_map("cyc_b").ok());
    CHECK(sv_items().count() == items + 1);
    const i32 blade = sv_items().find_id("test_blade");
    REQUIRE(blade >= 0);
    CHECK(sv_spell_world(*sv_world())->spells.item(static_cast<u32>(blade))->cast[0].damage == 7.0f);
    CHECK(sv_world()->rules().sunder.start_money == 999);
    CHECK(sv_definitions_version() != version);

    REQUIRE(sv_add_bot("bot", "wander", kTeamCovenant) >= 0);
    host.edit("items.gdf", "item test_blade", "item other_blade");
    REQUIRE(sv_restart().ok());
    CHECK(sv_items().find_id("test_blade") < 0);
    CHECK(sv_items().find_id("other_blade") >= 0);
    CHECK(sv_world()->player_count() == 1);
    for (int t = 0; t < 64; ++t) sv_frame();
}

TEST_CASE("server: reload_defs changes the running game, and nothing at all when one file is broken") {
    const CvarsOf sunder{{"mp_mode", "sunder"}};
    const ServerHost host(true);
    REQUIRE(sv_add_bot("bot", "wander", kTeamCovenant) >= 0);
    const auto damage = [] {
        return sv_spell_world(*sv_world())->spells.item(static_cast<u32>(sv_items().find_id("dagger")))->cast[0].damage;
    };
    const auto menu = [] { return std::string(sv_world()->config_strings().get(kCsBuyMenu + 1)); };
    const std::string menu_before = menu();
    CHECK(damage() == 12.5f);
    host.edit("items.gdf", "damage          12.5", "damage          13.5");
    host.edit("items.gdf", "health          60", "health          70");
    host.edit("modes.gdf", "round_time              115", "round_time              90");
    host.edit("modes.gdf", "[ hex_wand ", "[ ");
    host.edit("economy.gdf", "win_seal                3500", "win_seal                3600");
    host.edit("archetypes.gdf", "heal_on_kill        15", "heal_on_kill        20");

    // Broken: the last file read, so everything before it was fine.
    host.edit("economy.gdf", "economy sunder {", "economy sunder { {");
    CHECK_FALSE(sv_reload_definitions().ok());
    CHECK(damage() == 12.5f);
    CHECK(sv_world()->rules().sunder.round_time == 115.0f);
    CHECK(menu() == menu_before);
    CHECK(sv_archetypes().at(static_cast<u32>(sv_archetypes().find_id("warlock"))).passive.heal_on_kill == 15.0f);

    host.edit("economy.gdf", "economy sunder { {", "economy sunder {");
    REQUIRE(sv_reload_definitions().ok());
    CHECK(damage() == 13.5f);
    CHECK(sv_minion_defs().at(0).health == 70.0f);
    CHECK(sv_world()->rules().sunder.round_time == 90.0f);
    CHECK(sv_world()->rules().sunder.win_seal == 3600);
    CHECK(sv_archetypes().at(static_cast<u32>(sv_archetypes().find_id("warlock"))).passive.heal_on_kill == 20.0f);
    CHECK(menu() != menu_before);
    CHECK(sv_world()->player_count() == 1);
    for (int t = 0; t < 64; ++t) sv_frame();
}

TEST_CASE("server: server.cfg sets cvars that exist, and the movement to the game's defaults") {
    const ServerHost host;
    const NetServer net;  // links the network cvars
    std::istringstream cfg(grim_test::read_source_text("content/cfg/server.cfg"));
    u32 checked = 0, movement = 0;
    for (std::string line; std::getline(cfg, line);) {
        const std::string name = line.substr(0, line.find_first_of(" \t\r"));
        if (!name.starts_with("sv_") && !name.starts_with("mp_")) continue;
        CAPTURE(name);
        grim::Cvar* const cvar = grim::cvar_find(name);
        REQUIRE(cvar != nullptr);
        ++checked;
        const MoveVarInfo* const infos = move_var_infos();
        if (std::none_of(infos, infos + kMoveVarCount, [&](const MoveVarInfo& v) { return name == v.cvar; })) continue;
        const usize open = line.find('"'), close = line.find('"', open + 1);
        REQUIRE(close != std::string::npos);
        cvar->set(line.substr(open + 1, close - open - 1));
        CHECK(cvar->is_default());
        cvar->reset();
        ++movement;
    }
    CHECK(checked > 10);
    CHECK(movement > 10);
}

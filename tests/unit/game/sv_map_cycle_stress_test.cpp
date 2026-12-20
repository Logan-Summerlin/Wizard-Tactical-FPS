// Repeated level transitions through the real server host (QA principles
// section 5, stress: "repeated level transitions"; section 6 entity system):
// sv_init / sv_map / sv_frame over a VFS holding two generated maps, one of
// them with a bot route file.
//
//   * regression: a route bot keeps its requested route across a map that
//     does not have it (it wanders there) and takes the route again where it
//     exists (sv_map used to pass on the *effective* behaviour, so one visit
//     to a map without the route turned every route bot into a wanderer for
//     good);
//   * 30 map changes with 6 bots: every map loads, every bot is back and
//     thinking, the world runs, and the engine's tracked heap is identical on
//     every revisit of the same map (no allocation survives a map change).
#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/fs/fs.h"
#include "game/server/sv_main.h"
#include "game/server/sv_spell.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

namespace fsys = std::filesystem;

void write_file(const fsys::path& p, const std::vector<grim::u8>& bytes) {
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::vector<grim::u8> cycle_map(const char* name, u64 checksum) {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 256));
    b.world_box(Vec3(-100, -100, 0), Vec3(100, 100, 64));  // a block in the middle
    for (int i = 0; i < 8; ++i) {
        const int x = -800 + 200 * i;
        b.entity(MapBuilder::kv("classname", "info_player_start") +
                 MapBuilder::kv("origin", std::to_string(x) + " -600 40"));
    }
    return b.build(name, checksum);
}

// A square lap around the block (feet positions, z = 0).
const char* const kRoutes =
    "route loop {\n"
    "    description \"square lap\"\n"
    "    loop true\n"
    "    point -600 -600 0\n"
    "    point 600 -600 0\n"
    "    point 600 600 0\n"
    "    point -600 600 0\n"
    "}\n";

}  // namespace

TEST_CASE("server map cycle stress: route bots keep their routes, map changes leave nothing behind (regression)") {
    const fsys::path base = fsys::temp_directory_path() / "grim_g2_sv_map_cycle";
    std::error_code ec;
    fsys::remove_all(base, ec);
    fsys::create_directories(base / "maps");
    write_file(base / "maps" / "cyc_a.gbsp", cycle_map("cyc_a", 0xA1));
    write_file(base / "maps" / "cyc_b.gbsp", cycle_map("cyc_b", 0xB2));
    {
        std::ofstream f(base / "maps" / "cyc_a.route.gdf");
        f << kRoutes;  // only map a has routes
    }
    if (grim::fs_initialized()) grim::fs_shutdown();  // (grim_tests runs every module in one process)
    grim::FsConfig fc;
    const std::string base_str = base.string();
    fc.base_dir = base_str.c_str();
    REQUIRE(grim::fs_init(fc).ok());
    const bool spells_were_registered = sv_spells_registered();
    ServerConfig sc;
    REQUIRE(sv_init(sc));

    REQUIRE(sv_map("cyc_a").ok());
    i32 route_slots[3];
    for (int i = 0; i < 3; ++i) {
        route_slots[i] = sv_add_bot("route" + std::to_string(i), "loop", kTeamNone);
        REQUIRE(route_slots[i] >= 0);
    }
    for (int i = 0; i < 3; ++i) REQUIRE(sv_add_bot("wander" + std::to_string(i), "wander", kTeamNone) >= 0);
    for (i32 s : route_slots) {
        REQUIRE(sv_bot(static_cast<u32>(s)));
        CHECK(sv_bot(static_cast<u32>(s))->behavior() == BotBehavior::Route);
    }

    // Map b has no route: the route bots wander there...
    REQUIRE(sv_map("cyc_b").ok());
    u32 route_bots = 0, bots = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        if (BotBrain* b = sv_bot(s)) {
            ++bots;
            route_bots += b->behavior() == BotBehavior::Route ? 1u : 0u;
        }
    }
    CHECK(bots == 6);
    CHECK(route_bots == 0);
    // ...and take their route again back on map a (the regression).
    REQUIRE(sv_map("cyc_a").ok());
    route_bots = 0;
    bots = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        if (BotBrain* b = sv_bot(s)) {
            ++bots;
            route_bots += b->behavior() == BotBehavior::Route ? 1u : 0u;
        }
    }
    CHECK(bots == 6);
    CHECK(route_bots == 3);

    // 30 more map changes, 64 ticks each; tracked heap per map on every revisit.
    grim::usize heap_a = 0, heap_b = 0;
    u32 heap_changes = 0, failures = 0;
    for (int cycle = 0; cycle < 30; ++cycle) {
        const bool a = cycle % 2 == 1;
        const char* name = a ? "cyc_a" : "cyc_b";
        CAPTURE(cycle);
        REQUIRE(sv_map(name).ok());
        for (int t = 0; t < 64; ++t) sv_frame();
        GameWorld* w = sv_world();
        REQUIRE(w);
        failures += w->player_count() == 6 ? 0u : 1u;
        failures += w->tick() == 64 ? 0u : 1u;
        u32 n = 0, r = 0;
        for (u32 s = 0; s < kMaxPlayers; ++s) {
            if (BotBrain* b = sv_bot(s)) {
                ++n;
                r += b->behavior() == BotBehavior::Route ? 1u : 0u;
            }
        }
        failures += n == 6 ? 0u : 1u;
        failures += r == (a ? 3u : 0u) ? 0u : 1u;
        const grim::usize heap = grim::mem_total_current();
        grim::usize& ref = a ? heap_a : heap_b;
        if (cycle >= 2) heap_changes += heap == ref ? 0u : 1u;  // first visits set the reference
        ref = heap;
    }
    CHECK(failures == 0);
    CHECK(heap_changes == 0);
    MESSAGE("tracked heap after 30 map changes: " << heap_a << " B on cyc_a, " << heap_b << " B on cyc_b");

    SUBCASE("jointeam replaces a bot in warmup, keeps 5v5 and refuses a live switch") {
        REQUIRE(sv_map("cyc_a").ok());
        auto* world = sv_world();
        for (u32 i = 0; i < kMaxPlayers; ++i)
            if (world->player(i)) sv_remove_player(i);
        auto rules = world->rules();
        rules.mode = static_cast<u32>(GameMode::Sunder);
        world->set_rules(rules);
        world->sunder().phase = MatchPhase::Warmup;
        const i32 slot = world->add_player("friend", kTeamCovenant, false);
        REQUIRE(slot >= 0);
        auto* fill = grim::cvar_find("mp_bots");
        fill->set("1");
        sv_bots_balance();
        CHECK(world->player_count() == 10);
        const auto human = static_cast<u32>(slot);
        CHECK(sv_player_command(human, "jointeam wardens"));
        CHECK(world->player(human)->team == kTeamWardens);
        CHECK(world->player_count() == 10);
        int defenders = 0;
        for (u32 i = 0; i < kMaxPlayers; ++i)
            if (world->player(i) && world->player(i)->team == kTeamWardens) ++defenders;
        CHECK(defenders == 5);
        // Regression: `auto` with no other human moved the player to the Covenant, whatever side the
        // server (mp_humanteam) had chosen. It keeps the side, and follows a friend once there is one.
        CHECK(sv_player_command(human, "jointeam auto"));
        CHECK(world->player(human)->team == kTeamWardens);
        sv_bots_make_room(kTeamCovenant);
        const i32 friend_slot = world->add_player("friend2", kTeamCovenant, false);
        REQUIRE(friend_slot >= 0);
        CHECK(sv_player_command(static_cast<u32>(friend_slot), "jointeam auto"));
        CHECK(world->player(static_cast<u32>(friend_slot))->team == kTeamWardens);
        CHECK(world->player_count() == 10);
        world->sunder().phase = MatchPhase::Live;
        world->player(human)->alive = true;
        CHECK_FALSE(sv_player_command(human, "jointeam covenant"));
        CHECK(world->player(human)->team == kTeamWardens);
        fill->reset();
    }

    sv_shutdown();
    if (!spells_were_registered) sv_spells_shutdown();
    grim::fs_shutdown();
    fsys::remove_all(base, ec);
}

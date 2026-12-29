// Sunder bots on a real server host: the console orders bot_goto and bot_use.
#include <doctest.h>

#include "bot_test_util.h"
#include "engine/core/cmd.h"
#include "game/server/bot.h"
#include "unit/game/server_host.h"

using namespace btest;
using gtest::CvarsOf;
using gtest::ServerHost;

TEST_CASE("sunder bot: runs where bot_goto sends it, stays, and plays on after bot_goto stop") {
    const CvarsOf cvars{{"mp_mode", "sunder"}, {"sv_cheats", "1"}, {"mp_warmup_time", "600"}};
    const ServerHost host(false, with_navmesh(bots_map().build()));
    const i32 slot = sv_add_bot("runner", "sunder", kTeamCovenant);
    REQUIRE(slot >= 0);
    REQUIRE(sv_bot_director()->has_bot(static_cast<u32>(slot)));
    const Vec3 target(-1500.0f, 500.0f, 0.0f);  // in the spawn room, off every route
    const auto distance = [&] {
        return grim::length2d(sv_world()->player(static_cast<u32>(slot))->pm.origin - target);
    };
    const auto run = [](u32 seconds) {
        for (u32 i = 0; i < 64 * seconds; ++i) sv_frame();
    };
    run(1);
    grim::cbuf_add_text("bot_goto runner -1500 500 0\n");
    grim::cbuf_execute();
    run(10);
    CHECK(distance() < 48.0f);
    CHECK(sv_bot(static_cast<u32>(slot))->finished());
    grim::cbuf_add_text("bot_use runner 1\n");
    grim::cbuf_execute();
    run(1);
    CHECK((sv_world()->player(static_cast<u32>(slot))->last_cmd.buttons & kButtonUse) != 0);
    grim::cbuf_add_text("bot_goto runner stop\n");
    grim::cbuf_execute();
    // Bots stand around in the warmup: let the match start.
    sv_world()->sunder().phase_end_tick = sv_world()->tick() + 1;
    f32 farthest = 0.0f;
    for (u32 i = 0; i < 45; ++i) {
        run(1);
        farthest = grim::max(farthest, distance());
    }
    CHECK(farthest > 1000.0f);
}

// What resets when is listed in docs/architecture.md. Whatever a match, a round or a map leaves behind shows up here as
// a different world.
TEST_CASE("server: the same match runs the same after another map, a restart and another match") {
    const CvarsOf cvars{{"mp_mode", "sunder"},           {"mp_bots", "1"},       {"mp_archetypes", "1"},
                        {"mp_match_countdown", "0"},     {"mp_freezetime", "2"}, {"mp_roundtime", "25"},
                        {"mp_round_restart_delay", "2"}, {"sv_seed", "77"}};
    const ServerHost host(true, with_navmesh(bots_map().build()));
    struct Played {
        std::vector<u64> hashes;  // of the world, once per second
        u32 rounds = 0;
    };
    const auto play = [](u32 seconds) {
        Played p;
        for (u32 s = 0; s < seconds; ++s) {
            for (u32 i = 0; i < 64; ++i) sv_frame();
            p.hashes.push_back(sv_world()->state_hash());
        }
        p.rounds = sv_world()->sunder().round_number;
        return p;
    };
    REQUIRE(sv_map("cyc_a").ok());  // with the bots of the first load in their slots
    const Played first = play(60);
    CHECK(first.rounds >= 2);
    const auto same_as_first = [&] {
        const Played again = play(60);
        for (usize s = 0; s < first.hashes.size(); ++s) {
            CAPTURE(s);
            REQUIRE(again.hashes[s] == first.hashes[s]);
        }
    };
    SUBCASE("map_restart") {
        grim::cbuf_add_text("map_restart\n");
        grim::cbuf_execute();
        same_as_first();
    }
    SUBCASE("the same map again") {
        REQUIRE(sv_map("cyc_a").ok());
        same_as_first();
    }
    SUBCASE("another map in between") {
        REQUIRE(sv_map("cyc_b").ok());
        play(10);
        REQUIRE(sv_map("cyc_a").ok());
        same_as_first();
    }
}

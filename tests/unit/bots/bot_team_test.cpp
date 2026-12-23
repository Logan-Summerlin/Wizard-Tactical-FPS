// Team-level bot decisions (game/server/bot_director.h, bots.md 4): the
// economy a team plays from its gold, losses and the score, and the round
// plans (site choice varies between rounds but repeats for the same seed).
#include <doctest.h>

#include <cmath>

#include "bot_test_util.h"

using namespace game;
using btest::BotSim;

namespace {

void set_gold(GameWorld& w, u8 team, u32 gold) {
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        PlayerComponent* p = w.player(s);
        if (p && p->team == team) p->gold = gold;
    }
}

}  // namespace

TEST_CASE("bot team: the economy follows the round, the gold and the losses (bots.md 4)") {
    BotSim sim;
    for (int i = 0; i < 2; ++i) sim.add("c", kTeamCovenant);
    for (int i = 0; i < 2; ++i) sim.add("w", kTeamWardens);
    GameWorld& w = *sim.w;
    SunderState& s = sim.s();

    // The first round of each half is a pistol round, whatever the gold.
    s.round_number = 1;
    set_gold(w, kTeamCovenant, 16000);
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Pistol);
    s.round_number = static_cast<u16>(w.rules().sunder.max_rounds / 2 + 1);
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Pistol);

    s.round_number = 2;
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Full);
    set_gold(w, kTeamCovenant, 3700);
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Full);
    set_gold(w, kTeamCovenant, 3699);
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Eco);

    // Enough for a force buy: only after three losses in a row, or facing match point.
    set_gold(w, kTeamCovenant, 2500);
    s.loss_level[kTeamCovenant] = 2;
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Eco);
    s.loss_level[kTeamCovenant] = 3;
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Force);
    s.loss_level[kTeamCovenant] = 0;
    s.score[kTeamWardens] = static_cast<u8>(w.rules().sunder.max_rounds / 2);  // one round from winning
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Force);
    set_gold(w, kTeamCovenant, 1999);
    CHECK(bot_team_economy(w, kTeamCovenant) == BotEconomy::Eco);
}

TEST_CASE("bot team: round plans pick both sites over a match and repeat for the same seed") {
    const auto plans = [](u64 seed) {
        game::SunderRules r = btest::short_rules();
        r.max_rounds = 12;
        BotSim sim(r, true, seed);
        for (int i = 0; i < 3; ++i) sim.add("c", kTeamCovenant);
        for (int i = 0; i < 3; ++i) sim.add("w", kTeamWardens);
        std::string sites;
        for (u32 round = 0; round < 8; ++round) {
            REQUIRE(sim.until(MatchPhase::Live, 64 * 120));
            const TeamPlan& p = sim.director.plan(kTeamCovenant);
            CHECK(p.round == sim.s().round_number);
            sites += p.play.site;
            // The Wardens split over both sites with a rotator ('M').
            u32 a = 0;
            u32 b = 0;
            u32 m = 0;
            for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
                const PlayerComponent* pl = sim.w->player(slot);
                if (!pl || pl->team != kTeamWardens) continue;
                const char site = sim.director.plan(kTeamWardens).hold_site[slot];
                a += site == 'A' ? 1u : 0u;
                b += site == 'B' ? 1u : 0u;
                m += site == 'M' ? 1u : 0u;
            }
            CHECK(a == 1);
            CHECK(b == 1);
            CHECK(m == 1);
            if (sim.s().phase == MatchPhase::MatchEnd) break;
            REQUIRE(sim.until(MatchPhase::RoundEnd, 64 * 120));
        }
        return sites;
    };
    const std::string first = plans(11);
    CAPTURE(first);
    CHECK(first.find('A') != std::string::npos);
    CHECK(first.find('B') != std::string::npos);
    CHECK(plans(11) == first);
}

TEST_CASE("bot team: a human Warden counts as a holder of the site nearest to them (MVP_PLAN 5.4)") {
    BotSim sim;
    sim.add("c", kTeamCovenant);
    const i32 human = sim.w->add_player("human", kTeamWardens, false);
    REQUIRE(human >= 0);
    const u32 b1 = static_cast<u32>(sim.add("w1", kTeamWardens));
    const u32 b2 = static_cast<u32>(sim.add("w2", kTeamWardens));
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 10));
    stest::place(*sim.w, static_cast<u32>(human), btest::kNexusA + Vec3(0, 0, 40));
    sim.step();
    const TeamPlan& p = sim.director.plan(kTeamWardens);
    REQUIRE(p.round == sim.s().round_number);
    // The human holds A: the two bots take B and the rotator's place.
    const char s1 = p.hold_site[b1];
    const char s2 = p.hold_site[b2];
    CHECK(((s1 == 'B' && s2 == 'M') || (s1 == 'M' && s2 == 'B')));
}

TEST_CASE("bot team: two human Wardens cover both sites") {
    BotSim sim;
    sim.add("c", kTeamCovenant);
    const auto a = sim.w->add_player("friend1", kTeamWardens, false);
    const auto b = sim.w->add_player("friend2", kTeamWardens, false);
    const auto bot = static_cast<u32>(sim.add("rotator", kTeamWardens));
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 10));
    stest::place(*sim.w, static_cast<u32>(a), btest::kNexusA + Vec3(0, 0, 40));
    stest::place(*sim.w, static_cast<u32>(b), btest::kNexusB + Vec3(0, 0, 40));
    sim.step();
    CHECK(sim.director.plan(kTeamWardens).hold_site[bot] == 'M');
}

TEST_CASE("bot team: enemies between the sites make the Wardens rotate to the nearer one only") {
    // Regression: an enemy within the rotate radius of both sites counted for both, and the
    // rotation flipped between them at every update.
    BotSim sim;
    const i32 c1 = sim.w->add_player("c1", kTeamCovenant, false);
    const i32 c2 = sim.w->add_player("c2", kTeamCovenant, false);
    REQUIRE(c1 >= 0);
    REQUIRE(c2 >= 0);
    sim.add("w1", kTeamWardens);
    sim.add("w2", kTeamWardens);
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    // Both closer to A (y +500) than to B (y -500), within 1,000 u of each.
    stest::place(*sim.w, static_cast<u32>(c1), Vec3(800.0f, 120.0f, 40.0f));
    stest::place(*sim.w, static_cast<u32>(c2), Vec3(760.0f, 60.0f, 40.0f));
    bool to_b = false;
    for (u32 t = 0; t < 32; ++t) {
        sim.step();
        to_b = to_b || sim.director.plan(kTeamWardens).rotate_to == 'B';
    }
    CHECK(sim.director.plan(kTeamWardens).rotate_to == 'A');
    CHECK_FALSE(to_b);
}

TEST_CASE("bot team: the Covenant executes no earlier than it can have staged behind a timed gate") {
    const std::vector<u8> map = btest::gated_map();
    for (const u64 seed : {1u, 2u, 3u, 4u}) {
        BotSim sim(btest::short_rules(), true, seed, false, &map);
        sim.add("c", kTeamCovenant);
        sim.add("w", kTeamWardens);
        REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
        const TeamPlan& p = sim.director.plan(kTeamCovenant);
        const BotSite* site = sim.director.annotations().site(p.play.site);
        REQUIRE(site);
        CAPTURE(seed);
        CHECK(p.execute_tick >= sim.w->tick() + seconds_to_ticks(site->route[0].stage_seconds + 4.0f) - 2u);
    }
}

TEST_CASE("bot team: the wait before the execute follows the map, not the round clock (compact maps)") {
    // Regression: a late execute was a share of the round time (26-37 s of 100 s), so on a map whose
    // sites are 13 s away the Covenant stood staged for half a minute.
    const std::vector<u8> map = btest::lanes_map();
    game::SunderRules rules = btest::short_rules();
    rules.round_time = 300.0f;
    u32 late = 0;
    for (u64 seed = 1; seed <= 24; ++seed) {
        BotSim sim(rules, true, seed, false, &map);
        for (int i = 0; i < 5; ++i) sim.add("c", kTeamCovenant);
        REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
        const TeamPlan& p = sim.director.plan(kTeamCovenant);
        if (p.play.tempo == game::BotTempo::Rush) continue;
        f32 staged = 0.0f;
        for (const game::BotApproach& a : p.play.approach) {
            staged = std::fmax(staged, sim.director.annotations().site(a.site)->route[a.route].stage_seconds);
        }
        CAPTURE(seed);
        CHECK(p.execute_tick <= sim.w->tick() + seconds_to_ticks(staged + 21.0f) + 2u);
        late += p.play.tempo == game::BotTempo::Late ? 1u : 0u;
    }
    CHECK(late > 0);
}

TEST_CASE("bot team: the Wardens' rotation scales with the map's rotation time (bots.md 4)") {
    // The MVP map (about 12.5 s between the sites) keeps the old rule: two enemies known.
    CHECK(game::bot_rotation_scale(10.0f) == doctest::Approx(1.0f));
    CHECK(game::bot_rotation_scale(12.5f) == doctest::Approx(1.0f));
    CHECK(game::bot_rotation_scale(17.5f) == doctest::Approx(1.4f));
    CHECK(game::bot_rotation_scale(40.0f) == doctest::Approx(1.8f));
    CHECK(game::bot_rotation_need(1.0f, true) == 2);
    CHECK(game::bot_rotation_need(1.0f, false) == 2);
    // On a large map one enemy seen is enough; heard only, still two.
    CHECK(game::bot_rotation_need(1.4f, true) == 1);
    CHECK(game::bot_rotation_need(1.4f, false) == 2);
}

TEST_CASE("bot team: the Wardens stack a third holder on a site the Covenant keeps winning on (bots.md 4)") {
    CHECK(game::bot_stack_site(0, 0) == 0);
    CHECK(game::bot_stack_site(2, 0) == 0);
    CHECK(game::bot_stack_site(3, 0) == 'A');
    CHECK(game::bot_stack_site(4, 7) == 'B');
    CHECK(game::bot_stack_site(5, 7) == 0);
}

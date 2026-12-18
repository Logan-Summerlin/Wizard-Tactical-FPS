// The Covenant's routes and plays (game/server/bot_routes.h, bot_plays.h;
// bots.md 2 and 4): the lanes of a map become routes, a round's play is drawn
// from many (playtest of 2026-12-17: the attackers always walked one of two
// paths as five), and the bots of a play really walk in two groups.
#include <doctest.h>

#include <set>

#include "bot_test_util.h"
#include "game/server/bot_plays.h"

using namespace game;
using btest::BotSim;

namespace {

std::string describe(const BotPlay& play) {
    char text[96];
    bot_describe_play(play, text, sizeof(text));
    return text;
}

// What `draws` plays of a team of `bots` look like: the different plays, how often each formation.
struct Drawn {
    std::set<std::string> plays;
    u32 formation[static_cast<u32>(BotFormation::Count)] = {};
    u32 tempo[static_cast<u32>(BotTempo::Count)] = {};
};

Drawn draw(const BotAnnotations& ann, BotEconomy economy, u32 bots, u32 draws, u64 seed = 2026) {
    Drawn d;
    grim::Rng rng(seed, 17);
    BotPlay last;
    for (u32 i = 0; i < draws; ++i) {
        const BotPlay play = bot_choose_play(ann, economy, bots, i > 0 ? &last : nullptr, &rng);
        if (i > 0) CHECK_FALSE(play == last);  // never the same play twice in a row
        const BotSite* target = ann.site(play.site);
        REQUIRE(target);
        CHECK(play.approach[0].site == play.site);
        CHECK(play.approach[0].route < target->route_count);
        if (play.formation == BotFormation::Stack) CHECK(play.approach[1] == play.approach[0]);
        if (play.formation == BotFormation::Split) {
            // Another route to the same site.
            CHECK(play.approach[1].site == play.site);
            CHECK(play.approach[1].route != play.approach[0].route);
            CHECK(play.approach[1].route < target->route_count);
        }
        if (play.formation == BotFormation::Lurk || play.formation == BotFormation::Fake) {
            // The second group waits at the other site; nobody waits for it in a rush.
            CHECK(play.approach[1].site != play.site);
            CHECK(play.tempo != BotTempo::Rush);
            CHECK(play.approach[1].route < ann.site(play.approach[1].site)->route_count);
        }
        CHECK(bot_second_group_size(play.formation, bots) + (play.formation == BotFormation::Stack ? 1u : 0u) > 0);
        d.plays.insert(describe(play));
        ++d.formation[static_cast<u32>(play.formation)];
        ++d.tempo[static_cast<u32>(play.tempo)];
        last = play;
    }
    return d;
}

u32 count(const Drawn& d, BotFormation f) { return d.formation[static_cast<u32>(f)]; }
u32 count(const Drawn& d, BotTempo t) { return d.tempo[static_cast<u32>(t)]; }

// The Covenant bots of each group of the plan.
struct Groups {
    std::vector<u32> slot[2];
};

Groups groups(const BotSim& sim) {
    Groups g;
    const TeamPlan& plan = sim.director.plan(kTeamCovenant);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = sim.w->player(slot);
        if (p && p->team == kTeamCovenant && sim.director.has_bot(slot)) g.slot[plan.group[slot]].push_back(slot);
    }
    return g;
}

const BotRoute& route_of(const BotSim& sim, BotApproach approach) {
    return sim.director.annotations().site(approach.site)->route[approach.route];
}

// Five Covenant bots (and no Wardens: nothing to see or to fight on the way) on the map of two
// lanes, in the first round whose play has `formation` at a staged tempo: the plan is
// made and the round live. Seeds are tried in order, so the test does not depend on which seed
// draws what.
struct StagedPlay {
    std::vector<u8> map = btest::lanes_map();
    std::unique_ptr<BotSim> sim;

    explicit StagedPlay(BotFormation formation) {
        game::SunderRules rules = btest::short_rules();
        rules.round_time = 115.0f;  // room for a late execute
        for (u64 seed = 1; seed <= 64 && !sim; ++seed) {
            auto s = std::make_unique<BotSim>(rules, false, seed, false, &map);
            for (int i = 0; i < 5; ++i) s->add("c", kTeamCovenant);
            REQUIRE(s->until(MatchPhase::Live, 64 * 30));
            const BotPlay& play = s->director.plan(kTeamCovenant).play;
            if (play.formation == formation && play.tempo != BotTempo::Rush) sim = std::move(s);
        }
        REQUIRE(sim);
    }
    // Runs to one second before the execute.
    void stage() {
        const u32 execute = sim->director.plan(kTeamCovenant).execute_tick;
        REQUIRE(execute > sim->w->tick() + 64u);
        sim->step(execute - 64u - sim->w->tick());
    }
};

f32 feet_distance(const BotSim& sim, u32 slot, Vec3 to) { return grim::length2d(bot_feet(*sim.w->player(slot)) - to); }

}  // namespace

TEST_CASE("bot routes: a map of two lanes has a route to each site through each lane") {
    const std::vector<u8> map = btest::lanes_map();
    BotSim sim(btest::short_rules(), false, 7, false, &map);
    const BotAnnotations& a = sim.director.annotations();
    REQUIRE(a.ready());
    const grim::NavMesh& nav = sim.w->nav();
    for (u32 i = 0; i < a.site_count(); ++i) {
        const BotSite& s = a.site_at(i);
        CAPTURE(s.letter);
        REQUIRE(s.route_count == 2);
        // The shortest first: the lane on the site's side of the wall; the other at most half as long again.
        const f32 side = s.center.y > 0.0f ? 1.0f : -1.0f;
        CHECK(s.route[0].via.y * side > btest::kLaneWallHalf);
        CHECK(s.route[1].via.y * side < -btest::kLaneWallHalf);
        CHECK(s.route[0].length == doctest::Approx(s.path_from_spawn[kTeamCovenant]).epsilon(0.01));
        CHECK(s.route[1].length > s.route[0].length);
        CHECK(s.route[1].length < s.route[0].length * 1.5f);
        for (u32 k = 0; k < s.route_count; ++k) {
            const BotRoute& r = s.route[k];
            CAPTURE(k);
            // The route is the way through its via point; a group stages on it, short of the site.
            const f32 through =
                nav.path_length(a.spawn_center(kTeamCovenant), r.via) + nav.path_length(r.via, s.center);
            CHECK(through == doctest::Approx(r.length).epsilon(0.01));
            CHECK(nav.path_length(r.stage, s.center) == doctest::Approx(kStageBack).epsilon(0.05));
            CHECK(r.stage_seconds == doctest::Approx((r.length - kStageBack) / 240.0f).epsilon(0.05));
        }
    }
}

TEST_CASE("bot routes: a wall to walk around in an open room is no second lane") {
    BotSim sim;  // the middle wall of the bots' test map: 512 long
    const BotAnnotations& a = sim.director.annotations();
    REQUIRE(a.ready());
    for (u32 i = 0; i < a.site_count(); ++i) {
        CHECK(a.site_at(i).route_count == 1);
        CHECK(a.site_at(i).route[0].stage_past_via);  // the shortest route's via: half way
    }
}

TEST_CASE("bot routes: ashford_keep has three routes to each site, and 15 plays or more (needs the compiled map)") {
    const std::string path = btest::find_compiled_map("ashford_keep");
    if (path.empty()) {
        if (std::getenv("GRIM_MAP_RULES_REQUIRED")) FAIL("no compiled ashford_keep.gbsp (set GRIM_MAP_RULES_BASE)");
        MESSAGE("skipping: no compiled ashford_keep.gbsp (tools/build_content.py, or set GRIM_MAP_RULES_BASE)");
        return;
    }
    std::vector<u8> bytes;
    REQUIRE(btest::read_bytes(path, &bytes));
    const std::unique_ptr<GameWorld> w = stest::make_world(bytes, GameWorldConfig(), "ashford_keep");
    BotAnnotations a;
    a.build(*w);
    REQUIRE(a.ready());
    for (u32 i = 0; i < a.site_count(); ++i) {
        const BotSite& s = a.site_at(i);
        CAPTURE(s.letter);
        REQUIRE(s.route_count >= 3);
        for (u32 k = 0; k < s.route_count; ++k) {
            MESSAGE("ashford_keep: " << s.letter << " route " << k << ": via (" << s.route[k].via.x << " "
                                     << s.route[k].via.y << " " << s.route[k].via.z << "), " << s.route[k].length
                                     << " u, staged after " << s.route[k].stage_seconds << " s");
            CHECK(s.route[k].length <= s.route[0].length * 1.5f);
            // Different lanes: the via points are far apart.
            for (u32 j = 0; j < k; ++j) CHECK(grim::length(s.route[k].via - s.route[j].via) > 400.0f);
        }
    }
    // Long A runs over the rampart; one way to B through the catacombs.
    const auto any = [](const BotSite& s, bool (*is)(const BotRoute&)) {
        for (u32 k = 0; k < s.route_count; ++k) {
            if (is(s.route[k])) return true;
        }
        return false;
    };
    CHECK(any(*a.site('A'), [](const BotRoute& r) { return r.via.z > 100.0f; }));
    CHECK(any(*a.site('B'), [](const BotRoute& r) { return r.stage.z < -100.0f; }));
    const Drawn d = draw(a, BotEconomy::Full, 5, 600);
    MESSAGE("ashford_keep: " << d.plays.size() << " different plays in 600 rounds");
    CHECK(d.plays.size() >= 15);
}

TEST_CASE("bot plays: a full team draws 15 plays or more, of every formation and tempo (playtest 2026-12-17)") {
    const std::vector<u8> map = btest::lanes_map();
    BotSim sim(btest::short_rules(), false, 7, false, &map);
    const BotAnnotations& a = sim.director.annotations();
    const Drawn d = draw(a, BotEconomy::Full, 5, 600);
    MESSAGE(d.plays.size() << " different plays in 600 rounds");
    CHECK(d.plays.size() >= 15);
    // No formation is rare, and the five walk as one group in fewer than half of the rounds.
    for (const u32 rounds : d.formation) CHECK(rounds >= 60);
    for (const u32 rounds : d.tempo) CHECK(rounds >= 60);
    CHECK(count(d, BotFormation::Stack) < 300);
    // The same stream draws the same plays.
    CHECK(draw(a, BotEconomy::Full, 5, 600).plays == d.plays);
    CHECK(draw(a, BotEconomy::Full, 5, 40, 1).plays != draw(a, BotEconomy::Full, 5, 40, 2).plays);
}

TEST_CASE("bot plays: a small team and an eco round play what they can") {
    const std::vector<u8> map = btest::lanes_map();
    BotSim sim(btest::short_rules(), false, 7, false, &map);
    const BotAnnotations& a = sim.director.annotations();
    CHECK(bot_second_group_size(BotFormation::Stack, 5) == 0);
    CHECK(bot_second_group_size(BotFormation::Split, 5) == 2);
    CHECK(bot_second_group_size(BotFormation::Lurk, 5) == 1);
    CHECK(bot_second_group_size(BotFormation::Fake, 5) == 2);
    // One bot is a stack; two can split; a lurker needs three, a fake four.
    const Drawn one = draw(a, BotEconomy::Full, 1, 200);
    CHECK(count(one, BotFormation::Stack) == 200);
    const Drawn two = draw(a, BotEconomy::Full, 2, 200);
    CHECK(count(two, BotFormation::Split) > 0);
    CHECK(count(two, BotFormation::Lurk) + count(two, BotFormation::Fake) == 0);
    CHECK(bot_second_group_size(BotFormation::Split, 2) == 1);
    const Drawn three = draw(a, BotEconomy::Full, 3, 200);
    CHECK(count(three, BotFormation::Lurk) > 0);
    CHECK(count(three, BotFormation::Fake) == 0);
    // An eco round rushes: a stack or a split.
    const Drawn eco = draw(a, BotEconomy::Eco, 5, 200);
    CHECK(count(eco, BotTempo::Rush) == 200);
    CHECK(count(eco, BotFormation::Stack) > 0);
    CHECK(count(eco, BotFormation::Split) > 0);
    CHECK(count(eco, BotFormation::Lurk) + count(eco, BotFormation::Fake) == 0);
    // Without a second route there is no split (the bots' test map: one route a site).
    BotSim open;
    const Drawn no_lanes = draw(open.director.annotations(), BotEconomy::Full, 5, 200);
    CHECK(count(no_lanes, BotFormation::Split) == 0);
    CHECK(count(no_lanes, BotFormation::Lurk) > 0);
}

TEST_CASE("bot plays: a split stages three and two on different routes, the carrier in the main group") {
    StagedPlay t(BotFormation::Split);
    BotSim& sim = *t.sim;
    const TeamPlan plan = sim.director.plan(kTeamCovenant);
    const Groups g = groups(sim);
    REQUIRE(g.slot[0].size() == 3);
    REQUIRE(g.slot[1].size() == 2);
    for (const u32 slot : g.slot[1]) CHECK_FALSE(bot_carries_seed(*sim.w, *sim.w->player(slot)));
    const BotRoute& main = route_of(sim, plan.play.approach[0]);
    const BotRoute& second = route_of(sim, plan.play.approach[1]);
    // The two routes run on different sides of the wall.
    CHECK(main.via.y * second.via.y < 0.0f);
    t.stage();
    // Each group waits at its own route's staging point, and went there through its own lane.
    for (u32 group = 0; group < 2; ++group) {
        const BotRoute& route = group == 0 ? main : second;
        for (const u32 slot : g.slot[group]) {
            CAPTURE(slot);
            CHECK(sim.director.bot(slot).goal() == BotGoal::Stage);
            CHECK(feet_distance(sim, slot, route.stage) < 300.0f);
        }
    }
    CHECK(grim::length(main.stage - second.stage) > 400.0f);
    // The execute: both groups move onto the site.
    sim.step(64 * 2);
    for (const std::vector<u32>& group : g.slot) {
        for (const u32 slot : group) {
            const BotGoal goal = sim.director.bot(slot).goal();
            CHECK((goal == BotGoal::Execute || goal == BotGoal::Plant));
        }
    }
    CHECK(sim.max_stuck_ticks() < 64 * 4);
}

TEST_CASE("bot plays: the bots of a split walk through their own lane") {
    // Every bot of a group crosses the middle of the map on its route's side of the wall.
    StagedPlay t(BotFormation::Split);
    BotSim& sim = *t.sim;
    const TeamPlan plan = sim.director.plan(kTeamCovenant);
    const Groups g = groups(sim);
    f32 side_at_middle[kMaxPlayers] = {};
    const u32 execute = plan.execute_tick;
    while (sim.w->tick() + 64u < execute) {
        sim.step();
        for (const std::vector<u32>& group : g.slot) {
            for (const u32 slot : group) {
                const Vec3 feet = bot_feet(*sim.w->player(slot));
                if (std::fabs(feet.x + 300.0f) < 100.0f) side_at_middle[slot] = feet.y;  // beside the wall
            }
        }
    }
    for (u32 group = 0; group < 2; ++group) {
        const f32 via_side = route_of(sim, plan.play.approach[group]).via.y;
        for (const u32 slot : g.slot[group]) {
            CAPTURE(slot);
            CHECK(side_at_middle[slot] * via_side > 0.0f);
        }
    }
}

TEST_CASE("bot plays: a fake shows two bots at the other site, who come over with the execute") {
    StagedPlay t(BotFormation::Fake);
    BotSim& sim = *t.sim;
    const TeamPlan plan = sim.director.plan(kTeamCovenant);
    const Groups g = groups(sim);
    REQUIRE(g.slot[0].size() == 3);
    REQUIRE(g.slot[1].size() == 2);
    const BotAnnotations& a = sim.director.annotations();
    const BotSite& target = *a.site(plan.play.site);
    const BotSite& other = *a.site(plan.play.approach[1].site);
    REQUIRE(&target != &other);
    t.stage();
    for (const u32 slot : g.slot[0])
        CHECK(feet_distance(sim, slot, route_of(sim, plan.play.approach[0]).stage) < 300.0f);
    for (const u32 slot : g.slot[1]) {
        CHECK(feet_distance(sim, slot, route_of(sim, plan.play.approach[1]).stage) < 300.0f);
        // Near enough to the other site for its holders to hear them (the Wardens rotate on two).
        CHECK(feet_distance(sim, slot, other.center) < 1100.0f);
    }
    sim.step(64 * 2);
    for (const u32 slot : g.slot[1]) {
        CHECK(sim.director.bot(slot).goal() == BotGoal::Execute);
        CHECK(grim::length2d(sim.director.bot(slot).goal_pos() - target.center) < 800.0f);
    }
}

TEST_CASE("bot plays: a lurker waits alone at the other site") {
    StagedPlay t(BotFormation::Lurk);
    BotSim& sim = *t.sim;
    const TeamPlan plan = sim.director.plan(kTeamCovenant);
    const Groups g = groups(sim);
    REQUIRE(g.slot[0].size() == 4);
    REQUIRE(g.slot[1].size() == 1);
    CHECK(plan.play.approach[1].site != plan.play.site);
    t.stage();
    CHECK(feet_distance(sim, g.slot[1][0], route_of(sim, plan.play.approach[1]).stage) < 300.0f);
    for (const u32 slot : g.slot[0])
        CHECK(feet_distance(sim, slot, route_of(sim, plan.play.approach[0]).stage) < 300.0f);
}

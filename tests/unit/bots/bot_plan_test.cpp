// What the bots know of a map and what a team decides (game/server/bot_annotations.h, bot_routes.h, bot_plays.h,
// bot_director.h): sites, holds, staging points and hints; the lanes as routes; the economy, the site plans, the
// Wardens' rotation; a round's play, and the bots of a play walking in two groups.
#include <doctest.h>

#include <cmath>
#include <set>

#include "bot_test_util.h"
#include "game/server/bot_plays.h"

using namespace game;
using btest::BotSim;
using btest::BotSimOptions;
using btest::kNexusA;
using btest::kNexusB;
using btest::Vec3;
using doctest::Approx;

namespace {

bool inside_nexus(Vec3 p, Vec3 centre) {
    return std::fabs(p.x - centre.x) <= btest::kNexusHalf && std::fabs(p.y - centre.y) <= btest::kNexusHalf;
}

BotSimOptions on_map(std::vector<u8> map, u64 seed = 7, const SunderRules& rules = btest::short_rules()) {
    return {.rules = rules, .seed = seed, .archetypes = false, .map = std::move(map)};
}

}  // namespace

// ---- Annotations ----

TEST_CASE("bot annotations: sites, plant spots, holds and the staging point are derived") {
    const BotSim sim;
    const BotAnnotations& a = sim.director.annotations();
    REQUIRE(a.ready());
    CHECK(a.hint_count() == 0);
    CHECK(a.spawn_center(kTeamCovenant).x < -1500.0f);
    CHECK(a.spawn_center(kTeamWardens).x > 1500.0f);
    const grim::NavMesh& nav = sim.w->nav();
    for (const char letter : {'A', 'B'}) {
        CAPTURE(letter);
        const BotSite& s = sim.site(letter);
        const Vec3 nexus = letter == 'A' ? kNexusA : kNexusB;
        CHECK(inside_nexus(s.center, nexus));
        REQUIRE(s.plant_count >= 1);
        for (u32 i = 0; i < s.plant_count; ++i) CHECK(inside_nexus(s.plant[i].pos, nexus));
        REQUIRE(s.hold_count >= 2);
        const Vec3 up(0, 0, 48);
        for (u32 i = 0; i < s.hold_count; ++i) {
            CHECK(sim.clear_line(s.hold[i].pos + up, s.center + up));
            CHECK(nav.path_length(s.hold[i].pos, s.center) > 0.0f);
        }
        // One route (a wall to walk around in an open room is no second lane), staged short of the site.
        CHECK(s.route_count == 1);
        CHECK(s.route[0].stage_past_via);  // the shortest route's via: half way
        CHECK(nav.path_length(s.route[0].stage, s.center) == Approx(kStageBack).epsilon(0.05));
        CHECK(nav.path_length(a.spawn_center(kTeamCovenant), s.route[0].stage) < s.path_from_spawn[kTeamCovenant]);
        CHECK(nav.path_length(s.warden_entry, s.center) == Approx(kEntryBack).epsilon(0.05));
        CHECK(s.path_from_spawn[kTeamCovenant] > s.path_from_spawn[kTeamWardens]);
    }
}

TEST_CASE("bot annotations: hints override, those off the mesh are dropped, the staging time counts a timed gate") {
    btest::MapBuilder b = btest::bots_map();
    btest::add_hint(b, btest::kHintPlant, 0, Vec3(760, 560, 16));
    btest::add_hint(b, btest::kHintChoke, 0, Vec3(-1100, 0, 16));
    btest::add_hint(b, btest::kHintSniper, 0, Vec3(0, 0, 200));  // inside the middle wall
    const BotSim hinted(on_map(btest::with_navmesh(b.build())));
    const BotAnnotations& a = hinted.director.annotations();
    CHECK(a.hint_count() == 3);
    CHECK(a.dropped_count() == 1);
    REQUIRE(a.choke_count() == 1);
    CHECK(grim::length2d(a.choke(0).pos - Vec3(-1100, 0, 0)) < 16.0f);
    REQUIRE(hinted.site('A').plant_count >= 1);
    CHECK(grim::length2d(hinted.site('A').plant[0].pos - Vec3(760, 560, 0)) < 16.0f);

    const BotSim gated(on_map(btest::gated_map()));
    for (const char letter : {'A', 'B'}) {
        CAPTURE(letter);
        const BotSite& s = gated.site(letter);
        // The Covenant's cover hint 400 u west of the Nexus is a post-plant spot, not a Warden hold.
        REQUIRE(s.guard_count == 1);
        CHECK(grim::length2d(s.guard[0].pos - (s.center + Vec3(-400, 0, 0))) < 32.0f);
        for (u32 i = 0; i < s.hold_count; ++i) CHECK(grim::length2d(s.hold[i].pos - s.guard[0].pos) > 32.0f);
        // The gate opens 5 s after the freeze time and takes 0.5 s; then the walk beyond it.
        CHECK(s.route[0].stage_seconds > btest::kGateDelay + 0.5f);
        CHECK(s.route[0].stage_seconds < btest::kGateDelay + 0.5f + 10.0f);
    }
}

TEST_CASE("bot routes: a wall to walk around in an open room is no second lane") {
    const BotSim sim;  // its middle wall is 512 long
    const BotAnnotations& a = sim.director.annotations();
    REQUIRE(a.site_count() == 2);
    for (u32 i = 0; i < a.site_count(); ++i) {
        CHECK(a.site_at(i).route_count == 1);
        CHECK(a.site_at(i).route[0].stage_past_via);  // the shortest route's via: half way
    }
}

TEST_CASE("bot routes: a map of two lanes has a route to each site through each lane") {
    const BotSim sim(on_map(btest::lanes_map()));
    const Vec3 spawn = sim.director.annotations().spawn_center(kTeamCovenant);
    const grim::NavMesh& nav = sim.w->nav();
    for (const char letter : {'A', 'B'}) {
        CAPTURE(letter);
        const BotSite& s = sim.site(letter);
        REQUIRE(s.route_count == 2);
        // The shortest first: the lane on the site's side of the wall; the other at most half as long again.
        const f32 side = s.center.y > 0.0f ? 1.0f : -1.0f;
        CHECK(s.route[0].via.y * side > btest::kLaneWallHalf);
        CHECK(s.route[1].via.y * side < -btest::kLaneWallHalf);
        CHECK(s.route[0].length == Approx(s.path_from_spawn[kTeamCovenant]).epsilon(0.01));
        CHECK(s.route[1].length > s.route[0].length);
        CHECK(s.route[1].length < s.route[0].length * 1.5f);
        for (const BotRoute& r : {s.route[0], s.route[1]}) {
            CHECK(nav.path_length(spawn, r.via) + nav.path_length(r.via, s.center) == Approx(r.length).epsilon(0.01));
            CHECK(nav.path_length(r.stage, s.center) == Approx(kStageBack).epsilon(0.05));
            CHECK(r.stage_seconds == Approx((r.length - kStageBack) / 240.0f).epsilon(0.05));
        }
    }
}

TEST_CASE("bot routes: the shortest route's via lies on the floor, also where the way leads over a hill") {
    // The way is a straight line in plan: its middle lay inside the hill, where no bot ever got.
    BotSim sim(on_map(btest::hill_map()));
    for (const char letter : {'A', 'B'}) {
        CAPTURE(letter);
        const BotSite& s = sim.site(letter);
        REQUIRE(s.route_count >= 1);
        CHECK(s.route[0].via.x > -700.0f);
        CHECK(s.route[0].via.x < -300.0f);
        CHECK(s.route[0].via.z == Approx(btest::kHillHeight).epsilon(0.05));
    }
}

// ---- Team decisions ----

TEST_CASE("bot team: the economy follows the round, the gold and the losses") {
    BotSim sim;
    sim.add_bots(2, 2);
    SunderState& s = sim.s();
    const u8 half = static_cast<u8>(sim.w->rules().sunder.max_rounds / 2);
    auto economy = [&](u32 round, u32 gold, u8 losses = 0, u8 enemy_score = 0) {
        s.round_number = static_cast<u16>(round);
        s.loss_level[kTeamCovenant] = losses;
        s.score[kTeamWardens] = enemy_score;
        for (const u32 slot : {0u, 1u}) sim.p(slot).gold = gold;
        return bot_team_economy(*sim.w, kTeamCovenant);
    };
    CHECK(economy(1, 16000) == BotEconomy::Pistol);  // the first round of each half
    CHECK(economy(half + 1u, 16000) == BotEconomy::Pistol);
    CHECK(economy(2, 3700) == BotEconomy::Full);
    CHECK(economy(2, 3699) == BotEconomy::Eco);
    // Enough for a force buy: only after three losses in a row, or facing match point.
    CHECK(economy(2, 2500, 2) == BotEconomy::Eco);
    CHECK(economy(2, 2500, 3) == BotEconomy::Force);
    CHECK(economy(2, 2500, 0, half) == BotEconomy::Force);
    CHECK(economy(2, 1999, 0, half) == BotEconomy::Eco);
}

TEST_CASE("bot team: round plans pick both sites over a match and repeat for the same seed") {
    const auto plans = [](u64 seed) {
        BotSimOptions o;
        o.rules.max_rounds = 12;
        o.seed = seed;
        BotSim sim(o);
        sim.add_bots(3, 3);
        std::string sites;
        for (u32 round = 0; round < 8; ++round) {
            sim.until(MatchPhase::Live, 120);
            const TeamPlan& plan = sim.director.plan(kTeamCovenant);
            CHECK(plan.round == sim.s().round_number);
            sites += plan.play.site;
            // The Wardens split over both sites with a rotator ('M').
            std::multiset<char> held;
            for (u32 slot = 0; slot < 6; ++slot) {
                if (sim.p(slot).team == kTeamWardens) held.insert(sim.director.plan(kTeamWardens).hold_site[slot]);
            }
            CHECK(held == std::multiset<char>{'A', 'B', 'M'});
            sim.until(MatchPhase::RoundEnd, 120);
        }
        return sites;
    };
    const std::string first = plans(11);
    CAPTURE(first);
    CHECK(first.find('A') != std::string::npos);
    CHECK(first.find('B') != std::string::npos);
    CHECK(plans(11) == first);
}

TEST_CASE("bot team: a human Warden counts as a holder of the site nearest to them") {
    BotSim sim;
    const u32 friend_a = sim.add_human(kTeamWardens);
    const u32 b1 = sim.add_bot(kTeamWardens), b2 = sim.add_bot(kTeamWardens);
    sim.add_bot(kTeamCovenant);
    sim.until(MatchPhase::FreezeTime);
    sim.put(friend_a, kNexusA);
    sim.step();
    // The bots take B and the rotator's place.
    const TeamPlan& plan = sim.director.plan(kTeamWardens);
    CHECK(std::multiset<char>{plan.hold_site[b1], plan.hold_site[b2]} == std::multiset<char>{'B', 'M'});

    BotSim covered;
    const u32 at_a = covered.add_human(kTeamWardens), at_b = covered.add_human(kTeamWardens);
    const u32 rotator = covered.add_bot(kTeamWardens);
    covered.add_bot(kTeamCovenant);
    covered.until(MatchPhase::FreezeTime);
    covered.put(at_a, kNexusA);
    covered.put(at_b, kNexusB);
    covered.step();
    CHECK(covered.director.plan(kTeamWardens).hold_site[rotator] == 'M');
}

TEST_CASE("bot team: enemies between the sites make the Wardens rotate to the nearer one only") {
    // Within the rotate radius of both, they once counted for both and the rotation flipped at every update.
    BotSim sim;
    const u32 c1 = sim.add_human(kTeamCovenant), c2 = sim.add_human(kTeamCovenant);
    sim.add_bots(0, 2);
    sim.until(MatchPhase::Live);
    sim.put(c1, Vec3(800, 120, 0));  // A is at y 500, B at y -500
    sim.put(c2, Vec3(760, 60, 0));
    for (u32 t = 0; t < 32; ++t) {
        sim.step();
        CHECK(sim.director.plan(kTeamWardens).rotate_to != 'B');
    }
    CHECK(sim.director.plan(kTeamWardens).rotate_to == 'A');
}

TEST_CASE("bot team: Wardens know of a plant under way only when one of them hears or sees the planter") {
    for (const bool near : {false, true}) {
        CAPTURE(near);
        BotSim sim;
        const u32 planter = sim.add_human(kTeamCovenant);
        const u32 warden = sim.add_bot(kTeamWardens);
        sim.until(MatchPhase::Live);
        sim.put(planter, kNexusA);
        sim.hold(planter, "rift_seed");
        sim.cmds[planter].buttons = kButtonUse;
        bool planting = false, knew = false;
        for (u32 t = 0; t < 128 && sim.s().phase == MatchPhase::Live; ++t) {
            // Behind the wall in the middle of the room, 1,340 u away, or in the far corner.
            sim.put(warden, near ? Vec3(-400, -100, 0) : Vec3(-1900, -900, 0));
            sim.step();
            planting = planting || sim.s().planter != 0;
            knew = knew || sim.director.plan(kTeamWardens).rotate_to == 'A';
        }
        CHECK(planting);
        CHECK(knew == near);
    }
}

TEST_CASE("bot team: one bot fetches the dropped seed, also round a corner two bots are equally far from") {
    BotSim sim;
    sim.add_bots(3, 0);
    sim.until(MatchPhase::Live);
    const auto carrier = [&] {
        for (u32 slot = 0; slot < 3; ++slot) {
            if (sim.p(slot).alive && bot_carries_seed(*sim.w, sim.p(slot))) return static_cast<i32>(slot);
        }
        return -1;
    };
    const i32 first = carrier();
    REQUIRE(first >= 0);
    sim.put(static_cast<u32>(first), Vec3(110, 0, 0));  // the wall is between it and the others
    f32 y = 30.0f;
    for (u32 slot = 0; slot < 3; ++slot) {
        if (static_cast<i32>(slot) == first) continue;
        sim.put(slot, Vec3(-110, y, 0));
        y = -y;
    }
    sim.w->kill_player(static_cast<u32>(first));
    sim.step();
    const i32 fetcher = sim.director.plan(kTeamCovenant).fetcher;
    REQUIRE(fetcher >= 0);
    CHECK(fetcher != first);
    for (u32 t = 0; t < 64 * 10 && carrier() < 0; ++t) {
        CHECK(sim.director.plan(kTeamCovenant).fetcher == fetcher);
        sim.step();
    }
    CHECK(carrier() == fetcher);
    sim.step();
    CHECK(sim.director.plan(kTeamCovenant).fetcher == -1);
}

TEST_CASE("bot team: the Covenant executes once it can have staged, also behind a gate, and not much later") {
    const std::vector<u8> gated = btest::gated_map();
    for (const u64 seed : {1u, 2u, 3u, 4u}) {
        CAPTURE(seed);
        BotSim sim(on_map(gated, seed));
        sim.add_bots(1, 1);
        sim.until(MatchPhase::Live);
        const TeamPlan& plan = sim.director.plan(kTeamCovenant);
        const f32 staged = sim.site(plan.play.site).route[0].stage_seconds;
        CHECK(plan.execute_tick >= sim.w->tick() + seconds_to_ticks(staged + 4.0f) - 2u);
    }
    // A late execute was once a share of the round time: half a minute staged on a compact map.
    const std::vector<u8> lanes = btest::lanes_map();
    SunderRules rules = btest::short_rules();
    rules.round_time = 300.0f;
    u32 late = 0;
    for (u64 seed = 1; seed <= 24; ++seed) {
        CAPTURE(seed);
        BotSim sim(on_map(lanes, seed, rules));
        sim.add_bots(5, 0);
        sim.until(MatchPhase::Live);
        const TeamPlan& plan = sim.director.plan(kTeamCovenant);
        if (plan.play.tempo == BotTempo::Rush) continue;
        f32 staged = 0.0f;
        for (const BotApproach& a : plan.play.approach) {
            staged = std::fmax(staged, sim.site(a.site).route[a.route].stage_seconds);
        }
        CHECK(plan.execute_tick <= sim.w->tick() + seconds_to_ticks(staged + 21.0f) + 2u);
        late += plan.play.tempo == BotTempo::Late ? 1u : 0u;
    }
    CHECK(late > 0);
}

TEST_CASE("bot team: the rotation scales with the map; a third holder where the Covenant keeps winning") {
    CHECK(bot_rotation_scale(12.5f) == Approx(1.0f));  // seconds between the sites
    CHECK(bot_rotation_scale(17.5f) == Approx(1.4f));
    CHECK(bot_rotation_scale(40.0f) == Approx(1.8f));
    CHECK(bot_rotation_need(1.0f, true) == 2);
    CHECK(bot_rotation_need(1.0f, false) == 2);
    CHECK(bot_rotation_need(1.4f, true) == 1);  // on a large map one enemy seen is enough; heard only, still two
    CHECK(bot_rotation_need(1.4f, false) == 2);
    CHECK(bot_stack_site(0, 0) == 0);
    CHECK(bot_stack_site(2, 0) == 0);
    CHECK(bot_stack_site(3, 0) == 'A');
    CHECK(bot_stack_site(4, 7) == 'B');
    CHECK(bot_stack_site(5, 7) == 0);
}

// ---- Plays ----

namespace {

// `draws` plays of a team of `bots`: the different ones, and how often each formation and tempo.
struct Drawn {
    std::set<std::string> plays;
    u32 formation[static_cast<u32>(BotFormation::Count)] = {};
    u32 tempo[static_cast<u32>(BotTempo::Count)] = {};
    u32 of(BotFormation f) const { return formation[static_cast<u32>(f)]; }
    u32 of(BotTempo t) const { return tempo[static_cast<u32>(t)]; }
};

Drawn draw(const BotAnnotations& ann, BotEconomy economy, u32 bots, u32 draws, u64 seed = 2026) {
    Drawn d;
    grim::Rng rng(seed, 17);
    BotPlay last;
    for (u32 i = 0; i < draws; ++i) {
        const BotPlay play = bot_choose_play(ann, economy, bots, i > 0 ? &last : nullptr, &rng);
        if (i > 0) CHECK_FALSE(play == last);  // never the same play twice in a row
        const BotApproach& main = play.approach[0];
        const BotApproach& second = play.approach[1];
        CHECK(main.site == play.site);
        for (const BotApproach& a : play.approach) CHECK(a.route < ann.site(a.site)->route_count);
        if (play.formation == BotFormation::Stack) CHECK(second == main);
        if (play.formation == BotFormation::Split) {
            CHECK(second.site == play.site);
            CHECK(second.route != main.route);
        }
        if (play.formation == BotFormation::Lurk || play.formation == BotFormation::Fake) {
            // The second group waits at the other site; nobody waits for it in a rush.
            CHECK(second.site != play.site);
            CHECK(play.tempo != BotTempo::Rush);
        }
        char text[96];
        bot_describe_play(play, text, sizeof(text));
        d.plays.insert(text);
        ++d.formation[static_cast<u32>(play.formation)];
        ++d.tempo[static_cast<u32>(play.tempo)];
        last = play;
    }
    return d;
}

// Five Covenant bots (and no Wardens: nothing to see or to fight on the way) on the map of two lanes, one second before
// the execute of a round whose play has `formation` at a staged tempo.
struct StagedPlay {
    std::unique_ptr<BotSim> sim;
    TeamPlan plan;
    std::vector<u32> group[2];
    f32 lane[kMaxPlayers] = {};  // y of each bot as it passed the middle of the wall

    explicit StagedPlay(BotFormation formation) {
        SunderRules rules = btest::short_rules();
        rules.round_time = 115.0f;  // room for a late execute
        const std::vector<u8> map = btest::lanes_map();
        for (u64 seed = 1; seed <= 64 && !sim; ++seed) {
            auto s = std::make_unique<BotSim>(on_map(map, seed, rules));
            s->add_bots(5, 0);
            s->until(MatchPhase::Live);
            plan = s->director.plan(kTeamCovenant);
            if (plan.play.formation == formation && plan.play.tempo != BotTempo::Rush) sim = std::move(s);
        }
        REQUIRE(sim);
        for (u32 slot = 0; slot < 5; ++slot) group[plan.group[slot]].push_back(slot);
        while (sim->w->tick() + 64u < plan.execute_tick) {
            sim->step();
            for (u32 slot = 0; slot < 5; ++slot) {
                const Vec3 feet = sim->feet(slot);
                if (std::fabs(feet.x + 300.0f) < 100.0f) lane[slot] = feet.y;
            }
        }
        // Each group waits at its own route's staging point, and went there through its own lane.
        for (u32 g = 0; g < 2; ++g) {
            for (const u32 slot : group[g]) {
                CAPTURE(slot);
                CHECK(sim->director.bot(slot).goal() == BotGoal::Stage);
                CHECK(grim::length2d(sim->feet(slot) - route(g).stage) < 300.0f);
                CHECK(lane[slot] * route(g).via.y > 0.0f);
            }
        }
    }
    const BotRoute& route(u32 g) const {
        const BotApproach& a = plan.play.approach[g];
        return sim->site(a.site).route[a.route];
    }
};

}  // namespace

TEST_CASE("bot plays: a full team draws 15 plays or more, of every formation and tempo") {
    const BotSim sim(on_map(btest::lanes_map()));
    const BotAnnotations& a = sim.director.annotations();
    const Drawn d = draw(a, BotEconomy::Full, 5, 600);
    CHECK(d.plays.size() >= 15);
    // No formation is rare, and the five walk as one group in fewer than half of the rounds.
    for (const u32 rounds : d.formation) CHECK(rounds >= 60);
    for (const u32 rounds : d.tempo) CHECK(rounds >= 60);
    CHECK(d.of(BotFormation::Stack) < 300);
    CHECK(draw(a, BotEconomy::Full, 5, 600).plays == d.plays);
    CHECK(draw(a, BotEconomy::Full, 5, 40, 1).plays != draw(a, BotEconomy::Full, 5, 40, 2).plays);

    // One bot is a stack; two can split; a lurker needs three, a fake four.
    CHECK(draw(a, BotEconomy::Full, 1, 200).of(BotFormation::Stack) == 200);
    const Drawn two = draw(a, BotEconomy::Full, 2, 200);
    CHECK(two.of(BotFormation::Split) > 0);
    CHECK(two.of(BotFormation::Lurk) + two.of(BotFormation::Fake) == 0);
    const Drawn three = draw(a, BotEconomy::Full, 3, 200);
    CHECK(three.of(BotFormation::Lurk) > 0);
    CHECK(three.of(BotFormation::Fake) == 0);
    // An eco round rushes: a stack or a split.
    const Drawn eco = draw(a, BotEconomy::Eco, 5, 200);
    CHECK(eco.of(BotTempo::Rush) == 200);
    CHECK(eco.of(BotFormation::Stack) > 0);
    CHECK(eco.of(BotFormation::Split) > 0);
    CHECK(eco.of(BotFormation::Lurk) + eco.of(BotFormation::Fake) == 0);
    // Without a second route there is no split.
    const BotSim one_route;
    const Drawn no_lanes = draw(one_route.director.annotations(), BotEconomy::Full, 5, 200);
    CHECK(no_lanes.of(BotFormation::Split) == 0);
    CHECK(no_lanes.of(BotFormation::Lurk) > 0);

    CHECK(bot_second_group_size(BotFormation::Stack, 5) == 0);
    CHECK(bot_second_group_size(BotFormation::Split, 5) == 2);
    CHECK(bot_second_group_size(BotFormation::Split, 2) == 1);
    CHECK(bot_second_group_size(BotFormation::Lurk, 5) == 1);
    CHECK(bot_second_group_size(BotFormation::Fake, 5) == 2);
}

TEST_CASE("bot plays: a split stages three and two in different lanes, then both groups move onto the site") {
    StagedPlay t(BotFormation::Split);
    REQUIRE(t.group[0].size() == 3);
    REQUIRE(t.group[1].size() == 2);
    for (const u32 slot : t.group[1]) CHECK_FALSE(bot_carries_seed(*t.sim->w, t.sim->p(slot)));
    CHECK(t.route(0).via.y * t.route(1).via.y < 0.0f);
    CHECK(grim::length(t.route(0).stage - t.route(1).stage) > 400.0f);
    t.sim->step(64 * 2);
    for (u32 slot = 0; slot < 5; ++slot) {
        const BotGoal goal = t.sim->director.bot(slot).goal();
        CHECK((goal == BotGoal::Execute || goal == BotGoal::Plant));
        CHECK(t.sim->director.bot(slot).stats().max_stuck_ticks < 64 * 4);
    }
}

TEST_CASE("bot plays: a fake shows two bots at the other site, who come over; a lurker waits there alone") {
    StagedPlay fake(BotFormation::Fake);
    REQUIRE(fake.group[0].size() == 3);
    REQUIRE(fake.group[1].size() == 2);
    const char other = fake.plan.play.approach[1].site;
    CHECK(other != fake.plan.play.site);
    // Near enough to the other site for its holders to hear them (the Wardens rotate on two).
    for (const u32 slot : fake.group[1]) {
        CHECK(grim::length2d(fake.sim->feet(slot) - fake.sim->site(other).center) < 1100.0f);
    }
    fake.sim->step(64 * 2);
    for (const u32 slot : fake.group[1]) {
        const SunderBot& bot = fake.sim->director.bot(slot);
        CHECK(bot.goal() == BotGoal::Execute);
        CHECK(grim::length2d(bot.goal_pos() - fake.sim->site(fake.plan.play.site).center) < 800.0f);
    }
    const StagedPlay lurk(BotFormation::Lurk);
    CHECK(lurk.group[0].size() == 4);
    CHECK(lurk.group[1].size() == 1);
    CHECK(lurk.plan.play.approach[1].site != lurk.plan.play.site);
}

TEST_CASE("bot routes: the test keep's lanes are routes, and give 15 plays or more (needs the compiled map)") {
    const auto w = btest::compiled_world("ashford_mvp");
    if (!w) return;
    BotAnnotations a;
    a.build(*w);
    REQUIRE(a.ready());
    for (u32 i = 0; i < a.site_count(); ++i) {
        const BotSite& s = a.site_at(i);
        CAPTURE(s.letter);
        REQUIRE(s.route_count >= 3);
        // One way in the site's own lane, over the rampart (z 128) or through the catacombs (z -160); the others through
        // the bailey: from the gatehouse in the west and from the postern in the east.
        u32 own_lane = 0, gatehouse = 0, postern = 0;
        for (u32 k = 0; k < s.route_count; ++k) {
            const BotRoute& r = s.route[k];
            CHECK(r.length <= s.route[0].length * 1.5f);
            const bool level = std::fabs(r.via.z) < 16.0f;
            own_lane += !level && (r.stage.z > 100.0f) == (s.letter == 'A') && std::fabs(r.stage.z) > 100.0f ? 1u : 0u;
            gatehouse += level && r.via.x < 0.0f ? 1u : 0u;
            postern += level && r.via.x > 0.0f ? 1u : 0u;
        }
        CHECK(own_lane == 1);
        CHECK(gatehouse >= 1);
        CHECK(postern >= 1);
    }
    CHECK(draw(a, BotEconomy::Full, 5, 600).plays.size() >= 15);
}

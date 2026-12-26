// The Sunder bot brain on test maps (game/server/bot_sunder.h, bot_cover.h): the lone carrier's plant, a whole match,
// determinism; ways past walls, gates, dummies and Skeletons; how it fights: cover, melee, Skeletons, drawing its wand.
#include <doctest.h>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"
#include "game/server/bot_cover.h"
#include "game/server/bot_routes.h"

using namespace game;
using btest::BotSim;
using btest::BotSimOptions;
using btest::kNexusA;
using btest::kPartitionX;
using btest::kWallHalf;
using btest::MapBuilder;
using btest::Vec3;

namespace {

BotSimOptions on_map(std::vector<u8> map, f32 round_time = 60.0f, u64 seed = 7) {
    BotSimOptions o;
    o.rules.round_time = round_time;
    o.seed = seed;
    o.map = std::move(map);
    return o;
}

// The bots' room cut in two by a wall at x = 0 from the south to the north side, open for y in from..to (and south of
// `south`); a training dummy stands in the opening when `dummy`.
std::vector<u8> gap_map(f32 from, f32 to, f32 south, bool dummy) {
    MapBuilder b = btest::sunder_room();
    b.world_box(Vec3(-kWallHalf, south, 0), Vec3(kWallHalf, from, 384));
    b.world_box(Vec3(-kWallHalf, to, 0), Vec3(kWallHalf, 1024, 384));
    btest::add_sunder_entities(b);
    if (dummy) b.entity_at("info_target_dummy", Vec3(0, (from + to) * 0.5f, 40), 180.0f, "health 100000");
    return btest::with_navmesh(b.build());
}

}  // namespace

// ---- Whole rounds ----

TEST_CASE("bot sunder: a lone Covenant bot carries the seed through the door and plants, then guards") {
    BotSim t(on_map(btest::gated_map()));
    const u32 carrier = t.add_bot(kTeamCovenant), other = t.add_bot(kTeamCovenant);
    t.until(MatchPhase::RiftPlanted, 90);
    CHECK(t.director.bot(carrier).stats().plants_started + t.director.bot(other).stats().plants_started >= 1);
    t.check_not_stuck();
    t.step(12);  // a decision after the plant
    const BotSite& site = t.director.annotations().nearest_site(t.w->entity(t.s().seed)->origin);
    REQUIRE(site.guard_count == 1);
    for (const u32 slot : {carrier, other}) {
        CHECK(t.director.bot(slot).goal() == BotGoal::Guard);
        CHECK(grim::length2d(t.director.bot(slot).goal_pos() - site.guard[0].pos) < 1.0f);
    }
}

TEST_CASE("bot sunder: five a side finish a short match with no bot stuck; the same seed plays the same match") {
    std::vector<Vec3> at[2];
    for (std::vector<Vec3>& positions : at) {
        BotSim t;
        t.add_bots(5, 5);
        t.step(64 * 40);
        for (u32 slot = 0; slot < 10; ++slot) positions.push_back(t.p(slot).pm.origin);
        if (&positions == &at[1]) continue;
        t.until(MatchPhase::MatchEnd, 60 * 12);
        CHECK(t.s().score[kTeamCovenant] + t.s().score[kTeamWardens] >= 3);
        t.check_not_stuck();
        u32 buys = 0, casts = 0;
        for (u32 slot = 0; slot < 10; ++slot) {
            const BotRunStats& st = t.director.bot(slot).stats();
            buys += st.buys;
            casts += st.casts;
            CHECK(t.p(slot).archetype == 0);  // archetypes are off
            CHECK(st.barriers + st.hex_marks == 0);
        }
        CHECK(buys > 0);
        CHECK(casts > 0);
    }
    for (u32 i = 0; i < 10; ++i) CHECK(grim::bit_equal(at[0][i], at[1][i]));
}

// ---- Ways past what is in the way ----

TEST_CASE("bot sunder: a wall in the way turns the walk along it, at the same length") {
    BotSim t;
    const u32 slot = t.add_human(kTeamCovenant);
    t.put(slot, Vec3(-kWallHalf - 17.0f, 0, 0));  // 1 u west of the middle wall
    const Vec3 into(100.0f, 30.0f, 0.0f);
    const Vec3 along = bot_slide_along_walls(*t.w, t.p(slot), into);
    CHECK(grim::abs(along.x) < 0.01f);
    CHECK(along.y > 0.0f);
    CHECK(grim::length2d(along) == doctest::Approx(grim::length2d(into)));
    // Away from the wall, along it, or straight into it (nothing to slide along): unchanged.
    for (const Vec3 d : {Vec3(-100, 30, 0), Vec3(0, 100, 0), Vec3(100, 0, 0)}) {
        CHECK(grim::bit_equal(bot_slide_along_walls(*t.w, t.p(slot), d), d));
    }
}

TEST_CASE("bot sunder: a bot pressed against a wall beside a doorway walks through it (needs ashford_mvp)") {
    // It walked straight at the next path corner beyond the doorway; pmove slid it along the wall at a crawl.
    for (const bool slide : {false, true}) {
        const auto w = btest::compiled_world("ashford_mvp");
        if (!w) return;
        REQUIRE(w->add_player("p", kTeamWardens, false) == 0);
        PlayerComponent& p = *w->player(0);
        p.pm = pmove_spawn_state(Vec3(1298.89f, 912.031f, 36.031f));  // beside the door of the chapel
        w->entity(w->player_handle(0))->origin = p.pm.origin;
        for (u32 t = 0; t < 64; ++t) {
            Vec3 dir = Vec3(1408.0f, 640.0f, 36.0f) - p.pm.origin;  // the next path corner
            if (slide) dir = bot_slide_along_walls(*w, p, dir);
            stest::run(*w, 0, stest::cmd(grim::rad_to_deg(grim::det_atan2(dir.y, dir.x)), 0.0f, 127), 1);
        }
        CAPTURE(slide);
        CAPTURE(p.pm.origin.y);
        CHECK((p.pm.origin.y < 816.0f) == slide);
    }
}

TEST_CASE("bot sunder: a bot walks around a character that blocks a gap on its path, if there is a way round") {
    // A Warden stood for 10 s behind his team's Skeleton, which guarded such a gap.
    const std::vector<u8> map = gap_map(256.0f, 336.0f, -256.0f, true);
    const Vec3 at_gap(-40, 296, 0), dummy(0, 296, 40);
    Vec3 via;
    std::unique_ptr<BotSim> t;
    for (u64 seed = 1; seed <= 32 && !t; ++seed) {
        auto s = std::make_unique<BotSim>(on_map(map, 115.0f, seed));
        s->add_bot(kTeamCovenant);
        s->until(MatchPhase::Live);
        const BotPlay& play = s->director.plan(kTeamCovenant).play;
        if (play.site == 'A' && play.approach[0].route == 0) t = std::move(s);  // the shortest route: the gap
    }
    REQUIRE(t);
    REQUIRE(t->site('A').route[0].via.y > 0.0f);
    REQUIRE(bot_find_detour(t->w->nav(), at_gap, kNexusA, dummy, &via));
    CHECK(via.y < -256.0f);  // round the south end of the wall
    t->until(MatchPhase::RiftPlanted, 110);
    CHECK(t->s().rift_site == 'A');
    CHECK(t->director.bot(0).stats().max_stuck_ticks >= 64);  // it did run into the dummy
    CHECK(t->director.bot(0).stats().stuck_reports == 0);
    // In the only way there is no detour.
    const BotSim only(on_map(gap_map(256.0f, 336.0f, -1024.0f, true)));
    CHECK_FALSE(bot_find_detour(only.w->nav(), at_gap, kNexusA, dummy, &via));
}

TEST_CASE("bot sunder: a bot gets past its own team's Skeleton guarding the only way") {
    // A gap of 64 u, two characters' width with nothing to spare: the Skeleton must step aside.
    BotSim t(on_map(gap_map(260.0f, 324.0f, -1024.0f, false), 115.0f));
    const u32 slot = t.add_bot(kTeamCovenant);
    t.until(MatchPhase::Live);
    t.summon(slot, Vec3(-1000, -800, 0));
    // Both guard for the whole test: one in the gap, one out of the way.
    const Vec3 spots[2] = {Vec3(0, 292, 0), Vec3(-1000, -800, 0)};
    for (u32 k = 0; k < 2; ++k) {
        const u32 i = t.w->minions().dense_entity(k);
        MinionComponent& m = *t.w->minions().get(i);
        m.pm = pmove_spawn_state(spots[k] + Vec3(0, 0, 40));
        t.w->entities().at(i).origin = m.pm.origin;
        m.state = MinionState::Guard;
        m.goal = spots[k];
        m.end_tick = t.w->tick() + 64 * 200;
    }
    REQUIRE(t.w->nav().path_length(Vec3(-1000, 300, 0), kNexusA) > 0.0f);  // the gap is on the mesh
    t.until(MatchPhase::RiftPlanted, 100);
    CHECK(t.director.bot(slot).stats().stuck_reports == 0);
}

TEST_CASE("bot sunder: bots wait at a timed gate without counting as stuck, then go through") {
    // They asked the bots in front to step aside and jammed the doorway after it opened.
    BotSim t(on_map(btest::gated_map()));
    t.add_bots(5, 0);
    t.until(MatchPhase::Live);
    t.step(64 * 11);  // the gate opens 5 s into the round
    for (u32 slot = 0; slot < 5; ++slot) {
        CAPTURE(slot);
        CHECK(t.p(slot).pm.origin.x > kPartitionX + 48.0f);
        CHECK(t.director.bot(slot).stats().max_stuck_ticks < 128u);
    }
}

// ---- The fight ----

namespace {

// Each site has a Warden hold (a hint) 500 u west of its Nexus and, just beside it toward the room's middle line, a
// pillar (x 360..440, 340 u long): from the west it hides a pocket east of it that still sees the site.
const Vec3 kHoldA(300, 500, 0);
const Vec3 kThreats[2] = {Vec3(-300, 600, 0), Vec3(-300, 350, 0)};
const Vec3 kEye(0, 0, 60);

std::vector<u8> hold_map(bool pillars) {
    MapBuilder b = btest::sunder_room();
    if (pillars) {
        b.world_box(Vec3(360, 560, 0), Vec3(440, 900, 384));
        b.world_box(Vec3(360, -900, 0), Vec3(440, -560, 384));
    }
    btest::add_sunder_entities(b);
    btest::add_hint(b, btest::kHintCover, 2, kHoldA);
    btest::add_hint(b, btest::kHintCover, 2, Vec3(kHoldA.x, -kHoldA.y, 0));
    return btest::with_navmesh(b.build());
}

// A Warden bot at the hold of its site, and Covenant humans with wands at `enemies` (as seen from site A).
struct Holder : BotSim {
    u32 bot = 0;
    std::vector<u32> enemy;
    f32 side = 1.0f;  // -1: site B, the mirror image

    Holder(std::initializer_list<Vec3> enemies) : BotSim(on_map(hold_map(true))) {
        bot = add_bot(kTeamWardens);
        for (u32 i = 0; i < enemies.size(); ++i) enemy.push_back(add_human(kTeamCovenant));
        until(MatchPhase::Live);
        side = director.plan(kTeamWardens).hold_site[bot] == 'A' ? 1.0f : -1.0f;
        for (const u32 slot : enemy) hold(slot, "hex_wand");
        put(bot, mirrored(kHoldA));
        u32 i = 0;
        for (const Vec3 at : enemies) put(enemy[i++], mirrored(at));
        for (const u32 slot : enemy) p(slot).health = 100000.0f;
        p(bot).health = 100000.0f;  // it lives through the crossfire, to show what it does
    }
    Vec3 mirrored(Vec3 a) const { return Vec3(a.x, a.y * side, a.z); }
    // Whether within 3 s (the enemies aim at the holder and cast when `fire`) it stands out of every enemy's sight with
    // the site in view.
    bool hides(bool fire) {
        const Vec3 center = site(side > 0.0f ? 'A' : 'B').center;
        for (u32 t = 0; t < 64 * 3; ++t) {
            for (const u32 slot : enemy) look_at(slot, eye(bot), fire && t % 2 == 0 ? kButtonCast : 0);
            step();
            bool hidden = clear_line(eye(bot), center + kEye);
            for (const u32 slot : enemy) hidden = hidden && !clear_line(eye(slot), eye(bot));
            if (hidden) return true;
        }
        return false;
    }
};

}  // namespace

TEST_CASE("bot cover: out of every enemy's sight, the site in view, away from them; none in the open") {
    const BotSim t(on_map(hold_map(true)));
    const Vec3 threats[2] = {kThreats[0] + kEye, kThreats[1] + kEye};
    const Vec3 site = t.site('A').center;
    Vec3 cover;
    REQUIRE(bot_find_cover(*t.w, kHoldA, threats, 2, site, &cover));
    // A place to stand (a trace from inside a solid sees nothing), reachable from the hold.
    CHECK((t.w->collision().point_contents(cover + kEye) & grim::gbsp::kMaskPlayerSolid) == 0);
    CHECK(t.w->nav().path_length(kHoldA, cover) > 0.0f);
    CHECK(grim::length2d(cover - kHoldA) <= kCoverRange);
    CHECK(t.clear_line(cover + kEye, site + kEye));
    for (const Vec3& threat : threats) {
        CHECK_FALSE(t.clear_line(threat, cover + kEye));
        CHECK(grim::length2d(cover - threat) >= grim::length2d(kHoldA - threat));
    }
    const BotSim open(on_map(hold_map(false)));
    CHECK_FALSE(bot_find_cover(*open.w, kHoldA, threats, 2, site, &cover));
}

TEST_CASE("bot cover: a holder under fire from two enemies falls back out of their sight; not under fire it stays") {
    Holder crossfire({kThreats[0], kThreats[1]});
    CHECK(crossfire.hides(true));
    CHECK(crossfire.director.bot(crossfire.bot).goal() == BotGoal::Hold);
    Holder quiet({kThreats[0], kThreats[1]});
    CHECK_FALSE(quiet.hides(false));
    CHECK(quiet.director.sight(quiet.bot).visible[quiet.enemy[0]]);
}

TEST_CASE("bot fight: a bot with only a melee item left closes in on its target, round what is between them") {
    // Two Wardens with their daggers and the carrier once stood 130 u apart until the round ran out; others pushed
    // against a tomb between them.
    MapBuilder b = btest::sunder_room();
    b.world_box(Vec3(-48, -160, 0), Vec3(48, 160, 40));  // a tomb: seen over, not walked over
    btest::add_sunder_entities(b);
    BotSim t(on_map(btest::with_navmesh(b.build())));
    const u32 warden = t.add_bot(kTeamWardens);
    const u32 enemy = t.add_human(kTeamCovenant);
    t.until(MatchPhase::Live);
    for (const f32 distance : {200.0f, 600.0f}) {  // in the open, then across the tomb
        CAPTURE(distance);
        for (u32 i = 0; i < t.p(warden).inventory_count; ++i) {
            t.p(warden).spell.charges[i] = t.p(warden).spell.reserve[i] = 0;
        }
        const f32 y = distance > 300.0f ? 0.0f : 600.0f;
        t.put(warden, Vec3(distance * 0.5f, y, 0));
        t.put(enemy, Vec3(-distance * 0.5f, y, 0));
        t.p(enemy).health = 100000.0f;
        t.face(warden, 180.0f);
        for (u32 k = 0; k < 64 * 12 && t.health(enemy) == 100000.0f; ++k) t.step();
        CHECK(t.health(enemy) < 100000.0f);  // it got there and struck
        CHECK(t.director.bot(warden).stats().stuck_reports == 0);
    }
}

TEST_CASE("bot fight: with no enemy player in sight a bot shoots the enemy Skeletons it sees") {
    Holder t({Vec3(1800, 900, 0)});  // behind the holder, out of its view
    const Vec3 at = t.mirrored(Vec3(-250, 500, 0));
    t.summon(t.enemy[0], at);
    t.step(8);  // the sight refreshes every 6 ticks
    REQUIRE_FALSE(t.director.sight(t.bot).visible[t.enemy[0]]);
    for (u32 k = 0; k < 64 * 10 && t.minions_alive() > 0; ++k) t.step();
    CHECK(t.director.bot(t.bot).stats().casts > 0);
    CHECK(t.minions_alive() == 0);
}

TEST_CASE("bot fight: a carrier with the seed in its hand draws its wand to fight") {
    // It stood facing two Wardens until the round ran out.
    BotSim t;
    const u32 carrier = t.add_bot(kTeamCovenant);
    const u32 enemy = t.add_human(kTeamWardens);
    t.until(MatchPhase::Live);
    const SunderBot& bot = t.director.bot(carrier);
    for (u32 k = 0; k < 64 * 40 && bot.goal() != BotGoal::Plant; ++k) t.step();
    REQUIRE(bot.goal() == BotGoal::Plant);
    t.take(carrier, "rift_seed");
    t.put(carrier, Vec3(-600, 600, 0));
    t.put(enemy, Vec3(-200, 600, 0));
    t.face(carrier, 0.0f);
    t.perceive(8);  // it has seen the enemy
    const u32 casts = bot.stats().casts;
    for (u32 k = 0; k < 64 * 5 && bot.stats().casts == casts; ++k) {
        t.step();
        REQUIRE(bot.goal() == BotGoal::Plant);  // still the plant's carrier: the fight alone draws the wand
    }
    CHECK(bot.stats().casts > casts);
    CHECK(t.w->held_item(carrier)->name.view() != "rift_seed");
}

TEST_CASE("bot fight: a bot whose trigger is down when it draws a channelled item presses it again") {
    BotSim t;
    const u32 slot = t.add_bot(kTeamCovenant);
    const u32 enemy = t.add_human(kTeamWardens);
    t.until(MatchPhase::Live);
    REQUIRE(t.w->add_inventory_item(slot, t.id("chain_lightning_tome"), 64, 128) >= 0);
    t.take(slot, "chain_lightning_tome");
    PlayerComponent& p = t.p(slot);
    // Close enough that the bot's aim never leaves the enemy; the tome cannot cast for two seconds.
    t.put(slot, Vec3(-600, 600, 0));
    t.put(enemy, Vec3(-520, 600, 0));
    t.face(slot, 0.0f);
    t.perceive(8);
    p.spell.next_cast_tick = (t.w->tick() + 64 * 2) * kSubTicks;
    t.step(64);
    const f32 health = t.health(enemy);
    // As after the draw: the trigger down, no channel running, the tome ready for some time.
    p.spell.flags = static_cast<u8>(p.spell.flags | kSpellFlagPrimaryDown);
    p.spell.next_cast_tick = (t.w->tick() - 8) * kSubTicks;
    for (u32 k = 0; k < 32 && t.health(enemy) == health; ++k) t.step();
    CHECK(t.health(enemy) < health);  // it cast within half a second
}

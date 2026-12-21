// Sunder bots and the arsenal v2 (game/server/bot_utility.h, game/server/bot_arsenal.h, bots.md
// 10, arsenal-v2.md 6): the Sanctuary Rune when two hurt teammates are near and no enemy is; the
// Snare Glyph on the entrance of a held site; the Rime Rune in turns with fire where fire would go;
// an enemy Ice Wall across a bot's way is broken, not pushed against. What the bots know of walls,
// fields and glyphs is in tests/unit/spells/arsenal_b_test.cpp; that bots buy and use every new
// item in matches is the headless check (bot_matches.py, bots.md 8).
#include <doctest.h>

#include "bot_test_util.h"
#include "game/server/bot_sunder.h"
#include "game/server/bot_utility.h"
#include "game/server/sv_combat.h"

using namespace game;
using btest::BotSim;

namespace {

// The read-only context a brain thinks with, for a player the test moves itself.
struct Context {
    TeamPlan plan;
    TeamKnowledge know;
    BotSight sight;
    BotYield yield;

    BotContext of(BotSim& sim) {
        const SpellWorld* sw = sv_spell_world(*sim.w);
        return BotContext{*sim.w, sim.director.annotations(), sim.defs, sw ? &sw->spells : nullptr, plan, know, sight,
                          yield};
    }
};

// A human player (the test moves it) of `team` at `at` carrying `items`.
u32 add_carrier(BotSim& sim, const char* name, u8 team, Vec3 at, std::initializer_list<const char*> items) {
    const i32 slot = sim.w->add_player(name, team, false);
    REQUIRE(slot >= 0);
    const u32 s = static_cast<u32>(slot);
    stest::place(*sim.w, s, at);
    for (const char* item : items)
        REQUIRE(sim.w->add_inventory_item(s, static_cast<u16>(sim.items.find_id(item))) >= 0);
    return s;
}

}  // namespace

TEST_CASE("bot arsenal: a Sanctuary Rune goes between two hurt teammates while no enemy is near") {
    BotSim sim(btest::short_rules(), false, 7, false);
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    const u32 healer = add_carrier(sim, "healer", kTeamCovenant, Vec3(-700, 0, 40), {"sanctuary_rune"});
    const u32 a = add_carrier(sim, "a", kTeamCovenant, Vec3(-400, 200, 40), {});
    const u32 b = add_carrier(sim, "b", kTeamCovenant, Vec3(-400, -200, 40), {});
    const u32 enemy = add_carrier(sim, "enemy", kTeamWardens, Vec3(1800, 0, 40), {});
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    stest::place(*sim.w, healer, Vec3(-700, 0, 40));
    stest::place(*sim.w, a, Vec3(-400, 200, 40));
    stest::place(*sim.w, b, Vec3(-400, -200, 40));
    sim.w->player(a)->health = 50.0f;
    sim.w->player(b)->health = 60.0f;
    sim.step();
    Context c;
    const PlayerComponent& p = *sim.w->player(healer);
    BotThrowRequest req;
    REQUIRE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Execute, Vec3(), &req));
    CHECK(req.kind == UtilityKind::Heal);
    CHECK(grim::length2d(req.target - Vec3(-400, 0, 0)) < 32.0f);
    // An enemy in sight, or known near in the last 3 s: no heal.
    c.sight.visible[enemy] = true;
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Execute, Vec3(), &req));
    c.sight.visible[enemy] = false;
    c.know.enemy[enemy].pos = Vec3(-200, 0, 0);
    c.know.enemy[enemy].tick = sim.w->tick();
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Execute, Vec3(), &req));
    c.know.enemy[enemy] = EnemyInfo{};
    // One hurt teammate is not enough; an Easy bot throws none.
    sim.w->player(b)->health = 90.0f;
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Execute, Vec3(), &req));
    sim.w->player(b)->health = 60.0f;
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Easy, BotGoal::Execute, Vec3(), &req));
}

TEST_CASE("bot arsenal: a Warden holding a site puts its Snare Glyph on the site's entrance") {
    BotSim sim(btest::short_rules(), false, 7, false);
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    const BotSite& site = *sim.director.annotations().site('A');
    REQUIRE(site.route_count > 0);
    const u32 holder = add_carrier(sim, "holder", kTeamWardens, site.center + Vec3(250, 0, 40), {"snare_glyph"});
    add_carrier(sim, "enemy", kTeamCovenant, Vec3(-1800, 0, 40), {});
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    stest::place(*sim.w, holder, site.center + Vec3(250, 0, 40));
    sim.step();
    Context c;
    const PlayerComponent& p = *sim.w->player(holder);
    BotThrowRequest req;
    REQUIRE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Hold, site.center, &req));
    CHECK(req.kind == UtilityKind::Trap);
    // On the way in, not on the Nexus: toward the first route's staging point.
    const f32 from_centre = grim::length2d(req.target - site.center);
    CHECK(from_centre > 200.0f);
    CHECK(from_centre < 800.0f);
    CHECK(grim::length2d(req.target - site.route[0].stage) < grim::length2d(site.center - site.route[0].stage));
    // Not when the bot is not holding.
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Hunt, site.center, &req));
}

TEST_CASE("bot arsenal: a Warden carrying fire and frost throws them in turns where fire would go") {
    BotSim sim(btest::short_rules(), false, 7, false);
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    const BotSite& site = *sim.director.annotations().site('A');
    REQUIRE(site.plant_count > 0);
    const Vec3 spot = site.plant[0].pos;
    const u32 warden =
        add_carrier(sim, "warden", kTeamWardens, spot + Vec3(450, 0, 40), {"dragonfire_flask", "rime_rune"});
    const u32 enemy = add_carrier(sim, "enemy", kTeamCovenant, Vec3(-1800, 0, 40), {});
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    stest::place(*sim.w, warden, spot + Vec3(450, 0, 40));
    sim.step();
    Context c;
    c.know.enemy[enemy].pos = spot + Vec3(-100, 0, 0);
    c.know.enemy[enemy].tick = sim.w->tick();
    const PlayerComponent& p = *sim.w->player(warden);
    UtilityKind kinds[2] = {};
    for (u32 round = 0; round < 2; ++round) {
        BotThrowRequest req;
        REQUIRE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Hold, site.center, &req));
        CHECK(grim::length2d(req.target - spot) < 1.0f);
        kinds[round] = req.kind;
        ++sim.s().round_number;  // the next round: the other one first
    }
    sim.s().round_number -= 2;
    CHECK(kinds[0] != kinds[1]);
    CHECK((kinds[0] == UtilityKind::Fire || kinds[0] == UtilityKind::Frost));
    CHECK((kinds[1] == UtilityKind::Fire || kinds[1] == UtilityKind::Frost));
}

namespace {

// `caster` (a Warden the test drives, carrying `item`) raises its wall across the spawn door's far
// side (as the Barrier in bot_signature_test.cpp), pressing `button`; the wall.
BarrierComponent* raise_wall(BotSim& sim, u32 caster, const char* item, u16 button, Vec3 at) {
    REQUIRE(stest::select_item(*sim.w, static_cast<i32>(caster), item));
    stest::place(*sim.w, caster, Vec3(btest::kPartitionX + 400.0f, 0, 40));
    u32 command = 0;
    for (u32 t = 0; t < 64 && sim.w->barriers().size() == 0; ++t) {
        const grim::Angles a = grim::vec_to_angles(at - spell_eye(sim.w->player(caster)->pm));
        UserCmd cmd = stest::cmd(a.yaw, a.pitch, 0, 0, (t % 2) == 1 ? button : 0);
        cmd.command_number = ++command;
        cmd.tick = sim.w->tick();
        sim.w->set_player_cmd(caster, cmd);
        sim.step();
    }
    REQUIRE(sim.w->barriers().size() == 1);
    BarrierComponent* wall = nullptr;
    for (u32 i = 0; i < sim.w->entities().high_water() && !wall; ++i) wall = sim.w->barriers().get(i);
    REQUIRE(wall);
    // The caster out of the way, behind the middle wall.
    stest::place(*sim.w, caster, Vec3(600, -800, 40));
    sim.w->set_player_cmd(caster, stest::cmd(0.0f));
    return wall;
}

}  // namespace

TEST_CASE("bot arsenal: a bot breaks an enemy Ice Wall across its way that it can, else waits; never pushes") {
    BotSim sim(btest::short_rules(), false, 7, false);
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    const u32 caster =
        add_carrier(sim, "caster", kTeamWardens, Vec3(btest::kPartitionX + 400.0f, 0, 40), {"frostshard_staff"});
    const u32 bot = static_cast<u32>(sim.add("walker", kTeamCovenant));  // round 1: its wand
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    stest::place(*sim.w, bot, Vec3(btest::kPartitionX - 500.0f, -300.0f, 40.0f));
    const Vec3 at(btest::kPartitionX + 60.0f, 0.0f, 0.0f);
    BarrierComponent* wall = raise_wall(sim, caster, "frostshard_staff", kButtonAlt, at);
    const u32 raised = sim.w->tick();
    const u32 end = wall->end_tick;  // it stops blocking then and sinks away
    const u32 life = end - raised;
    // A wand breaks a wall that is half gone; a fresh Ice Wall (250) would outlast its casts.
    bool weakened = false;
    SUBCASE("half gone: broken") {
        wall->health = 110.0f;
        weakened = true;
    }
    SUBCASE("fresh: waited out") {}
    bool through = false;
    u32 gone = 0;
    u32 casts_while_standing = 0;
    for (u32 t = 0; t < 64 * 14 && !through; ++t) {
        const u32 casts = sim.director.bot(bot).stats().casts;
        sim.step();
        if (gone == 0 && (sim.w->barriers().size() == 0 || sim.w->tick() >= end)) gone = sim.w->tick();
        if (gone == 0) {
            casts_while_standing += sim.director.bot(bot).stats().casts - casts;
            CHECK(sim.w->player(bot)->pm.origin.x < at.x - 16.0f - 24.0f);  // never against it
        }
        through = sim.w->player(bot)->pm.origin.x > at.x + 24.0f;
    }
    REQUIRE(gone != 0);
    CHECK(through);
    CHECK(sim.director.bot(bot).stats().stuck_reports == 0);
    if (weakened) {
        CHECK(casts_while_standing >= 3);
        CHECK(gone - raised < life - seconds_to_ticks(1.0f));  // broken, not waited out
    } else {
        CHECK(casts_while_standing == 0);
        CHECK(gone - raised >= life);
    }
}

TEST_CASE("bot arsenal: a bot crouch-jumps an enemy Stone Bulwark across its way instead of waiting") {
    // Regression (headless match on Mirewood Abbey): a lone Warden waited behind a Bulwark for its
    // 25 s while the Rift erupted.
    BotSim sim(btest::short_rules(), false, 7, false);
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    const u32 caster =
        add_carrier(sim, "caster", kTeamWardens, Vec3(btest::kPartitionX + 400.0f, 0, 40), {"stone_bulwark"});
    const u32 bot = static_cast<u32>(sim.add("walker", kTeamCovenant));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    stest::place(*sim.w, bot, Vec3(btest::kPartitionX - 500.0f, -300.0f, 40.0f));
    const Vec3 at(btest::kPartitionX + 60.0f, 0.0f, 0.0f);
    const BarrierComponent* wall = raise_wall(sim, caster, "stone_bulwark", kButtonCast, at);
    REQUIRE(wall->walkable);
    const u32 end = wall->end_tick;
    bool through = false;
    for (u32 t = 0; t < 64 * 10 && !through; ++t) {
        sim.step();
        through = sim.w->player(bot)->pm.origin.x > wall->base.x + wall->half.x + 8.0f;
    }
    CHECK(through);
    CHECK(sim.w->tick() < end);  // over it, not waited out
    CHECK(sim.director.bot(bot).stats().stuck_reports == 0);
}

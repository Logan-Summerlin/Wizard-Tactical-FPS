// Sunder bots with archetypes (game/server/bot_signature.h, bots.md 9): they
// pick by role within the team's limit; a Warden Wizard raises its Barrier on
// the Covenant's approach when an enemy is known near its site; a Warlock
// throws the Hex Mark at an enemy it has not Marked yet; a Covenant bot
// throws its Grave Bell onto the target site as the execute starts; five a
// side with archetypes finish a match, Barriers and Marks included.
#include <doctest.h>

#include "bot_test_util.h"
#include "game/server/bot_signature.h"
#include "game/server/bot_sunder.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"
#include "game/shared/status.h"

using namespace game;
using btest::BotSim;

namespace {

constexpr u32 kTenSeconds = 64 * 10;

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

i32 archetype_id(const char* name) {
    const i32 id = sv_archetype_find(name);
    REQUIRE(id >= 0);
    return id;
}

// A human player (the test drives it) of `team` that bought `item` in the freeze time.
i32 add_buyer(BotSim& sim, const char* name, u8 team, const char* item) {
    const i32 slot = sim.w->add_player(name, team, false);
    REQUIRE(slot >= 0);
    if (item)
        sim.w->player_action(static_cast<u32>(slot), PlayerAction::Buy, static_cast<u16>(sim.items.find_id(item) + 1));
    return slot;
}

// Runs a cast the way the server would see the bot's command, the view turned at once.
template <typename Run>
void drive(BotSim& sim, u32 slot, u32 max_ticks, Run run) {
    f32 yaw = 0.0f;
    f32 pitch = 0.0f;
    u32 command = 0;
    for (u32 t = 0; t < max_ticks; ++t) {
        BotOutput out;
        f32 want_yaw = yaw;
        f32 want_pitch = pitch;
        const bool going = run(yaw, pitch, &want_yaw, &want_pitch, &out);
        yaw = want_yaw;
        pitch = want_pitch;
        out.cmd.command_number = ++command;
        out.cmd.tick = sim.w->tick();
        usercmd_set_angles(out.cmd, grim::Angles(pitch, yaw, 0.0f));
        sim.w->set_player_cmd(slot, out.cmd);
        sim.step();
        if (!going) return;
    }
}

}  // namespace

TEST_CASE("bot signatures: five a side pick by role, two of each archetype at most") {
    BotSim sim(btest::short_rules(), true, 7, true);
    u32 slots[10];
    for (u32 i = 0; i < 5; ++i) slots[i] = static_cast<u32>(sim.add("c", kTeamCovenant));
    for (u32 i = 5; i < 10; ++i) slots[i] = static_cast<u32>(sim.add("w", kTeamWardens));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    const i32 wizard = archetype_id("wizard");
    const i32 warlock = archetype_id("warlock");
    for (const u8 team : {kTeamCovenant, kTeamWardens}) {
        CAPTURE(team);
        CHECK(sv_archetype_team_count(*sim.w, team, wizard) == 2);
        CHECK(sv_archetype_team_count(*sim.w, team, warlock) == 2);
    }
    // The Covenant bots that lead the execute (even slots) throw the bolt; the others raise Barriers.
    CHECK(sim.w->player(slots[0])->archetype == static_cast<u32>(warlock + 1));
    CHECK(sim.w->player(slots[1])->archetype == static_cast<u32>(wizard + 1));
    CHECK(sim.w->player(slots[2])->archetype == static_cast<u32>(warlock + 1));
    CHECK(sim.w->player(slots[3])->archetype == static_cast<u32>(wizard + 1));
    CHECK(sim.w->player(slots[4])->archetype == 0);  // both full: the Classic loadout
    // Picks are closed in the Live phase: nothing more to ask for.
    Context c;
    for (const u32 s : slots) CHECK(bot_archetype_pick(c.of(sim), *sim.w->player(s), s) == 0);
}

TEST_CASE("bot signatures: with archetypes off the bots pick nothing and cast no signature") {
    BotSim sim;
    for (int i = 0; i < 2; ++i) sim.add("c", kTeamCovenant);
    for (int i = 0; i < 2; ++i) sim.add("w", kTeamWardens);
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    sim.step(64 * 20);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!sim.director.has_bot(slot)) continue;
        CHECK(sim.w->player(slot)->archetype == 0);
        CHECK(sim.director.bot(slot).stats().barriers == 0);
        CHECK(sim.director.bot(slot).stats().hex_marks == 0);
    }
}

TEST_CASE("bot signatures: a Warden Wizard raises its Barrier on the approach when an enemy is near its site") {
    BotSim sim(btest::short_rules(), false, 7, true);
    const i32 warden = add_buyer(sim, "warden", kTeamWardens, nullptr);
    const i32 enemy = add_buyer(sim, "enemy", kTeamCovenant, nullptr);
    sim.w->player_action(static_cast<u32>(warden), PlayerAction::Archetype,
                         static_cast<u16>(archetype_id("wizard") + 1));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    REQUIRE(sim.w->player(static_cast<u32>(warden))->signature_charges == 1);
    const Vec3 hold = btest::kNexusA + Vec3(150.0f, 150.0f, 40.0f);
    stest::place(*sim.w, static_cast<u32>(warden), hold);
    stest::place(*sim.w, static_cast<u32>(enemy), Vec3(-500.0f, 600.0f, 40.0f));
    Context c;
    const PlayerComponent& p = *sim.w->player(static_cast<u32>(warden));
    Vec3 at;
    // Nobody known near the site: no Barrier.
    CHECK_FALSE(bot_choose_barrier(c.of(sim), p, BotGoal::Hold, hold, &at));
    c.know.enemy[enemy].pos = Vec3(-500.0f, 600.0f, 0.0f);
    c.know.enemy[enemy].tick = sim.w->tick();
    c.know.enemy[enemy].seen = true;
    // A goal elsewhere (a retake, the plant) raises none either.
    CHECK_FALSE(bot_choose_barrier(c.of(sim), p, BotGoal::Retake, hold, &at));
    REQUIRE(bot_choose_barrier(c.of(sim), p, BotGoal::Hold, hold, &at));
    const BotSite& site = sim.director.annotations().nearest_site(hold);
    const Vec3 known = c.know.enemy[enemy].pos;
    CHECK(grim::length(at - known) < grim::length(site.center - known));  // between the site and the enemy
    CHECK(grim::length(at - site.center) < 1600.0f);
    // The cast: aim at the floor point, hold the key, release; the Barrier rises there.
    BotBarrierCaster caster;
    caster.start(at, sim.w->tick());
    drive(sim, static_cast<u32>(warden), BotBarrierCaster::kGiveUpTicks,
          [&](f32 yaw, f32 pitch, f32* want_yaw, f32* want_pitch, BotOutput* out) {
              return caster.run(c.of(sim), *sim.w->player(static_cast<u32>(warden)), yaw, pitch, want_yaw, want_pitch,
                                out);
          });
    CHECK(caster.raised() == 1);
    sim.step();
    REQUIRE(sim.w->barriers().size() == 1);
    CHECK(sim.w->player(static_cast<u32>(warden))->signature_charges == 0);
    for (u32 i = 0; i < sim.w->entities().high_water(); ++i) {
        const BarrierComponent* b = sim.w->barriers().get(i);
        if (!b) continue;
        CHECK(grim::length2d(b->base - at) < 96.0f);
        CHECK(sim.w->entities().at(i).team == kTeamWardens);
    }
    // No charge left: nothing more.
    CHECK_FALSE(bot_choose_barrier(c.of(sim), *sim.w->player(static_cast<u32>(warden)), BotGoal::Hold, hold, &at));
}

TEST_CASE("bot signatures: a Warlock wants the Hex Mark on an enemy it has not Marked") {
    BotSim sim(btest::short_rules(), false, 7, true);
    const i32 warlock = add_buyer(sim, "warlock", kTeamCovenant, nullptr);
    const i32 wizard = add_buyer(sim, "wizard", kTeamCovenant, nullptr);
    const i32 enemy = add_buyer(sim, "enemy", kTeamWardens, nullptr);
    sim.w->player_action(static_cast<u32>(warlock), PlayerAction::Archetype,
                         static_cast<u16>(archetype_id("warlock") + 1));
    sim.w->player_action(static_cast<u32>(wizard), PlayerAction::Archetype,
                         static_cast<u16>(archetype_id("wizard") + 1));
    Context c;
    // Not in the freeze time (no signature casts then).
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    CHECK_FALSE(bot_hex_mark_wanted(c.of(sim), *sim.w->player(static_cast<u32>(warlock)), static_cast<u32>(enemy)));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    const PlayerComponent& p = *sim.w->player(static_cast<u32>(warlock));
    CHECK(bot_hex_mark_wanted(c.of(sim), p, static_cast<u32>(enemy)));
    CHECK_FALSE(bot_hex_mark_wanted(c.of(sim), p, static_cast<u32>(wizard)));  // a teammate
    CHECK_FALSE(bot_hex_mark_wanted(c.of(sim), *sim.w->player(static_cast<u32>(wizard)), static_cast<u32>(enemy)));
    // Marked already: no second bolt.
    PlayerComponent& q = *sim.w->player(static_cast<u32>(enemy));
    q.status_end_tick[kStatusMarked] = sim.w->tick() + 64;
    CHECK_FALSE(bot_hex_mark_wanted(c.of(sim), p, static_cast<u32>(enemy)));
}

TEST_CASE("bot signatures: a Covenant bot throws its Grave Bell onto the site as the execute starts") {
    BotSim sim(btest::short_rules(), false, 7, false);
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 30));
    const i32 slot = add_buyer(sim, "bell", kTeamCovenant, nullptr);
    sim.step();
    sim.w->player_action(static_cast<u32>(slot), PlayerAction::Buy,
                         static_cast<u16>(sim.items.find_id("grave_bell") + 1));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    const BotSite& site = *sim.director.annotations().site('A');
    const Vec3 from = site.center + Vec3(-900.0f, 200.0f, 40.0f);
    stest::place(*sim.w, static_cast<u32>(slot), from);
    sim.step();
    Context c;
    c.plan.play.site = 'A';
    c.plan.execute_tick = sim.w->tick() + 64;
    const PlayerComponent& p = *sim.w->player(static_cast<u32>(slot));
    BotThrowRequest req;
    // Before the execute: not yet.
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Execute, site.center, &req));
    c.plan.execute_tick = sim.w->tick();
    // An easy bot throws only fog.
    CHECK_FALSE(bot_choose_throw(c.of(sim), p, BotDifficulty::Easy, BotGoal::Execute, site.center, &req));
    REQUIRE(bot_choose_throw(c.of(sim), p, BotDifficulty::Normal, BotGoal::Execute, site.center, &req));
    CHECK(req.kind == UtilityKind::Summon);
    CHECK(grim::length2d(req.target - site.center) < 1.0f);
    // Thrown: two Skeletons rise near the site.
    BotThrower thrower;
    thrower.start(req, sim.w->tick());
    drive(sim, static_cast<u32>(slot), BotThrower::kThrowGiveUpTicks,
          [&](f32 yaw, f32 pitch, f32* want_yaw, f32* want_pitch, BotOutput* out) {
              return thrower.run(c.of(sim), *sim.w->player(static_cast<u32>(slot)), yaw, pitch, want_yaw, want_pitch,
                                 out);
          });
    CHECK(thrower.thrown(UtilityKind::Summon) == 1);
    for (u32 t = 0; t < 64 * 4 && sim.w->minions().size() == 0; ++t) sim.step();
    REQUIRE(sim.w->minions().size() == 2);
    for (u32 i = 0; i < sim.w->entities().high_water(); ++i) {
        const MinionComponent* m = sim.w->minions().get(i);
        if (m) CHECK(grim::length2d(m->pm.origin - site.center) < 450.0f);
    }
}

TEST_CASE("bot signatures: five a side with archetypes finish a match; Barriers rise and Marks land") {
    // Seed 9: a match of nearly five minutes. In a very short one (seed 7: 97 s, 12 casts) every Mark can miss.
    BotSim sim(btest::short_rules(), true, 9, true);
    for (int i = 0; i < 5; ++i) sim.add("c", kTeamCovenant);
    for (int i = 0; i < 5; ++i) sim.add("w", kTeamWardens);
    u32 marked_ticks = 0;
    for (u32 t = 0; t < 64 * 60 * 12 && sim.s().phase != MatchPhase::MatchEnd; ++t) {
        sim.step();
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = sim.w->player(slot);
            if (p && p->alive && status_active(p->status_end_tick, kStatusMarked, sim.w->tick())) ++marked_ticks;
        }
    }
    REQUIRE(sim.s().phase == MatchPhase::MatchEnd);
    u32 barriers = 0;
    u32 marks = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!sim.director.has_bot(slot)) continue;
        const BotRunStats& st = sim.director.bot(slot).stats();
        CAPTURE(slot);
        CHECK(st.stuck_reports == 0);
        barriers += st.barriers;
        marks += st.hex_marks;
    }
    CHECK(sim.max_stuck_ticks() < kTenSeconds);
    CHECK(barriers > 0);
    CHECK(marks > 0);
    CHECK(marked_ticks > 0);
}

TEST_CASE("bot signatures: a bot whose way a Barrier blocks waits for it without counting as stuck") {
    // Regression (headless match, seed 1007): a Covenant bot walked into its teammate's Barrier, which
    // the navmesh does not know, for the Barrier's 10 s and was reported stuck.
    BotSim sim(btest::short_rules(), false, 7, true);
    const i32 wizard = add_buyer(sim, "wizard", kTeamCovenant, nullptr);
    const u32 bot = static_cast<u32>(sim.add("walker", kTeamCovenant));
    sim.w->player_action(static_cast<u32>(wizard), PlayerAction::Archetype,
                         static_cast<u16>(archetype_id("wizard") + 1));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    REQUIRE(sim.w->player(static_cast<u32>(wizard))->signature_charges == 1);
    // The Barrier rises right in front of the spawn door's far side (no room for a hull between it and
    // the partition), across the way of the bot (still in the spawn room).
    stest::place(*sim.w, static_cast<u32>(wizard), Vec3(btest::kPartitionX + 400.0f, 0.0f, 40.0f));
    stest::place(*sim.w, bot, Vec3(btest::kPartitionX - 500.0f, -300.0f, 40.0f));
    const Vec3 at(btest::kPartitionX + 60.0f, 0.0f, 0.0f);
    Context c;
    BotBarrierCaster caster;
    caster.start(at, sim.w->tick());
    drive(sim, static_cast<u32>(wizard), BotBarrierCaster::kGiveUpTicks,
          [&](f32 yaw, f32 pitch, f32* want_yaw, f32* want_pitch, BotOutput* out) {
              return caster.run(c.of(sim), *sim.w->player(static_cast<u32>(wizard)), yaw, pitch, want_yaw, want_pitch,
                                out);
          });
    REQUIRE(caster.raised() == 1);
    sim.step();
    REQUIRE(sim.w->barriers().size() == 1);
    // While it stands the bot cannot pass; it waits, and goes through once the Barrier is gone.
    bool reached = false;
    f32 furthest = -1.0e9f;
    for (u32 t = 0; t < 64 * 8 && sim.w->barriers().size() > 0; ++t) {
        sim.step();
        const f32 x = sim.w->player(bot)->pm.origin.x;
        reached = reached || x > btest::kPartitionX - 100.0f;
        furthest = grim::max(furthest, x);
    }
    CHECK(reached);
    CHECK(furthest < at.x);
    CHECK(sim.director.bot(bot).stats().max_stuck_ticks < 128u);
    CHECK(sim.director.bot(bot).stats().stuck_reports == 0);
    bool through = false;
    for (u32 t = 0; t < 64 * 12 && !through; ++t) {
        sim.step();
        through = sim.w->player(bot)->pm.origin.x > btest::kPartitionX + 200.0f;
    }
    CHECK(through);
}

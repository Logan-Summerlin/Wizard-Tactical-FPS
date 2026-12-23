// The bots' spells beyond the wand (game/server/bot_utility.h, bot_arsenal.h, bot_signature.h): the throw solver; when
// a bot throws which utility; archetype picks, the Barrier and the Hex Mark; what it does at a wall across its way.
#include <doctest.h>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"
#include "game/server/bot_signature.h"
#include "game/server/bot_utility.h"
#include "game/shared/projectile.h"
#include "game/shared/thrown.h"

using namespace game;
using btest::BotSim;
using btest::Context;
using btest::kNexusA;
using btest::kPartitionX;
using btest::Vec3;

namespace {

btest::BotSimOptions with_archetypes(u64 seed = 7) {
    btest::BotSimOptions o;
    o.archetypes = true;
    o.seed = seed;
    return o;
}

struct World : BotSim {
    using BotSim::BotSim;

    // The throw a Normal bot in the place of `slot` would make.
    bool chooses(Context& c, u32 slot, BotGoal goal, Vec3 site, BotThrowRequest* req,
                 BotDifficulty d = BotDifficulty::Normal) {
        return bot_choose_throw(c.of(*this), p(slot), d, goal, site, req);
    }
    void pick(u32 slot, const char* archetype) {
        REQUIRE(sv_archetype_find(archetype) >= 0);
        w->player_action(slot, PlayerAction::Archetype, static_cast<u16>(sv_archetype_find(archetype) + 1));
    }
    // Runs `caster` (a BotThrower or BotBarrierCaster) for `slot` the way the server would see the bot's commands, the
    // view turned at once.
    template <typename Caster>
    void drive(Context& c, u32 slot, Caster& caster, u32 max_ticks) {
        f32 yaw = 0.0f, pitch = 0.0f;
        bool going = true;
        for (u32 t = 0; t < max_ticks && going; ++t) {
            BotOutput out;
            f32 want_yaw = yaw, want_pitch = pitch;
            going = caster.run(c.of(*this), p(slot), yaw, pitch, &want_yaw, &want_pitch, &out);
            yaw = want_yaw;
            pitch = want_pitch;
            usercmd_set_angles(out.cmd, grim::Angles(pitch, yaw, 0.0f));
            cmds[slot] = out.cmd;
            step();
        }
        cmds[slot] = UserCmd();
    }
    BarrierComponent& barrier(EntityHandle* h = nullptr) {
        REQUIRE(w->barriers().size() == 1);
        const u32 i = w->barriers().dense_entity(0);
        if (h) *h = w->entities().handle_of(i);
        return *w->barriers().get(i);
    }
};

}  // namespace

TEST_CASE("bot utility: the solver's throws go off where they aim") {
    const World t;
    CHECK(utility_kind(t.def("fog_scroll").cast[0]) == UtilityKind::Fog);
    CHECK(utility_kind(t.def("sunburst_rune").cast[0]) == UtilityKind::Flash);
    CHECK(utility_kind(t.def("dragonfire_flask").cast[0]) == UtilityKind::Fire);
    CHECK(utility_kind(t.def("thunder_rune").cast[0]) == UtilityKind::Blast);
    CHECK(utility_kind(t.def("fireball_staff").cast[0]) == UtilityKind::None);
    t.sw->trace.use_live();
    const Vec3 eye(-900, 600, 64);  // open floor under a 384 u ceiling
    for (const char* name : {"fog_scroll", "sunburst_rune", "dragonfire_flask", "thunder_rune", "rime_rune"}) {
        const CastDef& cd = t.def(name).cast[0];
        const f32 g = projectile_gravity(cd, t.w->move_vars().gravity);
        auto aim_at = [&](f32 distance, ThrowAim* aim) {
            return bot_aim_throw(t.sw->trace, cd, g, eye, Vec3(eye.x + distance, eye.y, 0.0f), 160.0f, 96.0f,
                                 t.w->tick(), kNoEntity, aim);
        };
        ThrowAim aim;
        for (const f32 d : {250.0f, 500.0f, 900.0f}) {
            INFO(std::string(name) << " at " << d << " u");
            REQUIRE(aim_at(d, &aim));
            CHECK(grim::length2d(aim.lands - Vec3(eye.x + d, eye.y, 0.0f)) <= 160.0f);
            // The aim it returns flies there again (the flight the server runs).
            const Vec3 dir = grim::angles_forward(grim::Angles(aim.pitch, aim.yaw, 0.0f));
            const f32 v = cd.speed * cd.thrown.strength[static_cast<u32>(aim.strength)];
            const ThrownBody body = thrown_launch(eye, dir, v, Vec3(), g, t.w->tick() * kSubTicks);
            Vec3 again;
            REQUIRE(thrown_simulate(t.sw->trace, cd.thrown, g, body, t.w->tick(), kNoEntity, &again));
            CHECK(grim::bit_equal(again, aim.lands));
        }
        // Beyond a long throw under this ceiling (the Rime Rune, without gravity, flies straight at the point).
        if (g > 0.0f) CHECK_FALSE(aim_at(2800.0f, &aim));
    }
}

TEST_CASE("bot utility: a Sanctuary Rune goes between two hurt teammates while no enemy is near") {
    World t;
    const u32 healer = t.add_human(kTeamCovenant), a = t.add_human(kTeamCovenant), b = t.add_human(kTeamCovenant);
    const u32 enemy = t.add_human(kTeamWardens);
    t.until(MatchPhase::Live);
    REQUIRE(t.w->add_inventory_item(healer, t.id("sanctuary_rune")) >= 0);
    t.put(healer, Vec3(-700, 0, 0));
    t.put(a, Vec3(-400, 200, 0));
    t.put(b, Vec3(-400, -200, 0));
    t.p(a).health = 50.0f;
    t.p(b).health = 60.0f;
    t.step();
    Context c;
    BotThrowRequest req;
    REQUIRE(t.chooses(c, healer, BotGoal::Execute, Vec3(), &req));
    CHECK(req.kind == UtilityKind::Heal);
    CHECK(grim::length2d(req.target - Vec3(-400, 0, 0)) < 32.0f);
    c.sight.visible[enemy] = true;
    CHECK_FALSE(t.chooses(c, healer, BotGoal::Execute, Vec3(), &req));
    c.sight.visible[enemy] = false;
    c.knows(t, enemy, Vec3(-200, 0, 0));
    CHECK_FALSE(t.chooses(c, healer, BotGoal::Execute, Vec3(), &req));
    c.know.enemy[enemy] = EnemyInfo{};
    CHECK_FALSE(t.chooses(c, healer, BotGoal::Execute, Vec3(), &req, BotDifficulty::Easy));
    t.p(b).health = 90.0f;  // one hurt teammate is not enough
    CHECK_FALSE(t.chooses(c, healer, BotGoal::Execute, Vec3(), &req));
}

TEST_CASE("bot utility: a Warden puts its Snare Glyph on the entrance, and throws fire and frost in turns") {
    World t;
    const u32 warden = t.add_human(kTeamWardens);
    const u32 enemy = t.add_human(kTeamCovenant);
    t.until(MatchPhase::Live);
    const BotSite& site = t.site('A');
    t.put(warden, site.center + Vec3(250, 0, 0));
    REQUIRE(t.w->add_inventory_item(warden, t.id("snare_glyph")) >= 0);
    t.step();
    Context c;
    BotThrowRequest req;
    REQUIRE(t.chooses(c, warden, BotGoal::Hold, site.center, &req));
    CHECK(req.kind == UtilityKind::Trap);
    // On the way in, toward the first route's staging point, not on the Nexus.
    CHECK(grim::length2d(req.target - site.center) > 200.0f);
    CHECK(grim::length2d(req.target - site.center) < 800.0f);
    CHECK(grim::length2d(req.target - site.route[0].stage) < grim::length2d(site.center - site.route[0].stage));
    CHECK_FALSE(t.chooses(c, warden, BotGoal::Hunt, site.center, &req));

    REQUIRE(
        t.w->remove_inventory_item(warden, static_cast<u32>(t.w->find_inventory_item(warden, t.id("snare_glyph")))));
    REQUIRE(t.w->add_inventory_item(warden, t.id("dragonfire_flask")) >= 0);
    REQUIRE(t.w->add_inventory_item(warden, t.id("rime_rune")) >= 0);
    REQUIRE(site.plant_count > 0);
    const Vec3 spot = site.plant[0].pos;
    t.put(warden, spot + Vec3(450, 0, 0));
    t.step();
    c.knows(t, enemy, spot + Vec3(-100, 0, 0));
    bool fire = false, frost = false;
    for (int round = 0; round < 2; ++round, ++t.s().round_number) {
        REQUIRE(t.chooses(c, warden, BotGoal::Hold, site.center, &req));
        CHECK(grim::length2d(req.target - spot) < 1.0f);
        fire |= req.kind == UtilityKind::Fire;
        frost |= req.kind == UtilityKind::Frost;
    }
    CHECK(fire);
    CHECK(frost);
}

TEST_CASE("bot utility: a Covenant bot throws its Grave Bell onto the site as the execute starts") {
    World t;
    const u32 slot = t.add_human(kTeamCovenant);
    t.until(MatchPhase::Live);
    const Vec3 center = t.site('A').center;
    t.put(slot, center + Vec3(-900, 200, 0));
    REQUIRE(t.w->add_inventory_item(slot, t.id("grave_bell")) >= 0);
    t.step();
    Context c;
    c.plan.play.site = 'A';
    c.plan.execute_tick = t.w->tick() + 64;
    BotThrowRequest req;
    CHECK_FALSE(t.chooses(c, slot, BotGoal::Execute, center, &req));
    c.plan.execute_tick = t.w->tick();
    CHECK_FALSE(t.chooses(c, slot, BotGoal::Execute, center, &req, BotDifficulty::Easy));  // it throws only fog
    REQUIRE(t.chooses(c, slot, BotGoal::Execute, center, &req));
    CHECK(req.kind == UtilityKind::Summon);
    CHECK(grim::length2d(req.target - center) < 1.0f);
    BotThrower thrower;
    thrower.start(req, t.w->tick());
    t.drive(c, slot, thrower, BotThrower::kThrowGiveUpTicks);
    CHECK(thrower.thrown(UtilityKind::Summon) == 1);
    for (u32 k = 0; k < 64 * 4 && t.minions_alive() == 0; ++k) t.step();
    REQUIRE(t.minions_alive() == 2);
    for (u32 k = 0; k < 2; ++k) {
        const u32 m = t.w->minions().dense_entity(k);
        CHECK(grim::length2d(t.w->entities().at(m).origin - center) < 450.0f);
    }
}

// ---- Signatures ----

TEST_CASE("bot signatures: five a side pick by role, two of each archetype at most") {
    World t(with_archetypes());
    t.add_bots(5, 5);
    t.until(MatchPhase::Live);
    const u32 wizard = static_cast<u32>(sv_archetype_find("wizard")) + 1;
    const u32 warlock = static_cast<u32>(sv_archetype_find("warlock")) + 1;
    u32 of_wardens[3] = {};
    for (u32 slot = 0; slot < 10; ++slot) {
        CAPTURE(slot);
        // The Covenant bots that lead the execute (even slots) throw the bolt, the others raise Barriers; both are full
        // for the fifth.
        const u32 role = slot == 4 ? 0 : slot % 2 == 0 ? warlock : wizard;
        if (slot < 5) CHECK(t.p(slot).archetype == role);
        if (slot >= 5) ++of_wardens[t.p(slot).archetype];
        Context c;
        CHECK(bot_archetype_pick(c.of(t), t.p(slot), slot) == 0);  // picks are closed in the Live phase
    }
    CHECK(of_wardens[wizard] == 2);
    CHECK(of_wardens[warlock] == 2);
}

TEST_CASE("bot signatures: five a side with archetypes finish a match; Barriers rise and Marks land") {
    World t(with_archetypes(9));  // a match of nearly five minutes
    t.add_bots(5, 5);
    u32 marked_ticks = 0;
    for (u32 k = 0; k < 64 * 60 * 12 && t.s().phase != MatchPhase::MatchEnd; ++k) {
        t.step();
        for (u32 slot = 0; slot < 10; ++slot) marked_ticks += t.p(slot).alive && t.has(slot, kStatusMarked) ? 1u : 0u;
    }
    REQUIRE(t.s().phase == MatchPhase::MatchEnd);
    t.check_not_stuck();
    u32 barriers = 0, marks = 0;
    for (u32 slot = 0; slot < 10; ++slot) {
        barriers += t.director.bot(slot).stats().barriers;
        marks += t.director.bot(slot).stats().hex_marks;
    }
    CHECK(barriers > 0);
    CHECK(marks > 0);
    CHECK(marked_ticks > 0);
}

TEST_CASE("bot signatures: a Warden Wizard raises its Barrier on the approach when an enemy is near its site") {
    World t(with_archetypes());
    const u32 warden = t.add_human(kTeamWardens);
    const u32 enemy = t.add_human(kTeamCovenant);
    t.pick(warden, "wizard");
    t.until(MatchPhase::Live);
    const Vec3 hold = kNexusA + Vec3(150, 150, 40), known(-500, 600, 0);
    t.put(warden, kNexusA + Vec3(150, 150, 0));
    t.put(enemy, known);
    Context c;
    Vec3 at;
    CHECK_FALSE(bot_choose_barrier(c.of(t), t.p(warden), BotGoal::Hold, hold, &at));  // nobody known near the site
    c.knows(t, enemy, known);
    CHECK_FALSE(bot_choose_barrier(c.of(t), t.p(warden), BotGoal::Retake, hold, &at));
    REQUIRE(bot_choose_barrier(c.of(t), t.p(warden), BotGoal::Hold, hold, &at));
    const Vec3 center = t.site('A').center;
    CHECK(grim::length(at - known) < grim::length(center - known));  // between the site and the enemy
    CHECK(grim::length(at - center) < 1600.0f);
    // The cast: aim at the floor point, hold the key, release; the Barrier rises there.
    BotBarrierCaster caster;
    caster.start(at, t.w->tick());
    t.drive(c, warden, caster, BotBarrierCaster::kGiveUpTicks);
    CHECK(caster.raised() == 1);
    t.step();
    EntityHandle wall;
    CHECK(grim::length2d(t.barrier(&wall).base - at) < 96.0f);
    CHECK(t.w->entity(wall)->team == kTeamWardens);
    CHECK_FALSE(bot_choose_barrier(c.of(t), t.p(warden), BotGoal::Hold, hold, &at));  // no charge left
}

TEST_CASE("bot signatures: a Warlock wants the Hex Mark on an enemy it has not Marked") {
    World t(with_archetypes());
    const u32 warlock = t.add_human(kTeamCovenant), wizard = t.add_human(kTeamCovenant);
    const u32 enemy = t.add_human(kTeamWardens);
    t.pick(warlock, "warlock");
    t.pick(wizard, "wizard");
    Context c;
    const auto wants = [&](u32 slot, u32 target) { return bot_hex_mark_wanted(c.of(t), t.p(slot), target); };
    t.until(MatchPhase::FreezeTime);
    CHECK_FALSE(wants(warlock, enemy));  // no signature casts in the freeze time
    t.until(MatchPhase::Live);
    CHECK(wants(warlock, enemy));
    CHECK_FALSE(wants(warlock, wizard));
    CHECK_FALSE(wants(wizard, enemy));
    t.p(enemy).status_end_tick[kStatusMarked] = t.w->tick() + 64;
    CHECK_FALSE(wants(warlock, enemy));
}

// ---- A wall across the way ----

namespace {

// A Covenant bot on its way through the spawn door, the wall that `caster` raises with `item` just beyond it.
struct WalledDoor : World {
    const Vec3 at{kPartitionX + 60.0f, 0.0f, 0.0f};
    u32 bot = 0;
    BarrierComponent* wall = nullptr;

    WalledDoor(u8 caster_team, const char* item, u16 button, const btest::BotSimOptions& o = {}) : World(o) {
        const u32 caster = add_human(caster_team);
        if (!item) pick(caster, "wizard");
        bot = add_bot(kTeamCovenant);  // round 1: its wand
        until(MatchPhase::Live);
        put(bot, Vec3(kPartitionX - 500, -300, 0));
        if (item) {
            REQUIRE(w->add_inventory_item(caster, id(item)) >= 0);
            hold(caster, item);
        }
        put(caster, Vec3(kPartitionX + 400, 0, 0));
        for (u32 t = 0; t < 64 && w->barriers().size() == 0; ++t) {
            look_at(caster, at, (t % 2) == 1 ? button : 0);
            step();
        }
        wall = &barrier();
        put(caster, Vec3(300, 0, 0));  // out of sight, behind the middle wall
        cmds[caster] = UserCmd();
    }
    // Runs until the bot is beyond the wall (or `seconds` passed); counts its casts while the wall stood.
    u32 walk_through(u32 seconds, u32* gone) {
        const u32 end = wall->end_tick;  // it stops blocking then and sinks away
        u32 casts = 0;
        for (u32 t = 0; t < 64 * seconds && p(bot).pm.origin.x <= at.x + 24.0f; ++t) {
            const u32 before = director.bot(bot).stats().casts;
            step();
            if (*gone == 0 && (w->barriers().size() == 0 || w->tick() >= end)) *gone = w->tick();
            if (*gone != 0) continue;
            casts += director.bot(bot).stats().casts - before;
            CHECK(p(bot).pm.origin.x < at.x - 16.0f - 24.0f);  // never against it
        }
        CHECK(p(bot).pm.origin.x > at.x + 24.0f);
        CHECK(director.bot(bot).stats().stuck_reports == 0);
        CHECK(director.bot(bot).stats().max_stuck_ticks < 128);
        return casts;
    }
};

}  // namespace

TEST_CASE("bot walls: a bot breaks an enemy Ice Wall that it can, waits for a fresh one or its team's Barrier") {
    // A wand breaks a wall that is half gone; a fresh one (250) would outlast its casts.
    for (const bool weakened : {true, false}) {
        CAPTURE(weakened);
        WalledDoor t(kTeamWardens, "frostshard_staff", kButtonAlt);
        if (weakened) t.wall->health = 110.0f;
        const u32 end = t.wall->end_tick;
        u32 gone = 0;
        const u32 casts = t.walk_through(14, &gone);
        CHECK((casts >= 3) == weakened);
        CHECK((gone < end - 64) == weakened);
        if (!weakened) CHECK(casts == 0);
    }
    // Its own team's Barrier, which the navmesh does not know, stands for 10 s.
    WalledDoor own(kTeamCovenant, nullptr, kButtonSpell, with_archetypes());
    u32 gone = 0;
    CHECK(own.walk_through(20, &gone) == 0);
}

TEST_CASE("bot walls: a bot crouch-jumps an enemy Stone Bulwark across its way instead of waiting 25 s") {
    WalledDoor t(kTeamWardens, "stone_bulwark", kButtonCast);
    REQUIRE(t.wall->walkable);
    const u32 end = t.wall->end_tick;
    const f32 beyond = t.wall->base.x + t.wall->half.x + 8.0f;
    for (u32 k = 0; k < 64 * 10 && t.p(t.bot).pm.origin.x <= beyond; ++k) t.step();
    CHECK(t.p(t.bot).pm.origin.x > beyond);
    CHECK(t.w->tick() < end);
    CHECK(t.director.bot(t.bot).stats().stuck_reports == 0);
}

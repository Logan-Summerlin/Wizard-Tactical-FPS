// What the Sunder bots notice and how human-like they fight (bots.md 3, 5; the 2026-12-16
// playtest): a bot turns toward footsteps and casts it hears and toward an enemy that hits it;
// a cast carries as far as its item's sound; Wardens do not walk into a held site to Seal unless
// the clock says so; triggers are pressed at human rates and the aim never rests on a target.
#include <doctest.h>

#include <cmath>

#include "bot_test_util.h"

using namespace game;
using btest::BotSim;

namespace {

// Runs `n` ticks: the director and the bots as sv_frame does, the human `slot` with `c`.
void step_with(BotSim& sim, u32 slot, UserCmd c, u32 n = 1) {
    static u32 number = 0;
    for (u32 t = 0; t < n; ++t) {
        c.command_number = ++number;
        c.tick = sim.w->tick();
        sim.w->set_player_cmd(slot, c);
        sim.step();
    }
}

// Runs `n` ticks with only the human acting: the director perceives, no bot thinks (stands still).
void human_only(BotSim& sim, u32 slot, UserCmd c, u32 n = 1) {
    static u32 number = 0;
    for (u32 t = 0; t < n; ++t) {
        c.command_number = ++number;
        c.tick = sim.w->tick();
        sim.w->set_player_cmd(slot, c);
        sim.director.update(*sim.w);
        sim.w->run_tick();
    }
}

f32 view_yaw(const GameWorld& w, u32 slot) { return usercmd_angles(w.player(slot)->last_cmd).yaw; }

f32 yaw_to(const GameWorld& w, u32 from, u32 to) {
    const Vec3 d = w.player(to)->pm.origin - w.player(from)->pm.origin;
    return std::atan2(d.y, d.x) * 180.0f / grim::kPi;
}

f32 angle_off(f32 a, f32 b) {
    f32 d = std::fmod(a - b + 540.0f, 360.0f) - 180.0f;
    return std::fabs(d);
}

void blind(GameWorld& w, u32 slot) { w.player(slot)->status_end_tick[kStatusBlind] = w.tick() + 64 * 60; }

// A Warden bot and a Covenant human, live, the bot blinded (hearing only), both placed.
struct Listener {
    BotSim sim;
    u32 bot = 0;
    u32 human = 0;
    explicit Listener(Vec3 bot_at, Vec3 human_at) {
        bot = static_cast<u32>(sim.add("listener", kTeamWardens));
        human = static_cast<u32>(sim.w->add_player("enemy", kTeamCovenant, false));
        REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
        stest::place(*sim.w, bot, bot_at);
        stest::place(*sim.w, human, human_at);
        blind(*sim.w, bot);
    }
};

}  // namespace

TEST_CASE("bot hearing: a bot turns toward the footsteps of an enemy it cannot see") {
    // The bot walks east to its hold, looking where it goes; the enemy is behind it, to the west.
    Listener l(Vec3(-500, 700, 40), Vec3(-1100, 700, 40));
    GameWorld& w = *l.sim.w;
    // The enemy stands still: nothing to hear.
    step_with(l.sim, l.human, stest::cmd(90.0f), 64);
    CHECK(l.sim.director.sight(l.bot).alert.tick == 0);
    // It runs north and south: footsteps within 1,100 u.
    // Once it has heard them (and after its reaction time), it keeps looking toward the enemy (within
    // the hearing error).
    const u32 settle = seconds_to_ticks(l.sim.defs.skill(BotDifficulty::Normal).reaction) + 32;
    u32 heard_at = 0;
    u32 facing = 0;
    u32 looked = 0;
    for (u32 t = 0; t < 64 * 3; ++t) {
        const f32 yaw = (t / 48) % 2 == 0 ? -90.0f : 90.0f;
        step_with(l.sim, l.human, stest::cmd(yaw, 0.0f, 127));
        const BotAlert& a = l.sim.director.sight(l.bot).alert;
        if (!heard_at && a.tick != 0 && a.slot == static_cast<grim::i8>(l.human)) heard_at = w.tick();
        if (!heard_at || w.tick() < heard_at + settle) continue;  // placing the sound, then turning
        ++looked;
        if (angle_off(view_yaw(w, l.bot), yaw_to(w, l.bot, l.human)) < 25.0f) ++facing;
    }
    REQUIRE(heard_at);
    REQUIRE(looked > 64);
    CHECK(facing * 10 >= looked * 9);
}

TEST_CASE("bot hearing: placing a sound takes the bot's reaction time before it turns") {
    Listener l(Vec3(-500, 700, 40), Vec3(-1100, 700, 40));
    GameWorld& w = *l.sim.w;
    const u32 reaction = seconds_to_ticks(l.sim.defs.skill(BotDifficulty::Normal).reaction);
    u32 heard_at = 0;
    for (u32 t = 0; t < 64 * 2 && !heard_at; ++t) {
        step_with(l.sim, l.human, stest::cmd(90.0f, 0.0f, 127));
        const BotAlert& a = l.sim.director.sight(l.bot).alert;
        if (a.tick != 0 && a.slot == static_cast<grim::i8>(l.human)) heard_at = w.tick();
    }
    REQUIRE(heard_at);
    // Until the reaction time has passed the bot still looks where it walks (east), away from the enemy.
    step_with(l.sim, l.human, stest::cmd(90.0f, 0.0f, 127), reaction * 3 / 4);
    CHECK(angle_off(view_yaw(w, l.bot), yaw_to(w, l.bot, l.human)) > 60.0f);
}

TEST_CASE("bot hearing: a cast carries as far as its item's sound (the Warden Wand: 1,800 u)") {
    for (const f32 distance : {1700.0f, 1900.0f}) {
        CAPTURE(distance);
        BotSim sim;
        const u32 bot = static_cast<u32>(sim.add("listener", kTeamCovenant));
        const u32 human = static_cast<u32>(sim.w->add_player("caster", kTeamWardens, false));
        REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
        GameWorld& w = *sim.w;
        stest::place(w, bot, Vec3(-1000, 800, 40));
        stest::place(w, human, Vec3(-1000 + distance, 800, 40));
        blind(w, bot);
        REQUIRE(stest::select_item(w, static_cast<i32>(human), "warden_wand", -90.0f));
        sim.director.update(w);
        const u32 before = sim.director.sight(bot).alert.tick;
        human_only(sim, human, stest::cmd(-90.0f, 0.0f, 0, 0, kButtonCast));  // into the south wall
        human_only(sim, human, stest::cmd(-90.0f), 4);
        const BotAlert& a = sim.director.sight(bot).alert;
        const bool heard = a.tick != before && a.slot == static_cast<grim::i8>(human);
        CHECK(heard == (distance < 1800.0f));
        if (heard) CHECK(sim.director.knowledge(kTeamCovenant).enemy[human].tick == a.tick);
    }
}

TEST_CASE("bot hearing: an enemy that hits a bot from behind is turned to and seen") {
    BotSim sim;
    const u32 bot = static_cast<u32>(sim.add("target", kTeamWardens));
    const u32 human = static_cast<u32>(sim.w->add_player("shooter", kTeamCovenant, false));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    GameWorld& w = *sim.w;
    // The bot walks east to its hold, looking where it goes; the shooter is behind it, to the west.
    // The shooter waits behind the spawn partition while the bot walks away, then steps out.
    stest::place(w, bot, Vec3(-500, 700, 40));
    stest::place(w, human, Vec3(-1600, 700, 40));
    REQUIRE(stest::select_item(w, static_cast<i32>(human), "hex_wand", 0.0f));
    step_with(sim, human, stest::cmd(0.0f), 64);
    stest::place(w, human, Vec3(w.player(bot)->pm.origin.x - 600.0f, 700, 40));
    step_with(sim, human, stest::cmd(0.0f), 8);
    REQUIRE_FALSE(bot_can_see(w, *w.player(bot), human));
    REQUIRE_FALSE(sim.director.sight(bot).visible[human]);
    const auto aim = [&]() {
        const Vec3 d = w.player(bot)->pm.origin - w.player(human)->pm.origin;
        return std::atan2(d.y, d.x) * 180.0f / grim::kPi;
    };
    u32 hit_tick = 0;
    for (u32 t = 0; t < 32 && !hit_tick; ++t) {
        human_only(sim, human, stest::cmd(aim(), 0.0f, 0, 0, t % 2 == 0 ? kButtonCast : 0));
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::DamageTaken && w.player_slot(e.entity) == static_cast<i32>(bot)) {
                hit_tick = w.tick();
            }
        }
    }
    REQUIRE(hit_tick);
    sim.director.update(w);
    CHECK(sim.director.sight(bot).alert.slot == static_cast<grim::i8>(human));
    // Within a second and a half it has turned and sees the shooter.
    bool seen = false;
    for (u32 t = 0; t < 96 && !seen; ++t) {
        step_with(sim, human, stest::cmd(aim()));
        seen = sim.director.sight(bot).visible[human];
    }
    CHECK(seen);
}

namespace {

// A Covenant human plants on Nexus A while the Warden bot stands at its spawn (its director
// perceives: the team sees the planter), then the human stands at the Rift.
struct Retake {
    BotSim sim;
    u32 warden = 0;
    u32 planter = 0;
    explicit Retake(f32 rift_timer) : sim(rules(rift_timer), false) {
        warden = static_cast<u32>(sim.add("warden", kTeamWardens));
        planter = static_cast<u32>(sim.w->add_player("planter", kTeamCovenant, false));
        GameWorld& w = *sim.w;
        while (sim.s().phase != MatchPhase::Live) human_only(sim, planter, stest::cmd(0.0f));
        stest::place(w, planter, btest::kNexusA + Vec3(0, 0, 40));
        REQUIRE(stest::select_item(w, static_cast<i32>(planter), "rift_seed"));
        for (u32 t = 0; t < 64 * 6 && sim.s().phase != MatchPhase::RiftPlanted; ++t) {
            human_only(sim, planter, stest::cmd(0.0f, 0.0f, 0, 0, kButtonUse));
        }
        REQUIRE(sim.s().phase == MatchPhase::RiftPlanted);
        human_only(sim, planter, stest::cmd(0.0f), 8);
        REQUIRE(sim.director.knowledge(kTeamWardens).enemy[planter].tick != 0);
    }
    static SunderRules rules(f32 rift_timer) {
        SunderRules r = btest::short_rules();
        r.round_time = 115.0f;
        r.rift_timer = rift_timer;
        r.seal_time = 10.0f;
        r.seal_time_sigil = 10.0f;
        return r;
    }
};

}  // namespace

TEST_CASE("bot retake: a Warden does not Seal into a site the enemy holds; it Seals once it is clear") {
    Retake r(40.0f);
    GameWorld& w = *r.sim.w;
    step_with(r.sim, r.planter, stest::cmd(0.0f), 12);
    CHECK(r.sim.director.bot(r.warden).goal() == BotGoal::Retake);
    CHECK(r.sim.s().sealer == 0);
    // The site is clear (the planter is gone): the Warden Seals and wins.
    w.kill_player(r.planter);
    r.sim.step(12);
    CHECK(r.sim.director.bot(r.warden).goal() == BotGoal::Seal);
    REQUIRE(r.sim.until(MatchPhase::RoundEnd, 64 * 30));
    CHECK(r.sim.s().winner == kTeamWardens);
    CHECK(r.sim.director.bot(r.warden).stats().seals_started >= 1);
}

TEST_CASE("bot retake: a Warden walks silently on the last stretch toward the enemy holding the site") {
    Retake r(40.0f);
    GameWorld& w = *r.sim.w;
    // The planter hides behind the middle wall; the team last saw it at the Rift.
    stest::place(w, r.planter, Vec3(-200, 0, 40));
    const Vec3 known = r.sim.director.knowledge(kTeamWardens).enemy[r.planter].pos;
    bool walked = false;
    bool ran_far = false;
    for (u32 t = 0; t < 64 * 6 && !walked; ++t) {
        step_with(r.sim, r.planter, stest::cmd(0.0f));
        const PlayerComponent* p = w.player(r.warden);
        const bool moving = grim::length2d(p->pm.velocity) > 20.0f;
        const bool walk = (p->last_cmd.buttons & kButtonWalk) != 0;
        const f32 d = grim::length(bot_feet(*p) - known);
        if (moving && walk && d < 800.0f) walked = true;
        if (moving && !walk && d > 900.0f) ran_far = true;
    }
    CHECK(ran_far);
    CHECK(walked);
}

TEST_CASE("bot retake: when the Seal must start now, the Warden goes for it whatever the site holds") {
    // 15 s on the Rift, a 10 s Seal and a walk of about 4 s: no time to clear the site first.
    Retake r(15.0f);
    step_with(r.sim, r.planter, stest::cmd(0.0f), 12);
    CHECK(r.sim.director.bot(r.warden).goal() == BotGoal::Seal);
}

// Headless matches: the Warden closest to the Rift at the plant was the only one that would Seal;
// when it died with two or more Wardens left, nobody took over and the Rift erupted on a clear site.
TEST_CASE("bot retake: when the sealer dies the closest of the other Wardens Seals") {
    BotSim sim(Retake::rules(40.0f), false);
    GameWorld& w = *sim.w;
    u32 warden[3];
    for (u32& slot : warden) slot = static_cast<u32>(sim.add("warden", kTeamWardens));
    const u32 planter = static_cast<u32>(w.add_player("planter", kTeamCovenant, false));
    while (sim.s().phase != MatchPhase::Live) human_only(sim, planter, stest::cmd(0.0f));
    stest::place(w, planter, btest::kNexusA + Vec3(0, 0, 40));
    REQUIRE(stest::select_item(w, static_cast<i32>(planter), "rift_seed"));
    for (u32 t = 0; t < 64 * 6 && sim.s().phase != MatchPhase::RiftPlanted; ++t) {
        human_only(sim, planter, stest::cmd(0.0f, 0.0f, 0, 0, kButtonUse));
    }
    REQUIRE(sim.s().phase == MatchPhase::RiftPlanted);
    // The first Warden is the closest to the Rift; the site is clear.
    stest::place(w, warden[0], btest::kNexusA + Vec3(250, 0, 40));
    stest::place(w, warden[1], btest::kNexusA + Vec3(700, 200, 40));
    stest::place(w, warden[2], btest::kNexusA + Vec3(700, -200, 40));
    w.kill_player(planter);
    sim.step(12);
    CHECK(sim.director.plan(kTeamWardens).sealer == static_cast<grim::i8>(warden[0]));
    CHECK(sim.director.bot(warden[0]).goal() == BotGoal::Seal);
    // It dies before the Seal: one of the other two takes the job and the Wardens win.
    w.kill_player(warden[0]);
    sim.step(12);
    const grim::i8 next = sim.director.plan(kTeamWardens).sealer;
    CHECK((next == static_cast<grim::i8>(warden[1]) || next == static_cast<grim::i8>(warden[2])));
    REQUIRE(next >= 0);
    CHECK(sim.director.bot(static_cast<u32>(next)).goal() == BotGoal::Seal);
    REQUIRE(sim.until(MatchPhase::RoundEnd, 64 * 30));
    CHECK(sim.s().winner == kTeamWardens);
    CHECK(sim.s().result == RoundEndReason::Seal);
}

// Every item casts once per press (playtest 2026-12-17, D-35) and a press before the refire time is
// wasted: a bot presses when its wand can cast again, never faster than a person.
TEST_CASE("bot aim: a bot presses its wand at a human rate, every press casts and its aim never rests") {
    BotSim sim;
    const u32 bot = static_cast<u32>(sim.add("shooter", kTeamWardens));
    const u32 human = static_cast<u32>(sim.w->add_player("target", kTeamCovenant, false));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    GameWorld& w = *sim.w;
    stest::place(w, bot, Vec3(200, 700, 40));
    stest::place(w, human, Vec3(800, 700, 40));
    w.player(human)->health = 1.0e6f;  // keeps standing to be shot at
    const BotSkill& skill = sim.defs.skill(BotDifficulty::Normal);
    const ItemSpellDef* wand_def = sv_spell_world(w)->spells.item(static_cast<u32>(w.items().find_id("warden_wand")));
    REQUIRE(wand_def);
    const CastDef& wand = wand_def->cast[0];
    const u32 min_gap = seconds_to_ticks(grim::max(skill.tap_interval * 0.85f, wand.interval));
    const u32 casts_before = w.player(bot)->spell.cast_seq;
    u32 presses = 0;
    u32 last_press = 0;
    u32 shortest = 0xFFFFFFFFu;
    bool was_down = false;
    f32 off_sum = 0.0f;
    u32 off_n = 0;
    static u32 number = 0;
    for (u32 t = 0; t < 64 * 4; ++t) {
        sim.director.update(w);
        const BotOutput out = sim.director.think(w, bot);
        w.set_player_cmd(bot, out.cmd);
        UserCmd c = stest::cmd(180.0f);
        c.command_number = ++number;
        c.tick = w.tick();
        w.set_player_cmd(human, c);
        const bool down = (out.cmd.buttons & kButtonCast) != 0;
        if (down && !was_down) {
            if (presses > 0) shortest = grim::min(shortest, w.tick() - last_press);
            last_press = w.tick();
            ++presses;
        }
        was_down = down;
        if (presses > 0) {
            off_sum += angle_off(usercmd_angles(out.cmd).yaw, yaw_to(w, bot, human));
            ++off_n;
        }
        w.run_tick();
    }
    REQUIRE(presses >= 3);
    CHECK(shortest >= min_gap);
    CHECK(presses <= 64 * 4 / min_gap + 1);
    CHECK(w.player(bot)->spell.cast_seq - casts_before == presses);  // no press was wasted
    // Not more than half a tap interval late either: the wand is used at close to its rate.
    CHECK(presses >= 64 * 4 / (min_gap + seconds_to_ticks(skill.tap_interval * 0.5f) + 2));
    // The view keeps wandering a little around the target (the skill's aim floor).
    REQUIRE(off_n > 0);
    CHECK(off_sum / static_cast<f32>(off_n) > 0.1f);
}

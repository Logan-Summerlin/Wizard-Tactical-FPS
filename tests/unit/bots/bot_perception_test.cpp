// What the Sunder bots see and hear and how human-like they fight: sight lines, fog and blindness; footsteps, casts and
// hits they turn to; the retake (clear the site before the Seal unless the clock says so); trigger rates and aim.
#include <doctest.h>

#include <cmath>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"

using namespace game;
using btest::BotSim;
using btest::kNexusA;
using btest::Vec3;

namespace {

f32 angle_off(f32 a, f32 b) { return std::fabs(std::fmod(a - b + 540.0f, 360.0f) - 180.0f); }

struct World : BotSim {
    using BotSim::BotSim;

    bool sees(u32 viewer, u32 target) { return bot_can_see(*w, p(viewer), target); }
    // How far the view of `from` is off the direction to `to` (degrees of yaw).
    f32 off_target(u32 from, u32 to) {
        const f32 yaw = grim::vec_to_angles(p(to).pm.origin - p(from).pm.origin).yaw;
        return angle_off(usercmd_angles(p(from).last_cmd).yaw, yaw);
    }
    const BotAlert& alert(u32 bot) const { return director.sight(bot).alert; }
    // Whether the bot's last alert is `slot`.
    bool heard(u32 bot, u32 slot) const {
        return alert(bot).tick != 0 && alert(bot).slot == static_cast<grim::i8>(slot);
    }
};

}  // namespace

TEST_CASE("bot perception: field of view, walls, blindness, and the director's sight and team knowledge") {
    World t;
    const u32 viewer = t.add_bot(kTeamCovenant);
    const u32 target = t.add_bot(kTeamWardens);
    t.until(MatchPhase::FreezeTime);
    // 600 units ahead in the open, then turned away: the field of view is 120 degrees.
    t.put(viewer, Vec3(-600, 600, 0));
    t.put(target, Vec3(0, 600, 0));
    for (const f32 yaw : {0.0f, 50.0f, 70.0f, 180.0f}) {
        CAPTURE(yaw);
        t.face(viewer, yaw);
        CHECK(t.sees(viewer, target) == (yaw < 60.0f));
    }
    t.face(viewer, 0.0f);
    t.p(viewer).status_end_tick[kStatusBlind] = t.w->tick() + 64;
    CHECK_FALSE(t.sees(viewer, target));
    t.p(viewer).status_end_tick[kStatusBlind] = 0;
    // The middle wall between them.
    t.put(viewer, Vec3(-400, 0, 0));
    t.put(target, Vec3(400, 0, 0));
    CHECK_FALSE(t.sees(viewer, target));
    t.face(target, 180.0f);
    t.perceive(16);  // the sight refreshes at about 10 Hz
    CHECK_FALSE(t.director.sight(viewer).visible[target]);
    const EnemyInfo& known = t.director.knowledge(kTeamCovenant).enemy[target];
    CHECK(known.tick == 0);
    // Past its end.
    t.put(viewer, Vec3(-400, 600, 0));
    t.put(target, Vec3(400, 600, 0));
    CHECK(t.sees(viewer, target));
    t.perceive(16);
    CHECK(t.director.sight(viewer).visible[target]);
    CHECK(known.seen);
    CHECK(known.tick > 0);
    CHECK(grim::length2d(known.pos - Vec3(400, 600, 0)) < 32.0f);
    // Fog hides it until Thunder parts the cloud.
    t.go_off("fog_scroll", Vec3(0, 600, 0));
    CHECK_FALSE(t.sees(viewer, target));
    t.go_off("thunder_rune", Vec3(0, 900, 0));
    CHECK(t.sees(viewer, target));
    t.p(target).alive = false;
    CHECK_FALSE(t.sees(viewer, target));
}

TEST_CASE("bot aim: a target behind low cover is shot where it shows") {
    const stest::SystemsOn systems;
    stest::MapBuilder b;
    b.room(Vec3(-1024, -1280, 0), Vec3(1024, 1280, 384));
    b.world_box(Vec3(-8, -900, 0), Vec3(8, -700, 58));   // a parapet: only a head shows over it
    b.world_box(Vec3(-8, -100, 30), Vec3(8, 100, 384));  // a hanging wall: only shins show under it
    b.world_box(Vec3(-8, 700, 0), Vec3(8, 900, 384));    // a full wall
    b.spawn(Vec3(-600, 0, 40));
    const auto w = stest::make_world(b.build());
    const u32 viewer = static_cast<u32>(w->add_player("viewer", kTeamCovenant, true));
    const u32 target = static_cast<u32>(w->add_player("target", kTeamWardens, true));
    const PlayerComponent& q = *w->player(target);
    // Whether the aim, asked for the head and for the chest, goes to `head` and `chest`.
    auto aims_at = [&](f32 y, auto head, auto chest) {
        CAPTURE(y);
        stest::place(*w, viewer, Vec3(-600, y, 40));
        stest::place(*w, target, Vec3(40, y, 40));
        CHECK(grim::bit_equal(bot_aim_point(*w, *w->player(viewer), target, true), head()));
        CHECK(grim::bit_equal(bot_aim_point(*w, *w->player(viewer), target, false), chest()));
    };
    const auto head = [&] { return bot_eye(q); };
    const auto chest = [&] { return q.pm.origin + Vec3(0, 0, 8); };
    const auto shins = [&] { return bot_feet(q) + Vec3(0, 0, 12); };
    aims_at(400.0f, head, chest);  // in the open: the point asked for
    aims_at(-800.0f, head, head);  // aiming at the hidden chest, bots shot the parapet until the round ran out
    aims_at(0.0f, shins, shins);
    aims_at(800.0f, head, chest);  // nothing shows: the aim stays where the target went
}

TEST_CASE("bot hearing: after its reaction time a bot turns toward the footsteps of an enemy it cannot see") {
    World t;
    const u32 bot = t.add_bot(kTeamWardens);
    const u32 human = t.add_human(kTeamCovenant);
    t.until(MatchPhase::Live);
    // The bot walks east to its hold, looking where it goes; the enemy is behind it, to the west.
    t.put(bot, Vec3(-500, 700, 0));
    t.put(human, Vec3(-1100, 700, 0));
    t.p(bot).status_end_tick[kStatusBlind] = t.w->tick() + 64 * 60;  // hearing only
    t.cmds[human] = stest::cmd(90.0f);
    t.step(64);
    CHECK(t.alert(bot).tick == 0);  // standing still it makes no sound
    const u32 reaction = seconds_to_ticks(t.defs.skill(BotDifficulty::Normal).reaction);
    u32 heard_at = 0, looked = 0, facing = 0;
    for (u32 k = 0; k < 64 * 3; ++k) {
        t.cmds[human] = stest::cmd((k / 48) % 2 == 0 ? -90.0f : 90.0f, 0.0f, 127);  // it runs south and north
        t.step();
        if (!heard_at && t.heard(bot, human)) heard_at = t.w->tick();
        if (!heard_at) continue;
        const u32 since = t.w->tick() - heard_at;
        if (since == reaction * 3 / 4) CHECK(t.off_target(bot, human) > 60.0f);  // still placing the sound
        if (since < reaction + 32) continue;                                     // then turning
        ++looked;
        facing += t.off_target(bot, human) < 25.0f ? 1u : 0u;
    }
    REQUIRE(looked > 64);
    CHECK(facing * 10 >= looked * 9);
}

TEST_CASE("bot hearing: the steps of an enemy in plain sight do not blur where the team sees it") {
    World t;
    const u32 bot = t.add_bot(kTeamWardens), human = t.add_human(kTeamCovenant);
    while (t.s().phase != MatchPhase::Live) t.perceive();
    t.put(bot, Vec3(-600, 0, 0));
    t.put(human, Vec3(-200, 0, 0));
    u32 watched = 0;
    for (u32 k = 0; k < 64; ++k) {
        t.face(bot, 0.0f);
        t.cmds[human].side = k % 32 < 16 ? 127 : -127;  // loud steps from side to side
        t.perceive();
        const EnemyInfo& e = t.director.knowledge(kTeamWardens).enemy[human];
        if (!e.visible) continue;
        ++watched;
        CHECK(e.seen);
        CHECK(grim::length(e.pos - t.feet(human)) < 60.0f);
    }
    CHECK(watched > 32);
}

TEST_CASE("bot hearing: a cast carries as far as its item's sound (the Warden Wand: 1,800 u)") {
    for (const f32 distance : {1700.0f, 1900.0f}) {
        CAPTURE(distance);
        World t;
        const u32 bot = t.add_bot(kTeamCovenant);
        const u32 human = t.add_human(kTeamWardens);
        t.until(MatchPhase::Live);
        t.put(bot, Vec3(-1000, 800, 0));
        t.put(human, Vec3(-1000 + distance, 800, 0));
        t.p(bot).status_end_tick[kStatusBlind] = t.w->tick() + 64 * 60;
        t.cmds[human] = stest::cmd(-90.0f);  // toward the south wall
        t.hold(human, "warden_wand");
        t.director.update(*t.w);
        const u32 before = t.alert(bot).tick;
        t.cmds[human].buttons = kButtonCast;
        t.perceive();
        t.cmds[human].buttons = 0;
        t.perceive(4);
        const bool heard = t.alert(bot).tick != before && t.heard(bot, human);
        CHECK(heard == (distance < 1800.0f));
        if (heard) CHECK(t.director.knowledge(kTeamCovenant).enemy[human].tick == t.alert(bot).tick);
    }
}

TEST_CASE("bot hearing: an enemy that hits a bot from behind is turned to and seen") {
    World t;
    const u32 bot = t.add_bot(kTeamWardens);
    const u32 human = t.add_human(kTeamCovenant);
    t.until(MatchPhase::Live);
    // The shooter waits behind the spawn partition while the bot walks away to the east, then steps out behind it.
    t.put(bot, Vec3(-500, 700, 0));
    t.put(human, Vec3(-1600, 700, 0));
    t.hold(human, "hex_wand");
    t.step(64);
    t.put(human, Vec3(t.p(bot).pm.origin.x - 600.0f, 700, 0));
    t.step(8);
    REQUIRE_FALSE(t.sees(bot, human));
    const f32 health = t.health(bot);
    for (u32 k = 0; k < 32 && t.health(bot) == health; ++k) {
        t.look_at(human, t.p(bot).pm.origin, k % 2 == 0 ? kButtonCast : 0);
        t.perceive();
    }
    REQUIRE(t.health(bot) < health);
    t.director.update(*t.w);
    CHECK(t.alert(bot).slot == static_cast<grim::i8>(human));
    t.cmds[human].buttons = 0;
    for (u32 k = 0; k < 96 && !t.director.sight(bot).visible[human]; ++k) t.step();
    CHECK(t.director.sight(bot).visible[human]);  // within a second and a half
}

namespace {

// A Covenant human plants on Nexus A while the Warden bots stand at their spawns.
struct Retake : World {
    u32 planter = 0;

    static btest::BotSimOptions options(f32 rift_timer) {
        btest::BotSimOptions o;
        o.rules.round_time = 115.0f;
        o.rules.rift_timer = rift_timer;
        o.rules.seal_time = o.rules.seal_time_sigil = 10.0f;
        o.rules.rift_radius = 450.0f;
        return o;
    }
    explicit Retake(f32 rift_timer, u32 wardens = 1) : World(options(rift_timer)) {
        add_bots(0, wardens);  // slots 0 ..
        planter = add_human(kTeamCovenant);
        while (s().phase != MatchPhase::Live) perceive();
        put(planter, kNexusA);
        hold(planter, "rift_seed");
        cmds[planter].buttons = kButtonUse;
        for (u32 t = 0; t < 64 * 6 && s().phase != MatchPhase::RiftPlanted; ++t) perceive();
        REQUIRE(s().phase == MatchPhase::RiftPlanted);
        cmds[planter].buttons = 0;
        if (wardens > 1) return;
        perceive(8);  // the team knows the planter
        REQUIRE(director.knowledge(kTeamWardens).enemy[planter].tick != 0);
    }
    BotGoal goal(u32 bot) const { return director.bot(bot).goal(); }
};

}  // namespace

TEST_CASE("bot retake: a Warden Seals a site once it is clear, or when the Seal must start now") {
    Retake t(40.0f);
    t.step(12);
    CHECK(t.goal(0) == BotGoal::Retake);
    CHECK(t.s().sealer == 0);
    t.w->kill_player(t.planter);
    t.step(12);
    CHECK(t.goal(0) == BotGoal::Seal);
    t.until(MatchPhase::RoundEnd);
    CHECK(t.s().winner == kTeamWardens);
    CHECK(t.director.bot(0).stats().seals_started >= 1);
    // 16 s on the Rift, a 10 s Seal and a walk of about 4.5 s: no time to clear the site first.
    Retake late(16.0f);
    late.step(12);
    CHECK(late.goal(0) == BotGoal::Seal);
}

TEST_CASE("bot retake: too late to Seal, a Warden saves itself from the eruption") {
    Retake t(5.0f);  // a 10 s Seal
    t.w->kill_player(t.planter);
    t.step(12);
    CHECK(t.goal(0) == BotGoal::Save);
    t.until(MatchPhase::RoundEnd);
    CHECK(t.s().result == RoundEndReason::Eruption);
    CHECK(t.director.bot(0).stats().seals_started == 0);
    CHECK(t.p(0).alive);
}

TEST_CASE("bot retake: a Seal that cannot be finished is not started") {
    // 11.8 s left for a 10 s Seal and a walk of about 4.5 s.
    Retake t(12.0f);
    t.w->kill_player(t.planter);
    t.step(12);
    CHECK(t.goal(0) == BotGoal::Save);
    t.until(MatchPhase::RoundEnd);
    CHECK(t.director.bot(0).stats().seals_started == 0);
    CHECK(t.p(0).alive);
}

TEST_CASE("bot retake: Wardens kill the enemy that guards the Rift, then Seal") {
    Retake t(40.0f, 2);
    t.until(MatchPhase::RoundEnd, 45);
    CHECK_FALSE(t.p(t.planter).alive);
    CHECK(t.s().result == RoundEndReason::Seal);
}

TEST_CASE("bot retake: a Warden walks silently on the last stretch toward the enemy holding the site") {
    Retake t(40.0f);
    // The planter hides behind the middle wall; the team last saw it at the Rift.
    t.put(t.planter, Vec3(-200, 0, 0));
    const Vec3 known = t.director.knowledge(kTeamWardens).enemy[t.planter].pos;
    bool walked = false, ran_far = false;
    for (u32 k = 0; k < 64 * 6 && !walked; ++k) {
        t.step();
        if (grim::length2d(t.p(0).pm.velocity) <= 20.0f) continue;
        const bool walk = (t.p(0).last_cmd.buttons & kButtonWalk) != 0;
        const f32 d = grim::length(t.feet(0) - known);
        walked = walk && d < 800.0f;
        ran_far = ran_far || (!walk && d > 900.0f);
    }
    CHECK(ran_far);
    CHECK(walked);
}

TEST_CASE("bot retake: when the sealer dies the closest of the other Wardens Seals") {
    // Once only the Warden closest to the Rift at the plant would Seal: with it dead the Rift erupted on a clear site.
    Retake t(40.0f, 3);
    t.put(0, kNexusA + Vec3(250, 0, 0));
    t.put(1, kNexusA + Vec3(700, 200, 0));
    t.put(2, kNexusA + Vec3(700, -200, 0));
    t.w->kill_player(t.planter);
    t.step(12);
    CHECK(t.director.plan(kTeamWardens).sealer == 0);
    CHECK(t.goal(0) == BotGoal::Seal);
    t.w->kill_player(0);
    t.step(12);
    const auto next = static_cast<u8>(t.director.plan(kTeamWardens).sealer);
    REQUIRE((next == 1 || next == 2));
    CHECK(t.goal(next) == BotGoal::Seal);
    t.until(MatchPhase::RoundEnd);
    CHECK(t.s().result == RoundEndReason::Seal);
}

TEST_CASE("bot aim: a bot presses its wand at a human rate, every press casts and its aim never rests") {
    World t;
    const u32 bot = t.add_bot(kTeamWardens);
    const u32 human = t.add_human(kTeamCovenant);
    t.until(MatchPhase::Live);
    t.put(bot, Vec3(200, 700, 0));
    t.put(human, Vec3(800, 700, 0));
    t.p(human).health = 1.0e6f;  // keeps standing to be shot at
    const f32 tap = t.defs.skill(BotDifficulty::Normal).tap_interval;
    const u32 min_gap = seconds_to_ticks(grim::max(tap * 0.85f, t.def("warden_wand").cast[0].interval));
    const u32 casts_before = t.p(bot).spell.cast_seq;
    u32 presses = 0, last_press = 0, aimed = 0;
    bool was_down = false;
    f32 off_sum = 0.0f;
    for (u32 k = 0; k < 64 * 4; ++k) {
        t.step();
        const bool down = (t.p(bot).last_cmd.buttons & kButtonCast) != 0;
        if (down && !was_down) {
            if (presses > 0) CHECK(t.w->tick() - last_press >= min_gap);
            last_press = t.w->tick();
            ++presses;
        }
        was_down = down;
        if (presses == 0) continue;
        off_sum += t.off_target(bot, human);
        ++aimed;
    }
    REQUIRE(presses >= 3);
    CHECK(t.p(bot).spell.cast_seq - casts_before == presses);  // no press was wasted
    CHECK(presses <= 64 * 4 / min_gap + 1);
    CHECK(presses >= 64 * 4 / (min_gap + seconds_to_ticks(tap * 0.5f) + 2));  // close to the wand's rate
    CHECK(off_sum / static_cast<f32>(aimed) > 0.1f);                          // the skill's aim floor
}

// The conduct monitor (game/server/sv_conduct.h) against simulated aims whose nature is known: hands of every skill, on
// fast and slow computers, and the programs that players buy. It has to leave the hands alone and find the programs.
#include <doctest.h>

#include <algorithm>
#include <cmath>

#include "engine/core/rng.h"
#include "game/server/sv_conduct.h"
#include "spell_test_util.h"

using namespace game;
using stest::MapBuilder;
using stest::Vec3;

namespace {

constexpr Vec3 kPost(-500, 0, 40);  // the one who aims
constexpr u8 kInterp = 2;

struct View {
    f32 pitch = 0.0f, yaw = 0.0f;
};
View operator+(View a, View b) { return {a.pitch + b.pitch, a.yaw + b.yaw}; }
View operator-(View a, View b) { return {a.pitch - b.pitch, a.yaw - b.yaw}; }
View operator*(View a, f32 s) { return {a.pitch * s, a.yaw * s}; }

// What moves the view.
struct Aim {
    // Hands.
    f32 error = 0.6f;         // of a flick's end, in radii of a head (standard deviation)
    f32 flick_ticks = 9.0f;   // a flick takes this long
    f32 reaction = 13.0f;     // ticks from seeing to casting
    f32 track_lag = 7.0f;     // ticks a hand follows a target behind
    f32 track_noise = 0.12f;  // degrees per tick
    u32 frame_ticks = 1;      // ticks between two pictures of a slow computer
    // Programs.
    bool silent = false;   // turns to the head for the tick of the cast only
    bool snap = false;     // turns to the head in one tick, then casts
    bool trigger = false;  // casts when the enemy comes under the crosshair
    bool lock = false;     // stays on the head
};

struct Range : stest::Sim {
    ConductMonitor monitor;
    grim::Rng rng;
    Aim aim;
    u32 shooter = 0, enemy = 0;
    u32 number = 0;
    View view;  // the hand's
    i8 enemy_side = 0;
    u32 most_signs = 0;  // that stood out at any moment

    static std::vector<u8> map() {
        MapBuilder b;
        b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 256));
        b.world_box(Vec3(100, 300, 0), Vec3(200, 500, 256));  // a pillar to come out from
        b.spawn(kPost);
        b.spawn(Vec3(500, 0, 40), 180.0f);
        return b.build();
    }
    Range(const Aim& a, u64 seed) : Sim(map()), rng(seed, 7), aim(a) {
        shooter = add("shooter", kPost, kTeamCovenant);
        enemy = add("enemy", Vec3(500, 0, 40), kTeamWardens);
        give(shooter, "arcane_lancet");
    }

    f32 gauss() {
        const f32 u = std::max(rng.next_f32(), 1e-6f);
        return std::sqrt(-2.0f * std::log(u)) * std::cos(rng.range_f32(0.0f, 6.2831853f));
    }
    // Where the client shows the enemy when it makes the next command.
    LagCompRecord shown() {
        LagCompRecord r;
        const f64 t = static_cast<f64>(w->tick() - kInterp);
        REQUIRE(sw->history.sample(GameWorld::player_entity_index(enemy), handle(enemy).value, t, &r));
        return r;
    }
    View direction(Vec3 at) {
        const grim::Angles a = grim::vec_to_angles(at - eye(shooter));
        return {grim::angle_normalize180(a.pitch), grim::angle_normalize180(a.yaw)};
    }
    Vec3 head(const LagCompRecord& r) {
        CharacterHitboxSet set;
        sw->hitboxes->place(static_cast<HitboxPose>(r.pose), r.feet, r.yaw, set);
        for (u32 i = 0; i < set.count; ++i) {
            if (set.groups[i] == kHitHead) return set.boxes[i].center;
        }
        return r.feet;
    }
    View to_head() { return direction(head(shown())); }
    f32 head_degrees() { return 4.5f / grim::length(shown().feet - kPost) * 57.3f; }
    bool under(View v) {
        const LagCompRecord r = shown();
        CharacterHitboxSet set;
        sw->hitboxes->place(static_cast<HitboxPose>(r.pose), r.feet, r.yaw, set);
        const Vec3 from = eye(shooter);
        const Vec3 to = from + grim::angles_forward(grim::Angles(v.pitch, v.yaw, 0.0f)) * 2000.0f;
        HitboxHit hit;
        return trace_hitbox_set(from, to, set, 0.0f, &hit) &&
               !w->collision().trace_model(0, from, from + (to - from) * hit.fraction, Vec3(), Vec3(), 1).hit();
    }

    // One tick with the view `v` (a slow computer still sends the one of its last picture).
    void send(View v, bool cast) {
        if (number % aim.frame_ticks == 0 || aim.silent || aim.snap || aim.lock) sent_ = v;
        const auto put = [&](u32 slot, UserCmd c) {
            c.command_number = number;
            c.tick = w->tick();
            c.interp_ticks = kInterp;
            w->set_player_cmd(slot, c);
        };
        ++number;
        PlayerComponent& me = p(shooter);
        me.spell.charges[me.held_index] = 8;
        p(enemy).health = 1e6f;
        put(shooter, stest::cmd(sent_.yaw, sent_.pitch, 0, 0, cast ? u16{kButtonCast} : u16{0}));
        put(enemy, stest::cmd(180.0f, 0.0f, 0, enemy_side));
        w->run_tick();
        monitor.after_tick(*w);
        if (const Conduct* c = monitor.of(shooter)) most_signs = std::max(most_signs, conduct_signs(*c));
    }
    // The enemy changes direction as nobody can foresee.
    void dodge() {
        if (rng.next_f32() < 0.04f) enemy_side = static_cast<i8>(rng.range_i32(-1, 1) * 127);
        const f32 y = p(enemy).pm.origin.y;
        if (y > 220.0f) enemy_side = -127;  // the enemy looks along -x: +y is to their right
        if (y < -220.0f) enemy_side = 127;
    }
    void rest(u32 ticks) {
        for (u32 i = 0; i < ticks; ++i) {
            dodge();
            view = view + View{gauss(), gauss()} * 0.01f;
            send(view, false);
        }
    }

    // Looks somewhere else, turns to the enemy and casts for `burst` ticks.
    void flick(u32 burst) {
        const View start = to_head() + View{rng.range_f32(-6.0f, 6.0f),
                                            rng.range_f32(12.0f, 40.0f) * (rng.next_f32() < 0.5f ? -1.0f : 1.0f)};
        const View from = view;
        for (u32 i = 1; i <= 24; ++i) {
            dodge();
            view = from + (start - from) * smooth(static_cast<f32>(i) / 24.0f);
            send(view, false);
        }
        rest(static_cast<u32>(rng.range_i32(18, 40)));
        if (aim.silent) {
            const View before = view;
            send(to_head(), true);
            send(before, false);
            rest(24);
            return;
        }
        if (aim.snap) {
            send(to_head(), false);
        } else {
            const View begin = view;
            const u32 n = static_cast<u32>(std::max(3.0f, aim.flick_ticks * rng.range_f32(0.8f, 1.3f)));
            const View miss = View{gauss(), gauss()} * (aim.error * head_degrees());
            for (u32 i = 1; i <= n; ++i) {
                dodge();
                view = begin + (to_head() + miss - begin) * smooth(static_cast<f32>(i) / static_cast<f32>(n));
                send(view, false);
            }
            for (i32 i = rng.range_i32(0, 4); i > 0; --i) send(view, false);
        }
        spray(burst);
        rest(24);
    }
    // Holds the cast on the enemy.
    void spray(u32 ticks) {
        View shown_at[16];  // where the head was
        std::fill(shown_at, shown_at + 16, to_head());
        View offset = aim.snap ? View{} : view - to_head();
        for (u32 i = 0; i < ticks; ++i) {
            dodge();
            const PlayerSpellState& st = p(shooter).spell;
            const View drift{st.drift_pitch, st.drift_yaw};
            shown_at[i % 16] = to_head();
            const u32 lag = std::min(i, static_cast<u32>(aim.track_lag));
            offset = offset * 0.97f + View{gauss(), gauss()} * aim.track_noise;
            const View target = aim.lock ? to_head() : shown_at[(i - lag) % 16] + offset;
            view = target + drift;
            send(view, true);
        }
    }
    // Watches the edge of the pillar until the enemy comes out.
    void hold() {
        const Vec3 behind(300, 400, 40);
        stest::place(*w, enemy, behind);
        enemy_side = 0;
        // A hand holds as wide as it needs the time to react; a program right at the edge.
        const f32 out = aim.trigger ? 0.0f : 3.4f * aim.reaction;
        view = direction(Vec3(300, 335.0f - out + 3.0f * gauss(), 60));
        for (u32 i = 0; i < 30; ++i) send(view, false);
        enemy_side = -127;
        i32 react = -1;
        for (u32 i = 0; i < 160; ++i) {
            const LagCompRecord r = shown();
            const bool visible =
                !w->collision().trace_model(0, eye(shooter), r.feet + Vec3(0, -16, 50), Vec3(), Vec3(), 1).hit();
            bool cast = false;
            if (visible && react < 0) {
                react = static_cast<i32>(i) + static_cast<i32>(std::max(9.0f, aim.reaction + 2.0f * gauss()));
            } else if (aim.trigger || (react >= 0 && static_cast<i32>(i) >= react)) {
                cast = under(view);
            }
            send(view, cast);
            if (cast) break;
        }
        stest::place(*w, enemy, Vec3(500, 0, 40));
        rest(20);
    }
    void play(u32 rounds) {
        for (u32 i = 0; i < rounds; ++i) {
            flick(i % 3 == 0 ? 50 : 2);
            flick(2);
            hold();
        }
    }
    const Conduct& result() {
        const Conduct* c = monitor.of(shooter);
        REQUIRE(c);
        return *c;
    }

private:
    static f32 smooth(f32 x) { return x * x * x * (10.0f + x * (6.0f * x - 15.0f)); }
    View sent_;
};

// A hand of `skill` 0 (a beginner) to 1 (better than anybody).
Aim hand(f32 skill, u32 frame_ticks) {
    Aim a;
    a.error = 1.2f - 0.85f * skill;
    a.flick_ticks = 16.0f - 11.0f * skill;
    a.reaction = 18.0f - 8.0f * skill;
    a.track_lag = 12.0f - 7.0f * skill;
    a.track_noise = 0.25f - 0.19f * skill;
    a.frame_ticks = frame_ticks;
    return a;
}

// A match of about 25 rounds, with some 50 duels.
constexpr u32 kRounds = 25;

bool stands_out(const Conduct& c, ConductSign sign) {
    return conduct_stands_out(sign, c.signs[static_cast<u32>(sign)]);
}

}  // namespace

TEST_CASE("conduct: hands of every skill are left alone, also on a slow computer") {
    for (u32 i = 0; i < 24; ++i) {
        const f32 skill = static_cast<f32>(i % 8) / 7.0f;
        CAPTURE(skill);
        CAPTURE(i);
        Range r(hand(skill, 1 + i / 8), 100 + i);
        r.play(kRounds);
        const Conduct& c = r.result();
        // There was something to judge.
        CHECK(c.signs[static_cast<u32>(ConductSign::Snap)].seen >= 10);
        CHECK(c.signs[static_cast<u32>(ConductSign::Reaction)].seen >= 8);
        CHECK(r.most_signs == 0);
    }
}

TEST_CASE("conduct: aim programs stand out in two ways, a trigger program in one") {
    const auto play = [](Aim a) {
        Range r(a, 11);
        r.play(kRounds);
        return Conduct(r.result());
    };
    Aim silent = hand(0.5f, 1);
    silent.silent = true;
    const Conduct a = play(silent);
    CHECK(stands_out(a, ConductSign::RoundTrip));
    CHECK(conduct_signs(a) >= kConductKick);

    Aim aimbot = hand(0.5f, 1);
    aimbot.snap = aimbot.lock = true;
    const Conduct b = play(aimbot);
    CHECK(stands_out(b, ConductSign::Snap));
    CHECK(stands_out(b, ConductSign::SamePoint));
    CHECK(stands_out(b, ConductSign::Lock));

    Aim smooth = hand(0.5f, 1);  // turns like a hand, to the middle of the head
    smooth.error = 0.0f;
    smooth.lock = true;
    const Conduct c = play(smooth);
    CHECK_FALSE(stands_out(c, ConductSign::Snap));
    CHECK(stands_out(c, ConductSign::SamePoint));
    CHECK(stands_out(c, ConductSign::Lock));

    Aim trigger = hand(0.5f, 1);
    trigger.trigger = true;
    const Conduct d = play(trigger);
    CHECK(stands_out(d, ConductSign::Reaction));
    CHECK(conduct_signs(d) == 1);
}

TEST_CASE("conduct: a few exceptional shots are no evidence, and bots are not judged") {
    ConductCount few{4, 4};  // four instant reactions out of four
    CHECK_FALSE(conduct_stands_out(ConductSign::Reaction, few));
    few = {40, 4};  // and a good day
    CHECK_FALSE(conduct_stands_out(ConductSign::Reaction, few));

    stest::Sim sim(Range::map());
    REQUIRE(sim.w->add_player("bot", kTeamCovenant, true) == 0);
    REQUIRE(sim.w->add_player("human", kTeamWardens, false) == 1);
    ConductMonitor monitor;
    sim.run(4);
    monitor.after_tick(*sim.w);
    CHECK(monitor.of(0) == nullptr);
    CHECK(monitor.of(1) != nullptr);
    sim.w->remove_player(1);
    sim.run(1);
    monitor.after_tick(*sim.w);
    CHECK(monitor.of(1) == nullptr);
}

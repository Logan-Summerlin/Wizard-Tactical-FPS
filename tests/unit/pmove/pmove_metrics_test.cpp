// pmove against the movement metrics sheet (docs/design/movement-metrics.md):
// the paper simulation's numbers are the acceptance targets of pmove v1.
#include <doctest.h>

#include <cmath>
#include <cstdio>
#include <string>

#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;
using movelab::lab::kSpawn;

namespace {

constexpr f32 kRest = kDistEpsilon;  // hull bottom rests 1/32 above floors

}  // namespace

TEST_CASE("pmove: standing jump apex 45 and air time 43 ticks (table B)") {
    Runner r = runner(flat_world());
    const movelab::JumpResult j = movelab::measure_jump(r, 0, 0, 0, -1);
    MESSAGE("jump apex " << j.apex << " on tick " << j.apex_tick << ", landed on tick " << j.land_tick);
    CHECK(j.apex == doctest::Approx(44.97f + kRest).epsilon(0.0005));
    CHECK(std::fabs(j.apex - 45.0f) <= 0.5f);
    CHECK(j.apex_tick + 1 == 21);  // measure_jump counts the jump tick as 0
    CHECK(j.land_tick + 1 == 43);
}

TEST_CASE("pmove: crouch-jump apex about 63, lands crouched on tick 47 (table B)") {
    Runner r = runner(flat_world());
    for (int duck_tick : {0, 1, 8, 16, 20}) {
        CAPTURE(duck_tick);
        const movelab::JumpResult j = movelab::measure_jump(r, 0, 0, 0, duck_tick);
        MESSAGE("crouch-jump (duck from tick " << duck_tick << ") apex " << j.apex << " land tick " << j.land_tick);
        CHECK(j.apex == doctest::Approx(62.97f + kRest).epsilon(0.0005));
        CHECK(j.landed_ducked);
        CHECK(j.land_tick + 1 == 47);
    }
    // Late duck (after the apex) gives less.
    const movelab::JumpResult late = movelab::measure_jump(r, 0, 0, 0, 29);
    MESSAGE("crouch-jump duck on tick 30: apex " << late.apex);
    CHECK(late.apex < 60.0f);
}

TEST_CASE("pmove: ledges - jump mounts 40 not 46, crouch-jump mounts 56 not 64 (7.7, 14.1)") {
    auto ledge_world = [](f32 h) {
        return make_world([h](CollisionBuilder& b) {
            b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
            b.add_box(Vec3(0, -256, 0), Vec3(512, 256, h));
        });
    };
    struct Case {
        f32 h;
        bool crouch;
        bool expect;
    };
    const Case cases[] = {{32, false, true}, {40, false, true}, {44, false, true}, {46, false, false},
                          {56, false, false}, {56, true, true},  {62, true, true},  {63.5f, true, false},
                          {64, true, false}};
    for (const Case& c : cases) {
        auto w = ledge_world(c.h);
        Runner lr = runner(*w);
        const bool mounted = movelab::try_ledge(lr, 0.0f, 0.0f, 0.0f, c.h, c.crouch);
        CAPTURE(c.h);
        CAPTURE(c.crouch);
        CHECK(mounted == c.expect);
    }
}

TEST_CASE("pmove: true ledge limits by bisection (reported)") {
    auto limit = [](bool crouch) {
        f32 lo = crouch ? 56.0f : 40.0f;  // mountable
        f32 hi = crouch ? 64.0f : 46.0f;  // not mountable
        for (int it = 0; it < 14; ++it) {
            const f32 mid = (lo + hi) * 0.5f;
            auto w = make_world([mid](CollisionBuilder& b) {
                b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
                b.add_box(Vec3(0, -256, 0), Vec3(512, 256, mid));
            });
            Runner lr = runner(*w);
            if (movelab::try_ledge(lr, 0.0f, 0.0f, 0.0f, mid, crouch)) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        return lo;
    };
    const f32 jump_max = limit(false);
    const f32 crouch_max = limit(true);
    MESSAGE("max ledge: jump " << jump_max << ", crouch-jump " << crouch_max);
    // The sheet's 44.94 / 62.94 subtract the 1/32 standoff from the apex
    // above the floor; a player resting 1/32 above the floor gains it back.
    CHECK(jump_max == doctest::Approx(44.97f).epsilon(0.0005));
    CHECK(crouch_max == doctest::Approx(62.97f).epsilon(0.0005));
}

TEST_CASE("pmove: ground acceleration and stopping (table D, Dagger 250)") {
    Runner r = runner(flat_world());
    const movelab::AccelResult a = movelab::measure_accel(r, 0, 0, 0, 0.0f);
    MESSAGE("accel ticks: 50% " << a.t50 << " 90% " << a.t90 << " 100% " << a.t100 << " 240u/s " << a.t240);
    CHECK(a.t50 == 9);
    CHECK(a.t90 == 22);
    CHECK(a.t100 == 31);
    const movelab::StopResult s = movelab::measure_stop(r, 0, 0, 0, 90.0f);
    MESSAGE("release: accurate " << s.release_accurate << " stop " << s.release_stop << "; counter-strafe: accurate "
                                 << s.counter_accurate << " zero " << s.counter_zero << " window "
                                 << s.counter_window);
    CHECK(s.release_accurate == 14);
    CHECK(s.release_stop == 27);
    CHECK(s.counter_accurate == 5);
    CHECK(s.counter_zero == 8);
    CHECK(s.counter_window == 9);
}

TEST_CASE("pmove: D-11 slow states reach their target speed (table E, fix B)") {
    struct Case {
        std::string name;
        f32 item;
        u16 buttons;
        f32 scale;
        f32 status;
        f32 max_seconds;
    };
    const Case cases[] = {
        {"walk dagger", 250, game::kButtonWalk, 0.52f, 1.0f, 0.42f},
        {"crouch dagger", 250, game::kButtonDuck, 0.34f, 1.0f, 0.30f},
        {"crouch void lance", 200, game::kButtonDuck, 0.34f, 1.0f, 0.25f},
        {"walk bulwark", 140, game::kButtonWalk, 0.52f, 1.0f, 0.25f},
        {"crouch bulwark rime", 140, game::kButtonDuck, 0.34f, 0.55f, 0.10f},
        {"walk dagger rime", 250, game::kButtonWalk, 0.52f, 0.55f, 0.25f},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        Runner r = runner(flat_world(), c.item);
        r.speed_scale = c.status;
        const f32 target = c.item * c.status * c.scale;
        // Crouching on the ground takes duck_time before the full duck
        // scale applies; the sheet's numbers assume an instant state. Start
        // already crouched for the duck cases.
        r.spawn_on_floor(0, 0, 0);
        if (c.buttons & game::kButtonDuck) r.steps(cmd(0, 0, 0, 0, game::kButtonDuck), 20);
        const int ticks = movelab::ticks_until(r, cmd(0, 0, 127, 0, c.buttons), 256,
                                               [&](Runner& rr) { return rr.speed2d() >= 0.9f * target; });
        MESSAGE(c.name << ": target " << target << " u/s, 90% after " << ticks << " ticks");
        REQUIRE(ticks > 0);
        CHECK(static_cast<f32>(ticks) * kTickSecondsF <= c.max_seconds);
        // ... and settles exactly on the target.
        r.steps(cmd(0, 0, 127, 0, c.buttons), 128);
        CHECK(r.speed2d() == doctest::Approx(target).epsilon(0.001));
    }
}

TEST_CASE("pmove: ideal strafe-jump landing speed (table F)") {
    struct Case {
        f32 item;
        f32 landing;
    };
    for (const Case c : {Case{250, 318.1f}, Case{221, 295.9f}, Case{200, 280.5f}}) {
        Runner r = runner(flat_world(), c.item);
        const movelab::StrafeJumpResult s = movelab::measure_strafe_jump(r, -2000, 0, 0);
        MESSAGE("strafe-jump item " << c.item << ": take-off " << s.takeoff << " landing " << s.landing
                                    << " air path " << s.air_path << " ticks " << s.air_ticks);
        CHECK(s.landing == doctest::Approx(c.landing).epsilon(0.003));
    }
}

TEST_CASE("pmove: bunny-hop chains, cap, landing penalty and Arena (table G)") {
    struct Case {
        f32 item;
        f32 cap;
        u32 penalty;
        f32 expect_avg;
    };
    const Case cases[] = {{250, 1.15f, 1, 272}, {250, 1.15f, 0, 316}, {250, 1.0f, 1, 249},
                          {250, 0.0f, 1, 493}, {221, 1.15f, 1, 249}, {221, 1.15f, 0, 287}};
    for (const Case& c : cases) {
        game::MoveVars v;
        v.bhop_cap = c.cap;
        v.landing_penalty = c.penalty;
        Runner r = runner(flat_world(), c.item, v);
        const movelab::BhopResult b = movelab::measure_bhop(r, -3500, 0, 0, 10);
        CAPTURE(c.item);
        CAPTURE(c.cap);
        CAPTURE(c.penalty);
        MESSAGE("bhop item " << c.item << " cap " << c.cap << " penalty " << c.penalty << ": average " << b.average
                             << " (sheet " << c.expect_avg << "), hops " << b.takeoff_speeds.size());
        REQUIRE(b.takeoff_speeds.size() == 10);
        CHECK(b.cap_respected);
        CHECK(b.average == doctest::Approx(c.expect_avg).epsilon(0.02));
    }
}

TEST_CASE("pmove: fall damage curve (table H)") {
    struct Case {
        f32 height;
        f32 damage;
        bool lethal;
    };
    const Case cases[] = {{64, 0, false}, {192, 0, false}, {256, 13, false}, {320, 31, false},
                          {448, 59, false}, {576, 85, false}, {704, 100, true}};
    for (const Case& c : cases) {
        Runner r = runner(flat_world());
        const movelab::FallResult f = movelab::measure_fall(r, 0, 0, 0, c.height);
        MESSAGE("fall " << c.height << ": impact " << f.impact << " damage " << f.damage << " lethal " << f.lethal);
        REQUIRE(f.landed);
        CHECK(std::fabs(f.damage - c.damage) <= 1.0f);
        CHECK(f.lethal == c.lethal);
    }
    game::MoveVars v;
    bool lethal = true;
    CHECK(game::pmove_fall_damage(580.0f, v, &lethal) == 0.0f);
    CHECK_FALSE(lethal);
    CHECK(game::pmove_fall_damage(802.0f, v, &lethal) == doctest::Approx(50.0f));
    CHECK(game::pmove_fall_damage(1024.0f, v, &lethal) == 100.0f);
    CHECK(lethal);
}

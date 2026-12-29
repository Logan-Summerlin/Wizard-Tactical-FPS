// The movement rules of pmove, one test per rule: the numbers of the movement metrics sheet, then stairs, slopes, surfing,
// ladders, water, crouching, edges, un-sticking and the events, on the lab world and small purpose-built worlds.
#include <doctest.h>

#include <cmath>
#include <utility>

#include "engine/core/rng.h"
#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;

namespace {

constexpr f32 kRest = kDistEpsilon;  // the hull bottom rests 1/32 above floors
constexpr u16 kJump = game::kButtonJump, kDuck = game::kButtonDuck, kWalk = game::kButtonWalk;

game::UserCmd press(u16 buttons) { return cmd(0.0f, 0.0f, 0, 0, buttons); }
const game::UserCmd kIdle = cmd(0.0f);
const game::UserCmd kForward = cmd(0.0f, 0.0f, 127);

// Steps until the player lands and returns that tick's events.
game::PmoveEvents fall_until_landed(Runner& r, const game::UserCmd& c = kIdle) {
    for (int i = 0; i < 400; ++i) {
        r.step(c);
        if (r.ev.has(game::kPmEvLanded)) return r.ev;
    }
    FAIL("never landed");
    return r.ev;
}

}  // namespace

// ---- The movement metrics sheet ----

TEST_CASE("pmove: jump and crouch-jump apex and air time") {
    struct Case {
        int duck_tick;
        f32 apex;
        int land_tick;
    };
    for (const Case& c :
         {Case{-1, 44.97f, 43}, Case{0, 62.97f, 47}, Case{8, 62.97f, 47}, Case{20, 62.97f, 47}, Case{29, 0.0f, 0}}) {
        CAPTURE(c.duck_tick);
        Runner r = runner(flat_world());
        r.spawn_on_floor(0, 0, 0);
        f32 apex = 0.0f;
        int apex_tick = 0, tick = 0;
        do {
            const bool duck = c.duck_tick >= 0 && tick >= c.duck_tick;
            r.step(press(static_cast<u16>((tick == 0 ? kJump : 0) | (duck ? kDuck : 0))));
            ++tick;
            if (r.feet() > apex) {
                apex = r.feet();
                apex_tick = tick;
            }
        } while (!r.on_ground() && tick < 200);
        if (c.apex == 0.0f) {
            CHECK(apex < 60.0f);  // ducking after the apex gives less
            continue;
        }
        CHECK(apex == doctest::Approx(c.apex + kRest).epsilon(0.0005));
        CHECK(tick == c.land_tick);
        CHECK(game::pmove_ducked(r.s) == (c.duck_tick >= 0));
        if (c.duck_tick < 0) CHECK(apex_tick == 21);
    }
}

TEST_CASE("pmove: a jump mounts ledges up to 44.97, a crouch-jump up to 62.97") {
    struct Case {
        f32 height;
        bool crouch, mounts;
    };
    for (const Case& c : {Case{40, false, true}, Case{44.94f, false, true}, Case{45.0f, false, false},
                          Case{56, true, true}, Case{62.94f, true, true}, Case{63.0f, true, false}}) {
        CAPTURE(c.height);
        const auto w = make_world([&](CollisionBuilder& b) {
            b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
            b.add_box(Vec3(0, -256, 0), Vec3(512, 256, c.height));
        });
        Runner r = runner(*w);
        r.spawn_on_floor(-16.25f, 0.0f, 0.0f);
        const u16 duck = c.crouch ? kDuck : 0;
        r.step(cmd(0.0f, 0.0f, 127, 0, kJump | duck));
        r.steps(cmd(0.0f, 0.0f, 127, 0, duck), 95);
        CHECK((r.on_ground() && r.feet() > c.height - 0.5f && r.s.origin.x > 0.0f) == c.mounts);
    }
}

TEST_CASE("pmove: ground acceleration, release stop and counter-strafe ticks (250 u/s)") {
    Runner r = runner(flat_world());
    // Ticks of `c` until `done`.
    auto ticks_until = [&](const game::UserCmd& c, auto done) {
        for (int n = 1; n <= 200; ++n) {
            r.step(c);
            if (done(r)) return n;
        }
        return -1;
    };
    auto from_rest = [&](f32 speed) {
        r.spawn_on_floor(0, 0, 0);
        return ticks_until(kForward, [&](Runner& p) { return p.speed2d() >= speed; });
    };
    CHECK(from_rest(125.0f) == 9);
    CHECK(from_rest(225.0f) == 22);
    CHECK(from_rest(249.99f) == 31);
    constexpr f32 kAccurate = 0.34f * 250.0f;
    auto from_full_speed = [&](const game::UserCmd& c, auto done) {
        r.spawn_on_floor(0, 0, 0);
        r.steps(kForward, 64);
        return ticks_until(c, done);
    };
    const game::UserCmd counter = cmd(0.0f, 0.0f, -127);
    CHECK(from_full_speed(kIdle, [](Runner& p) { return p.speed2d() <= kAccurate; }) == 14);
    CHECK(from_full_speed(kIdle, [](Runner& p) { return p.speed2d() == 0.0f; }) == 27);
    CHECK(from_full_speed(counter, [](Runner& p) { return p.speed2d() <= kAccurate; }) == 5);
    CHECK(from_full_speed(counter, [](Runner& p) { return p.s.velocity.x <= 0.0f; }) == 8);
    CHECK(from_full_speed(counter, [](Runner& p) { return p.s.velocity.x < -kAccurate; }) == 5 + 9);
}

TEST_CASE("pmove: walking, crouching and slowed players reach exactly their target speed, soon") {
    struct Case {
        f32 item;
        u16 buttons;
        f32 scale, status, max_seconds;
    };
    for (const Case& c : {Case{250, kWalk, 0.52f, 1.0f, 0.42f}, Case{250, kDuck, 0.34f, 1.0f, 0.30f},
                          Case{200, kDuck, 0.34f, 1.0f, 0.25f}, Case{140, kWalk, 0.52f, 1.0f, 0.25f},
                          Case{140, kDuck, 0.34f, 0.55f, 0.10f}, Case{250, kWalk, 0.52f, 0.55f, 0.25f}}) {
        CAPTURE(c.item);
        CAPTURE(c.buttons);
        CAPTURE(c.status);
        Runner r = runner(flat_world(), c.item);
        r.speed_scale = c.status;
        const f32 target = c.item * c.status * c.scale;
        r.spawn_on_floor(0, 0, 0);
        if (c.buttons & kDuck) r.steps(press(kDuck), 20);  // the sheet starts already crouched
        const game::UserCmd go = cmd(0, 0, 127, 0, c.buttons);
        r.steps(go, static_cast<int>(c.max_seconds * 64.0f));
        CHECK(r.speed2d() >= 0.9f * target);
        r.steps(go, 128);
        CHECK(r.speed2d() == doctest::Approx(target).epsilon(0.001));
    }
}

TEST_CASE("pmove: strafe-jump landing speed; bunny-hop chains with the cap and the landing penalty") {
    // Runs up, then one perfectly timed hop with the ideal strafer.
    auto hop = [](Runner& r, auto each_tick) {
        r.step(autostrafe_cmd(r.s, 0.0f, kJump));
        CHECK(r.ev.has(game::kPmEvJumped));
        each_tick();
        while (!r.on_ground()) {
            r.step(autostrafe_cmd(r.s, 0.0f));
            each_tick();
        }
    };
    for (const auto& [item, landing] : {std::pair{250.0f, 318.1f}, {221.0f, 295.9f}, {200.0f, 280.5f}}) {
        Runner r = runner(flat_world(), item);
        r.spawn_on_floor(-2000, 0, 0);
        r.steps(kForward, 64);
        hop(r, [] {});
        CHECK(r.speed2d() == doctest::Approx(landing).epsilon(0.003));
    }
    struct Case {
        f32 item, cap;
        u32 penalty;
        f32 average;
    };
    for (const Case& c : {Case{250, 1.20f, 1, 280}, Case{250, 1.20f, 0, 326}, Case{250, 1.0f, 1, 249},
                          Case{250, 0.0f, 1, 493}, Case{221, 1.20f, 1, 256}, Case{221, 1.20f, 0, 296}}) {
        CAPTURE(c.item);
        CAPTURE(c.cap);
        CAPTURE(c.penalty);
        game::MoveVars v;
        v.bhop_cap = c.cap;
        v.landing_penalty = c.penalty;
        Runner r = runner(flat_world(), c.item, v);
        r.spawn_on_floor(-3500, 0, 0);
        r.steps(kForward, 64);
        f32 path = 0.0f;
        int ticks = 0;
        for (int n = 0; n < 10; ++n) {
            const int first = ticks;
            hop(r, [&] {
                path += r.speed2d();
                // The take-off speed is capped; its tick already holds one tick of air acceleration (at most 30 u/s).
                if (ticks++ == first && c.cap > 0.0f) CHECK(r.speed2d() <= c.item * c.cap + v.air_wishcap + 0.01f);
            });
        }
        CHECK(path / static_cast<f32>(ticks) == doctest::Approx(c.average).epsilon(0.02));
    }
}

TEST_CASE("pmove: fall damage curve; deep water and ladders break a fall") {
    struct Case {
        f32 height, damage;
        bool lethal;
    };
    for (const Case& c : {Case{192, 0, false}, Case{256, 13, false}, Case{448, 59, false}, Case{704, 100, true}}) {
        CAPTURE(c.height);
        Runner r = runner(flat_world());
        r.s = game::pmove_spawn_state(Vec3(0, 0, c.height + 36.0f + kRest));
        const game::PmoveEvents ev = fall_until_landed(r);
        CHECK(std::fabs(ev.fall_damage - c.damage) <= 1.0f);
        CHECK(ev.fall_lethal == c.lethal);
        CHECK(ev.has(game::kPmEvFallDamage) == (c.damage > 0.0f));
    }
    const game::MoveVars v;
    bool lethal = true;
    CHECK(game::pmove_fall_damage(580.0f, v, &lethal) == 0.0f);
    CHECK_FALSE(lethal);
    CHECK(game::pmove_fall_damage(802.0f, v, &lethal) == doctest::Approx(50.0f));
    CHECK(game::pmove_fall_damage(1024.0f, v, &lethal) == 100.0f);
    CHECK(lethal);
    // A 700-unit fall into feet-deep water hurts, into deep water it does not.
    for (const f32 depth : {20.0f, 100.0f}) {
        CAPTURE(depth);
        const auto w = make_world([depth](CollisionBuilder& b) {
            b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
            b.add_box(Vec3(-512, -512, 0), Vec3(512, 512, depth), gbsp::kContentsWater);
        });
        Runner r = runner(*w);
        r.s = game::pmove_spawn_state(Vec3(0, 0, 736));
        CHECK(fall_until_landed(r).has(game::kPmEvFallDamage) == (depth < 50.0f));
    }
    // A ladder caught on the way down.
    const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
        b.add_box(Vec3(64, -64, 0), Vec3(80, 64, 1200));
        b.add_box(Vec3(56, -32, 0), Vec3(64, 32, 200), gbsp::kContentsLadder);
    });
    Runner r = runner(*w);
    r.s = game::pmove_spawn_state(Vec3(40, 0, 1000));
    for (int n = 0; n < 128 && !(r.s.flags & game::kPmOnLadder); ++n) r.step(kIdle);
    CHECK((r.s.flags & game::kPmOnLadder) != 0);
    CHECK(r.s.fall_speed == 0.0f);
    CHECK_FALSE(fall_until_landed(r, cmd(0.0f, 45.0f, 127)).has(game::kPmEvFallDamage));
}

// ---- Stairs, slopes, ladders, water ----

TEST_CASE("pmove: stairs of 8..18 units are walked up with step events, 20 blocks (sv_stepsize 18)") {
    for (int i = 0; i < 5; ++i) {
        const f32 h = lab::kStepHeights[i];
        CAPTURE(h);
        Runner r = runner(lab_world());
        REQUIRE(r.spawn_on_floor(lab::stairs_cx(i), lab::stairs_y0() - 64.0f, 0.0f));
        f32 stepped = 0.0f;
        for (int n = 0; n < 192; ++n) {
            r.step(cmd(90.0f, 0.0f, 127));
            if (r.ev.has(game::kPmEvStep)) stepped += r.ev.step_height;
        }
        const f32 top = h <= 18.0f ? h * static_cast<f32>(lab::kStairSteps) : 0.0f;
        CHECK(r.on_ground());
        CHECK(r.feet() == doctest::Approx(top + kRest).epsilon(1e-3));
        CHECK(stepped == doctest::Approx(top).epsilon(1e-3));
    }
}

TEST_CASE("pmove: stairs are climbed along every horizontal axis") {
    struct Flight {
        RampDir rise;
        f32 yaw;
        Vec3 corner, top_lo, top_hi;  // the flight and the platform on its top
    };
    for (const Flight& f :
         {Flight{RampDir::PosX, 0.0f, Vec3(64, -64, 0), Vec3(192, -64, 0), Vec3(900, 64, 128)},
          Flight{RampDir::PosY, 90.0f, Vec3(-64, 64, 0), Vec3(-64, 192, 0), Vec3(64, 900, 128)},
          Flight{RampDir::NegX, 180.0f, Vec3(-192, -64, 0), Vec3(-900, -64, 0), Vec3(-192, 64, 128)},
          Flight{RampDir::NegY, 270.0f, Vec3(-64, -192, 0), Vec3(-64, -900, 0), Vec3(64, -192, 128)}}) {
        CAPTURE(f.yaw);
        const auto w = make_world([&](CollisionBuilder& b) {
            b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
            b.add_stairs(f.corner, f.rise, 8, 16, 16, 128);
            b.add_box(f.top_lo, f.top_hi);
        });
        Runner r = runner(*w);
        REQUIRE(r.spawn_on_floor(0, 0, 0));
        r.steps(cmd(f.yaw, 0.0f, 127), 128);
        CHECK(r.feet() == doctest::Approx(128.0f + kRest).epsilon(1e-3));
    }
}

TEST_CASE("pmove: a step of 1 unit is reported, a ramp reports none") {
    const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(64, -512, 0), Vec3(1024, -1, 1));
        b.add_ramp(Vec3(64, 0, 0), Vec2(512, 512), RampDir::PosX, 30.0f);
    });
    for (const bool ramp : {false, true}) {
        CAPTURE(ramp);
        Runner r = runner(*w);
        REQUIRE(r.spawn_on_floor(0.0f, ramp ? 256.0f : -256.0f, 0.0f));
        int steps = 0;
        f32 height = 0.0f;
        for (int n = 0; n < 64; ++n) {
            r.step(kForward);
            if (!r.ev.has(game::kPmEvStep)) continue;
            ++steps;
            height += r.ev.step_height;
        }
        CHECK(r.on_ground());
        CHECK(steps == (ramp ? 0 : 1));
        CHECK(height == (ramp ? 0.0f : 1.0f));
        if (ramp) CHECK(r.feet() > 50.0f);
    }
}

TEST_CASE("pmove: ramps of 30 and 44 degrees are walkable, 46 and 50 slide (normal z 0.7)") {
    for (int i = 0; i < 4; ++i) {
        const f32 angle = lab::kSlopes[i];
        CAPTURE(angle);
        Runner r = runner(lab_world());
        const f32 run = lab::ramp_run(lab::kSlopePlatformZ, angle);
        REQUIRE(r.spawn_on_floor(lab::slope_cx(i), lab::slope_platform_y() - run - 64.0f, 0.0f));
        int ground_ticks_on_slope = 0;
        for (int n = 0; n < 256; ++n) {
            r.step(cmd(90.0f, 0.0f, 127));
            if (r.on_ground() && r.feet() > 4.0f && r.feet() < 120.0f) {
                ++ground_ticks_on_slope;
                CHECK_FALSE(r.ev.has(game::kPmEvStep));  // a ramp is no stair
            }
        }
        if (angle < 45.0f) {
            CHECK(r.feet() == doctest::Approx(lab::kSlopePlatformZ + kRest).epsilon(1e-3));
            CHECK(ground_ticks_on_slope > 10);
        } else {
            CHECK(r.feet() < lab::kSlopePlatformZ - 8.0f);
            CHECK(ground_ticks_on_slope == 0);
            r.steps(cmd(90.0f), 128);  // let go: slides back down to the floor
            CHECK(r.on_ground());
            CHECK(r.feet() == doctest::Approx(kRest).epsilon(1e-3));
        }
    }
}

TEST_CASE("pmove: running up a 30 degree ramp launches the player above about 416 u/s") {
    const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -512, -64), Vec3(2048, 512, 0));
        b.add_ramp(Vec3(0, -512, 0), Vec2(1024, 1024), RampDir::PosX, 30.0f);
    });
    for (const f32 speed : {400.0f, 430.0f}) {
        CAPTURE(speed);
        game::MoveVars v;
        v.maxspeed = 2000.0f;
        Runner r = runner(*w, speed, v);
        r.spawn_on_floor(-600, 0, 0);
        r.s.velocity = Vec3(speed, 0, 0);
        bool launched = false;
        for (int n = 0; n < 128 && !launched; ++n) {
            r.step(kForward);
            launched = !r.on_ground() && r.s.origin.x > 0.0f && r.s.origin.x < 1024.0f - 32.0f;
        }
        CHECK(launched == (speed > 416.0f));
    }
}

TEST_CASE("pmove: surfing a 60 degree slope keeps the speed and never grounds") {
    Runner r = runner(lab_world());
    const f32 run = lab::ramp_run(lab::kSurfHeight, lab::kSurfAngle);
    r.s = game::pmove_spawn_state(Vec3(1200.0f, lab::lane_y1(lab::kLaneSurf) - run * 0.5f, 260.0f));
    r.s.velocity = Vec3(900.0f, 0.0f, 0.0f);
    for (int n = 0; n < 128; ++n) {
        r.step(cmd(0.0f, 0.0f, 0, -127));  // strafe left = into the slope
        CHECK_FALSE(r.on_ground());
        if (n > 8) CHECK(r.s.velocity.x > 850.0f);
    }
    CHECK(r.s.origin.z > 40.0f);  // still up on the slope after 2 s
}

TEST_CASE("pmove: a ladder is climbed at 200 u/s times the forward input, left on top or by a jump") {
    Runner r = runner(lab_world());
    REQUIRE(r.spawn_on_floor(640.0f, lab::tower_y0() - 32.5f, 0.0f));
    int attached = 0;
    for (int n = 0; n < 200 && !(r.on_ground() && r.feet() > lab::kLadderTowerZ - 1.0f); ++n) {
        const bool half = r.feet() > 150.0f && r.feet() < 200.0f;
        const f32 feet = r.feet();
        r.step(cmd(90.0f, 0.0f, half ? 64 : 127));
        if (r.ev.has(game::kPmEvLadderOn)) ++attached;
        if (feet > 50.0f && feet < 250.0f) {
            CHECK(r.s.velocity.z == doctest::Approx(half ? 200.0f * 64.0f / 127.0f : 200.0f).epsilon(1e-4));
        }
    }
    CHECK(attached == 1);
    CHECK(r.feet() == doctest::Approx(lab::kLadderTowerZ + kRest).epsilon(1e-3));
    // Half way up, look down past sv_ladder_down_pitch: forward goes down.
    REQUIRE(r.spawn_on_floor(640.0f, lab::tower_y0() - 32.5f, 0.0f));
    r.steps(cmd(90.0f, 0.0f, 127), 40);
    r.steps(cmd(90.0f, 45.0f, 127), 10);
    CHECK(r.s.velocity.z == doctest::Approx(-200.0f));
    // Jump off: pushed away from the ladder, which is ignored for a while.
    r.step(cmd(90.0f, 0.0f, 0, 0, kJump));
    CHECK(r.ev.has(game::kPmEvLadderJump));
    CHECK(r.s.velocity.y == doctest::Approx(-270.0f).epsilon(1e-3));
    r.steps(cmd(90.0f), 30);
    CHECK((r.s.flags & game::kPmOnLadder) == 0);
    CHECK(r.s.origin.y < lab::tower_y0() - 56.0f);
}

TEST_CASE("pmove: swimming at 0.7 speed, sinking when idle, the water jump out of a pool") {
    Runner r = runner(lab_world());
    r.s = game::pmove_spawn_state(Vec3(1832.0f, 1280.0f, -90.0f));
    r.steps(kForward, 96);
    CHECK(r.s.water_level == 3);
    CHECK(length(r.s.velocity) == doctest::Approx(250.0f * 0.7f).epsilon(0.01));
    r.s = game::pmove_spawn_state(Vec3(2048.0f, 1280.0f, -60.0f));
    r.steps(cmd(90.0f), 48);
    CHECK(r.s.velocity.z == doctest::Approx(-60.0f).epsilon(0.01));
    r.s = game::pmove_spawn_state(Vec3(2048.0f, 1350.0f, -30.0f));
    bool water_jump = false;
    for (int n = 0; n < 200 && !(r.on_ground() && r.s.water_level == 0); ++n) {
        r.step(cmd(90.0f, 0.0f, 127, 0, kJump));
        water_jump |= r.ev.has(game::kPmEvWaterJump);
    }
    CHECK(water_jump);
    CHECK(r.feet() == doctest::Approx(kRest).epsilon(1e-3));
    CHECK(r.s.origin.y > lab::kPoolY1);
    // No water jump against a ledge below the waist.
    const auto low = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -264), Vec3(512, 512, -200));
        b.add_box(Vec3(100, -512, -200), Vec3(512, 512, -10));
        b.add_box(Vec3(-512, -512, -200), Vec3(512, 512, 0), gbsp::kContentsWater);
    });
    Runner l = runner(*low);
    l.s = game::pmove_spawn_state(Vec3(80, 0, -10));
    l.step(cmd(0.0f, 0.0f, 127, 0, kJump));
    REQUIRE(l.s.water_level == 2u);
    CHECK_FALSE(l.ev.has(game::kPmEvWaterJump));
}

TEST_CASE("pmove: water levels, the deepest liquid and the transition events") {
    const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
        b.add_box(Vec3(-512, -512, 0), Vec3(512, 512, 60), gbsp::kContentsSlime);
        b.add_box(Vec3(-512, -512, 60), Vec3(512, 512, 100), gbsp::kContentsWater);
    });
    struct Case {
        u32 before;
        f32 z;  // origin z (feet sample at z - 35, eyes at z + 28)
        u32 level, contents, events;
    };
    for (const Case& c :
         {Case{0, 110.0f, 1, gbsp::kContentsWater, game::kPmEvEnterWater}, Case{1, 140.0f, 0, 0, game::kPmEvLeaveWater},
          Case{0, 80.0f, 2, gbsp::kContentsWater, game::kPmEvEnterWater},  // feet in slime
          Case{2, 50.0f, 3, gbsp::kContentsWater, game::kPmEvHeadUnder},
          Case{3, 80.0f, 2, gbsp::kContentsWater, game::kPmEvHeadOut}}) {
        CAPTURE(c.before);
        CAPTURE(c.z);
        Runner r = runner(*w);
        r.s = game::pmove_spawn_state(Vec3(0, 0, c.z));
        r.s.water_level = c.before;
        r.step(kIdle);
        const u32 all = game::kPmEvEnterWater | game::kPmEvLeaveWater | game::kPmEvHeadUnder | game::kPmEvHeadOut;
        CHECK(r.s.water_level == c.level);
        CHECK(r.s.water_contents == c.contents);
        CHECK((r.ev.flags & all) == c.events);
    }
}

// ---- Crouching, edges, corners, being stuck ----

TEST_CASE("pmove: crouched under a ceiling a player stays crouched, cannot jump and stands up outside") {
    const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(0, -512, 48), Vec3(256, 512, 128));  // 48-unit crawl space
    });
    Runner r = runner(*w);
    REQUIRE(r.spawn_on_floor(-100, 0, 0));
    r.steps(press(kDuck), 20);
    r.steps(cmd(0.0f, 0.0f, 127, 0, kDuck), 150);  // crawl in
    REQUIRE(r.s.origin.x > 64.0f);
    REQUIRE(r.s.origin.x < 200.0f);
    r.steps(kIdle, 8);  // release duck inside
    CHECK(game::pmove_ducked(r.s));
    r.step(press(kJump));
    CHECK_FALSE(r.ev.has(game::kPmEvJumped));
    CHECK(r.on_ground());
    r.steps(kForward, 30);
    CHECK(r.speed2d() <= 250.0f * 0.34f + 0.01f);
    for (int n = 0; n < 200 && game::pmove_ducked(r.s); ++n) r.step(kForward);
    CHECK(r.ev.has(game::kPmEvUnduck));
    CHECK(r.s.origin.x > 256.0f + 16.0f);
    CHECK(r.feet() == doctest::Approx(kRest).epsilon(1e-3));
}

TEST_CASE("pmove: the crouch takes 0.25 s with a smooth eye, at once in the air; the third quick press fatigues") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    f32 prev = game::pmove_eye_position(r.s).z;
    CHECK(prev == doctest::Approx(64.0f + kRest));
    int ticks = 0;
    for (; !game::pmove_ducked(r.s) && ticks < 64; ++ticks) {
        r.step(press(kDuck));
        const f32 eye = game::pmove_eye_position(r.s).z;
        CHECK(eye <= prev + 1e-4f);
        CHECK(prev - eye <= 34.0f / 16.0f + 1e-3f);
        prev = eye;
    }
    CHECK(ticks == 16);
    CHECK(prev == doctest::Approx(30.0f + kRest).epsilon(1e-4));
    CHECK(r.feet() == doctest::Approx(kRest).epsilon(1e-4));  // feet planted
    r.step(kIdle);  // standing up: the hull switches at once, the eye rises smoothly
    CHECK_FALSE(game::pmove_ducked(r.s));
    CHECK(game::pmove_eye_position(r.s).z < 34.0f);
    r.steps(kIdle, 16);
    CHECK(game::pmove_eye_position(r.s).z == doctest::Approx(64.0f + kRest).epsilon(1e-4));

    r.step(press(kJump));
    r.step(press(kDuck));
    CHECK_FALSE(r.on_ground());
    CHECK(game::pmove_ducked(r.s));
    CHECK(r.s.duck_amount == 1.0f);

    REQUIRE(r.spawn_on_floor(0, 0, 0));
    for (int n = 1; n <= 3; ++n) {
        CAPTURE(n);
        r.step(press(kDuck));
        CHECK(r.ev.has(game::kPmEvDuckFatigue) == (n == 3));
        r.step(kIdle);
    }
    r.steps(kIdle, 8);
    for (ticks = 0; !game::pmove_ducked(r.s) && ticks < 64; ++ticks) r.step(press(kDuck));
    CHECK(ticks > 16);  // slower while fatigued
}

TEST_CASE("pmove: edge friction stops a player sliding toward a ledge") {
    auto slide_end = [](f32 edgefriction) {
        game::MoveVars v;
        v.edgefriction = edgefriction;
        Runner r = runner(edge_world(), 250.0f, v);
        r.spawn_on_floor(-30.0f, 0, 0);
        r.s.velocity = Vec3(250.0f, 0.0f, 0.0f);
        r.steps(kIdle, 64);
        return r.s.origin.x;
    };
    CHECK(slide_end(2.0f) < slide_end(1.0f));
    CHECK(slide_end(2.0f) < 16.0f);  // still on the platform (the hull overlaps the edge)
}

TEST_CASE("pmove: pushing into a wall, a corner or a crease comes to rest and does not jitter") {
    const auto corner = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_box(Vec3(256, -1024, 0), Vec3(320, 1024, 128));
        b.add_box(Vec3(-1024, 256, 0), Vec3(320, 320, 128));
    });
    const f32 wall = 256.0f - 16.0f - kRest;
    struct Case {
        const TestWorld* world;
        f32 start_x, start_y, yaw;
    };
    for (const Case& c :
         {Case{corner.get(), 0, 0, 0.0f}, Case{corner.get(), 0, 0, 45.0f}, Case{&crease_world(), -200, 30, 0.0f}}) {
        CAPTURE(c.start_x);
        CAPTURE(c.yaw);
        Runner r = runner(*c.world);
        REQUIRE(r.spawn_on_floor(c.start_x, c.start_y, 0));
        r.steps(cmd(c.yaw, 0.0f, 127), 256);
        const Vec3 rest = r.s.origin;
        for (int n = 0; n < 256; ++n) {
            r.step(cmd(c.yaw, 0.0f, 127));
            CHECK_FALSE(r.ev.has(game::kPmEvStuck));
        }
        CHECK(length(r.s.origin - rest) < 0.01f);
        CHECK(r.on_ground());
        if (c.world == corner.get()) CHECK(rest.x == doctest::Approx(wall).epsilon(1e-4));
        if (c.yaw == 45.0f) CHECK(rest.y == doctest::Approx(wall).epsilon(1e-4));
    }
}

TEST_CASE("pmove: idle players do not drift on flat ground or walkable slopes") {
    for (const f32 angle : {0.0f, 10.0f, 44.0f}) {
        for (const u16 buttons : {u16(0), kDuck}) {
            CAPTURE(angle);
            CAPTURE(buttons);
            const auto w = make_world([angle](CollisionBuilder& b) {
                b.add_box(Vec3(-2048, -2048, -64), Vec3(2048, 2048, 0));
                if (angle > 0.0f) b.add_ramp(Vec3(-256, -256, 0), Vec2(1024, 512), RampDir::PosX, angle);
            });
            Runner r = runner(*w);
            REQUIRE(r.spawn(Vec3(256.0f, 0.0f, 512.0f * std::tan(angle * kPi / 180.0f) + 60.0f), 128.0f));
            r.steps(press(buttons), 64);  // land, finish the crouch
            const Vec3 start = r.s.origin;
            for (int n = 0; n < 20000; ++n) {
                r.step(cmd(static_cast<f32>((n * 7) % 360), 0.0f, 0, 0, buttons));
                REQUIRE(r.on_ground());
                REQUIRE(length(r.s.origin - start) <= (angle > 0.0f ? 1.0f / 64.0f : 0.0f));
            }
        }
    }
}

TEST_CASE("pmove: running in circles for 100k ticks never sinks or lifts off, and the speed does not creep up") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.steps(press(0), 4);
    const f32 rest_z = r.s.origin.z;
    f32 fastest[2] = {};  // in each half of the run
    for (int n = 0; n < 100000; ++n) {
        // 2 degrees a tick, with a diagonal input half of the time.
        const int side = (n / 2500) % 2 == 0 ? 0 : (n / 5000) % 2 == 0 ? -127 : 127;
        r.step(cmd(static_cast<f32>((n * 2) % 360), 0.0f, 127, side));
        REQUIRE(r.on_ground());
        REQUIRE(r.s.origin.z == rest_z);
        f32& half = fastest[n / 50000];
        half = grim::max(half, r.speed2d());
    }
    CHECK(fastest[1] <= fastest[0] + 1e-3f);
    CHECK(fastest[0] <= r.vars.maxspeed);
    CHECK(std::fabs(r.s.origin.x) < 4096.0f);
    CHECK(std::fabs(r.s.origin.y) < 4096.0f);
}

TEST_CASE("pmove: a player in solid is nudged out, nearest first, up before the rest, or reported stuck once") {
    auto first_step = [](Vec3 origin, auto&& build) {
        const auto w = make_world(build);
        Runner r = runner(*w);
        r.s = game::pmove_spawn_state(origin);
        r.step(kIdle);
        return r.ev;
    };
    // A solid block with one hull-sized pocket at `offset`.
    auto unstick = [&](Vec3 offset) {
        return first_step(Vec3(), [&](CollisionBuilder& b) {
            const Vec3 lo = offset + game::kHullStandMins, hi = offset + game::kHullStandMaxs;
            b.add_box(Vec3(-128, -128, -128), Vec3(lo.x, 128, 128));
            b.add_box(Vec3(hi.x, -128, -128), Vec3(128, 128, 128));
            b.add_box(Vec3(-128, -128, -128), Vec3(128, lo.y, 128));
            b.add_box(Vec3(-128, hi.y, -128), Vec3(128, 128, 128));
            b.add_box(Vec3(-128, -128, -128), Vec3(128, 128, lo.z));
            b.add_box(Vec3(-128, -128, hi.z), Vec3(128, 128, 128));
        });
    };
    for (const f32 dist : {0.125f, 2.0f, 32.0f}) {
        for (int dir = 0; dir < 27; ++dir) {
            const int x = dir % 3 - 1, y = dir / 3 % 3 - 1, z = dir / 9 - 1;
            const Vec3 offset = Vec3(static_cast<f32>(x), static_cast<f32>(y), static_cast<f32>(z)) * dist;
            if (offset == Vec3()) continue;
            CAPTURE(dist);
            CAPTURE(dir);
            const game::PmoveEvents ev = unstick(offset);
            REQUIRE(ev.has(game::kPmEvUnstuck));
            CHECK(ev.unstuck_offset == offset);
        }
    }
    CHECK(unstick(Vec3(0, 0, 40.0f)).has(game::kPmEvStuck));  // beyond the largest distance
    // Into the edge of a block: 3.9 deep from above, `side` deep from the side.
    for (const f32 side : {3.9f, 1.9f}) {
        const game::PmoveEvents ev = first_step(Vec3(), [side](CollisionBuilder& b) {
            b.add_box(Vec3(16.0f - side, -512, -512), Vec3(512, 512, -36.0f + 3.9f));
        });
        CHECK(ev.unstuck_offset == (side > 2.0f ? Vec3(0, 0, 4) : Vec3(-2, 0, 0)));
    }

    const auto solid = make_world([](CollisionBuilder& b) { b.add_box(Vec3(-512, -512, -512), Vec3(512, 512, 512)); });
    for (const Vec3 origin : {Vec3(), Vec3(std::nanf(""), 0, 40)}) {
        Runner r = runner(*solid);
        r.s = game::pmove_spawn_state(origin);
        r.s.velocity = Vec3(100, -50, 20);
        r.step(cmd(0.0f, 0.0f, 127, 0, kJump));
        CHECK(r.ev.has(game::kPmEvStuck));
        CHECK((r.s.flags & game::kPmStuck) != 0);
        CHECK(r.s.velocity == Vec3());
        r.step(kForward);
        CHECK_FALSE(r.ev.has(game::kPmEvStuck));
        CHECK((r.s.flags & game::kPmStuck) != 0);
    }
    Runner r = runner(*solid);
    r.s = game::pmove_spawn_state(Vec3());
    r.step(press(kJump | kDuck));
    CHECK((r.s.flags & game::kPmJumpHeld) != 0);
    CHECK((r.s.flags & game::kPmDuckHeld) != 0);
    // Freed (the mover that crushed the player moved away): the held button is no new press.
    Runner freed = runner(flat_world());
    freed.s = r.s;
    freed.s.origin = Vec3(0, 0, 40);
    REQUIRE(game::pmove_drop_to_floor(freed.s, freed.vars, *freed.world));
    freed.step(press(kJump));
    CHECK_FALSE(freed.ev.has(game::kPmEvJumped));
    freed.step(kIdle);
    freed.step(press(kJump));
    CHECK(freed.ev.has(game::kPmEvJumped));
}

// ---- Timers, limits and events ----

TEST_CASE("pmove: the landing penalty starts at 0.80 and fades over 0.5 s, not after short hops") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.step(press(kJump));
    CHECK_FALSE(fall_until_landed(r).has(game::kPmEvFallDamage));
    CHECK(game::pmove_landing_factor(r.s, r.vars) == doctest::Approx(0.80f));
    for (int n = 1; n <= 32; ++n) {
        r.step(kIdle);
        const f32 expect = 1.0f - 0.2f * (0.5f - static_cast<f32>(n) / 64.0f) / 0.5f;
        CHECK(game::pmove_landing_factor(r.s, r.vars) == doctest::Approx(expect).epsilon(1e-4));
    }
    r.step(press(kJump));
    fall_until_landed(r);
    r.steps(kForward, 8);
    CHECK(r.speed2d() < 250.0f * 0.9f);  // the penalty caps the wish speed
    for (const u32 air : {r.vars.landing_min_air_ticks - 1, r.vars.landing_min_air_ticks}) {
        CAPTURE(air);
        r.s = game::pmove_spawn_state(Vec3(0, 0, 36.0f + kRest + 0.5f));
        r.s.air_ticks = air;
        r.step(kIdle);
        REQUIRE(r.ev.has(game::kPmEvLanded));
        CHECK((r.s.landing_timer > 0.0f) == (air >= r.vars.landing_min_air_ticks));
    }
    game::MoveVars off;
    off.landing_penalty = 0;
    CHECK(game::pmove_landing_factor(r.s, off) == 1.0f);
}

TEST_CASE("pmove: tagging slows to 0.55 and recovers over 0.4 s") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.steps(kForward, 64);
    game::pmove_apply_tag(r.s, r.vars);
    CHECK(game::pmove_tag_factor(r.s, r.vars) == doctest::Approx(0.55f));
    game::MoveVars off;
    off.tagging_time = 0.0f;
    CHECK(game::pmove_tag_factor(r.s, off) == 1.0f);
    r.step(kForward);
    CHECK(r.speed2d() < 250.0f);
    r.steps(kForward, 26);
    CHECK(game::pmove_tag_factor(r.s, r.vars) == 1.0f);
    r.steps(kForward, 64);
    CHECK(r.speed2d() == doctest::Approx(250.0f));
}

TEST_CASE("pmove: a held jump button jumps once, with sv_autobunnyhop on every landing") {
    for (const u32 autohop : {0u, 1u}) {
        game::MoveVars v;
        v.autobunnyhop = autohop;
        Runner r = runner(flat_world(), 250.0f, v);
        REQUIRE(r.spawn_on_floor(0, 0, 0));
        int jumps = 0;
        for (int n = 0; n < 200; ++n) {
            r.step(press(kJump));
            if (r.ev.has(game::kPmEvJumped)) ++jumps;
        }
        CHECK(jumps == (autohop ? 5 : 1));
    }
}

TEST_CASE("pmove: walking and crouching stay silent while turning at any rate, running with taps of walk does not") {
    for (const f32 item : {200.0f, 250.0f}) {
        for (const f32 slow : {1.0f, 0.55f}) {
            u32 steps = 0, loud = 0;
            for (int turn = 0; turn <= 45; ++turn) {
                const f32 rate = static_cast<f32>(turn) * 16.0f;  // degrees per second
                for (const u16 key : {kWalk, kDuck}) {
                    Runner r = runner(flat_world(), item);
                    r.speed_scale = slow;
                    REQUIRE(r.spawn_on_floor(0, 0, 0));
                    for (int n = 0; n < 400; ++n) {
                        r.step(cmd(static_cast<f32>(n) * rate / 64.0f, 0.0f, 127, 0, key));
                        if (!r.ev.has(game::kPmEvFootstep)) continue;
                        ++steps;
                        loud += r.ev.footstep_audible ? 1u : 0u;
                    }
                }
            }
            CHECK(steps > 200);
            CHECK(loud == 0);
            Runner run = runner(flat_world(), item);
            run.speed_scale = slow;
            REQUIRE(run.spawn_on_floor(-3900, 0, 0));
            run.steps(kForward, 64);
            for (int n = 0; n < 400; ++n) {
                // The key for just the tick that makes the step.
                const bool due = run.s.step_distance + run.speed2d() / 64.0f >= run.vars.footstep_distance;
                run.step(cmd(0.0f, 0.0f, 127, 0, due ? kWalk : u16(0)));
                if (run.ev.has(game::kPmEvFootstep)) CHECK(run.ev.footstep_audible);
            }
        }
    }
}

TEST_CASE("pmove: one footstep per sv_footstep_distance, silent when walking, none in deep water") {
    for (const u16 buttons : {u16(0), kWalk}) {
        CAPTURE(buttons);
        Runner r = runner(flat_world());
        REQUIRE(r.spawn_on_floor(-3900, 0, 0));
        r.steps(cmd(0.0f, 0.0f, 127, 0, buttons), 64);
        const f32 x0 = r.s.origin.x;
        int steps = 0;
        for (int n = 0; n < 1000; ++n) {
            r.step(cmd(0.0f, 0.0f, 127, 0, buttons));
            if (!r.ev.has(game::kPmEvFootstep)) continue;
            ++steps;
            CHECK(r.ev.footstep_audible == (buttons == 0));
        }
        CHECK(std::abs(steps - static_cast<int>((r.s.origin.x - x0) / r.vars.footstep_distance)) <= 1);
    }
    const auto pool = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(-1024, -512, 0), Vec3(1024, 512, 50), gbsp::kContentsWater);
    });
    Runner wade = runner(*pool);
    REQUIRE(wade.spawn_on_floor(-800, 0, 0));
    for (int n = 0; n < 300; ++n) {
        wade.step(kForward);
        CHECK(wade.s.water_level == 2u);
        CHECK_FALSE(wade.ev.has(game::kPmEvFootstep));
    }
    CHECK(wade.s.origin.x > -700.0f);
}

TEST_CASE("pmove: the ground state names the floor (a brush or a player's head) and is cleared in the air") {
    TestWorld w;
    CollisionBuilder b;
    b.add_box(Vec3(900, 900, 0), Vec3(964, 964, 64));
    const i32 floor_brush = b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
    REQUIRE(w.collision.build(b.data()).ok());
    const game::PmoveBox head[] = {{Vec3(-16, -16, 0), Vec3(16, 16, 72)}};
    for (const bool on_head : {false, true}) {
        CAPTURE(on_head);
        w.pworld.set_boxes(on_head ? Span<const game::PmoveBox>(head, 1) : Span<const game::PmoveBox>());
        Runner r = runner(w);
        r.s = game::pmove_spawn_state(Vec3(0, 0, 200));
        r.step(kIdle);
        CHECK(r.s.ground_model == -1);
        CHECK(r.s.ground_brush == -1);
        CHECK(r.s.ground_contents == 0u);
        CHECK(r.s.ground_normal == Vec3());
        CHECK(r.s.air_ticks > 0u);
        const game::PmoveEvents ev = fall_until_landed(r);
        CHECK(ev.ground_model == (on_head ? -2 : 0));
        CHECK(ev.ground_brush == (on_head ? -1 : floor_brush));
        CHECK(ev.ground_contents == gbsp::kContentsSolid);
        CHECK(r.s.ground_brush == ev.ground_brush);
        CHECK(r.s.air_ticks == 0u);
        CHECK(r.feet() == doctest::Approx((on_head ? 72.0f : 0.0f) + kRest).epsilon(1e-4));
    }
}

TEST_CASE("pmove: a water jump that ends leaves nothing behind and can be tried again at once") {
    Runner r = runner(flat_world());
    r.s = game::pmove_spawn_state(Vec3(0, 0, 500));
    r.s.flags |= game::kPmWaterJump;
    r.s.water_jump_timer = 0.5f * grim::kTickSecondsF;
    r.s.water_jump_velocity = r.s.velocity = Vec3(50, 0, 100);
    r.step(kIdle);
    CHECK((r.s.flags & game::kPmWaterJump) == 0u);
    CHECK(r.s.water_jump_timer == 0.0f);
    CHECK(r.s.water_jump_velocity == Vec3());
    // A low ceiling over the pool makes every jump onto the bank fail.
    const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -512, -200), Vec3(220, 512, -80));
        b.add_box(Vec3(220, -512, -200), Vec3(1024, 512, -16));
        b.add_box(Vec3(-1024, -512, -80), Vec3(220, 512, -30), gbsp::kContentsWater);
        b.add_box(Vec3(-1024, -512, -4), Vec3(1024, 512, 60));
    });
    r = runner(*w);
    REQUIRE(r.spawn(Vec3(150, 0, -40)));
    r.steps(kForward, 40);
    REQUIRE(r.s.water_level == 2u);
    int water_jumps = 0;
    for (int n = 0; n < 32; ++n) {
        r.step(cmd(0.0f, 0.0f, 127, 0, kJump));
        if (r.ev.has(game::kPmEvWaterJump)) ++water_jumps;
        if ((r.s.flags & game::kPmWaterJump) == 0u) CHECK(r.s.water_jump_timer == 0.0f);
    }
    CHECK(water_jumps >= 2);
}

TEST_CASE("pmove: air_ticks saturates; a footstep distance and a duck time below their minimum act as the minimum") {
    Runner air = runner(flat_world());
    air.s = game::pmove_spawn_state(Vec3(0, 0, 3000));
    air.s.air_ticks = (1u << 30) - 1u;
    air.steps(kIdle, 2);
    CHECK(air.s.air_ticks == (1u << 30));

    game::MoveVars v;
    v.footstep_distance = v.friction = 0.0f;
    Runner r = runner(flat_world(), 250.0f, v);
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.s.velocity = Vec3(48, 0, 0);
    int steps = 0;
    for (int n = 0; n < 64; ++n) {
        r.step(kIdle);
        if (r.ev.has(game::kPmEvFootstep)) ++steps;
    }
    CHECK(steps == 48);  // one a unit

    // The eye moves 34 u in duck_time (at least 1 ms) times the fatigue's factor.
    v = game::MoveVars();
    v.duck_time = 0.0f;
    v.duck_fatigue_slow = 100.0f;
    Runner duck = runner(flat_world(), 250.0f, v);
    duck.s = game::pmove_spawn_state(Vec3(0, 0, 1000));
    duck.s.duck_fatigue_timer = 1.0f;
    duck.step(press(kDuck));
    CHECK(duck.s.view_offset ==
          doctest::Approx(game::kEyeOffsetStand - 34.0f / 0.1f * grim::kTickSecondsF).epsilon(1e-5));
}

TEST_CASE("pmove: sv_maxvelocity clamps every axis; a bad limit falls back to 3500") {
    for (const f32 limit : {1000.0f, std::nanf(""), -5.0f, 0.0f}) {
        CAPTURE(limit);
        game::MoveVars v;
        v.maxvelocity = limit;
        Runner r = runner(flat_world(), 250.0f, v);
        r.s = game::pmove_spawn_state(Vec3(0, 0, 3000));
        r.s.velocity = Vec3(4000, -4000, -4000);
        r.step(kIdle);
        const f32 expect = limit > 0.0f ? limit : 3500.0f;
        CHECK(r.s.velocity == Vec3(expect, -expect, -expect));
    }
}

// CollisionPmoveWorld skips boxes far from the move before the exact trace. That may never change an answer: every
// result must equal the plain loop over all boxes, bit by bit.
TEST_CASE("pmove world: skipping far boxes changes no trace (a million moves)") {
    grim::Rng rng(4711);
    const auto whole = [&](f32 lo, f32 hi) { return std::floor(rng.range_f32(lo, hi)); };
    const Vec3 mins(-16.0f, -16.0f, -36.0f), maxs(16.0f, 16.0f, 36.0f);
    constexpr u32 kBoxes = 6;
    game::CollisionPmoveWorld world;
    u32 different = 0, hits = 0, inside = 0;
    for (u32 round = 0; round < 50000; ++round) {
        game::PmoveBox boxes[kBoxes];
        for (game::PmoveBox& b : boxes) {
            const Vec3 at(whole(-96.0f, 96.0f), whole(-96.0f, 96.0f), whole(-64.0f, 64.0f));
            b.mins = at + mins;
            b.maxs = at + maxs;
            b.contents = rng.range_f32(0.0f, 1.0f) < 0.9f ? grim::gbsp::kContentsSolid : grim::gbsp::kContentsWater;
        }
        world.set_boxes(boxes);
        for (u32 move = 0; move < 20; ++move) {
            // Whole numbers and tiny steps off them: hulls that touch, nearly touch and barely overlap.
            Vec3 start(whole(-128.0f, 128.0f), whole(-128.0f, 128.0f), whole(-64.0f, 64.0f));
            start[move % 3] += rng.range_f32(-2.5f, 2.5f) * grim::kDistEpsilon;
            const Vec3 end = start + (move % 4 == 0 ? Vec3() : Vec3(whole(-24.0f, 24.0f), whole(-24.0f, 24.0f), 0.0f));
            const u32 mask = grim::gbsp::kContentsSolid;
            grim::TraceResult plain;
            plain.end_pos = end;
            for (u32 i = 0; i < kBoxes && !plain.all_solid; ++i) {
                if (!(boxes[i].contents & mask)) continue;
                grim::TraceResult tr =
                    grim::trace_box_vs_aabb(start, end, mins, maxs, boxes[i].mins, boxes[i].maxs, boxes[i].contents);
                if (tr.fraction >= 1.0f && !tr.start_solid) continue;
                tr.model = -2 - static_cast<i32>(i);
                tr.brush = -1;
                const bool start_solid = plain.start_solid || tr.start_solid;
                if (tr.all_solid || tr.fraction < plain.fraction) plain = tr;
                if (!tr.all_solid) plain.start_solid = start_solid;
            }
            const grim::TraceResult r = world.trace(start, end, mins, maxs, mask);
            different += r.fraction == plain.fraction && r.end_pos == plain.end_pos && r.normal == plain.normal &&
                                 r.model == plain.model && r.start_solid == plain.start_solid &&
                                 r.all_solid == plain.all_solid
                             ? 0u
                             : 1u;
            hits += r.hit() ? 1u : 0u;
            inside += r.start_solid ? 1u : 0u;
        }
    }
    CHECK(different == 0);
    CHECK(hits > 50000);
    CHECK(inside > 50000);
}

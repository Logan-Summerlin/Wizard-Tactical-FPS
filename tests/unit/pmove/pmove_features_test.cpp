// pmove features on the built-in lab world (replica of lab_movement) and
// small purpose-built worlds: stairs, slopes (D-13 model B), surfing,
// ladders, water, crouching under ceilings, edge friction, creases,
// un-sticking, tagging and the landing penalty.
#include <doctest.h>

#include <cmath>
#include <string>

#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;
namespace lab = movelab::lab;

TEST_CASE("pmove: lab stairs 8/12/16/18 are walked up, 20 is not (sv_stepsize 18)") {
    const TestWorld& w = lab_world();
    for (int i = 0; i < 5; ++i) {
        const f32 h = lab::kStepHeights[i];
        CAPTURE(h);
        Runner r = runner(w);
        REQUIRE(r.spawn_on_floor(lab::stairs_cx(i), lab::stairs_y0() - 64.0f, 0.0f));
        r.steps(cmd(90.0f, 0.0f, 127), 192);
        const f32 top = h * static_cast<f32>(lab::kStairSteps);
        if (h <= 18.0f) {
            CHECK(r.on_ground());
            CHECK(r.feet() == doctest::Approx(top + kDistEpsilon).epsilon(1e-4));
        } else {
            CHECK(r.feet() < 1.0f);  // blocked at the first riser
        }
    }
}

TEST_CASE("pmove: step up 18 but not 19; stairs down snap to each step") {
    for (f32 h : {18.0f, 18.5f, 19.0f}) {
        CAPTURE(h);
        auto w = make_world([h](CollisionBuilder& b) {
            b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
            b.add_box(Vec3(64, -512, 0), Vec3(1024, 512, h));
        });
        Runner r = runner(*w);
        REQUIRE(r.spawn_on_floor(0, 0, 0));
        r.steps(cmd(0.0f, 0.0f, 127), 64);
        if (h <= 18.0f) {
            CHECK(r.feet() == doctest::Approx(h + kDistEpsilon).epsilon(1e-4));
        } else {
            CHECK(r.feet() < 1.0f);
            CHECK(r.s.origin.x < 64.0f - 16.0f + 0.01f);
        }
    }
    // Walking down 16-unit stairs never leaves the ground (snap down).
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_stairs(Vec3(0, -128, 0), RampDir::NegX, 8, 32, 16, 256);  // highest step at x = 0..32
        b.add_box(Vec3(-512, -128, 0), Vec3(0, 128, 0.0f + 128.0f));    // landing at z 128 to the west
    });
    Runner r = runner(*w);
    REQUIRE(r.spawn_on_floor(-100, 0, 128.0f));
    int airborne = 0;
    int steps_down = 0;
    for (int n = 0; n < 160; ++n) {
        r.step(cmd(0.0f, 0.0f, 127));
        if (!r.on_ground()) ++airborne;
        if (r.ev.has(game::kPmEvStep) && r.ev.step_height < 0.0f) ++steps_down;
    }
    CHECK(airborne == 0);
    CHECK(steps_down == 8);
    CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3));
}

TEST_CASE("pmove: lab ramps 30/44 are walkable, 46/50 slide (normal z 0.7)") {
    const TestWorld& w = lab_world();
    for (int i = 0; i < 4; ++i) {
        const f32 angle = lab::kSlopes[i];
        CAPTURE(angle);
        Runner r = runner(w);
        const f32 run = lab::ramp_run(lab::kSlopePlatformZ, angle);
        REQUIRE(r.spawn_on_floor(lab::slope_cx(i), lab::slope_platform_y() - run - 64.0f, 0.0f));
        int ground_ticks_on_slope = 0;
        for (int n = 0; n < 256; ++n) {
            r.step(cmd(90.0f, 0.0f, 127));
            if (r.on_ground() && r.feet() > 4.0f && r.feet() < 120.0f) ++ground_ticks_on_slope;
        }
        if (angle < 45.57f) {
            CHECK(r.on_ground());
            CHECK(r.feet() == doctest::Approx(lab::kSlopePlatformZ + kDistEpsilon).epsilon(1e-3));
            CHECK(ground_ticks_on_slope > 10);
        } else {
            // Never standable. Holding forward still creeps up slowly: air
            // acceleration toward the slope (30 u/s cap) beats gravity's
            // along-slope pull below ~67 degrees (docs/design/spike-b.md).
            MESSAGE("steep ramp " << angle << ": feet after 4 s holding forward " << r.feet());
            CHECK(r.feet() < lab::kSlopePlatformZ - 8.0f);
            CHECK(ground_ticks_on_slope == 0);
            // Let go: slides back down to the floor.
            r.steps(cmd(90.0f), 128);
            CHECK(r.on_ground());
            CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3));
        }
    }
}

TEST_CASE("pmove: D-13 model B - ramp launch speed on a 30 degree ramp is about 416 u/s") {
    // vz after the slope clip is v sin(a) cos(a); above 180 u/s the player
    // leaves the ground (movement-metrics table I, model B: 416 at 30 deg).
    auto launch = [](f32 speed) {
        auto w = make_world([](CollisionBuilder& b) {
            b.add_box(Vec3(-2048, -512, -64), Vec3(2048, 512, 0));
            b.add_ramp(Vec3(0, -512, 0), Vec2(1024, 1024), RampDir::PosX, 30.0f);
        });
        game::MoveVars v;
        v.maxspeed = 2000.0f;
        Runner r = runner(*w, speed, v);
        r.spawn_on_floor(-600, 0, 0);
        r.s.velocity = Vec3(speed, 0, 0);
        bool launched = false;
        for (int n = 0; n < 128 && !launched; ++n) {
            r.step(cmd(0.0f, 0.0f, 127));
            launched = !r.on_ground() && r.s.origin.x > 0.0f && r.s.origin.x < 1024.0f - 32.0f;
        }
        return launched;
    };
    CHECK_FALSE(launch(400.0f));
    CHECK(launch(430.0f));
}

TEST_CASE("pmove: surfing on the lab's 60 degree slope keeps speed and never grounds") {
    const TestWorld& w = lab_world();
    game::MoveVars v;
    Runner r = runner(w, 250.0f, v);
    const f32 run = lab::ramp_run(lab::kSurfHeight, lab::kSurfAngle);
    // Above the left slope (rising toward +Y), at mid height, moving +X fast.
    const f32 y = lab::lane_y1(lab::kLaneSurf) - run * 0.5f;
    r.s = game::pmove_spawn_state(Vec3(1200.0f, y, 260.0f));
    r.s.velocity = Vec3(900.0f, 0.0f, 0.0f);
    int grounded = 0;
    f32 min_speed = 1e9f;
    for (int n = 0; n < 128; ++n) {
        r.step(cmd(0.0f, 0.0f, 0, -127));  // strafe left = into the slope
        if (r.on_ground()) ++grounded;
        if (n > 8) min_speed = grim::min(min_speed, r.s.velocity.x);
    }
    MESSAGE("surf: end " << r.s.origin.x << " " << r.s.origin.y << " " << r.s.origin.z << " vx " << r.s.velocity.x);
    CHECK(grounded == 0);
    CHECK(min_speed > 850.0f);   // no friction on a surf ramp
    CHECK(r.s.origin.z > 40.0f);  // still up on the ramp after 2 s
}

TEST_CASE("pmove: lab ladder - climb at 200 u/s, get off on top, jump off") {
    const TestWorld& w = lab_world();
    Runner r = runner(w);
    const f32 face = lab::tower_y0() - 16.0f;  // front of the ladder volume
    REQUIRE(r.spawn_on_floor(640.0f, face - 16.0f - 0.5f, 0.0f));
    bool saw_on = false;
    int climb_ticks = 0;
    f32 climb_vz = 0.0f;
    for (int n = 0; n < 200; ++n) {
        r.step(cmd(90.0f, 0.0f, 127));
        if (r.ev.has(game::kPmEvLadderOn)) saw_on = true;
        if (game::pmove_on_ground(r.s) && r.feet() > lab::kLadderTowerZ - 1.0f) break;
        if (r.s.flags & game::kPmOnLadder) {
            ++climb_ticks;
            if (r.feet() > 50.0f && r.feet() < 250.0f) climb_vz = r.s.velocity.z;
        }
    }
    MESSAGE("ladder: " << climb_ticks << " ticks on the ladder, climb vz " << climb_vz);
    CHECK(saw_on);
    CHECK(climb_vz == doctest::Approx(200.0f));
    CHECK(r.feet() == doctest::Approx(lab::kLadderTowerZ + kDistEpsilon).epsilon(1e-3));
    CHECK(r.on_ground());
    CHECK(static_cast<f32>(climb_ticks) * kTickSecondsF < 2.0f);

    // Climb half way, look down past sv_ladder_down_pitch: forward goes down.
    REQUIRE(r.spawn_on_floor(640.0f, face - 16.0f - 0.5f, 0.0f));
    r.steps(cmd(90.0f, 0.0f, 127), 40);
    const f32 high = r.feet();
    r.steps(cmd(90.0f, 45.0f, 127), 10);
    CHECK(r.feet() < high - 20.0f);
    CHECK(r.s.velocity.z == doctest::Approx(-200.0f));
    // Jump off: pushed away from the ladder, ladder ignored for the cooldown.
    r.step(cmd(90.0f, 0.0f, 0, 0, game::kButtonJump));
    CHECK(r.ev.has(game::kPmEvLadderJump));
    CHECK(r.s.velocity.y == doctest::Approx(-270.0f).epsilon(1e-3));
    r.steps(cmd(90.0f), 30);
    CHECK((r.s.flags & game::kPmOnLadder) == 0);
    CHECK(r.s.origin.y < face - 40.0f);
}

TEST_CASE("pmove: lab pool - enter, swim, sink, water jump out") {
    const TestWorld& w = lab_world();
    Runner r = runner(w);
    REQUIRE(r.spawn_on_floor(2048.0f, lab::kPoolY0 - 40.0f, 0.0f));
    bool entered = false;
    bool head_under = false;
    u32 max_level = 0;
    // Walk in, then dive (look down while moving forward).
    for (int n = 0; n < 96; ++n) {
        r.step(cmd(90.0f, n < 32 ? 0.0f : 60.0f, 127));
        entered |= r.ev.has(game::kPmEvEnterWater);
        head_under |= r.ev.has(game::kPmEvHeadUnder);
        max_level = grim::max(max_level, r.s.water_level);
        CHECK_FALSE(r.ev.has(game::kPmEvFallDamage));
    }
    CHECK(entered);
    CHECK(head_under);
    CHECK(max_level == 3);
    // Swim level along +X underwater: speed settles at 0.7 x item speed.
    r.s.origin = Vec3(lab::kPoolX0 + 40.0f, 1280.0f, -90.0f);
    r.s.velocity = Vec3();
    r.steps(cmd(0.0f, 0.0f, 127), 96);
    MESSAGE("swim speed " << length(r.s.velocity) << " level " << r.s.water_level);
    CHECK(r.s.water_level == 3);
    CHECK(length(r.s.velocity) == doctest::Approx(250.0f * 0.7f).epsilon(0.01));
    // Idle: sink at sv_water_sink_speed.
    r.s.origin = Vec3(2048.0f, 1280.0f, -60.0f);
    r.s.velocity = Vec3();
    r.steps(cmd(90.0f), 48);
    CHECK(r.s.velocity.z == doctest::Approx(-60.0f).epsilon(0.01));
    // Surface and swim to the far wall holding jump: water jump onto the rim.
    r.s.origin = Vec3(2048.0f, 1350.0f, -30.0f);
    r.s.velocity = Vec3();
    bool water_jump = false;
    for (int n = 0; n < 200; ++n) {
        r.step(cmd(90.0f, 0.0f, 127, 0, game::kButtonJump));
        water_jump |= r.ev.has(game::kPmEvWaterJump);
        if (r.on_ground() && r.s.water_level == 0) break;
    }
    MESSAGE("after water jump: " << r.s.origin.y << " feet " << r.feet() << " level " << r.s.water_level);
    CHECK(water_jump);
    CHECK(r.on_ground());
    CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3));
    CHECK(r.s.origin.y > lab::kPoolY1);
}

TEST_CASE("pmove: crouched under a ceiling stays crouched and cannot jump") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(0, -512, 48), Vec3(256, 512, 128));  // 48-unit crawl space
    });
    Runner r = runner(*w);
    REQUIRE(r.spawn_on_floor(-100, 0, 0));
    r.steps(cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck), 20);  // crouch first
    CHECK(game::pmove_ducked(r.s));
    r.steps(cmd(0.0f, 0.0f, 127, 0, game::kButtonDuck), 150);  // crawl in
    REQUIRE(r.s.origin.x > 64.0f);
    REQUIRE(r.s.origin.x < 200.0f);
    // Release duck inside: no room, stays crouched at crouch speed.
    r.steps(cmd(0.0f, 0.0f, 0), 8);
    CHECK(game::pmove_ducked(r.s));
    r.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    CHECK_FALSE(r.ev.has(game::kPmEvJumped));
    CHECK(r.on_ground());
    r.steps(cmd(0.0f, 0.0f, 127), 30);
    CHECK(r.speed2d() <= 250.0f * 0.34f + 0.01f);
    // Out the other side: stands up by itself.
    bool unducked = false;
    for (int n = 0; n < 200 && !unducked; ++n) {
        r.step(cmd(0.0f, 0.0f, 127));
        unducked = r.ev.has(game::kPmEvUnduck);
    }
    CHECK(unducked);
    CHECK(r.s.origin.x > 256.0f + 16.0f);
    CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3));
}

TEST_CASE("pmove: crouch transition, smooth eye height and duck fatigue") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    const f32 eye0 = game::pmove_eye_position(r.s).z;
    CHECK(eye0 == doctest::Approx(64.0f + kDistEpsilon));
    f32 prev = eye0;
    int ticks = 0;
    while (!game::pmove_ducked(r.s) && ticks < 64) {
        r.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck));
        const f32 eye = game::pmove_eye_position(r.s).z;
        CHECK(eye <= prev + 1e-4f);
        CHECK(prev - eye <= 34.0f / 16.0f + 1e-3f);  // smooth: at most 1/16 of the travel per tick
        prev = eye;
        ++ticks;
    }
    CHECK(ticks == 16);  // sv_duck_time 0.25 s = 16 ticks
    CHECK(game::pmove_eye_position(r.s).z == doctest::Approx(30.0f + kDistEpsilon).epsilon(1e-4));
    CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-4));  // feet planted
    // Stand up: hull switches at once (room above), the eye rises smoothly.
    r.step(cmd(0.0f));
    CHECK_FALSE(game::pmove_ducked(r.s));
    CHECK(game::pmove_eye_position(r.s).z < 34.0f);
    r.steps(cmd(0.0f), 16);
    CHECK(game::pmove_eye_position(r.s).z == doctest::Approx(64.0f + kDistEpsilon).epsilon(1e-4));

    // Duck spam: the 3rd press within 1 s fatigues; transitions then take 2x.
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    bool fatigued = false;
    for (int press = 0; press < 3; ++press) {
        r.steps(cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck), 4);
        fatigued |= r.ev.has(game::kPmEvDuckFatigue) || r.s.duck_fatigue_timer > 0.0f;
        r.steps(cmd(0.0f), 4);
    }
    CHECK(fatigued);
    r.steps(cmd(0.0f), 8);
    int slow_ticks = 0;
    while (!game::pmove_ducked(r.s) && slow_ticks < 64) {
        r.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck));
        ++slow_ticks;
    }
    CHECK(slow_ticks > 16);
}

TEST_CASE("pmove: edge friction slows a player sliding toward a ledge") {
    auto slide_distance = [](f32 edgefriction) {
        auto w = make_world([](CollisionBuilder& b) {
            b.add_box(Vec3(-2048, -512, -64), Vec3(0, 512, 0));      // platform ends at x = 0
            b.add_box(Vec3(0, -512, -256), Vec3(2048, 512, -192));    // floor 192 below
        });
        game::MoveVars v;
        v.edgefriction = edgefriction;
        Runner r = runner(*w, 250.0f, v);
        r.spawn_on_floor(-30.0f, 0, 0);
        r.s.velocity = Vec3(250.0f, 0.0f, 0.0f);
        r.steps(cmd(0.0f), 64);  // released: friction only
        return r.s.origin.x;
    };
    const f32 with_edge = slide_distance(2.0f);
    const f32 without = slide_distance(1.0f);
    MESSAGE("slide end x: edgefriction 2 -> " << with_edge << ", 1 -> " << without);
    CHECK(with_edge < without);
    CHECK(with_edge < 16.0f);  // still on the platform (hull overlaps the edge)
}

TEST_CASE("pmove: creases and corners - slide along, stop in the wedge, never jitter") {
    // Two walls meeting at 60 degrees (a V opening toward -X) on a floor.
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_yawed_box(Vec3(300, 120, 64), Vec3(200, 16, 64), 30.0f);
        b.add_yawed_box(Vec3(300, -120, 64), Vec3(200, 16, 64), -30.0f);
        b.add_box(Vec3(400, -1024, 0), Vec3(1024, 1024, 128));  // closes the V
    });
    Runner r = runner(*w);
    REQUIRE(r.spawn_on_floor(-200, 30, 0));
    Vec3 last;
    for (int n = 0; n < 256; ++n) {
        r.step(cmd(0.0f, 0.0f, 127));
        CHECK_FALSE(r.ev.has(game::kPmEvStuck));
        last = r.s.origin;
    }
    // Wedged: holding forward keeps it in place.
    r.steps(cmd(0.0f, 0.0f, 127), 32);
    CHECK(length(r.s.origin - last) < 0.01f);
    CHECK(r.on_ground());
    // Inside corner of two box walls: diagonal run stops in the corner.
    auto corner = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_box(Vec3(256, -1024, 0), Vec3(320, 1024, 128));
        b.add_box(Vec3(-1024, 256, 0), Vec3(320, 320, 128));
    });
    Runner c = runner(*corner);
    REQUIRE(c.spawn_on_floor(0, 0, 0));
    c.steps(cmd(45.0f, 0.0f, 127), 128);
    CHECK(c.s.origin.x == doctest::Approx(256.0f - 16.0f - kDistEpsilon).epsilon(1e-3));
    CHECK(c.s.origin.y == doctest::Approx(256.0f - 16.0f - kDistEpsilon).epsilon(1e-3));
}

TEST_CASE("pmove: stuck in solid - deterministic nudge out, or report") {
    Runner r = runner(flat_world());
    r.s = game::pmove_spawn_state(Vec3(10.0f, 0.0f, 30.0f));  // feet 6 units into the floor
    r.step(cmd(0.0f));
    CHECK(r.ev.has(game::kPmEvUnstuck));
    CHECK(r.ev.unstuck_offset.z == doctest::Approx(8.0f));
    CHECK((r.s.flags & game::kPmStuck) == 0);
    // Deep inside a big block: nothing frees it.
    auto w = make_world([](CollisionBuilder& b) { b.add_box(Vec3(-512, -512, -512), Vec3(512, 512, 512)); });
    Runner s = runner(*w);
    s.s = game::pmove_spawn_state(Vec3(0, 0, 0));
    s.s.velocity = Vec3(100, 0, 0);
    s.step(cmd(0.0f, 0.0f, 127));
    CHECK(s.ev.has(game::kPmEvStuck));
    CHECK((s.s.flags & game::kPmStuck) != 0);
    CHECK(s.s.origin == Vec3(0, 0, 0));
    s.step(cmd(0.0f, 0.0f, 127));
    CHECK_FALSE(s.ev.has(game::kPmEvStuck));  // reported once
}

TEST_CASE("pmove: landing penalty curve 0.80 -> 1.0 over 0.5 s (D-12)") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    while (!r.ev.has(game::kPmEvLanded)) r.step(cmd(0.0f));
    CHECK(r.s.landing_timer == doctest::Approx(0.5f));
    CHECK(game::pmove_landing_factor(r.s, r.vars) == doctest::Approx(0.80f));
    for (int n = 1; n <= 32; ++n) {
        r.step(cmd(0.0f));
        const f32 expect = 1.0f - 0.2f * grim::max(0.5f - static_cast<f32>(n) / 64.0f, 0.0f) / 0.5f;
        CHECK(game::pmove_landing_factor(r.s, r.vars) == doctest::Approx(expect).epsilon(1e-4));
    }
    CHECK(game::pmove_landing_factor(r.s, r.vars) == 1.0f);
    // The penalty caps the wish speed: running right after a landing tops out lower.
    r.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    while (!r.ev.has(game::kPmEvLanded)) r.step(cmd(0.0f));
    r.steps(cmd(0.0f, 0.0f, 127), 8);
    CHECK(r.speed2d() < 250.0f * 0.9f);
    // Short hops (< 4 air ticks) do not count.
    game::MoveVars v;
    v.jump_impulse = 60.0f;  // ~2 tick hop
    Runner h = runner(flat_world(), 250.0f, v);
    REQUIRE(h.spawn_on_floor(0, 0, 0));
    h.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    int guard = 0;
    while (!h.ev.has(game::kPmEvLanded) && guard++ < 20) h.step(cmd(0.0f));
    CHECK(h.s.landing_timer == 0.0f);
}

TEST_CASE("pmove: tagging slows to 0.55 and recovers over 0.4 s") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.steps(cmd(0.0f, 0.0f, 127), 64);
    CHECK(r.speed2d() == doctest::Approx(250.0f));
    game::pmove_apply_tag(r.s, r.vars);
    CHECK(game::pmove_tag_factor(r.s, r.vars) == doctest::Approx(0.55f));
    r.step(cmd(0.0f, 0.0f, 127));
    CHECK(r.speed2d() < 250.0f);
    r.steps(cmd(0.0f, 0.0f, 127), 26);
    CHECK(game::pmove_tag_factor(r.s, r.vars) == 1.0f);
    r.steps(cmd(0.0f, 0.0f, 127), 64);
    CHECK(r.speed2d() == doctest::Approx(250.0f));
}

TEST_CASE("pmove: autobunnyhop and the pogo rule") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    int jumps = 0;
    for (int n = 0; n < 200; ++n) {
        r.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));  // held all the time
        if (r.ev.has(game::kPmEvJumped)) ++jumps;
    }
    CHECK(jumps == 1);  // must re-press
    game::MoveVars v;
    v.autobunnyhop = 1;
    Runner a = runner(flat_world(), 250.0f, v);
    REQUIRE(a.spawn_on_floor(0, 0, 0));
    jumps = 0;
    for (int n = 0; n < 200; ++n) {
        a.step(cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
        if (a.ev.has(game::kPmEvJumped)) ++jumps;
    }
    CHECK(jumps == 5);  // 43-tick hops back to back
}

TEST_CASE("pmove: footsteps are silent while walking or crouching") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    int audible = 0, silent = 0;
    for (int n = 0; n < 256; ++n) {
        r.step(cmd(0.0f, 0.0f, 127));
        if (r.ev.has(game::kPmEvFootstep)) (r.ev.footstep_audible ? audible : silent)++;
    }
    CHECK(audible >= 10);
    CHECK(silent <= 1);
    audible = silent = 0;
    for (int n = 0; n < 512; ++n) {
        r.step(cmd(0.0f, 0.0f, 127, 0, game::kButtonWalk));
        if (n > 64 && r.ev.has(game::kPmEvFootstep)) (r.ev.footstep_audible ? audible : silent)++;
    }
    CHECK(audible == 0);
    CHECK(silent >= 5);
}

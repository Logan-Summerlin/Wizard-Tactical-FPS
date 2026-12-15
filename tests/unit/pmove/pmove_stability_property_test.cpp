// Long-run pmove stability (QA principles section 6, "Physics: stability,
// numerical drift" and "Player movement: slopes, wall sliding"):
//
//   * a player standing idle on flat ground for 100k ticks (26 minutes) does
//     not move by a single bit and never leaves the ground;
//   * standing idle (and crouched) on walkable slopes for 100k ticks does not
//     slide, creep or sink (total drift within the 1/64 u golden tolerance);
//   * running into a wall settles and then stays bit-still (no jitter); a
//     diagonal run along a wall never moves off the wall plane;
//   * running in circles for 100k ticks never changes the resting height
//     (no sinking into the floor) and the speed stays bounded: turning while
//     running gains a little speed (Quake ground acceleration projects onto
//     the wish direction, docs/design/pmove.md step 7), but it converges and
//     stays under the sv_maxspeed hard cap; no runaway.
#include <doctest.h>

#include <cmath>
#include <cstring>

#include "engine/core/bit_equal.h"
#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;

namespace {

constexpr int kLongTicks = 100000;
constexpr f32 kDriftTolerance = 1.0f / 64.0f;  // ADR-0012 golden tolerance

bool bit_equal(Vec3 a, Vec3 b) { return grim::bit_equal(a, b); }

game::UserCmd idle(f32 yaw = 0.0f, u16 buttons = 0) { return cmd(yaw, 0.0f, 0, 0, buttons); }

// A floor and a ramp rising toward +X with its top at `angle_deg`.
std::unique_ptr<TestWorld> slope_world(f32 angle_deg) {
    return make_world([angle_deg](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -2048, -64), Vec3(2048, 2048, 0));
        b.add_ramp(Vec3(-256, -256, 0), Vec2(1024, 512), RampDir::PosX, angle_deg);
    });
}

}  // namespace

TEST_CASE("pmove stability: idle on flat ground for 100k ticks is bit-still") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(123.0f, -45.0f, 0.0f));
    r.steps(idle(), 4);  // settle (spawn state -> grounded)
    const Vec3 start = r.s.origin;
    u32 moved = 0, airborne = 0, events = 0;
    for (int n = 0; n < kLongTicks; ++n) {
        r.step(idle(static_cast<f32>(n % 360)));  // turning on the spot changes nothing either
        moved += bit_equal(r.s.origin, start) ? 0u : 1u;
        airborne += r.on_ground() ? 0u : 1u;
        events += r.ev.has(game::kPmEvStuck) ? 1u : 0u;
    }
    CHECK(moved == 0);
    CHECK(airborne == 0);
    CHECK(events == 0);
    CHECK(bit_equal(r.s.velocity, Vec3()));
    CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-6));
}

TEST_CASE("pmove stability: idle on walkable slopes for 100k ticks does not slide or sink") {
    for (f32 angle : {10.0f, 30.0f, 44.0f}) {
        for (bool crouched : {false, true}) {
            CAPTURE(angle);
            CAPTURE(crouched);
            auto w = slope_world(angle);
            Runner r = runner(*w);
            // Middle of the ramp: x = 256 -> height (256 + 256) * tan(angle).
            const f32 x = 256.0f;
            const f32 surface = (x + 256.0f) * std::tan(angle * kPi / 180.0f);
            REQUIRE(r.spawn(Vec3(x, 0.0f, surface + 60.0f), 128.0f));
            const u16 buttons = crouched ? game::kButtonDuck : 0;
            r.steps(idle(0.0f, buttons), 64);  // settle: land, finish the crouch transition
            REQUIRE(r.on_ground());
            const Vec3 start = r.s.origin;
            f32 max_drift = 0.0f;
            u32 airborne = 0;
            for (int n = 0; n < kLongTicks; ++n) {
                r.step(idle(static_cast<f32>((n * 7) % 360), buttons));
                const f32 d = length(r.s.origin - start);
                if (d > max_drift) max_drift = d;
                airborne += r.on_ground() ? 0u : 1u;
            }
            MESSAGE("slope " << angle << (crouched ? " crouched" : " standing") << ": max drift " << max_drift
                             << " u over " << kLongTicks << " ticks");
            CHECK(max_drift <= kDriftTolerance);
            CHECK(airborne == 0);
            // Never inside the ramp.
            const TraceResult t = w->collision.trace(r.s.origin, r.s.origin, game::pmove_hull_mins(r.s),
                                                     game::pmove_hull_maxs(r.s), gbsp::kMaskPlayerSolid);
            CHECK_FALSE(t.start_solid);
        }
    }
}

TEST_CASE("pmove stability: held against a wall the player stays bit-still, no jitter") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -2048, -64), Vec3(2048, 2048, 0));
        b.add_box(Vec3(256, -2048, 0), Vec3(320, 2048, 256));            // wall facing -X
        b.add_yawed_box(Vec3(-600, 600, 64), Vec3(256, 16, 64), 30.0f);  // a diagonal wall
    });
    for (f32 yaw : {0.0f, 10.0f, -25.0f}) {
        CAPTURE(yaw);
        Runner r = runner(*w);
        REQUIRE(r.spawn_on_floor(0.0f, 0.0f, 0.0f));
        // Run into the wall, then keep pushing for 10 s (at -25 degrees it slides
        // ~1050 u along the wall: still on the floor, which ends at |y| = 2048).
        r.steps(cmd(yaw, 0.0f, 127), 128);
        REQUIRE(r.s.origin.x == doctest::Approx(256.0f - 16.0f - kDistEpsilon).epsilon(1e-4));
        const f32 wall_x = r.s.origin.x;
        u32 x_changes = 0, stuck = 0;
        Vec3 prev = r.s.origin;
        u32 still_breaks = 0;
        for (int n = 0; n < 640; ++n) {
            r.step(cmd(yaw, 0.0f, 127));
            x_changes += r.s.origin.x == wall_x ? 0u : 1u;
            stuck += r.ev.has(game::kPmEvStuck) ? 1u : 0u;
            // Head-on: no movement at all; at an angle: slides along +-Y only.
            if (yaw == 0.0f) still_breaks += bit_equal(r.s.origin, prev) ? 0u : 1u;
            prev = r.s.origin;
        }
        CHECK(x_changes == 0);
        CHECK(stuck == 0);
        CHECK(still_breaks == 0);
        CHECK(r.on_ground());
    }
    // The diagonal wall: running into it at 45 degrees slides along it; the
    // distance to the wall plane never changes once in contact.
    Runner r = runner(*w);
    REQUIRE(r.spawn_on_floor(-700.0f, 400.0f, 0.0f));
    const f32 yaw = 30.0f + 90.0f - 45.0f;  // 45 degrees into the wall's -normal side
    const f32 rad = 30.0f * kPi / 180.0f;
    const Vec3 normal(-std::sin(rad), std::cos(rad), 0.0f);  // wall normal (+local Y)
    const Vec3 c(-600.0f, 600.0f, 0.0f);
    f32 last_dist = 1e9f;
    int contact = -1;
    f32 dist_min = 1e9f, dist_max = -1e9f;
    const Vec3 tangent(std::cos(rad), std::sin(rad), 0.0f);
    u32 samples = 0;
    for (int n = 0; n < 512; ++n) {
        r.step(cmd(yaw, 0.0f, 127));
        const f32 dist = std::fabs(dot(r.s.origin - c, normal));
        const f32 along = dot(r.s.origin - c, tangent);
        if (along > 256.0f - 32.0f) break;  // the end of the wall
        if (contact < 0 && n > 0 && std::fabs(dist - last_dist) < 1e-3f && r.speed2d() > 50.0f) contact = n;
        if (contact >= 0 && n > contact + 8) {
            ++samples;
            dist_min = dist < dist_min ? dist : dist_min;
            dist_max = dist > dist_max ? dist : dist_max;
        }
        last_dist = dist;
    }
    MESSAGE("diagonal wall: contact at tick " << contact << ", distance band " << dist_min << " .. " << dist_max);
    REQUIRE(contact >= 0);
    CHECK(samples > 50);
    CHECK(dist_max - dist_min <= kDriftTolerance);
}

TEST_CASE("pmove stability: running in circles for 100k ticks never sinks and the speed converges") {
    Runner r = runner(flat_world());
    REQUIRE(r.spawn_on_floor(0.0f, 0.0f, 0.0f));
    r.steps(idle(), 4);
    const f32 rest_z = r.s.origin.z;
    u32 z_changes = 0, airborne = 0;
    f32 max_speed = 0.0f;
    f32 max_first_half = 0.0f, max_second_half = 0.0f;
    f32 yaw = 0.0f;
    for (int n = 0; n < kLongTicks; ++n) {
        yaw += 2.0f;  // a circle of about 1150 u circumference at 250 u/s
        if (yaw >= 360.0f) yaw -= 360.0f;
        const int side = (n / 5000) % 2 ? 127 : -127;  // also strafe now and then (diagonal input)
        r.step(cmd(yaw, 0.0f, 127, (n / 2500) % 2 ? side : 0));
        z_changes += r.s.origin.z == rest_z ? 0u : 1u;
        airborne += r.on_ground() ? 0u : 1u;
        const f32 s = r.speed2d();
        if (s > max_speed) max_speed = s;
        f32& half = n < kLongTicks / 2 ? max_first_half : max_second_half;
        if (s > half) half = s;
    }
    MESSAGE("circles: max ground speed " << max_speed << " u/s (first half " << max_first_half << ", second half "
                                         << max_second_half << ")");
    CHECK(z_changes == 0);
    CHECK(airborne == 0);
    CHECK(max_second_half <= max_first_half + 1e-3f);  // converged: no growth over 50k more ticks
    CHECK(max_speed <= game::MoveVars{}.maxspeed);     // documented hard cap (320)
    CHECK(std::fabs(r.s.origin.x) < 4096.0f);
    CHECK(std::fabs(r.s.origin.y) < 4096.0f);
}

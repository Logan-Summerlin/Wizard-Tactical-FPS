// Movement lab scenarios (Spike B, PROJECT_PLAN 7.8), header-only so that
// both the movelab tool and the pmove unit tests (tests/unit/pmove) can use
// them.
//
//   * lab:: constants mirror tools/content_gen/mapgen/layouts/lab_movement.py
//     (the generator of content/maps/lab_movement.map). build_lab_world()
//     rebuilds that layout with CollisionBuilder, so every scenario runs the
//     same way on the compiled map and on the built-in replica.
//   * Runner wraps pmove_run with a command counter; cmd() builds commands;
//     autostrafe_cmd() picks the ideal strafe yaw every tick.
//   * measure_*() functions return the metrics of movement-metrics.md.
//
// Test/tool code: std::vector is fine here; the simulation itself
// (pmove_run) never allocates.
#pragma once

#include <cmath>
#include <vector>

#include "engine/collision/collision_builder.h"
#include "engine/core/math.h"
#include "game/shared/pmove.h"

namespace movelab {

using grim::f32;
using grim::i32;
using grim::i8;
using grim::u16;
using grim::u32;
using grim::Vec2;
using grim::Vec3;

// ---------------------------------------------------------------------------
// Layout of lab_movement (see tools/content_gen/mapgen/layouts/lab_movement.py)
// ---------------------------------------------------------------------------
namespace lab {

inline constexpr f32 kX0 = -640.0f, kX1 = 4608.0f;
inline constexpr f32 kY0 = -1536.0f, kY1 = 1536.0f;
inline constexpr f32 kZSub = -160.0f, kZTop = 640.0f;
inline constexpr f32 kLanes[7] = {-1536.0f, -1024.0f, -512.0f, 0.0f, 512.0f, 1024.0f, 1536.0f};
inline constexpr f32 kWallHalf = 16.0f;
inline constexpr f32 kSpawnZ = 40.0f;  // spawn origins are 40 above the floor (hull centre 36 + 4)

inline f32 lane_y0(int lane) { return kLanes[lane] + kWallHalf; }      // interior min y
inline f32 lane_y1(int lane) { return kLanes[lane + 1] - kWallHalf; }  // interior max y
inline f32 lane_cy(int lane) { return (lane_y0(lane) + lane_y1(lane)) * 0.5f; }

// Spawn hub.
inline const Vec3 kSpawn(-384.0f, 0.0f, kSpawnZ);  // info_player_start, angle 0
// Lane 0: bunny-hop strip (flat, 4608 long).
inline constexpr int kLaneBhop = 0;
// Lane 1: gaps between platforms over a 64-deep pit.
inline constexpr int kLaneGaps = 1;
inline constexpr f32 kGaps[7] = {96.0f, 128.0f, 160.0f, 192.0f, 224.0f, 256.0f, 288.0f};
inline constexpr f32 kGapStartX = 512.0f;  // the first gap starts here
inline constexpr f32 kGapPlatform = 256.0f;
inline constexpr f32 kPitDepth = 64.0f;
inline const Vec3 kGapStart(256.0f, -768.0f, kSpawnZ);  // info_teleport_destination gap_start
// x of the near edge of gap i.
inline f32 gap_x(int i) {
    f32 x = kGapStartX;
    for (int k = 0; k < i; ++k) x += kGaps[k] + kGapPlatform;
    return x;
}
// Lane 2: surf corridor.
inline constexpr int kLaneSurf = 2;
inline constexpr int kSurfSteps = 24;
inline constexpr f32 kSurfStepRise = 16.0f, kSurfStepDepth = 24.0f, kSurfStepWidth = 160.0f;
inline constexpr f32 kSurfLandingX0 = 576.0f, kSurfLandingX1 = 704.0f, kSurfLandingZ = 384.0f;
inline constexpr f32 kSurfHeight = 320.0f, kSurfAngle = 60.0f, kSurfX0 = 704.0f, kSurfLength = 4096.0f - 704.0f;
// Lane 3: crouch-jump ledges and staircases.
inline constexpr int kLaneLedges = 3;
inline constexpr f32 kLedges[5] = {32.0f, 40.0f, 48.0f, 56.0f, 64.0f};
inline f32 ledge_x0(int i) { return 256.0f + static_cast<f32>(i) * 320.0f; }
inline constexpr f32 kLedgeSize = 192.0f;
inline constexpr f32 kStepHeights[5] = {8.0f, 12.0f, 16.0f, 18.0f, 20.0f};
inline constexpr int kStairSteps = 6;
inline constexpr f32 kStairDepth = 32.0f, kStairWidth = 128.0f, kStairLanding = 64.0f;
inline f32 stairs_cx(int i) { return 2048.0f + static_cast<f32>(i) * 320.0f + 64.0f; }
inline f32 stairs_y0() { return lane_y1(kLaneLedges) - static_cast<f32>(kStairSteps) * kStairDepth - 64.0f; }
// Lane 4: ramps onto a 128 platform.
inline constexpr int kLaneSlopes = 4;
inline constexpr f32 kSlopes[4] = {30.0f, 44.0f, 46.0f, 50.0f};
inline constexpr f32 kSlopePlatformZ = 128.0f, kSlopeWidth = 192.0f;
inline f32 slope_platform_y() { return lane_y1(kLaneSlopes) - 128.0f; }
inline f32 slope_cx(int i) { return 640.0f + static_cast<f32>(i) * 512.0f; }
inline f32 ramp_run(f32 height, f32 angle_deg) { return height / grim::det_tan(angle_deg * grim::kDegToRad); }
// Lane 5: ladder tower, ivy wall, water pool.
inline constexpr int kLaneClimb = 5;
inline constexpr f32 kPoolX0 = 1792.0f, kPoolX1 = 2304.0f, kPoolY0 = 1104.0f, kPoolY1 = 1456.0f;
inline constexpr f32 kPoolSurface = -16.0f, kPoolBottom = -144.0f;
inline constexpr f32 kLadderTowerX0 = 512.0f, kLadderTowerX1 = 768.0f, kLadderTowerZ = 320.0f;
inline constexpr f32 kLadderX0 = 576.0f, kLadderX1 = 704.0f, kLadderTop = 336.0f;
inline constexpr f32 kIvyTowerX0 = 1024.0f, kIvyTowerX1 = 1280.0f, kIvyTowerZ = 256.0f;
inline constexpr f32 kIvyX0 = 1056.0f, kIvyX1 = 1248.0f, kIvyTop = 272.0f;
inline f32 tower_y0() { return lane_y1(kLaneClimb) - 256.0f; }  // tower front face (ladder side)

}  // namespace lab

// Solid world brushes and the two ladder models of lab_movement.
inline void build_lab_world(grim::CollisionBuilder& b) {
    using namespace lab;
    using grim::RampDir;
    using grim::gbsp::kContentsLadder;
    using grim::gbsp::kContentsWater;
    const f32 t = 32.0f;
    // Shell (sealed room around the interior).
    b.add_box(Vec3(kX0 - t, kY0 - t, kZSub - t), Vec3(kX1 + t, kY1 + t, kZSub));
    b.add_box(Vec3(kX0 - t, kY0 - t, kZTop), Vec3(kX1 + t, kY1 + t, kZTop + t));
    b.add_box(Vec3(kX0 - t, kY0 - t, kZSub), Vec3(kX0, kY1 + t, kZTop));
    b.add_box(Vec3(kX1, kY0 - t, kZSub), Vec3(kX1 + t, kY1 + t, kZTop));
    b.add_box(Vec3(kX0, kY0 - t, kZSub), Vec3(kX1, kY0, kZTop));
    b.add_box(Vec3(kX0, kY1, kZSub), Vec3(kX1, kY1 + t, kZTop));
    // Lane walls.
    for (int i = 1; i < 6; ++i)
        b.add_box(Vec3(0, kLanes[i] - kWallHalf, kZSub), Vec3(kX1, kLanes[i] + kWallHalf, kZTop));
    auto ground = [&](f32 x0, f32 x1, f32 y0, f32 y1, f32 top) { b.add_box(Vec3(x0, y0, kZSub), Vec3(x1, y1, top)); };
    ground(kX0, 0, kY0, kY1, 0);  // spawn hub
    // Lane 0: bunny-hop strip.
    ground(0, kX1, kLanes[0], kLanes[1], 0);
    // Lane 1: gaps.
    {
        const f32 y0 = kLanes[1], y1 = kLanes[2];
        f32 x = kGapStartX;
        ground(0, x, y0, y1, 0);
        for (int i = 0; i < 7; ++i) {
            ground(x, x + kGaps[i], y0, y1, -kPitDepth);
            x += kGaps[i];
            const f32 end = i == 6 ? kX1 : x + kGapPlatform;
            ground(x, end, y0, y1, 0);
            x = end;
        }
    }
    // Lane 2: surf corridor.
    {
        const f32 y0 = kLanes[2], y1 = kLanes[3];
        const f32 iy0 = lane_y0(kLaneSurf), iy1 = lane_y1(kLaneSurf), cy = lane_cy(kLaneSurf);
        ground(0, kX1, y0, y1, 0);
        b.add_stairs(Vec3(0, cy - kSurfStepWidth * 0.5f, 0), RampDir::PosX, kSurfSteps, kSurfStepDepth, kSurfStepRise,
                     kSurfStepWidth);
        b.add_box(Vec3(kSurfLandingX0, cy - 80, 0), Vec3(kSurfLandingX1, cy + 80, kSurfLandingZ));
        const f32 run = ramp_run(kSurfHeight, kSurfAngle);
        b.add_wedge(Vec3(kSurfX0, iy1 - run, 0), Vec2(kSurfLength, run), RampDir::PosY, 0.0f, kSurfHeight);
        b.add_wedge(Vec3(kSurfX0, iy0, 0), Vec2(kSurfLength, run), RampDir::NegY, 0.0f, kSurfHeight);
    }
    // Lane 3: ledges and staircases.
    {
        const f32 y0 = kLanes[3], y1 = kLanes[4], iy0 = lane_y0(kLaneLedges);
        ground(0, kX1, y0, y1, 0);
        for (int i = 0; i < 5; ++i) {
            b.add_box(Vec3(ledge_x0(i), iy0, 0), Vec3(ledge_x0(i) + kLedgeSize, iy0 + kLedgeSize, kLedges[i]));
        }
        for (int i = 0; i < 5; ++i) {
            const f32 cx = stairs_cx(i);
            const f32 by = stairs_y0();
            b.add_stairs(Vec3(cx - kStairWidth * 0.5f, by, 0), RampDir::PosY, kStairSteps, kStairDepth, kStepHeights[i],
                         kStairWidth);
            const f32 ly = by + static_cast<f32>(kStairSteps) * kStairDepth;
            b.add_box(Vec3(cx - kStairWidth * 0.5f, ly, 0), Vec3(cx + kStairWidth * 0.5f, ly + kStairLanding,
                                                                 static_cast<f32>(kStairSteps) * kStepHeights[i]));
        }
    }
    // Lane 4: ramps onto a platform.
    {
        const f32 y0 = kLanes[4], y1 = kLanes[5], iy1 = lane_y1(kLaneSlopes), py = slope_platform_y();
        ground(0, kX1, y0, y1, 0);
        b.add_box(Vec3(384, py, 0), Vec3(2560, iy1, kSlopePlatformZ));
        for (int i = 0; i < 4; ++i) {
            const f32 run = ramp_run(kSlopePlatformZ, kSlopes[i]);
            b.add_wedge(Vec3(slope_cx(i) - kSlopeWidth * 0.5f, py - run, 0), Vec2(kSlopeWidth, run), RampDir::PosY,
                        0.0f, kSlopePlatformZ);
        }
    }
    // Lane 5: ladder, ivy, pool.
    {
        const f32 y0 = kLanes[5], y1 = kLanes[6], iy1 = lane_y1(kLaneClimb), ty = tower_y0();
        ground(0, kPoolX0, y0, y1, 0);
        ground(kPoolX1, kX1, y0, y1, 0);
        ground(kPoolX0, kPoolX1, y0, kPoolY0, 0);
        ground(kPoolX0, kPoolX1, kPoolY1, y1, 0);
        b.add_box(Vec3(kPoolX0, kPoolY0, kZSub), Vec3(kPoolX1, kPoolY1, kPoolBottom));
        b.add_box(Vec3(kPoolX0, kPoolY0, kPoolBottom), Vec3(kPoolX1, kPoolY1, kPoolSurface), kContentsWater);
        b.add_box(Vec3(kLadderTowerX0, ty, 0), Vec3(kLadderTowerX1, iy1, kLadderTowerZ));
        b.add_box(Vec3(kIvyTowerX0, ty, 0), Vec3(kIvyTowerX1, iy1, kIvyTowerZ));
        b.begin_model();  // *1 func_ladder
        b.add_box(Vec3(kLadderX0, ty - 16, 0), Vec3(kLadderX1, ty, kLadderTop), kContentsLadder);
        b.end_model();
        b.begin_model();  // *2 func_ivy
        b.add_box(Vec3(kIvyX0, ty - 8, 0), Vec3(kIvyX1, ty, kIvyTop), kContentsLadder);
        b.end_model();
    }
}

// ---------------------------------------------------------------------------
// Commands and the runner
// ---------------------------------------------------------------------------

inline game::UserCmd cmd(f32 yaw, f32 pitch = 0.0f, int forward = 0, int side = 0, u16 buttons = 0) {
    game::UserCmd c;
    game::usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    c.forward = static_cast<i8>(grim::clamp(forward, -127, 127));
    c.side = static_cast<i8>(grim::clamp(side, -127, 127));
    c.buttons = buttons;
    return c;
}

// Horizontal velocity direction in degrees (0 when at rest).
inline f32 velocity_yaw(const game::PmoveState& s) {
    if (s.velocity.x == 0.0f && s.velocity.y == 0.0f) return 0.0f;
    return grim::det_atan2(s.velocity.y, s.velocity.x) * grim::kRadToDeg;
}

// Ideal air strafe (movement-metrics.md 4.3): look along the velocity and
// hold a pure strafe key, so the wish direction is perpendicular to the
// velocity (the speed gain sqrt(v^2 + 30^2) - v is then maximal). The key
// side is chosen to turn the velocity toward `heading` (degrees), which
// keeps the path zig-zagging around the heading. At rest it runs forward.
inline game::UserCmd autostrafe_cmd(const game::PmoveState& s, f32 heading, u16 buttons = 0) {
    const f32 speed = grim::length2d(s.velocity);
    if (speed < 1.0f) return cmd(heading, 0.0f, 127, 0, buttons);
    const f32 vyaw = velocity_yaw(s);
    const f32 delta = grim::angle_normalize180(heading - vyaw);
    return cmd(vyaw, 0.0f, 0, delta >= 0.0f ? -127 : 127, buttons);
}

struct Runner {
    const game::PmoveWorld* world = nullptr;
    game::MoveVars vars;
    f32 item_speed = 250.0f;  // Dagger
    f32 speed_scale = 1.0f;
    game::PmoveState s;
    game::PmoveEvents ev;
    u32 tick = 0;
    u32 command_number = 0;
    // Optional per-tick observer (tests record trajectories through it).
    void (*observer)(const Runner&, void*) = nullptr;
    void* observer_user = nullptr;

    Runner() = default;
    Runner(const game::PmoveWorld& w, const game::MoveVars& v, f32 item) : world(&w), vars(v), item_speed(item) {}

    // Places a standing player at `origin` (hull centre) and drops it onto the floor.
    bool spawn(Vec3 origin, f32 max_drop = 64.0f) {
        s = game::pmove_spawn_state(origin);
        tick = 0;
        return game::pmove_drop_to_floor(s, vars, *world, max_drop);
    }
    // Feet on the floor below (x, y) at height floor_z (exact rest height
    // is floor + 1/32 after the drop).
    bool spawn_on_floor(f32 x, f32 y, f32 floor_z) { return spawn(Vec3(x, y, floor_z + 37.0f), 8.0f); }

    void step(game::UserCmd c) {
        c.command_number = ++command_number;
        c.tick = tick;
        game::PmoveInput in;
        in.cmd = &c;
        in.max_speed = item_speed;
        in.speed_scale = speed_scale;
        game::pmove_run(s, in, vars, *world, &ev);
        ++tick;
        if (observer) observer(*this, observer_user);
    }
    void steps(const game::UserCmd& c, int n) {
        for (int i = 0; i < n; ++i) step(c);
    }
    f32 feet() const { return game::pmove_feet_z(s); }
    f32 speed2d() const { return grim::length2d(s.velocity); }
    bool on_ground() const { return game::pmove_on_ground(s); }
};

// ---------------------------------------------------------------------------
// Measurements (movement-metrics.md tables B, D, E, F, G, H)
// ---------------------------------------------------------------------------

struct JumpResult {
    f32 apex = 0.0f;    // highest hull bottom above the take-off floor (u)
    int apex_tick = 0;  // tick (1-based after the jump tick) of the apex
    int land_tick = 0;  // tick on which the player was on the ground again
    bool landed_ducked = false;
};

// Standing jump (or crouch-jump: duck held from the jump tick on) from rest
// at the floor position `at` (feet on floor_z). duck_tick < 0: no duck.
inline JumpResult measure_jump(Runner& r, f32 x, f32 y, f32 floor_z, int duck_tick, int max_ticks = 200) {
    JumpResult out;
    r.spawn_on_floor(x, y, floor_z);
    const f32 base = floor_z;
    for (int n = 0; n < max_ticks; ++n) {
        u16 buttons = n == 0 ? game::kButtonJump : 0;
        if (duck_tick >= 0 && n >= duck_tick) buttons |= game::kButtonDuck;
        r.step(cmd(0.0f, 0.0f, 0, 0, buttons));
        const f32 h = r.feet() - base;
        if (h > out.apex) {
            out.apex = h;
            out.apex_tick = n;
        }
        if (n > 0 && r.on_ground()) {
            out.land_tick = n;
            out.landed_ducked = game::pmove_ducked(r.s);
            break;
        }
    }
    return out;
}

// Standing touching the -X face of a ledge whose top is ledge_z (x of the
// face: face_x), holding forward, jump (crouch: duck from the jump tick).
// Returns true when the player ends on top of the ledge.
inline bool try_ledge(Runner& r, f32 face_x, f32 y, f32 floor_z, f32 ledge_z, bool crouch, int ticks = 96) {
    r.spawn_on_floor(face_x - 16.0f - 0.25f, y, floor_z);
    for (int n = 0; n < ticks; ++n) {
        u16 buttons = n == 0 ? game::kButtonJump : 0;
        if (crouch) buttons |= game::kButtonDuck;
        r.step(cmd(0.0f, 0.0f, 127, 0, buttons));
    }
    return r.on_ground() && r.feet() > ledge_z - 0.5f && r.s.origin.x > face_x;
}

// Ticks (1-based) until a predicate on the runner holds, or -1.
template <typename Pred>
inline int ticks_until(Runner& r, const game::UserCmd& c, int max_ticks, Pred pred) {
    for (int n = 1; n <= max_ticks; ++n) {
        r.step(c);
        if (pred(r)) return n;
    }
    return -1;
}

struct AccelResult {
    int t50 = -1, t90 = -1, t100 = -1, t240 = -1;  // ticks from rest
};
inline AccelResult measure_accel(Runner& r, f32 x, f32 y, f32 floor_z, f32 yaw, u16 buttons = 0, int max_ticks = 400) {
    AccelResult out;
    r.spawn_on_floor(x, y, floor_z);
    const f32 target = r.item_speed;
    for (int n = 1; n <= max_ticks; ++n) {
        r.step(cmd(yaw, 0.0f, 127, 0, buttons));
        const f32 v = r.speed2d();
        if (out.t50 < 0 && v >= 0.5f * target) out.t50 = n;
        if (out.t90 < 0 && v >= 0.9f * target) out.t90 = n;
        if (out.t100 < 0 && v >= target - 0.01f) out.t100 = n;
        if (out.t240 < 0 && v >= 240.0f) out.t240 = n;
    }
    return out;
}

struct StopResult {
    int release_accurate = -1, release_stop = -1;  // friction only
    int counter_accurate = -1, counter_zero = -1;  // opposite key held
    int counter_window = -1;                       // ticks inside the accurate band while holding
};
// Runs at full speed along +yaw (strafing sideways, like a peek), then
// releases (or counter-strafes). The accurate threshold is 34% of item speed.
inline StopResult measure_stop(Runner& r, f32 x, f32 y, f32 floor_z, f32 yaw) {
    StopResult out;
    const f32 accurate = 0.34f * r.item_speed;
    // Release.
    r.spawn_on_floor(x, y, floor_z);
    r.steps(cmd(yaw, 0.0f, 0, 127), 64);
    for (int n = 1; n <= 200; ++n) {
        r.step(cmd(yaw));
        const f32 v = r.speed2d();
        if (out.release_accurate < 0 && v <= accurate) out.release_accurate = n;
        if (v == 0.0f) {
            out.release_stop = n;
            break;
        }
    }
    // Counter-strafe. Velocity along the original direction is +right.
    r.spawn_on_floor(x, y, floor_z);
    r.steps(cmd(yaw, 0.0f, 0, 127), 64);
    Vec3 right;
    grim::angle_vectors(grim::Angles(0.0f, yaw, 0.0f), nullptr, &right, nullptr);
    for (int n = 1; n <= 200; ++n) {
        r.step(cmd(yaw, 0.0f, 0, -127));
        const f32 along = grim::dot(r.s.velocity, right);
        if (out.counter_accurate < 0 && std::fabs(along) <= accurate) out.counter_accurate = n;
        if (out.counter_zero < 0 && along <= 0.0f) out.counter_zero = n;
        if (out.counter_accurate >= 0 && along < 0.0f && std::fabs(along) > accurate) {
            out.counter_window = n - out.counter_accurate;
            break;
        }
    }
    return out;
}

// Time (ticks) from rest to 90% of a state's target speed (walk/duck).
inline int measure_slow_state(Runner& r, f32 x, f32 y, f32 floor_z, u16 buttons, f32 target, int max_ticks = 256) {
    r.spawn_on_floor(x, y, floor_z);
    return ticks_until(r, cmd(0.0f, 0.0f, 127, 0, buttons), max_ticks,
                       [&](Runner& rr) { return rr.speed2d() >= 0.9f * target; });
}

struct StrafeJumpResult {
    f32 takeoff = 0.0f;
    f32 landing = 0.0f;
    f32 air_path = 0.0f;  // horizontal path length in the air
    int air_ticks = 0;
};
// Runs up to item speed along `heading` (degrees), then one ideal strafe-jump.
inline StrafeJumpResult measure_strafe_jump(Runner& r, f32 x, f32 y, f32 floor_z, f32 heading = 0.0f) {
    StrafeJumpResult out;
    r.spawn_on_floor(x, y, floor_z);
    r.steps(cmd(heading, 0.0f, 127), 64);
    out.takeoff = r.speed2d();
    r.step(autostrafe_cmd(r.s, heading, game::kButtonJump));
    out.air_path += r.speed2d() * grim::kTickSecondsF;
    out.air_ticks = 1;
    while (!r.on_ground() && out.air_ticks < 400) {
        r.step(autostrafe_cmd(r.s, heading));
        out.air_path += r.speed2d() * grim::kTickSecondsF;
        ++out.air_ticks;
    }
    out.landing = r.speed2d();
    return out;
}

struct BhopResult {
    std::vector<f32> takeoff_speeds;  // horizontal speed right after each jump
    std::vector<f32> landing_speeds;
    f32 average = 0.0f;         // path length / time over the whole chain
    bool cap_respected = true;  // every take-off <= cap * landing factor (+eps)
};
// Starts at item speed (running along `heading`, degrees), then `hops`
// perfectly timed bunny hops with the ideal strafer keeping that heading.
inline BhopResult measure_bhop(Runner& r, f32 x, f32 y, f32 floor_z, int hops, f32 heading = 0.0f) {
    BhopResult out;
    r.spawn_on_floor(x, y, floor_z);
    r.steps(cmd(heading, 0.0f, 127), 64);
    f32 path = 0.0f;
    int ticks = 0;
    for (int hop = 0; hop < hops; ++hop) {
        // Landing factor as pmove will see it (timers tick down first).
        game::PmoveState next = r.s;
        next.landing_timer = next.landing_timer > grim::kTickSecondsF ? next.landing_timer - grim::kTickSecondsF : 0.0f;
        const f32 factor = game::pmove_landing_factor(next, r.vars);
        r.step(autostrafe_cmd(r.s, heading, game::kButtonJump));
        if (!r.ev.has(game::kPmEvJumped)) break;
        // Take-off speed before this tick's air acceleration is not visible
        // from outside; the cap check uses the speed after one air tick
        // minus the largest possible air gain (30 u/s).
        const f32 sp = r.speed2d();
        out.takeoff_speeds.push_back(sp);
        if (r.vars.bhop_cap > 0.0f) {
            const f32 cap = r.item_speed * r.vars.bhop_cap * factor;
            if (sp > cap + r.vars.air_wishcap + 0.01f) out.cap_respected = false;
        }
        path += sp * grim::kTickSecondsF;
        ++ticks;
        int guard = 0;
        while (!r.on_ground() && guard++ < 400) {
            r.step(autostrafe_cmd(r.s, heading));
            path += r.speed2d() * grim::kTickSecondsF;
            ++ticks;
        }
        out.landing_speeds.push_back(r.speed2d());
    }
    out.average = ticks > 0 ? path / (static_cast<f32>(ticks) * grim::kTickSecondsF) : 0.0f;
    return out;
}

struct FallResult {
    f32 impact = 0.0f;
    f32 damage = 0.0f;
    bool lethal = false;
    bool landed = false;
};
// Free fall from rest with the feet `height` above the floor at floor_z.
inline FallResult measure_fall(Runner& r, f32 x, f32 y, f32 floor_z, f32 height) {
    FallResult out;
    r.s = game::pmove_spawn_state(Vec3(x, y, floor_z + height + 36.0f + grim::kDistEpsilon));
    r.tick = 0;
    for (int n = 0; n < 1000; ++n) {
        r.step(cmd(0.0f));
        if (r.ev.has(game::kPmEvLanded)) {
            out.landed = true;
            out.impact = r.ev.land_speed;
            out.damage = r.ev.fall_damage;
            out.lethal = r.ev.fall_lethal;
            break;
        }
    }
    return out;
}

}  // namespace movelab

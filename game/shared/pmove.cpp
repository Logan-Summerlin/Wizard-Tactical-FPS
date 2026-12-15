// pmove_run: one tick of player movement (PROJECT_PLAN 7.4 order).
//
//   0. timers, velocity clamp, stuck check (nudge out of solid)
//   1. categorize position (ground, water level)
//   2. duck
//   3. ladders
//   4. jump (or ladder jump-off, water jump)
//   5. friction (ground only, edge friction)
//   6./7. ground: wish velocity (yaw only), Accelerate (D-11), step-slide, stay on ground
//   8. air: AirAccelerate, half gravity, slide move, half gravity
//      (water: swim; ladder: climb; water jump: ballistic with a push)
//   9. re-categorize: landing, fall damage, landing penalty, footsteps, water events
//
// docs/design/pmove.md explains every rule; the comments here say why.
#include <cmath>
#include <cstring>

#include "engine/core/hash.h"
#include "game/shared/pmove.h"

namespace game {

using grim::Angles;
using grim::dot;
using grim::gbsp::kContentsLadder;
using grim::gbsp::kContentsSolid;
using grim::gbsp::kMaskLiquid;
using grim::gbsp::kMaskPlayerSolid;

namespace {

constexpr f32 kAgeCap = 1000.0f;            // duck press ages saturate here (s)
constexpr u32 kAirTicksCap = 1u << 30;
// Eye travel of a full ground crouch: 64 above the feet to 30 above the feet.
constexpr f32 kDuckEyeTravel = kEyeOffsetStand - kEyeOffsetDuck + kDuckHullShift;  // 34
// A step-up shorter than this is a slope, not a stair (no kPmEvStep).
constexpr f32 kMinReportedStep = 1.0f;

// Nudge directions for un-sticking, in the order they are tried at each
// distance: straight up first (the usual case is sinking into a floor or a
// mover), then the horizontal axes, down, horizontal diagonals and the 3D
// diagonals. Fixed order = deterministic.
constexpr f32 kNudgeDirs[26][3] = {
    {0, 0, 1},  {1, 0, 0},   {-1, 0, 0},  {0, 1, 0},   {0, -1, 0},  {0, 0, -1}, {1, 1, 0},
    {1, -1, 0}, {-1, 1, 0},  {-1, -1, 0}, {1, 0, 1},   {-1, 0, 1},  {0, 1, 1},  {0, -1, 1},
    {1, 1, 1},  {1, -1, 1},  {-1, 1, 1},  {-1, -1, 1}, {1, 0, -1},  {-1, 0, -1}, {0, 1, -1},
    {0, -1, -1}, {1, 1, -1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, -1},
};
constexpr f32 kNudgeDistances[] = {0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 24.0f, 32.0f};

struct Tick {
    PmoveState& s;
    const UserCmd& cmd;
    const MoveVars& v;
    const PmoveWorld& w;
    PmoveEvents& ev;
    f32 dt = grim::kTickSecondsF;

    // Input (sanitised).
    f32 fmove = 0.0f;  // [-1, 1]
    f32 smove = 0.0f;  // [-1, 1], + = right
    f32 umove = 0.0f;  // [-1, 1], + = up
    bool jump_held = false;
    bool jump_new = false;     // pressed this tick (was not held last tick)
    bool duck_held = false;
    bool walk_held = false;
    f32 pitch = 0.0f;
    Vec3 flat_forward;         // yaw only
    Vec3 flat_right;
    Vec3 view_forward;         // with pitch (swimming)
    f32 effective_speed = 0.0f;

    // Bookkeeping.
    bool jumped = false;
    Vec3 start_origin;
    u32 start_water_level = 0;
    TraceResult ground_trace;  // latest successful ground trace (footstep surface)

    Tick(PmoveState& s_, const UserCmd& c, const MoveVars& v_, const PmoveWorld& w_, PmoveEvents& e)
        : s(s_), cmd(c), v(v_), w(w_), ev(e) {}
};

bool has_flag(const PmoveState& s, u32 f) { return (s.flags & f) != 0; }
void set_flag(PmoveState& s, u32 f, bool on) { s.flags = on ? (s.flags | f) : (s.flags & ~f); }

f32 axis_input(i8 value) {
    const i32 v = grim::clamp(static_cast<i32>(value), -127, 127);
    return static_cast<f32>(v) * (1.0f / 127.0f);
}

void decrement(f32& timer, f32 dt) { timer = timer > dt ? timer - dt : 0.0f; }

f32 approach(f32 value, f32 target, f32 max_step) {
    if (value < target) return grim::min(value + max_step, target);
    if (value > target) return grim::max(value - max_step, target);
    return value;
}

TraceResult trace_hull(const Tick& t, Vec3 start, Vec3 end) {
    return t.w.trace(start, end, pmove_hull_mins(t.s), pmove_hull_maxs(t.s), kMaskPlayerSolid);
}

bool position_free(const Tick& t, Vec3 pos, Vec3 mins, Vec3 maxs) {
    const TraceResult tr = t.w.trace(pos, pos, mins, maxs, kMaskPlayerSolid);
    return !tr.start_solid && !tr.all_solid;
}

void clamp_velocity(PmoveState& s, f32 limit) {
    if (!(limit > 0.0f)) limit = 3500.0f;  // unsanitised MoveVars (NaN / negative)
    for (usize i = 0; i < 3; ++i) {
        f32 c = s.velocity[i];
        if (!std::isfinite(c)) c = 0.0f;
        s.velocity[i] = grim::clamp(c, -limit, limit);
    }
}

void clear_ground(PmoveState& s) {
    set_flag(s, kPmOnGround, false);
    s.ground_normal = Vec3();
    s.ground_model = -1;
    s.ground_brush = -1;
    s.ground_contents = 0;
}

// ---------------------------------------------------------------------------
// 0. Stuck handling
// ---------------------------------------------------------------------------

// Returns false when the player is (still) inside solid.
bool unstick(Tick& t) {
    PmoveState& s = t.s;
    const Vec3 mins = pmove_hull_mins(s);
    const Vec3 maxs = pmove_hull_maxs(s);
    if (position_free(t, s.origin, mins, maxs)) {
        set_flag(s, kPmStuck, false);
        return true;
    }
    for (f32 dist : kNudgeDistances) {
        for (const auto& d : kNudgeDirs) {
            const Vec3 offset(d[0] * dist, d[1] * dist, d[2] * dist);
            const Vec3 pos = s.origin + offset;
            if (position_free(t, pos, mins, maxs)) {
                s.origin = pos;
                set_flag(s, kPmStuck, false);
                t.ev.flags |= kPmEvUnstuck;
                t.ev.unstuck_offset = offset;
                return true;
            }
        }
    }
    if (!has_flag(s, kPmStuck)) t.ev.flags |= kPmEvStuck;
    set_flag(s, kPmStuck, true);
    s.velocity = Vec3();
    return false;
}

// ---------------------------------------------------------------------------
// 1 / 9. Categorize position
// ---------------------------------------------------------------------------

void update_water_level(Tick& t) {
    PmoveState& s = t.s;
    const Vec3 mins = pmove_hull_mins(s);
    u32 level = 0;
    u32 contents = 0;
    const Vec3 feet(s.origin.x, s.origin.y, s.origin.z + mins.z + 1.0f);
    const u32 c1 = t.w.point_contents(feet) & kMaskLiquid;
    if (c1 != 0) {
        level = 1;
        contents = c1;
        const u32 c2 = t.w.point_contents(s.origin) & kMaskLiquid;
        if (c2 != 0) {
            level = 2;
            contents = c2;
            const Vec3 eye(s.origin.x, s.origin.y, s.origin.z + pmove_hull_eye_offset(s));
            const u32 c3 = t.w.point_contents(eye) & kMaskLiquid;
            if (c3 != 0) {
                level = 3;
                contents = c3;
            }
        }
    }
    s.water_level = level;
    s.water_contents = contents;
}

void land(Tick& t) {
    PmoveState& s = t.s;
    const f32 impact = grim::max(s.fall_speed, 0.0f);
    t.ev.flags |= kPmEvLanded;
    t.ev.land_speed = impact;
    t.ev.ground_contents = s.ground_contents;
    t.ev.ground_model = s.ground_model;
    t.ev.ground_brush = s.ground_brush;
    // Deep water breaks the fall.
    if (s.water_level < 2) {
        bool lethal = false;
        const f32 damage = pmove_fall_damage(impact, t.v, &lethal);
        if (damage > 0.0f) {
            t.ev.flags |= kPmEvFallDamage;
            t.ev.fall_damage = damage;
            t.ev.fall_lethal = lethal;
        }
    }
    // D-12: only real airtime counts (not a lip or a snap).
    if (t.v.landing_penalty != 0 && t.v.landing_time > 0.0f && s.air_ticks >= t.v.landing_min_air_ticks) {
        s.landing_timer = t.v.landing_time;
    }
    s.step_distance = 0.0f;
    s.fall_speed = 0.0f;
    if (has_flag(s, kPmWaterJump)) {
        set_flag(s, kPmWaterJump, false);
        s.water_jump_timer = 0.0f;
        s.water_jump_velocity = Vec3();
    }
}

void categorize(Tick& t) {
    PmoveState& s = t.s;
    update_water_level(t);
    const bool was_on_ground = has_flag(s, kPmOnGround);
    bool grounded = false;
    TraceResult tr;
    // Moving up faster than ground_max_vz (jumps, ramp launches, knockback)
    // always means airborne; so does any upward motion while swimming (off
    // the bottom of a pool) or water-jumping.
    const bool rising_in_water =
        (s.water_level >= 2 || has_flag(s, kPmWaterJump)) && s.velocity.z > 0.0f;
    if (s.velocity.z <= t.v.ground_max_vz && !rising_in_water) {
        tr = trace_hull(t, s.origin, s.origin - Vec3(0.0f, 0.0f, kGroundTraceDistance));
        grounded = tr.hit() && !tr.all_solid && tr.normal.z >= t.v.standable_normal;
    }
    if (!grounded) {
        clear_ground(s);
        return;
    }
    if (!tr.start_solid) s.origin = tr.end_pos;  // rest exactly on the floor (1/32 standoff)
    set_flag(s, kPmOnGround, true);
    s.ground_normal = tr.normal;
    s.ground_model = tr.model;
    s.ground_brush = tr.brush;
    s.ground_contents = tr.contents;
    t.ground_trace = tr;
    // Model B (D-13): ground velocity is horizontal; any vertical part from
    // a slope clip has done its job (the launch test above).
    s.velocity.z = 0.0f;
    if (!was_on_ground) land(t);
    s.fall_speed = 0.0f;
}

// ---------------------------------------------------------------------------
// 2. Duck
// ---------------------------------------------------------------------------

f32 duck_slowdown(const Tick& t) { return t.s.duck_fatigue_timer > 0.0f ? t.v.duck_fatigue_slow : 1.0f; }

void duck(Tick& t) {
    PmoveState& s = t.s;
    const bool held = t.duck_held;
    const bool pressed = held && !has_flag(s, kPmDuckHeld);
    if (pressed) {
        // Fatigue: this is at least the 3rd press within the window when the
        // press before the previous one is recent enough.
        if (s.duck_press_age[1] <= t.v.duck_fatigue_window && t.v.duck_fatigue_time > 0.0f) {
            s.duck_fatigue_timer = t.v.duck_fatigue_time;
            t.ev.flags |= kPmEvDuckFatigue;
        }
        s.duck_press_age[1] = s.duck_press_age[0];
        s.duck_press_age[0] = 0.0f;
    }
    set_flag(s, kPmDuckHeld, held);

    const bool on_ground = has_flag(s, kPmOnGround);
    const f32 step = t.dt / (grim::max(t.v.duck_time, 0.001f) * duck_slowdown(t));

    if (held) {
        if (!has_flag(s, kPmDucked)) {
            if (!on_ground) {
                // Air: legs up at once, hull shrinks about its centre (the
                // bottom rises 18) -> crouch-jumps reach about 63.
                set_flag(s, kPmDucked, true);
                s.duck_amount = 1.0f;
                t.ev.flags |= kPmEvDuck;
            } else {
                // Ground: the view lowers over duck_time, then the hull
                // switches with the feet planted.
                s.duck_amount = grim::min(s.duck_amount + step, 1.0f);
                if (s.duck_amount >= 1.0f) {
                    s.origin.z -= kDuckHullShift;
                    s.view_offset += kDuckHullShift;  // keep the eye where it is
                    set_flag(s, kPmDucked, true);
                    t.ev.flags |= kPmEvDuck;
                }
            }
        } else {
            s.duck_amount = on_ground ? grim::min(s.duck_amount + step, 1.0f) : 1.0f;
        }
        return;
    }

    if (has_flag(s, kPmDucked)) {
        if (on_ground) {
            // Stand up with the feet planted: the hull grows upward.
            const Vec3 pos = s.origin + Vec3(0.0f, 0.0f, kDuckHullShift);
            if (position_free(t, pos, kHullStandMins, kHullStandMaxs)) {
                s.origin = pos;
                s.view_offset -= kDuckHullShift;
                set_flag(s, kPmDucked, false);
                t.ev.flags |= kPmEvUnduck;
            }
        } else if (position_free(t, s.origin, kHullStandMins, kHullStandMaxs)) {
            // Air: legs down about the centre.
            set_flag(s, kPmDucked, false);
            t.ev.flags |= kPmEvUnduck;
        }
        // Otherwise there is no room: stay crouched (ceiling, or the floor
        // is right below the raised legs).
    }
    if (!has_flag(s, kPmDucked)) s.duck_amount = on_ground ? grim::max(s.duck_amount - step, 0.0f) : 0.0f;
}

bool room_to_stand(const Tick& t) {
    if (!has_flag(t.s, kPmDucked)) return true;
    const Vec3 pos = t.s.origin + Vec3(0.0f, 0.0f, kDuckHullShift);
    return position_free(t, pos, kHullStandMins, kHullStandMaxs);
}

// ---------------------------------------------------------------------------
// 3. Ladders
// ---------------------------------------------------------------------------

void detect_ladder(Tick& t) {
    PmoveState& s = t.s;
    const bool was = has_flag(s, kPmOnLadder);
    bool now = false;
    if (s.ladder_cooldown <= 0.0f && !has_flag(s, kPmWaterJump)) {
        const u32 c = t.w.box_contents(s.origin + pmove_hull_mins(s), s.origin + pmove_hull_maxs(s));
        now = (c & kContentsLadder) != 0;
    }
    set_flag(s, kPmOnLadder, now);
    if (now && !was) t.ev.flags |= kPmEvLadderOn;
    if (!now && was) t.ev.flags |= kPmEvLadderOff;
}

// ---------------------------------------------------------------------------
// Wish direction helpers
// ---------------------------------------------------------------------------

// Horizontal wish direction from the movement keys (yaw only). Returns the
// input magnitude in [0, 1] (diagonals are not faster).
f32 flat_wish(const Tick& t, Vec3* dir) {
    Vec3 wish = t.flat_forward * t.fmove + t.flat_right * t.smove;
    wish.z = 0.0f;
    const f32 len = grim::length(wish);
    if (len < 1e-6f) {
        *dir = Vec3();
        return 0.0f;
    }
    *dir = wish * (1.0f / len);
    return grim::min(len, 1.0f);
}

// ---------------------------------------------------------------------------
// 4. Jump
// ---------------------------------------------------------------------------

void apply_bhop_cap(Tick& t) {
    if (t.v.bhop_cap <= 0.0f) return;  // Arena: uncapped
    const f32 cap = t.effective_speed * t.v.bhop_cap * pmove_landing_factor(t.s, t.v);
    Vec3& vel = t.s.velocity;
    const f32 speed = grim::length2d(vel);
    if (speed > cap && speed > 0.0f) {
        const f32 scale = cap / speed;
        vel.x *= scale;
        vel.y *= scale;
    }
}

void ground_jump(Tick& t) {
    PmoveState& s = t.s;
    if (!t.jump_held || !has_flag(s, kPmOnGround) || s.water_level >= 2 || has_flag(s, kPmOnLadder)) return;
    const bool may_jump = t.v.autobunnyhop != 0 ? true : t.jump_new;
    if (!may_jump) return;
    if (!room_to_stand(t)) return;  // crouched under a ceiling
    apply_bhop_cap(t);
    s.velocity.z = t.v.jump_impulse;
    clear_ground(s);
    t.jumped = true;
    t.ev.flags |= kPmEvJumped;
}

// ---------------------------------------------------------------------------
// 5. Friction
// ---------------------------------------------------------------------------

// True when the leading face of the hull is over a drop deeper than
// stepsize + kEdgeProbeExtraDepth.
bool near_edge(const Tick& t) {
    const PmoveState& s = t.s;
    const f32 speed = grim::length2d(s.velocity);
    if (speed < 1e-3f) return false;
    const f32 inv = 1.0f / speed;
    const Vec3 start(s.origin.x + s.velocity.x * inv * kEdgeProbeAhead, s.origin.y + s.velocity.y * inv * kEdgeProbeAhead,
                     pmove_feet_z(s));
    const Vec3 end = start - Vec3(0.0f, 0.0f, t.v.stepsize + kEdgeProbeExtraDepth);
    const TraceResult tr = t.w.trace(start, end, Vec3(), Vec3(), kMaskPlayerSolid);
    return !tr.start_solid && !tr.hit();
}

void ground_friction(Tick& t) {
    const f32 edge = near_edge(t) ? t.v.edgefriction : 1.0f;
    pmove_friction(t.s.velocity, t.v.friction, t.v.stopspeed, edge, t.dt);
}

// ---------------------------------------------------------------------------
// 7. Ground move
// ---------------------------------------------------------------------------

void step_slide_move(Tick& t) {
    PmoveState& s = t.s;
    const Vec3 mins = pmove_hull_mins(s);
    const Vec3 maxs = pmove_hull_maxs(s);
    const f32 standable = t.v.standable_normal;
    const Vec3 start_origin = s.origin;
    const Vec3 start_velocity = s.velocity;

    // Plain slide.
    Vec3 down_origin = start_origin;
    Vec3 down_velocity = start_velocity;
    const PmoveSlideResult down =
        pmove_slide_move(t.w, down_origin, down_velocity, mins, maxs, t.dt, kMaskPlayerSolid, standable);
    auto use_down = [&]() {
        s.origin = down_origin;
        s.velocity = down_velocity;
    };
    if (down.hits == 0 || down.all_solid || t.v.stepsize <= 0.0f) {
        use_down();
        return;
    }

    // Step up, slide at that height, step back down.
    TraceResult tr = trace_hull(t, start_origin, start_origin + Vec3(0.0f, 0.0f, t.v.stepsize));
    if (tr.all_solid) {
        use_down();
        return;
    }
    Vec3 up_origin = tr.end_pos;
    const f32 raised = up_origin.z - start_origin.z;
    if (raised <= 0.0f) {
        use_down();
        return;
    }
    Vec3 up_velocity = start_velocity;
    pmove_slide_move(t.w, up_origin, up_velocity, mins, maxs, t.dt, kMaskPlayerSolid, standable);
    tr = trace_hull(t, up_origin, up_origin - Vec3(0.0f, 0.0f, raised));
    if (tr.all_solid || (tr.hit() && tr.normal.z < standable)) {
        use_down();  // would end on something too steep to stand on
        return;
    }
    const Vec3 up_final = tr.end_pos;

    // Keep whichever went further horizontally (ties: the plain slide).
    const f32 down_dx = down_origin.x - start_origin.x;
    const f32 down_dy = down_origin.y - start_origin.y;
    const f32 up_dx = up_final.x - start_origin.x;
    const f32 up_dy = up_final.y - start_origin.y;
    if (up_dx * up_dx + up_dy * up_dy <= down_dx * down_dx + down_dy * down_dy) {
        use_down();
        return;
    }
    s.origin = up_final;
    // Model B: horizontal speed from the stepped path, vertical speed from
    // the plain slide (v sin a cos a on a slope; feeds the launch test).
    s.velocity = Vec3(up_velocity.x, up_velocity.y, down_velocity.z);
    if (down.wall && up_final.z - start_origin.z >= kMinReportedStep) {
        t.ev.flags |= kPmEvStep;
        t.ev.step_height += up_final.z - start_origin.z;
    }
}

// Walking off a stair or down a slope: follow the floor down by up to
// stepsize instead of becoming airborne. Not after a jump, not when moving
// up fast enough to launch.
void stay_on_ground(Tick& t) {
    PmoveState& s = t.s;
    if (t.jumped || s.velocity.z > t.v.ground_max_vz || t.v.stepsize <= 0.0f) return;
    TraceResult tr = trace_hull(t, s.origin, s.origin - Vec3(0.0f, 0.0f, kGroundTraceDistance));
    if (tr.hit() && tr.normal.z >= t.v.standable_normal) return;  // still on the ground
    tr = trace_hull(t, s.origin, s.origin - Vec3(0.0f, 0.0f, t.v.stepsize));
    if (tr.start_solid || tr.all_solid || !tr.hit() || tr.normal.z < t.v.standable_normal) return;
    const f32 dz = tr.end_pos.z - s.origin.z;
    s.origin = tr.end_pos;
    if (-dz >= kMinReportedStep) {
        t.ev.flags |= kPmEvStep;
        t.ev.step_height += dz;
    }
}

void ground_move(Tick& t) {
    PmoveState& s = t.s;
    s.velocity.z = 0.0f;  // model B: re-derive a horizontal ground velocity every tick
    Vec3 wishdir;
    const f32 input = flat_wish(t, &wishdir);
    f32 scale = grim::lerp(1.0f, t.v.duck_scale, s.duck_amount);
    if (t.walk_held) scale = grim::min(scale, t.v.walk_scale);
    scale *= pmove_landing_factor(s, t.v);
    const f32 wishspeed = grim::min(input * t.effective_speed * scale, t.v.maxspeed);
    pmove_accelerate(s.velocity, wishdir, wishspeed, t.v.accelerate, t.v.accelerate_min_speed, t.dt);
    if (s.velocity.x != 0.0f || s.velocity.y != 0.0f) step_slide_move(t);
    stay_on_ground(t);
}

// ---------------------------------------------------------------------------
// 8. Air move (and the water jump)
// ---------------------------------------------------------------------------

void gravity_slide(Tick& t) {
    PmoveState& s = t.s;
    const f32 half_g = t.v.gravity * t.dt * 0.5f;
    s.velocity.z -= half_g;
    s.fall_speed = grim::max(-s.velocity.z, 0.0f);
    const PmoveSlideResult r = pmove_slide_move(t.w, s.origin, s.velocity, pmove_hull_mins(s), pmove_hull_maxs(s),
                                                t.dt, kMaskPlayerSolid, t.v.standable_normal);
    // Hitting a floor ends the fall at the speed of impact; otherwise finish
    // the symmetric (exact for constant gravity) integration step.
    if (!r.floor) {
        s.velocity.z -= half_g;
        s.fall_speed = grim::max(-s.velocity.z, 0.0f);
    }
}

void air_move(Tick& t) {
    Vec3 wishdir;
    const f32 input = flat_wish(t, &wishdir);
    // Air strafing uses the held item's speed: walking and crouching only
    // scale ground movement (crouch-jumps keep full air control).
    const f32 wishspeed = grim::min(input * t.effective_speed, t.v.maxspeed);
    pmove_air_accelerate(t.s.velocity, wishdir, wishspeed, t.v.airaccelerate, t.v.air_wishcap, t.dt);
    gravity_slide(t);
}

void water_jump_move(Tick& t) {
    PmoveState& s = t.s;
    // Keep pushing toward the ledge: the wall clips the horizontal speed
    // while the hull is still below the ledge top.
    s.velocity.x = s.water_jump_velocity.x;
    s.velocity.y = s.water_jump_velocity.y;
    gravity_slide(t);
}

// ---------------------------------------------------------------------------
// Water
// ---------------------------------------------------------------------------

bool try_water_jump(Tick& t) {
    PmoveState& s = t.s;
    if (s.water_level != 2 || !t.jump_held || s.water_jump_timer > 0.0f) return false;
    const f32 reach = pmove_hull_maxs(s).x + kWaterJumpProbeAhead;
    const Vec3 front(s.origin.x + t.flat_forward.x * reach, s.origin.y + t.flat_forward.y * reach, s.origin.z);
    // A wall at waist height ...
    if ((t.w.point_contents(front + Vec3(0.0f, 0.0f, 8.0f)) & kContentsSolid) == 0) return false;
    // ... whose top is below the top of the hull.
    if ((t.w.point_contents(front + Vec3(0.0f, 0.0f, pmove_hull_maxs(s).z)) & kContentsSolid) != 0) return false;
    s.water_jump_velocity = Vec3(t.flat_forward.x * t.v.water_jump_push, t.flat_forward.y * t.v.water_jump_push, 0.0f);
    s.velocity = s.water_jump_velocity;
    s.velocity.z = t.v.water_jump_speed;
    s.water_jump_timer = t.v.water_jump_time;
    set_flag(s, kPmWaterJump, true);
    clear_ground(s);
    t.ev.flags |= kPmEvWaterJump;
    return true;
}

void water_move(Tick& t) {
    PmoveState& s = t.s;
    // Swim along the full view direction; jump/duck/up swim vertically.
    Vec3 wish = t.view_forward * t.fmove + t.flat_right * t.smove;
    wish.z += t.umove;
    if (t.jump_held) wish.z += 1.0f;
    if (t.duck_held) wish.z -= 1.0f;
    const f32 len = grim::length(wish);
    Vec3 wishdir;
    f32 wishspeed;
    if (len < 1e-6f) {
        wishdir = Vec3(0.0f, 0.0f, -1.0f);  // no input: sink slowly
        wishspeed = t.v.water_sink_speed;
    } else {
        wishdir = wish * (1.0f / len);
        const f32 swim = grim::min(t.effective_speed, t.v.maxspeed) * t.v.water_speed_scale;
        wishspeed = grim::min(len, 1.0f) * swim;
    }
    // Water friction grows with the immersion depth.
    const f32 speed = grim::length(s.velocity);
    if (speed > 0.0f) {
        const f32 drop = speed * t.v.water_friction * static_cast<f32>(s.water_level) * t.dt;
        const f32 scale = grim::max(speed - drop, 0.0f) / speed;
        s.velocity *= scale;
    }
    pmove_accelerate(s.velocity, wishdir, wishspeed, t.v.water_accelerate, 0.0f, t.dt);
    s.fall_speed = 0.0f;
    pmove_slide_move(t.w, s.origin, s.velocity, pmove_hull_mins(s), pmove_hull_maxs(s), t.dt, kMaskPlayerSolid,
                     t.v.standable_normal);
}

// ---------------------------------------------------------------------------
// Ladder
// ---------------------------------------------------------------------------

// Returns false when the player jumped off (the tick continues as air).
bool ladder_move(Tick& t) {
    PmoveState& s = t.s;
    if (t.jump_new) {
        Vec3 dir;
        if (flat_wish(t, &dir) <= 0.0f) dir = -t.flat_forward;
        s.velocity = dir * t.v.ladder_jump_speed;
        s.ladder_cooldown = t.v.ladder_cooldown;
        set_flag(s, kPmOnLadder, false);
        clear_ground(s);
        t.ev.flags |= kPmEvLadderJump | kPmEvLadderOff;
        return false;
    }
    const f32 speed = t.v.ladder_speed;
    // Forward climbs up, or down when looking down past ladder_down_pitch;
    // the horizontal part pushes into the ladder (blocked by the wall behind
    // it) and carries the player onto the ledge at the top.
    const f32 climb = t.pitch > t.v.ladder_down_pitch ? -1.0f : 1.0f;
    Vec3 vel = t.flat_forward * (t.fmove * speed) + t.flat_right * (t.smove * speed);
    vel.z = 0.0f;
    const f32 h = grim::length2d(vel);
    if (h > speed) vel *= speed / h;
    vel.z = grim::clamp((t.fmove * climb + t.umove) * speed, -speed, speed);
    s.velocity = vel;
    s.fall_speed = 0.0f;
    pmove_slide_move(t.w, s.origin, s.velocity, pmove_hull_mins(s), pmove_hull_maxs(s), t.dt, kMaskPlayerSolid,
                     t.v.standable_normal);
    return true;
}

// ---------------------------------------------------------------------------
// 9. End of tick
// ---------------------------------------------------------------------------

void footsteps(Tick& t, bool was_on_ground) {
    PmoveState& s = t.s;
    if (!was_on_ground || !has_flag(s, kPmOnGround) || has_flag(s, kPmOnLadder) || s.water_level >= 2) return;
    const f32 dx = s.origin.x - t.start_origin.x;
    const f32 dy = s.origin.y - t.start_origin.y;
    s.step_distance += std::sqrt(dx * dx + dy * dy);
    const f32 stride = grim::max(t.v.footstep_distance, 1.0f);
    if (s.step_distance < stride) return;
    s.step_distance -= stride;
    if (s.step_distance >= stride) s.step_distance = 0.0f;  // teleport-sized moves: one step only
    const f32 silent_below = t.effective_speed * t.v.walk_scale + kFootstepSilentTolerance;
    t.ev.flags |= kPmEvFootstep;
    t.ev.footstep_audible = grim::length2d(s.velocity) > silent_below;
    t.ev.footstep_surface = t.w.surface_at(t.ground_trace);
    t.ev.ground_contents = s.ground_contents;
    t.ev.ground_model = s.ground_model;
    t.ev.ground_brush = s.ground_brush;
}

void water_events(Tick& t) {
    const u32 before = t.start_water_level;
    const u32 after = t.s.water_level;
    if (before == after) return;
    t.ev.water_contents = after > 0 ? t.s.water_contents : 0;
    if (before == 0 && after > 0) t.ev.flags |= kPmEvEnterWater;
    if (before > 0 && after == 0) t.ev.flags |= kPmEvLeaveWater;
    if (before < 3 && after == 3) t.ev.flags |= kPmEvHeadUnder;
    if (before == 3 && after < 3) t.ev.flags |= kPmEvHeadOut;
}

void update_view_offset(Tick& t) {
    PmoveState& s = t.s;
    const f32 target =
        has_flag(s, kPmDucked) ? kEyeOffsetDuck : kEyeOffsetStand - kDuckEyeTravel * s.duck_amount;
    const f32 rate = kDuckEyeTravel / (grim::max(t.v.duck_time, 0.001f) * duck_slowdown(t));
    if (!std::isfinite(s.view_offset)) s.view_offset = target;
    s.view_offset = approach(s.view_offset, target, rate * t.dt);
}

void read_input(Tick& t, const PmoveInput& input) {
    const UserCmd& cmd = t.cmd;
    t.fmove = axis_input(cmd.forward);
    t.smove = axis_input(cmd.side);
    t.umove = axis_input(cmd.up);
    t.jump_held = usercmd_button(cmd, kButtonJump);
    t.jump_new = t.jump_held && !has_flag(t.s, kPmJumpHeld);
    t.duck_held = usercmd_button(cmd, kButtonDuck);
    t.walk_held = usercmd_button(cmd, kButtonWalk);
    t.pitch = grim::clamp(usercmd_pitch(cmd), -kMaxPitch, kMaxPitch);
    const f32 yaw = usercmd_yaw(cmd);
    Vec3 forward;
    Vec3 right;
    grim::angle_vectors(Angles(0.0f, yaw, 0.0f), &forward, &right, nullptr);
    t.flat_forward = forward;
    t.flat_right = right;
    grim::angle_vectors(Angles(t.pitch, yaw, 0.0f), &t.view_forward, nullptr, nullptr);
    t.effective_speed = pmove_effective_speed(t.s, input, t.v);
}

const UserCmd& empty_cmd() {
    static const UserCmd kEmpty{};
    return kEmpty;
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void pmove_run(PmoveState& state, const PmoveInput& input, const MoveVars& vars, const PmoveWorld& world,
               PmoveEvents* events) {
    PmoveEvents local_events;
    PmoveEvents& ev = events ? *events : local_events;
    ev.clear();
    Tick t(state, input.cmd ? *input.cmd : empty_cmd(), vars, world, ev);
    PmoveState& s = state;

    // ---- 0. Timers, sanity, stuck ------------------------------------------------
    decrement(s.landing_timer, t.dt);
    decrement(s.tag_timer, t.dt);
    decrement(s.duck_fatigue_timer, t.dt);
    decrement(s.ladder_cooldown, t.dt);
    decrement(s.water_jump_timer, t.dt);
    for (f32& age : s.duck_press_age) age = grim::min(age + t.dt, kAgeCap);
    if (has_flag(s, kPmWaterJump) && s.water_jump_timer <= 0.0f) {
        set_flag(s, kPmWaterJump, false);
        s.water_jump_velocity = Vec3();
    }
    clamp_velocity(s, vars.maxvelocity);
    read_input(t, input);
    if (!grim::is_finite(s.origin)) {
        // Corrupt state (bad snapshot): nothing can be traced from here.
        s.velocity = Vec3();
        if (!has_flag(s, kPmStuck)) ev.flags |= kPmEvStuck;
        set_flag(s, kPmStuck, true);
        return;
    }
    t.start_water_level = s.water_level;
    if (!unstick(t)) {
        set_flag(s, kPmJumpHeld, t.jump_held);
        set_flag(s, kPmDuckHeld, t.duck_held);
        return;
    }
    t.start_origin = s.origin;

    // ---- 1. Categorize ------------------------------------------------------------
    categorize(t);
    const bool was_on_ground = has_flag(s, kPmOnGround);

    // ---- 2. Duck ---------------------------------------------------------------------
    duck(t);

    // ---- 3. Ladders --------------------------------------------------------------------
    detect_ladder(t);

    // ---- 4.-8. Move -----------------------------------------------------------------------
    if (has_flag(s, kPmOnLadder)) {
        if (!ladder_move(t)) air_move(t);
    } else if (has_flag(s, kPmWaterJump)) {
        water_jump_move(t);
    } else if (s.water_level >= 2) {
        if (try_water_jump(t)) {
            water_jump_move(t);
        } else {
            water_move(t);
        }
    } else {
        ground_jump(t);  // 4
        if (has_flag(s, kPmOnGround)) {
            ground_friction(t);  // 5 (skipped on the jump tick: no longer grounded)
            ground_move(t);      // 6, 7
        } else {
            air_move(t);  // 8
        }
    }

    // ---- 9. Re-categorize and events ----------------------------------------------------
    categorize(t);
    if (has_flag(s, kPmWaterJump) && s.water_level >= 2 && s.velocity.z < 0.0f) {
        // Fell back into the water: the water jump failed.
        set_flag(s, kPmWaterJump, false);
        s.water_jump_timer = 0.0f;
        s.water_jump_velocity = Vec3();
    }
    if (has_flag(s, kPmOnGround)) {
        s.air_ticks = 0;
    } else if (s.air_ticks < kAirTicksCap) {
        ++s.air_ticks;
    }
    footsteps(t, was_on_ground);
    water_events(t);
    clamp_velocity(s, vars.maxvelocity);
    update_view_offset(t);
    set_flag(s, kPmJumpHeld, t.jump_held);
}

PmoveState pmove_spawn_state(Vec3 origin) {
    PmoveState s;
    s.origin = origin;
    return s;
}

bool pmove_drop_to_floor(PmoveState& state, const MoveVars& vars, const PmoveWorld& world, f32 max_drop) {
    const Vec3 mins = pmove_hull_mins(state);
    const Vec3 maxs = pmove_hull_maxs(state);
    const TraceResult tr =
        world.trace(state.origin, state.origin - Vec3(0.0f, 0.0f, grim::max(max_drop, 0.0f)), mins, maxs, kMaskPlayerSolid);
    if (tr.all_solid || tr.start_solid || !tr.hit() || tr.normal.z < vars.standable_normal) return false;
    state.origin = tr.end_pos;
    state.velocity.z = 0.0f;
    set_flag(state, kPmOnGround, true);
    state.ground_normal = tr.normal;
    state.ground_model = tr.model;
    state.ground_brush = tr.brush;
    state.ground_contents = tr.contents;
    state.air_ticks = 0;
    state.fall_speed = 0.0f;
    return true;
}

f32 pmove_landing_factor(const PmoveState& state, const MoveVars& vars) {
    if (vars.landing_penalty == 0 || vars.landing_time <= 0.0f || state.landing_timer <= 0.0f) return 1.0f;
    const f32 remaining = grim::clamp(state.landing_timer / vars.landing_time, 0.0f, 1.0f);
    return 1.0f - (1.0f - vars.landing_slow) * remaining;
}

f32 pmove_tag_factor(const PmoveState& state, const MoveVars& vars) {
    if (vars.tagging_time <= 0.0f || state.tag_timer <= 0.0f) return 1.0f;
    const f32 remaining = grim::clamp(state.tag_timer / vars.tagging_time, 0.0f, 1.0f);
    return 1.0f - (1.0f - vars.tagging) * remaining;
}

void pmove_apply_tag(PmoveState& state, const MoveVars& vars) { state.tag_timer = grim::max(vars.tagging_time, 0.0f); }

f32 pmove_fall_damage(f32 impact_speed, const MoveVars& vars, bool* lethal) {
    if (lethal) *lethal = false;
    if (!(impact_speed > vars.fall_safe)) return 0.0f;  // also NaN
    if (impact_speed >= vars.fall_fatal) {
        if (lethal) *lethal = true;
        return vars.fall_damage_scale;
    }
    const f32 span = vars.fall_fatal - vars.fall_safe;
    if (!(span > 0.0f)) return vars.fall_damage_scale;
    return vars.fall_damage_scale * (impact_speed - vars.fall_safe) / span;
}

f32 pmove_effective_speed(const PmoveState& state, const PmoveInput& input, const MoveVars& vars) {
    f32 speed = input.max_speed * input.speed_scale * pmove_tag_factor(state, vars);
    if (!std::isfinite(speed)) speed = 0.0f;
    return grim::clamp(speed, 0.0f, vars.maxspeed);
}

bool pmove_state_equal(const PmoveState& a, const PmoveState& b) {
    return std::memcmp(&a, &b, sizeof(PmoveState)) == 0;
}

grim::u64 pmove_state_hash(const PmoveState& state, grim::u64 seed) {
    // Fixed little-endian serialisation of the 4-byte fields.
    static_assert(sizeof(PmoveState) % 4 == 0);
    unsigned char bytes[sizeof(PmoveState)];
    std::memcpy(bytes, &state, sizeof(PmoveState));
    // Hosts are little-endian (x86-64, ARM64); the copy is the serialisation.
    return grim::hash_bytes(bytes, sizeof(bytes), seed);
}

}  // namespace game

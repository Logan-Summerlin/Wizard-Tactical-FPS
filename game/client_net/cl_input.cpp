// Headless input generators (see cl_input.h).
#include "game/client_net/cl_input.h"

#include <cmath>

#include "engine/core/math.h"

namespace game {

namespace {

constexpr f32 kHopMinDistance = 192.0f;
constexpr f32 kHopMinSpeed = 150.0f;
constexpr u32 kStuckWindow = 64;
constexpr f32 kStuckProgress = 24.0f;
constexpr u32 kSkipAfterWindows = 10;

f32 wrap360(f32 a) {
    a = std::fmod(a, 360.0f);
    return a < 0.0f ? a + 360.0f : a;
}

// Player state the generators steer by: the predicted state when there is one.
const PlayerState* steering_state(const NetClient& client) {
    const LocalView& v = client.local_view();
    if (v.valid) return &v.state;
    return client.has_server_player() ? &client.server_player() : nullptr;
}

constexpr u32 kClickTicks = 24;  // between the clicks of a RandomInput that casts

f32 speed2d(const PlayerState& ps) { return grim::length2d(ps.pm.velocity); }

}  // namespace

// ---- RandomInput ----

void RandomInput::reset(u64 seed) {
    rng_ = grim::Rng(seed, 0x52414E44ull);  // "RAND"
    yaw_ = rng_.range_f32(0.0f, 360.0f);
    pitch_ = 0.0f;
    turn_rate_ = 0.0f;
    forward_ = 0;
    side_ = 0;
    hold_buttons_ = 0;
    cast_buttons_ = 0;
    bhop_ = false;
    jump_once_ = false;
    jump_held_ = false;
    ticks_left_ = 0;
    slow_ticks_ = 0;
    started_ = false;
}

void RandomInput::decide(const PlayerState& ps) {
    GRIM_UNUSED(ps);
    ticks_left_ = static_cast<u32>(rng_.range_i32(16, 128));
    const i32 f = rng_.range_i32(0, 9);
    forward_ = f < 6 ? 127 : (f < 8 ? 0 : -127);
    const i32 s = rng_.range_i32(0, 5);
    side_ = s < 3 ? 0 : (s == 3 ? 127 : -127);
    turn_rate_ = rng_.range_f32(-3.0f, 3.0f);  // degrees per tick (up to ~190 deg/s)
    pitch_ = rng_.range_f32(-20.0f, 20.0f);
    bhop_ = rng_.range_i32(0, 9) < 3;
    jump_once_ = !bhop_ && rng_.range_i32(0, 4) == 0;
    hold_buttons_ = 0;
    const i32 m = rng_.range_i32(0, 19);
    if (m == 0) hold_buttons_ = kButtonDuck;
    if (m == 1) hold_buttons_ = kButtonWalk;
    cast_buttons_ = 0;
    const i32 c = rng_.range_i32(0, 9);
    if (c < 3) cast_buttons_ = kButtonCast;
    if (c == 3) cast_buttons_ = kButtonAlt;
    if (c == 4) cast_buttons_ = kButtonRecharge;
}

void RandomInput::build_cmd(const NetClient& client, UserCmd& cmd) {
    const PlayerState* ps = steering_state(client);
    if (!started_ && ps) {
        yaw_ = ps->forced_angles[1];
        started_ = true;
    }
    if (ticks_left_ == 0 && ps) decide(*ps);
    if (ticks_left_ > 0) --ticks_left_;
    // Turn around when stuck against something.
    if (ps && forward_ != 0 && speed2d(*ps) < 40.0f) {
        if (++slow_ticks_ > 24) {
            yaw_ = wrap360(yaw_ + rng_.range_f32(90.0f, 270.0f));
            slow_ticks_ = 0;
            jump_once_ = true;
        }
    } else {
        slow_ticks_ = 0;
    }
    yaw_ = wrap360(yaw_ + turn_rate_);
    usercmd_set_angles(cmd, grim::Angles(pitch_, yaw_, 0.0f));
    cmd.forward = forward_;
    cmd.side = side_;
    u16 buttons = hold_buttons_;
    if (ticks_left_ % kClickTicks >= kClickTicks / 2) buttons |= cast_buttons_;
    const bool on_ground = ps && pmove_on_ground(ps->pm);
    if ((bhop_ || jump_once_) && on_ground && !jump_held_) {
        buttons |= kButtonJump;
        jump_once_ = false;
    }
    jump_held_ = (buttons & kButtonJump) != 0;
    cmd.buttons = buttons;
}

// ---- RouteInput ----

bool RouteInput::set_route(const Route& route, u64 seed) {
    if (route.count == 0) return false;
    route_ = route;
    rng_ = grim::Rng(seed, 0x524F5554ull);  // "ROUT"
    joined_ = false;
    waypoint_ = 0;
    reached_ = 0;
    stuck_events_ = 0;
    window_ticks_ = 0;
    window_best_ = 0.0f;
    window_start_ = 0.0f;
    unstick_ticks_ = 0;
    stuck_windows_ = 0;
    jump_held_ = false;
    return true;
}

void RouteInput::build_cmd(const NetClient& client, UserCmd& cmd) {
    const PlayerState* ps = steering_state(client);
    if (!ps || route_.count == 0) return;
    const Vec3 pos = ps->pm.origin;
    const f32 feet = pmove_feet_z(ps->pm);
    if (!joined_) {
        // Start at the nearest point (looping routes) or the first one.
        u32 best = 0;
        if (route_.loop) {
            f32 best_d = 1e30f;
            for (u32 i = 0; i < route_.count; ++i) {
                const Vec3 d = route_.points[i].pos - Vec3(pos.x, pos.y, feet);
                const f32 dd = grim::length_sq(d);
                if (dd < best_d) {
                    best_d = dd;
                    best = i;
                }
            }
        }
        waypoint_ = best;
        joined_ = true;
        window_ticks_ = 0;
    }
    {
        const RoutePoint& p = route_.points[waypoint_];
        const f32 dx = p.pos.x - pos.x;
        const f32 dy = p.pos.y - pos.y;
        if (std::sqrt(dx * dx + dy * dy) <= p.radius && std::fabs(p.pos.z - feet) < 72.0f) {
            ++reached_;
            stuck_windows_ = 0;
            waypoint_ = waypoint_ + 1 < route_.count ? waypoint_ + 1 : (route_.loop ? 0 : waypoint_);
            window_ticks_ = 0;
        }
    }
    // Progress check: stuck when the best approach to the target during a window of kStuckWindow ticks is
    // less than kStuckProgress units.
    const RoutePoint& p = route_.points[waypoint_];
    const f32 pdx = p.pos.x - pos.x;
    const f32 pdy = p.pos.y - pos.y;
    const f32 dist = std::sqrt(pdx * pdx + pdy * pdy);
    if (window_ticks_ == 0) {
        window_start_ = dist;
        window_best_ = dist;
    }
    if (dist < window_best_) window_best_ = dist;
    if (++window_ticks_ >= kStuckWindow) {
        if (window_start_ - window_best_ < kStuckProgress && dist > p.radius) {
            ++stuck_events_;
            unstick_ticks_ = 32;
            unstick_side_ = rng_.next_bool() ? static_cast<i8>(127) : static_cast<i8>(-127);
            if (++stuck_windows_ >= kSkipAfterWindows) {
                waypoint_ = waypoint_ + 1 < route_.count ? waypoint_ + 1 : 0;
                stuck_windows_ = 0;
            }
        } else {
            stuck_windows_ = 0;
        }
        window_ticks_ = 0;
    }
    const RoutePoint& t = route_.points[waypoint_];
    const f32 tx = t.pos.x - pos.x;
    const f32 ty = t.pos.y - pos.y;
    const f32 yaw = wrap360(grim::rad_to_deg(grim::det_atan2(ty, tx)));
    usercmd_set_angles(cmd, grim::Angles(0.0f, yaw, 0.0f));
    cmd.forward = 127;
    cmd.side = 0;
    u16 buttons = 0;
    if (t.flags & kRouteWalk) buttons |= kButtonWalk;
    const bool on_ground = pmove_on_ground(ps->pm);
    bool jump = false;
    if (unstick_ticks_ > 0) {
        --unstick_ticks_;
        cmd.side = unstick_side_;
        jump = on_ground && (unstick_ticks_ % 16) == 0;
    } else if (on_ground && !(t.flags & (kRouteRun | kRouteWalk | kRoutePrecise)) && speed2d(*ps) > kHopMinSpeed &&
               std::sqrt(tx * tx + ty * ty) > kHopMinDistance) {
        jump = true;  // bunny hop
    }
    if (!on_ground && (t.flags & kRouteCrouch)) buttons |= kButtonDuck;
    if (jump && !jump_held_) buttons |= kButtonJump;
    jump_held_ = (buttons & kButtonJump) != 0;
    cmd.buttons = buttons;
}

// ---- ScriptedInput ----

bool ScriptedInput::add(const ScriptStep& step) {
    if (count_ >= kMaxSteps) return false;
    steps_[count_++] = step;
    return true;
}

void ScriptedInput::build_cmd(const NetClient& client, UserCmd& cmd) {
    GRIM_UNUSED(client);
    if (count_ == 0) return;
    const ScriptStep& s = steps_[step_];
    yaw_ = wrap360(yaw_ + s.yaw_rate);
    usercmd_set_angles(cmd, grim::Angles(s.pitch, yaw_, 0.0f));
    cmd.forward = s.forward;
    cmd.side = s.side;
    cmd.buttons = s.buttons;
    cmd.item_select = tick_in_step_ == 0 ? s.item_select : static_cast<u8>(0);
    if (++tick_in_step_ >= (s.ticks ? s.ticks : 1u)) {
        tick_in_step_ = 0;
        step_ = (step_ + 1) % count_;
    }
}

}  // namespace game

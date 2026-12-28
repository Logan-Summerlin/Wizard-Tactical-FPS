// Motion of the held item with the player (see cl_viewmodel_motion.h).
#include "game/client/cl_viewmodel_motion.h"

#include <cmath>

#include "engine/core/math.h"

namespace game {
namespace {

using grim::u32;
using grim::Vec3;

constexpr f32 kRunSpeed = 250.0f;     // units per second at which the bob and the lean are full
constexpr f32 kStep = 1.0f / 240.0f;  // longest step of the springs, so every frame rate gives the same motion
constexpr f32 kMaxFrame = 0.1f;       // a hitch longer than this is not caught up
constexpr f32 kViewJump = 60.0f;      // degrees in one frame: the view was set, not turned
constexpr f32 kLagShare = 0.22f;      // of a turn the item does not follow at once
constexpr f32 kLagLimit = 4.5f;       // degrees
constexpr f32 kFallSpeed = 220.0f;    // units per second: a real jump or drop, not a step or a spawn's settling

struct Tuning {
    f32 rate;     // radians per second
    f32 damping;  // 1: returns without passing the target
};
constexpr Tuning kBob{11.0f, 1.0f};
constexpr Tuning kLag{12.0f, 0.62f};
constexpr Tuning kLean{9.0f, 0.75f};
constexpr Tuning kHeave{13.0f, 0.5f};

void pull(Spring& s, f32 target, Tuning t, f32 dt) {
    s.speed += (t.rate * t.rate * (target - s.value) - 2.0f * t.damping * t.rate * s.speed) * dt;
    s.value += s.speed * dt;
}

// `v` for small values, never more than `limit`.
f32 soft_limit(f32 v, f32 limit) { return limit * std::tanh(v / limit); }

f32 share_of_run(f32 speed) { return grim::clamp(speed / kRunSpeed, -1.2f, 1.2f); }

// Rising presses the item down, falling lifts it; the first units of either are not shown.
f32 heave_target(const ViewmodelMotionFrame& f) {
    if (f.on_ground) return 0.0f;
    const f32 fast = grim::max(std::fabs(f.velocity.z) - 0.5f * kFallSpeed, 0.0f);
    return std::copysign(grim::min(fast / 350.0f, 1.0f) * 0.55f, -f.velocity.z);
}

}  // namespace

ViewmodelOffset viewmodel_motion_advance(ViewmodelMotion& m, const ViewmodelMotionFrame& f) {
    const f32 dt = grim::clamp(f.dt, 0.0f, kMaxFrame);
    if (!m.started) {
        m = ViewmodelMotion{};
        m.started = true;
        m.view = f.view;
    }
    const f32 yaw = grim::angle_normalize180(f.view.yaw - m.view.yaw);
    const f32 pitch = grim::angle_normalize180(f.view.pitch - m.view.pitch);
    m.view = f.view;
    if (std::fabs(yaw) < kViewJump && std::fabs(pitch) < kViewJump) {
        m.lag_yaw.value -= yaw * kLagShare;
        m.lag_pitch.value -= pitch * kLagShare;
    }
    if (f.on_ground && m.fall_speed > kFallSpeed) m.heave.speed -= grim::min(m.fall_speed * 0.055f, 34.0f);
    m.fall_speed = f.on_ground ? 0.0f : grim::max(-f.velocity.z, 0.0f);

    Vec3 forward, right;
    grim::angle_vectors(grim::Angles(0.0f, f.view.yaw, 0.0f), &forward, &right, nullptr);
    const f32 speed = grim::length2d(f.velocity);
    const f32 bob_target = f.on_ground ? grim::min(speed / kRunSpeed, 1.2f) : 0.0f;
    const f32 side = share_of_run(grim::dot(f.velocity, right));
    const f32 ahead = share_of_run(grim::dot(f.velocity, forward));
    const f32 heave = heave_target(f);
    const u32 steps = static_cast<u32>(std::ceil(dt / kStep));
    for (u32 i = 0; i < steps; ++i) {
        const f32 h = dt / static_cast<f32>(steps);
        pull(m.bob, bob_target, kBob, h);
        pull(m.lag_yaw, 0.0f, kLag, h);
        pull(m.lag_pitch, 0.0f, kLag, h);
        pull(m.side, side, kLean, h);
        pull(m.ahead, ahead, kLean, h);
        pull(m.heave, heave, kHeave, h);
    }
    // One stride to either side per turn of the phase.
    m.bob_phase = std::fmod(m.bob_phase + dt * (0.5f + speed / 320.0f) * 6.0f, 2.0f * grim::kPi);

    const f32 b = m.bob.value * f.bob, s = f.sway, p = m.bob_phase;
    const f32 lag_yaw = soft_limit(m.lag_yaw.value, kLagLimit) * s;
    const f32 lag_pitch = soft_limit(m.lag_pitch.value, kLagLimit) * s;
    ViewmodelOffset out;
    out.move = Vec3(-0.35f * m.ahead.value * s, -0.60f * std::sin(p) * b + 0.35f * m.side.value * s,
                    0.36f * (std::cos(2.0f * p) - 1.0f) * b + (m.heave.value - 0.12f * std::fabs(m.ahead.value)) * s);
    out.turn = grim::Angles(lag_pitch + 0.45f * std::cos(2.0f * p - 0.7f) * b - 1.4f * m.heave.value * s,
                            lag_yaw - 0.55f * std::sin(p - 0.5f) * b,
                            1.1f * std::sin(p - 0.4f) * b + 2.2f * m.side.value * s - 0.4f * lag_yaw);
    return out;
}

}  // namespace game

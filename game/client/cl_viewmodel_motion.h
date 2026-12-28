// How the held item moves with the player beyond its clips: it bobs while running, lags behind a turning view, leans
// into a strafe, sinks when the player lands. Pure arithmetic on a small state, the same at any frame rate; the view of
// the game client (cl_view.cpp) owns one ViewmodelMotion and draws the item at the offset.
#pragma once

#include "engine/core/math_angles.h"
#include "engine/core/types.h"

namespace game {

using grim::f32;

// A value on a damped spring.
struct Spring {
    f32 value = 0.0f;
    f32 speed = 0.0f;
};

struct ViewmodelMotion {
    bool started = false;   // false: the next frame only takes over the view's angles
    grim::Angles view;      // of the last frame
    f32 fall_speed = 0.0f;  // downward speed at the last frame in the air
    f32 bob_phase = 0.0f;
    Spring bob;      // how much of the bob is shown
    Spring lag_yaw;  // degrees the item is behind the view
    Spring lag_pitch;
    Spring side;   // share of the running speed to the right
    Spring ahead;  // ... and forward
    Spring heave;  // units up
};

struct ViewmodelMotionFrame {
    f32 dt = 0.0f;
    grim::Angles view;
    grim::Vec3 velocity;
    bool on_ground = true;
    f32 bob = 0.0f;   // strength of the bob (cl_bob)
    f32 sway = 0.0f;  // strength of everything else (cl_viewmodel_sway)
};

// Where the item is drawn, in the axes of the view: x ahead, y left, z up; angles as everywhere (pitch down, yaw left).
struct ViewmodelOffset {
    grim::Vec3 move;
    grim::Angles turn;
};

// One frame. A player who stands still, or whose view jumps (a respawn, a teleporter), gets no offset from it.
ViewmodelOffset viewmodel_motion_advance(ViewmodelMotion& motion, const ViewmodelMotionFrame& frame);

}  // namespace game

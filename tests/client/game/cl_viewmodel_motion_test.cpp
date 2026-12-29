// Motion of the held item with the player (game/client/cl_viewmodel_motion.h): rest, the lag behind a turning view, the
// bob and lean of a run, the dip of a landing, and that the frame rate does not change it.
#include "game/client/cl_viewmodel_motion.h"

#include <cmath>

#include "doctest.h"
#include "engine/core/math.h"

namespace {

using namespace game;
using doctest::Approx;
using grim::Vec3;

struct Player {
    ViewmodelMotion motion;
    ViewmodelMotionFrame frame;
    ViewmodelOffset offset;
    f32 rate = 120.0f;

    Player() {
        frame.sway = 1.0f;
        frame.bob = 1.0f;
        run(0.1f);
    }
    // Plays `seconds`, turning the view by `yaw` degrees per second.
    void run(f32 seconds, f32 yaw = 0.0f) {
        frame.dt = 1.0f / rate;
        for (int i = 0; i < static_cast<int>(std::lround(seconds * rate)); ++i) {
            frame.view.yaw += yaw * frame.dt;
            offset = viewmodel_motion_advance(motion, frame);
        }
    }
    f32 shown() const {
        return grim::length(offset.move) + std::fabs(offset.turn.pitch) + std::fabs(offset.turn.yaw) +
               std::fabs(offset.turn.roll);
    }
};

}  // namespace

TEST_CASE("viewmodel motion: a player who stands still holds the item still") {
    Player p;
    CHECK(p.shown() == 0.0f);
    p.frame.view = grim::Angles(20.0f, 170.0f, 0.0f);  // a respawn turns the view at once
    p.run(0.5f);
    CHECK(p.shown() == 0.0f);
    p.frame.velocity = Vec3(0.0f, 0.0f, -120.0f);  // and drops the player onto the floor
    p.frame.on_ground = false;
    p.run(0.02f);
    p.frame.velocity = Vec3();
    p.frame.on_ground = true;
    p.run(0.05f);
    CHECK(p.shown() < 0.05f);
}

TEST_CASE("viewmodel motion: the item trails a turn and comes back") {
    Player p;
    p.run(0.25f, 180.0f);  // to the left
    CHECK(p.offset.turn.yaw < -1.5f);
    CHECK(p.offset.turn.yaw > -4.6f);
    p.run(0.6f, 3000.0f / 0.6f / 60.0f);
    p.run(1.2f);
    CHECK(std::fabs(p.offset.turn.yaw) < 0.02f);
    p.frame.view.yaw += 359.0f;  // one degree to the right: angles wrap
    p.run(1.0f / p.rate);
    CHECK((p.offset.turn.yaw > 0.0f && p.offset.turn.yaw < 0.5f));
    p.frame.sway = 0.0f;
    p.run(0.2f, 180.0f);
    CHECK(p.shown() == 0.0f);
}

TEST_CASE("viewmodel motion: running bobs, strafing leans, both stop with the player") {
    Player p;
    p.frame.velocity = Vec3(0.0f, -250.0f, 0.0f);  // to the right of a view along +X
    f32 left = 0.0f, right = 0.0f;
    for (int i = 0; i < 240; ++i) {
        p.run(1.0f / p.rate);
        left = grim::max(left, p.offset.move.y);
        right = grim::min(right, p.offset.move.y);
        CHECK(p.offset.move.z < 0.05f);
    }
    CHECK((left > 0.6f && right < -0.1f));
    CHECK(p.motion.side.value == Approx(1.0f).epsilon(0.01));
    p.frame.velocity = Vec3();
    p.run(1.5f);
    CHECK(p.shown() < 0.01f);
}

TEST_CASE("viewmodel motion: a landing presses the item down, the higher the fall the deeper") {
    f32 dip[2] = {};
    for (int i = 0; i < 2; ++i) {
        Player p;
        p.frame.on_ground = false;
        p.frame.velocity = Vec3(0.0f, 0.0f, i ? -600.0f : -260.0f);
        p.run(0.4f);
        CHECK(p.offset.move.z > 0.1f);  // it floats up in the fall
        p.frame.on_ground = true;
        p.frame.velocity = Vec3();
        for (int k = 0; k < 60; ++k) {
            p.run(1.0f / p.rate);
            dip[i] = grim::min(dip[i], p.offset.move.z);
        }
        p.run(1.5f);
        CHECK(p.shown() < 0.01f);
    }
    CHECK(dip[0] < -0.3f);
    CHECK(dip[1] < dip[0] - 0.3f);
    CHECK(dip[1] > -2.5f);
}

TEST_CASE("viewmodel motion: the same at 40 and at 240 frames per second") {
    ViewmodelOffset at[2];
    for (int i = 0; i < 2; ++i) {
        Player p;
        p.rate = i ? 240.0f : 40.0f;
        p.frame.velocity = Vec3(180.0f, -170.0f, 0.0f);
        p.run(0.5f, 90.0f);
        at[i] = p.offset;
    }
    CHECK(grim::length(at[0].move - at[1].move) < 0.08f);
    CHECK(at[0].turn.yaw == Approx(at[1].turn.yaw).epsilon(0.12));
    CHECK(at[0].turn.roll == Approx(at[1].turn.roll).epsilon(0.12));
}

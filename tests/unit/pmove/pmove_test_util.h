// Shared helpers for the pmove unit tests: the built-in lab world (a replica of content/maps/lab_movement.map, see
// tools/movelab/lab_scenarios.h, which also has the command builders and the runner) and small purpose-built worlds.
#pragma once

#include <doctest.h>

#include <memory>

#include "engine/collision/collision.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/math.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "tools/movelab/lab_scenarios.h"

namespace pmtest {

namespace lab = movelab::lab;
using grim::CollisionBuilder;
using grim::CollisionWorld;
using grim::f32;
using grim::RampDir;
using grim::u16;
using grim::u32;
using grim::Vec2;
using grim::Vec3;
using movelab::autostrafe_cmd;
using movelab::cmd;
using movelab::Runner;

// ---- Worlds ----

// A CollisionWorld plus its PmoveWorld adapter.
struct TestWorld {
    CollisionWorld collision;
    game::CollisionPmoveWorld pworld;
    TestWorld() : pworld(&collision) {}
};

// Builds a world from a builder callback. Fails the test if the data is bad.
template <typename Fn>
inline std::unique_ptr<TestWorld> make_world(Fn&& fn) {
    auto w = std::make_unique<TestWorld>();
    CollisionBuilder b;
    fn(b);
    REQUIRE(w->collision.build(b.data()).ok());
    return w;
}

inline Runner runner(const TestWorld& w, f32 item_speed = 250.0f, const game::MoveVars& vars = game::MoveVars{}) {
    return Runner(w.pworld, vars, item_speed);
}

// A flat floor (top at z = 0) spanning +-4096.
inline const TestWorld& flat_world() {
    static const auto w =
        make_world([](CollisionBuilder& b) { b.add_box(Vec3(-4096, -4096, -64), Vec3(4096, 4096, 0)); });
    return *w;
}

// A platform that ends at x = 0, a floor 192 below it.
inline const TestWorld& edge_world() {
    static const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -512, -64), Vec3(0, 512, 0));
        b.add_box(Vec3(0, -512, -256), Vec3(2048, 512, -192));
    });
    return *w;
}

// Two walls meeting at 60 degrees (a V opening toward -X) on a floor.
inline const TestWorld& crease_world() {
    static const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_yawed_box(Vec3(300, 120, 64), Vec3(200, 16, 64), 30.0f);
        b.add_yawed_box(Vec3(300, -120, 64), Vec3(200, 16, 64), -30.0f);
        b.add_box(Vec3(400, -1024, 0), Vec3(1024, 1024, 128));  // closes the V
    });
    return *w;
}

inline const TestWorld& lab_world() {
    static const auto w = make_world(movelab::build_lab_world);
    return *w;
}

}  // namespace pmtest

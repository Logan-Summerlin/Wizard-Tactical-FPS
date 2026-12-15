// Shared helpers for the pmove unit tests: the built-in lab world (a
// CollisionBuilder replica of content/maps/lab_movement.map, see
// tools/movelab/lab_scenarios.h) and small purpose-built worlds.
#pragma once

#include <doctest.h>

#include <memory>

#include "engine/collision/collision.h"
#include "engine/collision/collision_builder.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "tools/movelab/lab_scenarios.h"

namespace pmtest {

using grim::CollisionBuilder;
using grim::CollisionWorld;
using grim::f32;
using grim::Status;
using grim::Vec3;
using movelab::cmd;
using movelab::Runner;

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
    const Status st = w->collision.build(b.data());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    return w;
}

// The lab replica, built once per test executable.
inline const TestWorld& lab_world() {
    static std::unique_ptr<TestWorld> w = make_world([](CollisionBuilder& b) { movelab::build_lab_world(b); });
    return *w;
}

// A flat floor (top at z = 0) spanning +-4096.
inline const TestWorld& flat_world() {
    static std::unique_ptr<TestWorld> w =
        make_world([](CollisionBuilder& b) { b.add_box(Vec3(-4096, -4096, -64), Vec3(4096, 4096, 0)); });
    return *w;
}

inline Runner runner(const TestWorld& w, f32 item_speed = 250.0f, const game::MoveVars& vars = game::MoveVars{}) {
    return Runner(w.pworld, vars, item_speed);
}

}  // namespace pmtest

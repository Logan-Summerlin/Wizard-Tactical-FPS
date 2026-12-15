// Mover long-run behaviour (QA principles section 6, "Physics: numerical
// drift"; section 5, stress): movers evaluate their position from the tick
// count, so hundreds of cycles must reproduce exactly the same positions,
// and riders must not drift or sink relative to what carries them.
//
//   * a door opened 500 times follows a bit-identical trajectory every cycle
//     and returns exactly to its closed position;
//   * a player riding a lift (a vertical toggle door fired 600 times) and a
//     low-trigger plat (300 rides) stays within one rider grid step (1/1024 u,
//     game/shared/mover_push.h) of its starting offset to the platform, keeps
//     exactly the same offset after every cycle once the first cycle has
//     rounded its position onto the grid, stays grounded, never ends inside
//     solid and is never hurt. (Before the fix the lift rider sank 6e-5 u per
//     cycle and the lift jammed after ~512 cycles.)
#include <doctest.h>

#include <cstring>
#include <vector>

#include "engine/core/bit_equal.h"
#include "game/shared/mover_push.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

bool bit_equal(Vec3 a, Vec3 b) { return grim::bit_equal(a, b); }

// A rider may differ from its starting offset to the platform by at most one
// rider grid step (mover_push.h), plus float noise of the offset computation.
constexpr f32 kOneGridStep = 1.0f / kMoverRiderGrid + 1e-5f;

struct MoverMap {
    u32 door = 0, lift = 0, plat = 0;
    std::vector<grim::u8> bytes;
};

MoverMap build_mover_map() {
    MoverMap m;
    MapBuilder b;
    b.room(Vec3(-2048, -2048, 0), Vec3(2048, 2048, 512));
    m.door = b.model_box(Vec3(0, 1000, 0), Vec3(128, 1016, 128));
    m.lift = b.model_box(Vec3(-600, 0, -176), Vec3(-472, 128, 16));  // a tall slab, top at z = 16
    m.plat = b.model_box(Vec3(-1000, 0, 8), Vec3(-872, 128, 192));   // drawn raised, starts lowered
    using K = MapBuilder;
    b.entity(K::kv("classname", "info_player_start") + K::kv("origin", "1500 1500 40"));
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(m.door)) + K::kv("angle", "0") +
             K::kv("speed", "200") + K::kv("lip", "8") + K::kv("wait", "0.5") + K::kv("targetname", "door"));
    // Up-moving toggle door (spawnflag 32): fired open, fired closed.
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(m.lift)) + K::kv("angle", "-1") +
             K::kv("speed", "100") + K::kv("lip", "8") + K::kv("spawnflags", "32") + K::kv("targetname", "lift"));
    // Low-trigger plat (spawnflag 1): a rider does not reverse it while it lowers.
    b.entity(K::kv("classname", "func_plat") + K::kv("model", K::model(m.plat)) + K::kv("height", "184") +
             K::kv("speed", "150") + K::kv("wait", "1") + K::kv("spawnflags", "1"));
    m.bytes = b.build("mover_stress", 0x4D4F56);
    return m;
}

bool in_solid(GameWorld& w, u32 slot) {
    const PlayerComponent* p = w.player(slot);
    const grim::TraceResult t = w.collision().trace(p->pm.origin, p->pm.origin, pmove_hull_mins(p->pm),
                                                    pmove_hull_maxs(p->pm), grim::gbsp::kMaskPlayerSolid);
    return t.start_solid || t.all_solid;
}

}  // namespace

TEST_CASE("mover stress: a door cycled 500 times repeats a bit-identical trajectory") {
    const MoverMap m = build_mover_map();
    auto w = gtest::make_world(m.bytes);
    const EntityHandle door = w->entity_for_model(static_cast<i32>(m.door));
    const MoverComponent* mv = w->movers().get(door.index());
    REQUIRE(mv);
    const Vec3 closed = w->collision().model_offset(m.door);
    std::vector<Vec3> first;  // offsets of cycle 0, per tick since the open command
    std::vector<MoverState> first_states;
    u32 cycles = 0, mismatches = 0, closed_mismatch = 0, open_mismatch = 0;
    while (cycles < 500) {
        REQUIRE(mv->state == MoverState::Closed);
        w->mover_open(door, kNullEntity);
        std::vector<Vec3> offs;
        std::vector<MoverState> states;
        bool was_open = false;
        for (u32 k = 0; k < 1000; ++k) {
            w->run_tick();
            offs.push_back(w->collision().model_offset(m.door));
            states.push_back(mv->state);
            if (mv->state == MoverState::Open && !was_open) {
                was_open = true;
                open_mismatch += bit_equal(offs.back(), mv->pos2) ? 0u : 1u;
            }
            if (was_open && mv->state == MoverState::Closed) break;
        }
        REQUIRE(was_open);
        REQUIRE(mv->state == MoverState::Closed);
        closed_mismatch += bit_equal(w->collision().model_offset(m.door), closed) ? 0u : 1u;
        closed_mismatch += bit_equal(w->entity(door)->origin, closed) ? 0u : 1u;
        if (cycles == 0) {
            first = offs;
            first_states = states;
        } else {
            if (offs.size() != first.size()) {
                ++mismatches;
            } else {
                for (usize i = 0; i < offs.size(); ++i) {
                    mismatches += (bit_equal(offs[i], first[i]) && states[i] == first_states[i]) ? 0u : 1u;
                }
            }
        }
        ++cycles;
        w->run_tick();  // one closed tick between cycles
    }
    MESSAGE("door: 500 cycles of " << first.size() << " ticks");
    CHECK(mismatches == 0);
    CHECK(closed_mismatch == 0);
    CHECK(open_mismatch == 0);
    CHECK(w->collision().model_offset(m.door).x == 0.0f);
}

TEST_CASE("mover stress: a rider on a lift fired 600 times does not drift or sink (regression)") {
    // Before mover_push.h the rider sank ~6e-5 u per cycle (float rounding of
    // origin += delta); after ~512 cycles its hull reached the lift, which
    // then could not close any more (blocked) and crushed it.
    const MoverMap m = build_mover_map();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("rider", kTeamNone, true) == 0);
    w->run_tick();
    gtest::place(*w, 0, Vec3(-536.0f, 64.0f, 16.0f + 60.0f));
    const EntityHandle lift = w->entity_for_model(static_cast<i32>(m.lift));
    const MoverComponent* mv = w->movers().get(lift.index());
    REQUIRE(mv);
    CHECK(mv->pos2.z == doctest::Approx(184.0f));
    const UserCmd idle = gtest::cmd(0.0f);
    gtest::run(*w, 0, idle, 8);  // settle on the lift
    REQUIRE(pmove_on_ground(w->player(0)->pm));
    const Vec3 rel_start = w->player(0)->pm.origin - w->collision().model_offset(m.lift);
    Vec3 rel_ref[2];  // per phase, after the first cycle
    u32 drift = 0, airborne = 0, solid = 0, cycles = 0;
    f32 max_dev = 0.0f, min_gap = 1.0f;
    for (; cycles < 600; ++cycles) {
        for (int phase = 0; phase < 2; ++phase) {  // open (up), then closed (down)
            REQUIRE(w->console_fire("lift") == 1);
            const MoverState want = phase == 0 ? MoverState::Open : MoverState::Closed;
            u32 guard = 0;
            do {
                gtest::run(*w, 0, idle, 1);
                airborne += pmove_on_ground(w->player(0)->pm) ? 0u : 1u;
                solid += in_solid(*w, 0) ? 1u : 0u;
            } while (mv->state != want && ++guard < 1000);
            CAPTURE(cycles);
            REQUIRE(mv->state == want);
            gtest::run(*w, 0, idle, 2);
            const Vec3 rel = w->player(0)->pm.origin - w->collision().model_offset(m.lift);
            const f32 dev = grim::length(rel - rel_start);
            max_dev = dev > max_dev ? dev : max_dev;
            const f32 gap = pmove_feet_z(w->player(0)->pm) - (16.0f + w->collision().model_offset(m.lift).z);
            min_gap = gap < min_gap ? gap : min_gap;
            if (cycles == 0) {
                rel_ref[phase] = rel;  // one-time rounding while the rider's low bits clear
            } else {
                drift += bit_equal(rel, rel_ref[phase]) ? 0u : 1u;  // then exact, every cycle
            }
        }
    }
    MESSAGE("lift: " << cycles << " cycles, max rider deviation " << max_dev << " u, min gap " << min_gap << " u");
    CHECK(drift == 0);
    CHECK(max_dev <= kOneGridStep);
    CHECK(min_gap >= grim::kDistEpsilon - kOneGridStep);
    CHECK(airborne == 0);
    CHECK(solid == 0);
    CHECK(w->player(0)->health == 100.0f);
    CHECK(w->player(0)->alive);
}

TEST_CASE("mover stress: a rider on a low-trigger plat for 300 rides does not drift or sink") {
    const MoverMap m = build_mover_map();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("rider", kTeamNone, true) == 0);
    w->run_tick();
    const EntityHandle plat = w->entity_for_model(static_cast<i32>(m.plat));
    const MoverComponent* mv = w->movers().get(plat.index());
    REQUIRE(mv);
    REQUIRE(mv->low_trigger);
    gtest::place(*w, 0, Vec3(-936.0f, 64.0f, 8.0f + 60.0f));  // on the lowered plat (top at z = 8)
    const UserCmd idle = gtest::cmd(90.0f);
    const Vec3 rel_start = w->player(0)->pm.origin - w->collision().model_offset(m.plat);
    Vec3 rel_top, rel_bottom;
    u32 drift = 0, airborne = 0, solid = 0, rides = 0;
    bool have_top = false, have_bottom = false;
    f32 max_dev = 0.0f;
    u32 guard = 0;
    while (rides < 300 && ++guard < 200000) {
        gtest::run(*w, 0, idle, 1);
        airborne += pmove_on_ground(w->player(0)->pm) ? 0u : 1u;
        solid += in_solid(*w, 0) ? 1u : 0u;
        const Vec3 rel = w->player(0)->pm.origin - w->collision().model_offset(m.plat);
        const f32 dev = grim::length(rel - rel_start);
        max_dev = dev > max_dev ? dev : max_dev;
        if (mv->state == MoverState::Open) {
            // At the top: compare, then send it down (the rider would hold it up forever).
            if (rides == 1) {
                rel_top = rel;  // after the first ride (one-time rounding)
                have_top = true;
            } else if (have_top) {
                drift += bit_equal(rel, rel_top) ? 0u : 1u;
            }
            w->mover_close(plat, kNullEntity);
            ++rides;
        } else if (mv->state == MoverState::Opening && rides >= 2 &&
                   bit_equal(w->collision().model_offset(m.plat), mv->pos1)) {
            // Back at the bottom: the rider's touch already restarted it this tick.
            if (!have_bottom) {
                rel_bottom = rel;
                have_bottom = true;
            }
            drift += bit_equal(rel, rel_bottom) ? 0u : 1u;  // the next touch starts the next ride
        }
    }
    MESSAGE("plat: " << rides << " rides in " << guard << " ticks, max rider deviation " << max_dev << " u");
    CHECK(rides == 300);
    CHECK(have_top);
    CHECK(have_bottom);
    CHECK(drift == 0);
    CHECK(max_dev <= kOneGridStep);
    CHECK(airborne == 0);
    CHECK(solid == 0);
    CHECK(w->player(0)->health == 100.0f);
}

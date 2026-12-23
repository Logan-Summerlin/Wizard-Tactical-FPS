// The parts of pmove tested on their own: velocity changes, the slide move, the player boxes merged into world traces,
// and random runs (never inside solid, bit-identical when re-predicted, no heap allocation).
#include <doctest.h>

#include <cmath>
#include <utility>
#include <vector>

#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;

namespace {

// A PmoveWorld that answers trace() from a script (the fraction and the plane normal of each hit), then misses.
class ScriptedWorld final : public game::PmoveWorld {
public:
    struct Hit {
        f32 fraction;
        Vec3 normal;
    };
    explicit ScriptedWorld(std::vector<Hit> script) : script_(std::move(script)) {}
    TraceResult trace(Vec3 start, Vec3 end, Vec3 /*mins*/, Vec3 /*maxs*/, u32 /*mask*/) const override {
        TraceResult r;
        const usize k = calls_++;
        if (k < script_.size()) {
            r.fraction = script_[k].fraction;
            r.normal = script_[k].normal;
            r.model = 0;
            r.brush = 0;
            r.contents = gbsp::kContentsSolid;
        }
        r.end_pos = start + (end - start) * r.fraction;
        return r;
    }
    u32 point_contents(Vec3 /*p*/) const override { return 0; }
    u32 box_contents(Vec3 /*abs_mins*/, Vec3 /*abs_maxs*/) const override { return 0; }

private:
    std::vector<Hit> script_;
    mutable usize calls_ = 0;
};

// One slide move of a standing hull (dt 0.1 s, standable normal 0.7).
game::PmoveSlideResult slide(const game::PmoveWorld& w, Vec3& velocity) {
    Vec3 origin(0, 0, 100);
    return game::pmove_slide_move(w, origin, velocity, game::kHullStandMins, game::kHullStandMaxs, 0.1f,
                                  gbsp::kMaskPlayerSolid, 0.7f);
}

Vec3 clip(Vec3 v, Vec3 n) { return game::pmove_clip_velocity(v, n, game::kPmoveOverclip); }

i64 total_allocs() {
    i64 n = 0;
    for (usize t = 0; t < kMemTagCount; ++t) n += mem_stats(static_cast<MemTag>(t)).total_allocs;
    return n;
}

// A closed room with 24 random boxes, ramps, stairs and low ceilings.
void add_random_room(CollisionBuilder& b, Rng& rng) {
    b.add_box(Vec3(-1088, -1088, -64), Vec3(1088, 1088, 0));
    b.add_box(Vec3(-1088, -1088, 512), Vec3(1088, 1088, 576));
    b.add_box(Vec3(-1088, -1088, 0), Vec3(-1024, 1088, 512));
    b.add_box(Vec3(1024, -1088, 0), Vec3(1088, 1088, 512));
    b.add_box(Vec3(-1024, -1088, 0), Vec3(1024, -1024, 512));
    b.add_box(Vec3(-1024, 1024, 0), Vec3(1024, 1088, 512));
    for (u32 k = 0; k < 24; ++k) {
        const Vec3 at(rng.range_f32(-900.0f, 900.0f), rng.range_f32(-900.0f, 900.0f), 0.0f);
        const RampDir dir = static_cast<RampDir>(rng.next_below(4));
        const f32 w = rng.range_f32(8.0f, 160.0f), h = rng.range_f32(16.0f, 96.0f), z = rng.range_f32(40.0f, 200.0f);
        switch (k % 5) {
            case 0: b.add_box(at, at + Vec3(w, w, h)); break;
            case 1: b.add_yawed_box(at + Vec3(0, 0, h), Vec3(w, 16, h), rng.range_f32(0.0f, 180.0f)); break;
            case 2: b.add_ramp(at, Vec2(w + 64.0f, w + 64.0f), dir, rng.range_f32(10.0f, 70.0f)); break;
            case 3: b.add_stairs(at, dir, 1 + rng.next_below(8), 32.0f, h * 0.25f, w + 48.0f); break;
            default: b.add_box(at + Vec3(0, 0, z), at + Vec3(w, w, z + 16.0f)); break;
        }
    }
}

}  // namespace

TEST_CASE("pmove parts: accelerate, air accelerate, friction and clip work on all three axes") {
    constexpr f32 kDt = 1.0f / 64.0f;
    Vec3 v;
    game::pmove_accelerate(v, Vec3(0, 0, -1), 100.0f, 10.0f, 0.0f, kDt);
    CHECK(v == Vec3(0, 0, -10.0f * 100.0f * kDt));
    v = Vec3();
    const Vec3 wish = normalize(Vec3(1, 0, 1));
    game::pmove_air_accelerate(v, wish, 30.0f, 10.0f, 30.0f, 0.1f);  // step = min(10 * 30 * 0.1, 30) = 30
    CHECK(v.x == doctest::Approx(wish.x * 30.0f));
    CHECK(v.z == doctest::Approx(wish.z * 30.0f));
    v = Vec3(0.0f, 300.0f, 400.0f);
    game::pmove_friction(v, 5.0f, 80.0f, 1.0f, kDt);
    CHECK(v.y == doctest::Approx(300.0f * (1.0f - 5.0f * kDt)));
    CHECK(v.z == doctest::Approx(400.0f * (1.0f - 5.0f * kDt)));
    v = Vec3(0.05f, 0.0f, 0.0f);
    game::pmove_friction(v, 5.0f, 80.0f, 1.0f, kDt);
    CHECK(v == Vec3());  // tiny speeds stop
    CHECK(game::pmove_clip_velocity(Vec3(5e-5f, -5.0f, 3e-4f), Vec3(0, 1, 0), 1.0f) == Vec3(0, 0, 3e-4f));
}

TEST_CASE("pmove parts: the slide move classifies planes at the standable normal as floor, wall and ceiling") {
    const f32 side = std::sqrt(1.0f - 0.7f * 0.7f);
    struct Case {
        Vec3 normal, velocity;
        bool floor, wall, ceiling;
    };
    for (const Case& c : {Case{Vec3(0, 0, 1), Vec3(0, 0, -100), true, false, false},
                          Case{Vec3(0, side, 0.7f), Vec3(0, -100, -100), true, false, false},
                          Case{Vec3(-1, 0, 0), Vec3(100, 0, 0), false, true, false},
                          Case{Vec3(0, -side, -0.7f), Vec3(0, 100, 100), false, true, false},
                          Case{Vec3(0, 0, -1), Vec3(0, 0, 100), false, false, true}}) {
        CAPTURE(c.normal.z);
        Vec3 v = c.velocity;
        const game::PmoveSlideResult r = slide(ScriptedWorld({{0.5f, c.normal}}), v);
        CHECK(r.floor == c.floor);
        CHECK(r.wall == c.wall);
        CHECK(r.ceiling == c.ceiling);
    }
    const auto solid = make_world([](CollisionBuilder& b) { b.add_box(Vec3(-512, -512, -512), Vec3(512, 512, 512)); });
    Vec3 v(100, 0, 0);
    CHECK(slide(solid->pworld, v).all_solid);
    CHECK(v == Vec3());
}

TEST_CASE("pmove parts: the slide move against several planes") {
    using Hits = std::vector<ScriptedWorld::Hit>;
    const Vec3 v0(100, 50, 0), x(-1, 0, 0), up(0, 0, 1), a(-0.8f, -0.6f, 0.0f);
    Vec3 v = v0;
    CHECK(slide(ScriptedWorld(Hits(10, {0.5f, up})), v).hits == static_cast<u32>(game::kPmoveMaxBumps));
    // The same plane twice without progress: pushed off it.
    v = v0;
    slide(ScriptedWorld({{0.0f, x}, {0.0f, x}}), v);
    CHECK(v == clip(v0, x) + x);
    // One plane's clip satisfies both.
    v = Vec3(100, 100, 0);
    slide(ScriptedWorld({{0.0f, x}, {0.0f, a}}), v);
    CHECK(v == clip(Vec3(100, 100, 0), a));
    // Progress in between forgets the first plane.
    const Vec3 n1(-0.6f, 0.8f, 0.0f), n2(-0.6f, -0.8f, 0.0f);
    v = Vec3(100, 0, 0);
    slide(ScriptedWorld({{0.0f, n1}, {0.5f, n2}}), v);
    CHECK(v == clip(clip(Vec3(100, 0, 0), n1), n2));
    // Two planes that each push into the other: along their crease; a third across the crease stops the move.
    const Vec3 down(100, 50, -100), wedge(-0.8f, 0.0f, -0.6f), floor(0.0f, 0.0f, 1.0f);
    v = down;
    slide(ScriptedWorld({{0.0f, floor}, {0.0f, wedge}}), v);
    CHECK(v.x == doctest::Approx(0.0f));
    CHECK(v.z == doctest::Approx(0.0f));
    CHECK(v.y == doctest::Approx(50.0f));
    v = down;
    slide(ScriptedWorld({{0.0f, floor}, {0.0f, wedge}, {0.0f, Vec3(0, -1, 0)}}), v);
    CHECK(v == Vec3());
    // A crease exactly across the entry velocity stops it too: here a vertical one, after a sloped ceiling.
    v = v0;
    slide(ScriptedWorld({{0.5f, Vec3(-0.6f, 0.0f, -0.8f)}, {0.5f, Vec3(0, -1, 0)}, {0.0f, x}}), v);
    CHECK(v == Vec3());
}

TEST_CASE("pmove parts: CollisionPmoveWorld merges player boxes into the traces") {
    const Vec3 z;
    const game::CollisionPmoveWorld none(nullptr);
    CHECK_FALSE(none.trace(Vec3(), Vec3(100, 0, 0), z, z, ~0u).hit());
    CHECK(none.point_contents(Vec3()) == 0u);
    CHECK(none.box_contents(Vec3(-1, -1, -1), Vec3(1, 1, 1)) == 0u);

    const auto w = make_world([](CollisionBuilder& b) { b.add_box(Vec3(200, -64, -64), Vec3(264, 64, 64)); });
    game::CollisionPmoveWorld pw(&w->collision);
    const game::PmoveBox boxes[] = {
        {Vec3(100, -8, -8), Vec3(116, 8, 8)},
        {Vec3(50, -8, -8), Vec3(66, 8, 8)},
        {Vec3(200, 20, -8), Vec3(216, 36, 8)},    // as far as the wall
        {Vec3(-10, -10, -10), Vec3(10, 10, 10)},  // contains the origin
        {Vec3(50, -8, -8), Vec3(66, 8, 8), gbsp::kContentsWater},
    };
    auto trace = [&](usize first, usize count, Vec3 from, Vec3 to) {
        pw.set_boxes(Span<const game::PmoveBox>(boxes + first, count));
        return pw.trace(from, to, z, z, gbsp::kMaskPlayerSolid);
    };
    TraceResult tr = trace(0, 3, Vec3(), Vec3(300, 0, 0));  // the nearest box: model -2 - index
    CHECK(tr.model == -3);
    CHECK(tr.brush == -1);
    CHECK(tr.contents == gbsp::kContentsSolid);
    CHECK(tr.end_pos.x == doctest::Approx(50.0f - kDistEpsilon));
    CHECK(trace(2, 1, Vec3(0, 28, 0), Vec3(300, 28, 0)).model == 0);  // the world wins a tie
    CHECK(trace(4, 1, Vec3(), Vec3(300, 0, 0)).model == 0);           // not in the mask
    tr = trace(3, 1, Vec3(), Vec3(300, 0, 0));                        // starting inside a box and leaving it
    CHECK(tr.start_solid);
    CHECK_FALSE(tr.all_solid);
    CHECK(tr.model == 0);
    tr = trace(3, 1, Vec3(), Vec3(5, 0, 0));
    CHECK(tr.all_solid);
    CHECK(tr.model == -2);

    const u8 surfaces[] = {5, 7};
    pw.set_brush_surfaces(Span<const u8>(surfaces, 2));
    for (const auto& [brush, surface] : {std::pair{-1, 0}, {0, 5}, {1, 7}, {2, 0}}) {
        tr.brush = brush;
        CHECK(pw.surface_at(tr) == surface);
    }
}

TEST_CASE("pmove: random runs in random rooms stay out of solid, re-predict bit-identically and never allocate") {
    for (u64 room = 0; room < 8; ++room) {
        CAPTURE(room);
        Rng rng(777 + room, 3);
        const auto w = make_world([&](CollisionBuilder& b) { add_random_room(b, rng); });
        const auto inside = [&](const game::PmoveState& s) {
            return w->collision
                .trace(s.origin, s.origin, game::pmove_hull_mins(s), game::pmove_hull_maxs(s), gbsp::kMaskPlayerSolid)
                .start_solid;
        };
        game::MoveVars vars;
        vars.maxspeed = 2000.0f;
        Runner r = runner(*w, 250.0f, vars);
        do {
            r.s = game::pmove_spawn_state(Vec3(rng.range_f32(-900, 900), rng.range_f32(-900, 900), 300.0f));
        } while (inside(r.s));
        std::vector<game::UserCmd> cmds;
        std::vector<game::PmoveState> before, after;
        game::UserCmd held;
        f32 yaw = 0.0f;
        for (int n = 0; n < 2500; ++n) {
            if (n % 12 == 0) {
                const u16 buttons = static_cast<u16>(rng.next_u32() & (game::kButtonJump | game::kButtonDuck));
                held = cmd(0.0f, 0.0f, rng.range_i32(-127, 127), rng.range_i32(-127, 127), buttons);
            }
            // Knockback now and then: fast arbitrary velocities find tunnelling.
            if (rng.next_below(200) == 0) {
                r.s.velocity = Vec3(rng.range_f32(-1500, 1500), rng.range_f32(-1500, 1500), rng.range_f32(-600, 1200));
            }
            yaw += rng.range_f32(-20.0f, 20.0f);
            cmds.push_back(cmd(yaw, rng.range_f32(-60.0f, 60.0f), held.forward, held.side, held.buttons));
            before.push_back(r.s);
            const i64 allocs = total_allocs();
            r.step(cmds.back());
            after.push_back(r.s);
            REQUIRE(total_allocs() == allocs);
            REQUIRE_FALSE(r.ev.has(game::kPmEvStuck));
            REQUIRE_FALSE(inside(r.s));
            REQUIRE(std::fabs(r.s.origin.x) < 1024.0f);
            REQUIRE(std::fabs(r.s.origin.y) < 1024.0f);
            REQUIRE(r.s.origin.z > 0.0f);
            REQUIRE(r.s.origin.z < 512.0f);
        }
        // Prediction: a restored state and the same command give the same next state.
        Runner p = runner(*w, 250.0f, vars);
        for (usize i = 0; i < cmds.size(); ++i) {
            p.s = before[i];
            p.step(cmds[i]);
            REQUIRE(game::pmove_state_equal(p.s, after[i]));
        }
    }
}

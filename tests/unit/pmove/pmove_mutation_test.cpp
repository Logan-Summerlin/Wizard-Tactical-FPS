// Tests added from mutation testing of game/shared/pmove.cpp and
// game/shared/pmove_move.cpp (tools/ci/mutate.py; QA-1 report d2-perf).
// Every case pins documented behaviour (game/shared/pmove.h,
// docs/design/pmove.md) that no earlier test observed; the comment above each
// case names the surviving mutants it kills.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;

namespace {

// Solid everywhere inside [lo, hi] except the given free boxes: the space is
// cut into a grid at every box boundary and each cell outside all free boxes
// becomes a solid brush (adjacent cells only touch, so free boxes are exact).
void add_solid_except(CollisionBuilder& b, Vec3 lo, Vec3 hi, const std::vector<Bounds>& free_boxes) {
    std::vector<f32> xs{lo.x, hi.x}, ys{lo.y, hi.y}, zs{lo.z, hi.z};
    for (const Bounds& f : free_boxes) {
        xs.push_back(f.mins.x);
        xs.push_back(f.maxs.x);
        ys.push_back(f.mins.y);
        ys.push_back(f.maxs.y);
        zs.push_back(f.mins.z);
        zs.push_back(f.maxs.z);
    }
    for (std::vector<f32>* v : {&xs, &ys, &zs}) {
        std::sort(v->begin(), v->end());
        v->erase(std::unique(v->begin(), v->end()), v->end());
    }
    for (usize i = 0; i + 1 < xs.size(); ++i) {
        for (usize j = 0; j + 1 < ys.size(); ++j) {
            for (usize k = 0; k + 1 < zs.size(); ++k) {
                const Vec3 cmin(xs[i], ys[j], zs[k]);
                const Vec3 cmax(xs[i + 1], ys[j + 1], zs[k + 1]);
                const Vec3 c = (cmin + cmax) * 0.5f;
                bool is_free = false;
                for (const Bounds& f : free_boxes) is_free = is_free || f.contains(c);
                if (!is_free) b.add_box(cmin, cmax);
            }
        }
    }
}

// The standing hull of a player whose origin is `o`.
Bounds hull_at(Vec3 o) { return Bounds(o + game::kHullStandMins, o + game::kHullStandMaxs); }

struct Sim {
    const TestWorld& w;
    game::MoveVars vars;
    game::PmoveState s;
    game::PmoveEvents ev;
    f32 item_speed = 250.0f;
    explicit Sim(const TestWorld& world, Vec3 origin = Vec3()) : w(world), s(game::pmove_spawn_state(origin)) {}
    void step(const game::UserCmd& c) {
        const game::PmoveInput in{&c, item_speed, 1.0f};
        game::pmove_run(s, in, vars, w.pworld, &ev);
    }
};

// The 26 nudge directions of docs/design/pmove.md ("up first, then +-X,
// +-Y, down, the horizontal diagonals, the upper and lower 3D diagonals"):
// every non-zero vector of {-1, 0, 1}^3.
std::vector<Vec3> nudge_directions() {
    std::vector<Vec3> out;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                if (x != 0 || y != 0 || z != 0) {
                    out.push_back(Vec3(static_cast<f32>(x), static_cast<f32>(y), static_cast<f32>(z)));
                }
            }
        }
    }
    return out;
}

constexpr f32 kNudgeDistances[] = {0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 24.0f, 32.0f};

// One tick of a player stuck at the origin inside solid with the given free
// pockets (each a hull-sized hole at an offset). Returns the events.
game::PmoveEvents unstick_once(const std::vector<Vec3>& pocket_offsets) {
    std::vector<Bounds> holes;
    for (const Vec3& off : pocket_offsets) holes.push_back(hull_at(off));
    auto w = make_world(
        [&](CollisionBuilder& b) { add_solid_except(b, Vec3(-128, -128, -128), Vec3(128, 128, 128), holes); });
    Sim sim(*w);
    sim.step(movelab::cmd(0.0f));
    return sim.ev;
}

// A PmoveWorld that answers trace() from a script (one entry per call: the
// fraction and the plane normal of the hit), then misses. It exercises the
// documented slide-move algorithm (game/shared/pmove.h, docs/design/pmove.md
// "Slide move") plane by plane, independent of collision geometry.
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
    usize calls() const { return calls_; }

private:
    std::vector<Hit> script_;
    mutable usize calls_ = 0;
};

// One slide move of a standing hull through a scripted world (dt 0.1 s).
game::PmoveSlideResult scripted_slide(const ScriptedWorld& w, Vec3& velocity) {
    Vec3 origin(0, 0, 100);
    return game::pmove_slide_move(w, origin, velocity, game::kHullStandMins, game::kHullStandMaxs, 0.1f,
                                  gbsp::kMaskPlayerSolid, 0.7f);
}

Vec3 clip(Vec3 v, Vec3 n) { return game::pmove_clip_velocity(v, n, game::kPmoveOverclip); }

}  // namespace

// Kills: every entry of the nudge direction table (kNudgeDirs) and the
// nudge distance table (kNudgeDistances), the offset computation in
// unstick() (d[0] * dist ...), and the "smallest distance first, up first"
// order.
TEST_CASE("pmove mutation: un-sticking tries all 26 directions at every documented distance") {
    for (const Vec3& d : nudge_directions()) {
        CAPTURE(d.x);
        CAPTURE(d.y);
        CAPTURE(d.z);
        const game::PmoveEvents ev = unstick_once({d * 0.125f});
        REQUIRE(ev.has(game::kPmEvUnstuck));
        CHECK(ev.unstuck_offset == d * 0.125f);
    }
    for (const f32 dist : kNudgeDistances) {
        CAPTURE(dist);
        const game::PmoveEvents ev = unstick_once({Vec3(0, 0, dist)});
        REQUIRE(ev.has(game::kPmEvUnstuck));
        CHECK(ev.unstuck_offset == Vec3(0, 0, dist));
        const game::PmoveEvents ev2 = unstick_once({Vec3(0, -dist, 0)});
        REQUIRE(ev2.has(game::kPmEvUnstuck));
        CHECK(ev2.unstuck_offset == Vec3(0, -dist, 0));
        // Up first at every distance (a negated distance would try the same
        // 26 offsets, but down and the negative axes first).
        CHECK(unstick_once({Vec3(-dist, 0, 0), Vec3(0, 0, dist)}).unstuck_offset == Vec3(0, 0, dist));
    }
    // Up wins over the other directions at the same distance ...
    CHECK(unstick_once({Vec3(0.125f, 0, 0), Vec3(0, 0, 0.125f)}).unstuck_offset == Vec3(0, 0, 0.125f));
    // ... but a smaller distance wins over up.
    CHECK(unstick_once({Vec3(0.25f, 0, 0), Vec3(0, 0, 0.5f)}).unstuck_offset == Vec3(0.25f, 0, 0));
    // Beyond the largest distance nothing frees the player.
    const game::PmoveEvents far = unstick_once({Vec3(0, 0, 40.0f)});
    CHECK(far.has(game::kPmEvStuck));
    CHECK_FALSE(far.has(game::kPmEvUnstuck));
}

// Kills: unstick() not zeroing the velocity of a player that stays stuck
// ("s.velocity = Vec3();" deleted), and the non-finite-origin path not
// setting kPmStuck ("set_flag(s, kPmStuck, true);" deleted).
TEST_CASE("pmove mutation: a stuck player stops; a corrupt origin is stuck") {
    auto w = make_world([](CollisionBuilder& b) { b.add_box(Vec3(-512, -512, -512), Vec3(512, 512, 512)); });
    Sim sim(*w);
    sim.s.velocity = Vec3(100, -50, 20);
    sim.step(movelab::cmd(0.0f, 0.0f, 127));
    CHECK(sim.ev.has(game::kPmEvStuck));
    CHECK(sim.s.velocity == Vec3());

    Sim bad(flat_world(), Vec3(std::nanf(""), 0, 40));
    bad.s.velocity = Vec3(10, 0, 0);
    bad.step(movelab::cmd(0.0f, 0.0f, 127));
    CHECK(bad.ev.has(game::kPmEvStuck));
    CHECK((bad.s.flags & game::kPmStuck) != 0u);
    CHECK(bad.s.velocity == Vec3());
    bad.step(movelab::cmd(0.0f, 0.0f, 127));
    CHECK_FALSE(bad.ev.has(game::kPmEvStuck));  // reported once
    CHECK((bad.s.flags & game::kPmStuck) != 0u);
}

// Kills: the end-of-tick clamp_velocity call deleted, and the guard for an
// unsanitised sv_maxvelocity ("if (!(limit > 0.0f)) limit = 3500.0f;":
// negation removed, comparison flipped, fallback changed).
TEST_CASE("pmove mutation: sv_maxvelocity clamps every axis at the end of the tick") {
    Sim sim(flat_world(), Vec3(0, 0, 3000));
    sim.vars.maxvelocity = 1000.0f;
    sim.s.velocity = Vec3(2000, -2000, -1000);
    sim.step(movelab::cmd(0.0f));
    CHECK(sim.s.velocity.x == 1000.0f);
    CHECK(sim.s.velocity.y == -1000.0f);
    CHECK(sim.s.velocity.z == -1000.0f);  // gravity added 12.5 this tick; clamped again at the end

    // An unsanitised limit (NaN, negative, zero) falls back to the default 3500.
    for (const f32 bad_limit : {std::nanf(""), -5.0f, 0.0f}) {
        CAPTURE(bad_limit);
        Sim s2(flat_world(), Vec3(0, 0, 3000));
        s2.vars.maxvelocity = bad_limit;
        s2.s.velocity = Vec3(3000, -4000, 0);
        s2.step(movelab::cmd(0.0f));
        CHECK(s2.s.velocity.x == 3000.0f);
        CHECK(s2.s.velocity.y == -3500.0f);
        CHECK(std::isfinite(s2.s.velocity.z));
    }
}

// Kills: clear_ground() keeping the ground normal or setting a non-zero
// ground_contents, categorize() not updating ground_brush, air_ticks not
// reset on the ground, and pmove_drop_to_floor() not zeroing the vertical
// speed or not storing the ground contents.
TEST_CASE("pmove mutation: ground state follows the floor brush and is cleared in the air") {
    CollisionBuilder probe;
    const i32 brush_a = probe.add_box(Vec3(-1024, -512, -64), Vec3(0, 512, 0));
    const i32 brush_b = probe.add_box(Vec3(0, -512, -64), Vec3(512, 512, 0));
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -512, -64), Vec3(0, 512, 0));         // A
        b.add_box(Vec3(0, -512, -64), Vec3(512, 512, 0));           // B, ends in a ledge at x = 512
        b.add_box(Vec3(-1024, -512, -600), Vec3(2048, 512, -512));  // floor below the ledge
    });
    Sim sim(*w, Vec3(-300, 0, 40));
    sim.s.velocity = Vec3(0, 0, -300);
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
    CHECK(sim.s.velocity.z == 0.0f);
    CHECK(sim.s.ground_brush == brush_a);
    CHECK(sim.s.ground_contents == gbsp::kContentsSolid);
    CHECK(sim.s.ground_model == 0);
    CHECK(sim.s.air_ticks == 0u);

    bool saw_b = false, saw_air = false, landed = false;
    for (int i = 0; i < 400 && !landed; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, 127));
        if (game::pmove_on_ground(sim.s)) {
            CHECK(sim.s.air_ticks == 0u);
            CHECK(sim.s.ground_contents == gbsp::kContentsSolid);
            if (sim.s.origin.x > 32.0f && sim.s.origin.x < 480.0f) {
                CHECK(sim.s.ground_brush == brush_b);
                saw_b = true;
            }
            if (saw_air) {
                landed = true;
                // A landing starts a fresh stride ("s.step_distance = 0" in
                // land(); the footstep accumulator is predicted state).
                CHECK(sim.s.step_distance == 0.0f);
            }
        } else {
            saw_air = true;
            CHECK(sim.s.ground_normal == Vec3());
            CHECK(sim.s.ground_model == -1);
            CHECK(sim.s.ground_brush == -1);
            CHECK(sim.s.ground_contents == 0u);
            CHECK(sim.s.air_ticks > 0u);
        }
    }
    CHECK(saw_b);
    CHECK(saw_air);
    CHECK(landed);
}

// Kills: "damage > 0" -> ">= 0" (a soft landing reported as fall damage)
// and the deep-water rule "water_level < 2" -> "< 1" (feet-deep water does
// not break a fall).
TEST_CASE("pmove mutation: fall damage only above sv_fall_safe; only deep water breaks the fall") {
    // A small jump on flat ground lands without a damage event.
    Sim hop(flat_world(), Vec3(0, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(hop.s, hop.vars, flat_world().pworld));
    hop.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    bool landed = false;
    for (int i = 0; i < 100 && !landed; ++i) {
        hop.step(movelab::cmd(0.0f));
        if (hop.ev.has(game::kPmEvLanded)) {
            landed = true;
            CHECK_FALSE(hop.ev.has(game::kPmEvFallDamage));
            CHECK(hop.ev.fall_damage == 0.0f);
        }
    }
    CHECK(landed);

    // A 700-unit fall into water 20 deep (feet only) hurts; into water 100
    // deep it does not.
    for (const f32 depth : {20.0f, 100.0f}) {
        CAPTURE(depth);
        auto w = make_world([depth](CollisionBuilder& b) {
            b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
            b.add_box(Vec3(-512, -512, 0), Vec3(512, 512, depth), gbsp::kContentsWater);
        });
        Sim fall(*w, Vec3(0, 0, 736));
        game::PmoveEvents land_ev;
        for (int i = 0; i < 200; ++i) {
            fall.step(movelab::cmd(0.0f));
            if (fall.ev.has(game::kPmEvLanded)) {
                land_ev = fall.ev;
                break;
            }
        }
        REQUIRE(land_ev.has(game::kPmEvLanded));
        // Feet-deep water does not slow the fall (no swimming below water level 2).
        if (depth < 50.0f) CHECK(land_ev.land_speed > fall.vars.fall_safe);
        CHECK(land_ev.has(game::kPmEvFallDamage) == (depth < 50.0f));
    }
}

// Kills: "air_ticks >= landing_min_air_ticks" -> ">" (D-12 boundary) and
// pmove_landing_factor's "||" -> "&&" (the penalty applies while disabled).
TEST_CASE("pmove mutation: the landing penalty starts at exactly sv_landing_min_air_ticks of air time") {
    const game::MoveVars vars{};
    for (const u32 air : {vars.landing_min_air_ticks - 1, vars.landing_min_air_ticks}) {
        CAPTURE(air);
        Sim sim(flat_world(), Vec3(0, 0, 36.0f + kDistEpsilon + 0.5f));  // 0.5 above the floor, falling
        sim.s.air_ticks = air;
        sim.step(movelab::cmd(0.0f));
        REQUIRE(sim.ev.has(game::kPmEvLanded));
        CHECK((sim.s.landing_timer > 0.0f) == (air >= vars.landing_min_air_ticks));
    }
    game::PmoveState s;
    s.landing_timer = 0.25f;
    game::MoveVars off{};
    off.landing_penalty = 0;
    CHECK(game::pmove_landing_factor(s, off) == 1.0f);
    CHECK(game::pmove_landing_factor(s, vars) < 1.0f);
    off = vars;
    off.landing_time = 0.0f;
    CHECK(game::pmove_landing_factor(s, off) == 1.0f);
}

// Kills: the air crouch setting duck_amount to something other than 1
// ("s.duck_amount = 1.0f" -> 0.5 / -1) and the airborne branch keeping it
// at 1 ("... : 1.0f" -> 2.0f). duck_amount is 0 standing .. 1 crouched.
TEST_CASE("pmove mutation: crouching in the air sets duck_amount to 1 at once and keeps it there") {
    Sim sim(flat_world(), Vec3(0, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, flat_world().pworld));
    sim.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    REQUIRE_FALSE(game::pmove_on_ground(sim.s));
    sim.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck));
    CHECK(game::pmove_ducked(sim.s));
    CHECK(sim.s.duck_amount == 1.0f);
    for (int i = 0; i < 10; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck));
        REQUIRE_FALSE(game::pmove_on_ground(sim.s));
        CHECK(sim.s.duck_amount == 1.0f);
    }
}

// Kills: kPmEvLadderOn firing every tick on the ladder ("now && !was" ->
// "now && was" never fires on attach) and the climb direction factor
// (1 -> 2: half forward would climb at full speed).
TEST_CASE("pmove mutation: ladder attach event once; half forward climbs at half speed") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
        b.add_box(Vec3(64, -64, 0), Vec3(80, 64, 512));                         // wall
        b.add_box(Vec3(56, -32, 0), Vec3(64, 32, 400), gbsp::kContentsLadder);  // ladder volume on it
    });
    Sim sim(*w, Vec3(0, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
    int on_events = 0, ticks_on = 0;
    f32 climb_vz = 0.0f;
    for (int i = 0; i < 128; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, i < 40 ? 127 : 64));
        if (sim.ev.has(game::kPmEvLadderOn)) ++on_events;
        if ((sim.s.flags & game::kPmOnLadder) != 0u) {
            ++ticks_on;
            if (i >= 60) climb_vz = sim.s.velocity.z;
        }
    }
    CHECK(ticks_on > 20);
    CHECK(on_events == 1);
    // forward 64 -> fmove 64/127; climb speed sv_ladder_speed * fmove.
    CHECK(climb_vz == doctest::Approx(sim.vars.ladder_speed * 64.0f / 127.0f).epsilon(1e-4));
}

// Kills: footsteps() losing the distance carried past a stride
// ("s.step_distance -= stride" deleted, "s.step_distance >= stride" ->
// "<="), start_origin not recorded (distance measured from the world
// origin), and footsteps in waist-deep water ("water_level >= 2" -> "> 2" /
// ">= 3", "||" -> "&&").
TEST_CASE("pmove mutation: one footstep per sv_footstep_distance of ground travel, none in deep water") {
    Sim sim(flat_world(), Vec3(-3900, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, flat_world().pworld));
    const f32 x0 = sim.s.origin.x;
    int steps = 0;
    for (int i = 0; i < 2000; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, 127));
        if (sim.ev.has(game::kPmEvFootstep)) ++steps;
    }
    const f32 travelled = sim.s.origin.x - x0;
    REQUIRE(travelled > 7000.0f);
    const int expected = static_cast<int>(travelled / sim.vars.footstep_distance);
    CHECK(std::abs(steps - expected) <= 1);

    // Walking on the floor of a pool, waist deep (water level 2): silent.
    auto pool = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(-1024, -512, 0), Vec3(1024, 512, 50), gbsp::kContentsWater);
    });
    Sim wade(*pool, Vec3(-800, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(wade.s, wade.vars, pool->pworld));
    int wet_steps = 0;
    for (int i = 0; i < 300; ++i) {
        wade.step(movelab::cmd(0.0f, 0.0f, 127));
        CHECK(wade.s.water_level == 2u);
        if (wade.ev.has(game::kPmEvFootstep)) ++wet_steps;
    }
    CHECK(wade.s.origin.x > -700.0f);  // it did move
    CHECK(wet_steps == 0);

    // Kills "s.water_level >= 2" -> ">= 3" in categorize(): rising in
    // waist-deep water (level 2) is airborne (docs/design/pmove.md step 1),
    // so holding jump swims up off the pool floor instead of being snapped
    // back onto it every tick.
    Sim swim(*pool, Vec3(-800, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(swim.s, swim.vars, pool->pworld));
    swim.step(movelab::cmd(0.0f));  // categorize once: standing in level 2 water
    REQUIRE(swim.s.water_level == 2u);
    REQUIRE(game::pmove_on_ground(swim.s));
    const f32 z0 = swim.s.origin.z;
    bool left_floor = false;
    for (int i = 0; i < 20; ++i) {
        swim.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
        left_floor = left_floor || !game::pmove_on_ground(swim.s);
    }
    CHECK(left_floor);
    CHECK(swim.s.origin.z > z0 + 4.0f);
}

// Kills: water level 1 reported as 0 ("level = 1" -> 0), water_contents
// not taken from the deepest wet sample ("contents = c2" deleted), and the
// enter / leave / head-out events (comparisons flipped).
TEST_CASE("pmove mutation: water levels, deepest liquid and transition events") {
    // Slime up to z = 60, water above it up to z = 100.
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
        b.add_box(Vec3(-512, -512, 0), Vec3(512, 512, 60), gbsp::kContentsSlime);
        b.add_box(Vec3(-512, -512, 60), Vec3(512, 512, 100), gbsp::kContentsWater);
    });
    struct Case {
        u32 before;
        f32 z;  // origin z (feet sample at z - 35, eyes at z + 28)
        u32 level;
        u32 contents;
        u32 events;
    };
    const Case cases[] = {
        {0, 110.0f, 1, gbsp::kContentsWater, game::kPmEvEnterWater},
        {1, 140.0f, 0, 0, game::kPmEvLeaveWater},
        {0, 80.0f, 2, gbsp::kContentsWater, game::kPmEvEnterWater},  // feet in slime, waist in water
        {2, 50.0f, 3, gbsp::kContentsWater, game::kPmEvHeadUnder},
        {3, 80.0f, 2, gbsp::kContentsWater, game::kPmEvHeadOut},
    };
    for (const Case& c : cases) {
        CAPTURE(c.before);
        CAPTURE(c.z);
        Sim sim(*w, Vec3(0, 0, c.z));
        sim.s.water_level = c.before;
        sim.step(movelab::cmd(0.0f));
        const u32 all = game::kPmEvEnterWater | game::kPmEvLeaveWater | game::kPmEvHeadUnder | game::kPmEvHeadOut;
        CHECK(sim.s.water_level == c.level);
        if (c.level != 3) CHECK(sim.s.water_contents == c.contents);
        CHECK((sim.ev.flags & all) == c.events);
    }
}

// Kills: the step-up path choosing by "dx * dx - dy * dy" (stairs along Y
// not climbed) and kPmEvStep not reported on a stair step-up.
TEST_CASE("pmove mutation: stairs are climbed along every horizontal axis and report steps") {
    // 8 steps of 16 x 16 over a 128-wide flight starting 64 units from the
    // origin, then a platform at the top (z = 128).
    struct Dir {
        RampDir rise;
        f32 yaw;
        Vec3 corner;
        Vec3 plat_lo, plat_hi;
    };
    const Dir dirs[] = {
        {RampDir::PosY, 90.0f, Vec3(-64, 64, 0), Vec3(-64, 192, 0), Vec3(64, 900, 128)},
        {RampDir::NegY, 270.0f, Vec3(-64, -192, 0), Vec3(-64, -900, 0), Vec3(64, -192, 128)},
        {RampDir::NegX, 180.0f, Vec3(-192, -64, 0), Vec3(-900, -64, 0), Vec3(-192, 64, 128)},
    };
    for (const Dir& d : dirs) {
        CAPTURE(d.yaw);
        auto w = make_world([&](CollisionBuilder& b) {
            b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
            b.add_stairs(d.corner, d.rise, 8, 16, 16, 128);
            b.add_box(d.plat_lo, d.plat_hi);
        });
        Sim sim(*w, Vec3(0, 0, 40));
        REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
        int step_events = 0;
        f32 max_step = 0.0f;
        for (int i = 0; i < 128; ++i) {
            sim.step(movelab::cmd(d.yaw, 0.0f, 127));
            if (sim.ev.has(game::kPmEvStep) && sim.ev.step_height > 0.0f) {
                ++step_events;
                max_step = std::max(max_step, sim.ev.step_height);
            }
        }
        CHECK(game::pmove_feet_z(sim.s) == doctest::Approx(128.0f + kDistEpsilon).epsilon(1e-3));
        CHECK(step_events >= 7);
        CHECK(max_step == doctest::Approx(16.0f).epsilon(1e-3));
    }
}

// Kills: the water jump not pushing toward the ledge along X
// ("s.velocity.x = s.water_jump_velocity.x;" deleted).
TEST_CASE("pmove mutation: a water jump toward +X climbs onto the ledge") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -512, -200), Vec3(220, 512, -80));  // pool floor
        b.add_box(Vec3(220, -512, -200), Vec3(1024, 512, -16));   // bank, top at z = -16
        b.add_box(Vec3(-1024, -512, -80), Vec3(220, 512, -30), gbsp::kContentsWater);
    });
    Sim sim(*w, Vec3(150, 0, -40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
    // Wade to the bank (waist deep: water level 2), then jump while pushing into it.
    for (int i = 0; i < 40; ++i) sim.step(movelab::cmd(0.0f, 0.0f, 127));
    REQUIRE(sim.s.water_level == 2u);
    REQUIRE(sim.s.origin.x > 200.0f);
    bool water_jump = false;
    for (int i = 0; i < 128; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, 127, 0, game::kButtonJump));
        water_jump = water_jump || sim.ev.has(game::kPmEvWaterJump);
    }
    CHECK(water_jump);
    CHECK(sim.s.origin.x > 236.0f);  // the hull is over the bank
    CHECK(game::pmove_feet_z(sim.s) == doctest::Approx(-16.0f + kDistEpsilon).epsilon(1e-3));
}

// ---------------------------------------------------------------------------
// pmove_move.cpp: the public core algorithms (pmove.h)
// ---------------------------------------------------------------------------

// Kills: pmove_accelerate ignoring the vertical wish component (swimming).
TEST_CASE("pmove mutation: pmove_accelerate adds speed along a 3D wish direction") {
    Vec3 vel;
    game::pmove_accelerate(vel, Vec3(0, 0, 1), 100.0f, 10.0f, 0.0f, 1.0f / 64.0f);
    CHECK(vel == Vec3(0, 0, 10.0f * 100.0f / 64.0f));
    vel = Vec3();
    game::pmove_accelerate(vel, Vec3(0, 0, -1), 100.0f, 10.0f, 0.0f, 1.0f / 64.0f);
    CHECK(vel.z == -10.0f * 100.0f / 64.0f);
}

// Kills: pmove_friction keeping a sub-kStopEpsilon speed ("vel = Vec3()"
// deleted) or not scaling the vertical component (3D speed).
TEST_CASE("pmove mutation: pmove_friction stops tiny speeds and scales all three axes") {
    Vec3 vel(0.05f, 0.0f, 0.0f);
    game::pmove_friction(vel, 5.0f, 80.0f, 1.0f, 1.0f / 64.0f);
    CHECK(vel == Vec3());
    vel = Vec3(0.0f, 300.0f, 400.0f);  // speed 500
    game::pmove_friction(vel, 5.0f, 80.0f, 1.0f, 1.0f / 64.0f);
    const f32 scale = (500.0f - 500.0f * 5.0f / 64.0f) / 500.0f;
    CHECK(vel.y == doctest::Approx(300.0f * scale));
    CHECK(vel.z == doctest::Approx(400.0f * scale));
}

// Kills: the 1e-4 snapping of pmove_clip_velocity (threshold halved,
// doubled, negated, or "<" -> "<=") on each axis.
TEST_CASE("pmove mutation: pmove_clip_velocity snaps components below 1e-4 to zero, per axis") {
    for (int axis = 0; axis < 3; ++axis) {
        CAPTURE(axis);
        // Clip against a plane perpendicular to another axis so `axis` passes unchanged.
        const int other = (axis + 1) % 3;
        Vec3 n;
        n[static_cast<usize>(other)] = 1.0f;
        for (const f32 v : {5e-5f, 1e-4f, 1.5e-4f, 3e-4f}) {
            CAPTURE(v);
            Vec3 vel;
            vel[static_cast<usize>(axis)] = v;
            vel[static_cast<usize>(other)] = -5.0f;
            const Vec3 out = game::pmove_clip_velocity(vel, n, 1.0f);
            CHECK(out[static_cast<usize>(axis)] == (v < 1e-4f ? 0.0f : v));
            CHECK(out[static_cast<usize>(other)] == 0.0f);
        }
    }
}

// Kills: pmove_slide_move not classifying walls / ceilings, not recording
// the first floor trace, and not zeroing the velocity when it starts inside
// solid.
TEST_CASE("pmove mutation: pmove_slide_move reports floor, wall, ceiling and all_solid") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));    // floor
        b.add_box(Vec3(-512, -512, 200), Vec3(512, 512, 264));  // ceiling
        b.add_box(Vec3(100, -512, 0), Vec3(164, 512, 200));     // wall
    });
    const Vec3 mins = game::kHullStandMins, maxs = game::kHullStandMaxs;
    const f32 dt = 1.0f / 64.0f;
    // Into the wall.
    Vec3 o(50, 0, 100), v(6400, 0, 0);
    game::PmoveSlideResult r = game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(r.wall);
    CHECK_FALSE(r.floor);
    CHECK_FALSE(r.ceiling);
    // Into the ceiling.
    o = Vec3(0, 0, 100);
    v = Vec3(0, 0, 6400);
    r = game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(r.ceiling);
    CHECK_FALSE(r.wall);
    // Onto the floor: floor_trace is the floor hit.
    o = Vec3(0, 0, 100);
    v = Vec3(0, 0, -6400);
    r = game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(r.floor);
    CHECK(r.floor_trace.hit());
    CHECK(r.floor_trace.normal == Vec3(0, 0, 1));
    // Starting inside the wall.
    o = Vec3(132, 0, 100);
    v = Vec3(100, 0, 0);
    r = game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(r.all_solid);
    CHECK(v == Vec3());
}

// Kills: a move that reaches its end being classified as a hit ("fraction >=
// 1" -> "> 1" / ">= 2"), the crease rule (two planes: slide along their
// intersection; dir / along computed from other plane slots, "*" -> "/"), the
// wedge stop (three planes: velocity zeroed), and a non-zero initial plane
// count.
TEST_CASE("pmove mutation: pmove_slide_move slides along a crease and stops in a wedge") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));  // floor (top z = 0)
        b.add_box(Vec3(100, -512, 0), Vec3(164, 512, 300));   // wall, face at x = 100
        b.add_box(Vec3(-512, 100, 0), Vec3(100, 164, 300));   // wall, face at y = 100
    });
    const Vec3 mins = game::kHullStandMins, maxs = game::kHullStandMaxs;
    const f32 dt = 1.0f / 64.0f;
    // Open space: no hit, nothing reported, the whole move is made.
    Vec3 o(-200, -200, 100), v(640, 0, 0);
    game::PmoveSlideResult r = game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(r.hits == 0u);
    CHECK_FALSE(r.wall);
    CHECK_FALSE(r.floor);
    CHECK(o == Vec3(-190, -200, 100));
    CHECK(v == Vec3(640, 0, 0));

    // Resting on the floor against the x wall (both at the trace standoff),
    // pushing into both: slide along their crease (the y axis).
    const f32 eps = kDistEpsilon;
    o = Vec3(100 - 16 - eps, -200, 36 + eps);
    v = Vec3(100, 50, -100);
    r = game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(r.floor);
    CHECK(r.wall);
    CHECK(v.x == 0.0f);
    CHECK(v.z == 0.0f);
    CHECK(v.y == doctest::Approx(50.0f));
    CHECK(o.y > -200.0f);  // it moved along the crease
    CHECK(o.x == doctest::Approx(100 - 16 - eps).epsilon(1e-5));

    // In the corner of the floor and both walls: wedged, stop dead.
    o = Vec3(100 - 16 - eps, 100 - 16 - eps, 36 + eps);
    v = Vec3(100, 100, -100);
    const Vec3 before = o;
    game::pmove_slide_move(w->pworld, o, v, mins, maxs, dt, gbsp::kMaskPlayerSolid, 0.7f);
    CHECK(v == Vec3());
    CHECK(o.x == doctest::Approx(before.x).epsilon(1e-5));
    CHECK(o.y == doctest::Approx(before.y).epsilon(1e-5));
}

// Kills (game/shared/pmove_world.cpp): a missing world not giving end_pos ==
// end, the box merge rules (all-solid box, start_solid kept from either
// side, earlier hit wins, ties to the world / the lower box index), the box
// model encoding "-2 - index" and brush -1, the "box missed" skip, contents
// without a world, and surface_at's bounds checks.
TEST_CASE("pmove mutation: CollisionPmoveWorld merges player boxes as documented") {
    const Vec3 z;
    const game::CollisionPmoveWorld none(nullptr);
    TraceResult tr = none.trace(Vec3(0, 0, 0), Vec3(100, 0, 0), z, z, ~0u);
    CHECK_FALSE(tr.hit());
    CHECK(tr.end_pos == Vec3(100, 0, 0));
    CHECK(none.point_contents(Vec3()) == 0u);
    CHECK(none.box_contents(Vec3(-1, -1, -1), Vec3(1, 1, 1)) == 0u);

    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(200, -64, -64), Vec3(264, 64, 64));  // world wall, face at x = 200
        b.add_box(Vec3(-512, -64, -64), Vec3(-500, 64, 64));
    });
    game::CollisionPmoveWorld pw(&w->collision);
    const game::PmoveBox boxes[] = {
        {Vec3(100, -8, -8), Vec3(116, 8, 8)},     // box 0, face at x = 100
        {Vec3(50, -8, -8), Vec3(66, 8, 8)},       // box 1, face at x = 50
        {Vec3(200, 20, -8), Vec3(216, 36, 8)},    // box 2, face at x = 200 (tie with the wall)
        {Vec3(-10, -10, -10), Vec3(10, 10, 10)},  // box 3 contains the origin
        {Vec3(150, -40, -8), Vec3(166, -24, 8)},  // box 4, face at x = 150
        {Vec3(150, 24, -8), Vec3(166, 40, 8)},    // box 5, face at x = 150 (tie with box 4)
    };
    // Earliest hit: box 1 (model -2 - 1 = -3, brush -1).
    pw.set_boxes(grim::Span<const game::PmoveBox>(boxes, 3));
    tr = pw.trace(Vec3(0, 0, 0), Vec3(300, 0, 0), z, z, ~0u);
    REQUIRE(tr.hit());
    CHECK(tr.model == -3);
    CHECK(tr.brush == -1);
    CHECK(tr.contents == gbsp::kContentsSolid);
    CHECK(tr.end_pos.x == doctest::Approx(50.0f - kDistEpsilon));
    // A box hit at 3/4 of the move still counts (box 0 only).
    pw.set_boxes(grim::Span<const game::PmoveBox>(boxes, 1));
    tr = pw.trace(Vec3(0, 0, 0), Vec3(132, 0, 0), z, z, ~0u);
    REQUIRE(tr.hit());
    CHECK(tr.model == -2);
    // Tie between the world wall and box 2: the world wins.
    pw.set_boxes(grim::Span<const game::PmoveBox>(boxes + 2, 1));
    tr = pw.trace(Vec3(0, 28, 0), Vec3(300, 28, 0), z, z, ~0u);
    REQUIRE(tr.hit());
    CHECK(tr.model == 0);
    // Tie between boxes 4 and 5 (passed as indices 0 and 1): the lower index wins.
    pw.set_boxes(grim::Span<const game::PmoveBox>(boxes + 4, 2));
    tr = pw.trace(Vec3(0, 0, 0), Vec3(300, 0, 0), Vec3(0, -32, -1), Vec3(1, 32, 1), ~0u);
    REQUIRE(tr.hit());
    CHECK(tr.model == -2);
    // Starting inside box 3 and moving out: start_solid, not blocked.
    pw.set_boxes(grim::Span<const game::PmoveBox>(boxes + 3, 1));
    tr = pw.trace(Vec3(0, 0, 0), Vec3(-100, 0, 0), z, z, ~0u);
    CHECK(tr.start_solid);
    CHECK_FALSE(tr.all_solid);
    // ... and moving out into the world wall behind: the wall hit keeps start_solid.
    tr = pw.trace(Vec3(0, 0, 0), Vec3(300, 0, 0), z, z, ~0u);
    REQUIRE(tr.hit());
    CHECK(tr.model == 0);
    CHECK(tr.start_solid);
    // Entirely inside box 3: all_solid, reported as the box.
    tr = pw.trace(Vec3(0, 0, 0), Vec3(5, 0, 0), z, z, ~0u);
    CHECK(tr.all_solid);
    CHECK(tr.model == -2);
    // A box whose contents are not in the mask is ignored.
    game::PmoveBox water{Vec3(50, -8, -8), Vec3(66, 8, 8), gbsp::kContentsWater};
    pw.set_boxes(grim::Span<const game::PmoveBox>(&water, 1));
    CHECK(pw.trace(Vec3(0, 0, 0), Vec3(300, 0, 0), z, z, gbsp::kMaskPlayerSolid).model == 0);

    // surface_at: by brush index, 0 for no brush or an index past the table.
    const u8 surfaces[] = {5, 7};
    pw.set_brush_surfaces(grim::Span<const u8>(surfaces, 2));
    TraceResult g;
    g.brush = 0;
    CHECK(pw.surface_at(g) == 5);
    g.brush = 1;
    CHECK(pw.surface_at(g) == 7);
    g.brush = 2;
    CHECK(pw.surface_at(g) == 0);
    g.brush = -1;
    CHECK(pw.surface_at(g) == 0);
}

// Kills: "bump < kPmoveMaxBumps" starting at 1 or running to "<=": the slide
// move makes at most kPmoveMaxBumps (4) traces and uses all of them while
// every leg hits a plane.
TEST_CASE("pmove mutation: pmove_slide_move makes exactly kPmoveMaxBumps traces when every leg hits") {
    ScriptedWorld w(std::vector<ScriptedWorld::Hit>(10, {0.5f, Vec3(0, 0, 1)}));
    Vec3 v(100, 0, -50);
    const game::PmoveSlideResult r = scripted_slide(w, v);
    CHECK(w.calls() == static_cast<usize>(game::kPmoveMaxBumps));
    CHECK(r.hits == static_cast<u32>(game::kPmoveMaxBumps));
    CHECK(r.floor);
    CHECK(v == Vec3(100, 0, 0));
}

// Kills: the duplicate-plane test (loop start, bound, condition and the 0.99
// threshold halved or doubled) and its "velocity += tr.normal" (deleted or
// "-="). Hitting an already recorded plane again adds its normal (1 u/s);
// a different plane (dot 0.8 with the first) is a new plane.
TEST_CASE("pmove mutation: pmove_slide_move pushes off a plane hit twice and records a different one") {
    const Vec3 n1(-1, 0, 0);
    const Vec3 v0(100, 50, 0);
    {
        ScriptedWorld w({{0.0f, n1}, {0.0f, n1}});
        Vec3 v = v0;
        const game::PmoveSlideResult r = scripted_slide(w, v);
        CHECK(w.calls() == 3u);
        CHECK(r.hits == 2u);
        CHECK(r.wall);
        CHECK(v == clip(v0, n1) + n1);
    }
    {
        const Vec3 n2(-0.8f, 0.6f, 0.0f);  // dot(n1, n2) = 0.8: not the same plane
        ScriptedWorld w({{0.0f, n1}, {0.0f, n2}});
        Vec3 v = v0;
        scripted_slide(w, v);
        // Clipping against n1 alone does not move into n2: that is the velocity.
        REQUIRE(dot(clip(v0, n1), n2) >= 0.0f);
        CHECK(v == clip(v0, n1));
    }
}

// Kills: "num_planes = 0" after real progress deleted or set to 1. Any
// progress clears the recorded planes, so the next clip only respects the
// new plane (with the old one still recorded the move would stop in the
// crease between them).
TEST_CASE("pmove mutation: pmove_slide_move forgets earlier planes after progress") {
    const Vec3 n1(-0.6f, 0.8f, 0.0f), n2(-0.6f, -0.8f, 0.0f);
    const Vec3 v0(100, 0, 0);
    ScriptedWorld w({{0.0f, n1}, {0.5f, n2}});
    Vec3 v = v0;
    scripted_slide(w, v);
    const Vec3 expected = clip(clip(v0, n1), n2);
    REQUIRE(dot(expected, v0) > 0.0f);
    CHECK(v == expected);
}

// Kills: "j != i && dot(candidate, planes[j]) < 0" -> "||" (every candidate
// rejected as soon as two planes are recorded). With two planes, a velocity
// clipped against one of them that does not move into the other is used;
// the crease is only the fallback.
TEST_CASE("pmove mutation: pmove_slide_move uses a single-plane clip when it satisfies the other plane") {
    const Vec3 n1(-1, 0, 0), n2(-0.8f, -0.6f, 0.0f);
    const Vec3 v0(100, 100, 0);
    ScriptedWorld w({{0.0f, n1}, {0.0f, n2}});
    Vec3 v = v0;
    scripted_slide(w, v);
    REQUIRE(dot(clip(v0, n1), n2) < 0.0f);   // n1 alone moves into n2
    REQUIRE(dot(clip(v0, n2), n1) >= 0.0f);  // n2 alone is fine
    CHECK(v == clip(v0, n2));
}

// Kills: classify_hit's "normal.z >= standable_normal" -> ">": a plane whose
// normal.z equals sv_standable_normal is a floor (pmove.h PmoveSlideResult).
TEST_CASE("pmove mutation: a plane exactly at the standable normal is a floor") {
    const f32 nz = 0.7f;
    const Vec3 n(0.0f, std::sqrt(1.0f - nz * nz), nz);
    ScriptedWorld w({{0.5f, n}});
    Vec3 v(0, -100, -100);
    const game::PmoveSlideResult r = scripted_slide(w, v);
    CHECK(r.floor);
    CHECK_FALSE(r.wall);
    CHECK(r.floor_trace.normal == n);
}

// Kills: pmove_air_accelerate's z component (deleted, "+=" -> "-=",
// "* step" -> "/ step"): like pmove_accelerate it accelerates along the full
// wish direction.
TEST_CASE("pmove mutation: pmove_air_accelerate adds speed along a 3D wish direction") {
    const Vec3 wish = normalize(Vec3(1, 0, 1));
    Vec3 vel;
    game::pmove_air_accelerate(vel, wish, 30.0f, 10.0f, 30.0f, 0.1f);  // step = min(10 * 30 * 0.1, 30) = 30
    CHECK(vel.x == doctest::Approx(wish.x * 30.0f));
    CHECK(vel.z == doctest::Approx(wish.z * 30.0f));
    CHECK(vel.y == 0.0f);
}

// ---------------------------------------------------------------------------
// QA-2: survivors of the second mutate.py round (seed 1, 80 sampled mutants
// of pmove.cpp and pmove_move.cpp, all 35 of pmove_world.cpp). The
// equivalent mutants of that round are listed in docs/design/pmove.md §6.
// ---------------------------------------------------------------------------

// Kills: kAirTicksCap 1 << 30 -> 2 << 30. air_ticks saturates at 2^30
// (pmove.h: "consecutive ticks ended airborne (saturates)").
TEST_CASE("pmove mutation: air_ticks saturates at 2^30") {
    Sim sim(flat_world(), Vec3(0, 0, 3000));
    sim.s.air_ticks = (1u << 30) - 1u;
    sim.step(movelab::cmd(0.0f));
    REQUIRE_FALSE(game::pmove_on_ground(sim.s));
    CHECK(sim.s.air_ticks == (1u << 30));
    sim.step(movelab::cmd(0.0f));
    CHECK(sim.s.air_ticks == (1u << 30));
}

// Kills: land() not copying the ground model / brush / contents into the
// events ("t.ev.ground_model = s.ground_model;" and its neighbours deleted).
// kPmEvLanded reports what the player landed on (PmoveEvents::ground_*).
TEST_CASE("pmove mutation: a landing reports the ground model, brush and contents") {
    CollisionBuilder probe;
    probe.add_box(Vec3(900, 900, 0), Vec3(964, 964, 64));
    const i32 floor_brush = probe.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
    REQUIRE(floor_brush == 1);
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(900, 900, 0), Vec3(964, 964, 64));     // brush 0, out of the way
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));  // brush 1, the floor
    });
    // Onto the world floor from 60 units up.
    {
        Sim sim(*w, Vec3(0, 0, 96));
        game::PmoveEvents land_ev;
        for (int i = 0; i < 64 && !land_ev.has(game::kPmEvLanded); ++i) {
            sim.step(movelab::cmd(0.0f));
            if (sim.ev.has(game::kPmEvLanded)) land_ev = sim.ev;
        }
        REQUIRE(land_ev.has(game::kPmEvLanded));
        CHECK_FALSE(land_ev.has(game::kPmEvFootstep));
        CHECK(land_ev.ground_model == 0);
        CHECK(land_ev.ground_brush == floor_brush);
        CHECK(land_ev.ground_contents == gbsp::kContentsSolid);
    }
    // Onto another player's box: model -2 - index, no brush.
    {
        const game::PmoveBox boxes[] = {{Vec3(-16, -16, 0), Vec3(16, 16, 72)}};
        w->pworld.set_boxes(grim::Span<const game::PmoveBox>(boxes, 1));
        Sim sim(*w, Vec3(0, 0, 200));
        game::PmoveEvents land_ev;
        for (int i = 0; i < 64 && !land_ev.has(game::kPmEvLanded); ++i) {
            sim.step(movelab::cmd(0.0f));
            if (sim.ev.has(game::kPmEvLanded)) land_ev = sim.ev;
        }
        w->pworld.set_boxes({});
        REQUIRE(land_ev.has(game::kPmEvLanded));
        CHECK(land_ev.ground_model == -2);
        CHECK(land_ev.ground_brush == -1);
        CHECK(land_ev.ground_contents == gbsp::kContentsSolid);
    }
}

// Kills: duck() resetting the wrong press age ("s.duck_press_age[0] = 0" ->
// "[1]"), which fatigues on the 2nd press. Fatigue needs the 3rd press
// within sv_duck_fatigue_window (docs/design/pmove.md step 2).
TEST_CASE("pmove mutation: duck fatigue starts at the 3rd press, not the 2nd") {
    Sim sim(flat_world(), Vec3(0, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, flat_world().pworld));
    const game::UserCmd press = movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck);
    const game::UserCmd release = movelab::cmd(0.0f);
    for (int n = 1; n <= 3; ++n) {
        CAPTURE(n);
        sim.step(press);
        CHECK(sim.ev.has(game::kPmEvDuckFatigue) == (n == 3));
        CHECK((sim.s.duck_fatigue_timer > 0.0f) == (n == 3));
        sim.step(release);
    }
}

// Kills: the step event condition "down.wall && rise >= 1" -> "||". Walking
// up a 30° ramp takes the stepped path every tick (it goes further than the
// slide clipped against the ramp) and rises about 2 units per tick, but the
// plain slide hit a floor, not a wall: no kPmEvStep (a slope is not a stair).
TEST_CASE("pmove mutation: walking up a ramp reports no steps") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_ramp(Vec3(64, -256, 0), Vec2(512, 512), RampDir::PosX, 30.0f);
    });
    Sim sim(*w, Vec3(0, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
    int ramp_ticks = 0;
    for (int i = 0; i < 64; ++i) {
        const f32 z0 = sim.s.origin.z;
        sim.step(movelab::cmd(0.0f, 0.0f, 127));
        REQUIRE(game::pmove_on_ground(sim.s));
        if (sim.s.origin.z > z0 + 1.0f) ++ramp_ticks;  // rose more than kMinReportedStep
        CHECK_FALSE(sim.ev.has(game::kPmEvStep));
    }
    CHECK(ramp_ticks > 20);
    CHECK(game::pmove_feet_z(sim.s) > 50.0f);
}

// Kills: the step event threshold "rise >= kMinReportedStep" -> ">". A wall
// exactly 1 unit high is a stair: it is climbed and reported with height 1.
TEST_CASE("pmove mutation: a step exactly 1 unit high is reported") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(64, -512, 0), Vec3(1024, 512, 1));  // 1-unit step, face at x = 64
    });
    Sim sim(*w, Vec3(0, 0, 40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
    const f32 z0 = sim.s.origin.z;
    int steps = 0;
    f32 height = 0.0f;
    for (int i = 0; i < 64; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, 127));
        if (sim.ev.has(game::kPmEvStep)) {
            ++steps;
            height += sim.ev.step_height;
        }
    }
    REQUIRE(sim.s.origin.x > 100.0f);
    REQUIRE(sim.s.origin.z - z0 == 1.0f);  // the climb is exact (1/32 standoff on both floors)
    CHECK(steps == 1);
    CHECK(height == 1.0f);
}

// Kills: the water jump wall probe at origin - 8 instead of origin + 8. A
// submerged ledge whose top is between origin - 8 and origin + 8 is not a
// wall at waist height: no water jump (docs/design/pmove.md step 8).
TEST_CASE("pmove mutation: no water jump against a ledge below waist height") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -264), Vec3(512, 512, -200));                     // pool floor
        b.add_box(Vec3(100, -512, -200), Vec3(512, 512, -10));                       // ledge, top at z = -10
        b.add_box(Vec3(-512, -512, -200), Vec3(512, 512, 0), gbsp::kContentsWater);  // water up to z = 0
    });
    // Origin 10 below the surface (level 2: the eyes at +28 are dry), the
    // front probe point (x = 80 + 16 + 8) is over the ledge, whose top is 0
    // units from the origin: solid at origin - 8, open at origin + 8.
    Sim sim(*w, Vec3(80, 0, -10));
    sim.step(movelab::cmd(0.0f, 0.0f, 127, 0, game::kButtonJump));
    REQUIRE(sim.s.water_level == 2u);
    CHECK_FALSE(sim.ev.has(game::kPmEvWaterJump));
    CHECK((sim.s.flags & game::kPmWaterJump) == 0u);
}

// Kills: ladder_move not clearing fall_speed ("s.fall_speed = 0.0f;"
// deleted). Grabbing a ladder ends a fall: climbing down to the floor
// afterwards is a gentle landing, whatever the speed of the fall before.
TEST_CASE("pmove mutation: catching a ladder ends the fall") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0));
        b.add_box(Vec3(64, -64, 0), Vec3(80, 64, 1200));                        // wall
        b.add_box(Vec3(56, -32, 0), Vec3(64, 32, 200), gbsp::kContentsLadder);  // ladder up to z = 200
    });
    Sim sim(*w, Vec3(40, 0, 1000));
    bool caught = false;
    for (int i = 0; i < 128 && !caught; ++i) {
        sim.step(movelab::cmd(0.0f));
        caught = (sim.s.flags & game::kPmOnLadder) != 0u;
    }
    REQUIRE(caught);
    CHECK(sim.s.fall_speed == 0.0f);
    // Climb down: forward while looking down past sv_ladder_down_pitch.
    game::PmoveEvents land_ev;
    for (int i = 0; i < 128 && !land_ev.has(game::kPmEvLanded); ++i) {
        sim.step(movelab::cmd(0.0f, 45.0f, 127));
        if (sim.ev.has(game::kPmEvLanded)) land_ev = sim.ev;
    }
    REQUIRE(land_ev.has(game::kPmEvLanded));
    CHECK(land_ev.land_speed == 0.0f);
    CHECK_FALSE(land_ev.has(game::kPmEvFallDamage));
}

// Kills: the footstep stride floor "max(sv_footstep_distance, 1)" -> 0.5.
// An unsanitised sv_footstep_distance below the cvar minimum (1) acts as 1:
// at 48 u/s (0.75 units per tick) that is 3 footsteps every 4 ticks, not one
// per tick.
TEST_CASE("pmove mutation: sv_footstep_distance below 1 acts as 1") {
    Sim sim(flat_world(), Vec3(0, 0, 40));
    sim.vars.footstep_distance = 0.0f;
    sim.vars.friction = 0.0f;
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, flat_world().pworld));
    sim.s.velocity = Vec3(48, 0, 0);
    int steps = 0;
    for (int i = 0; i < 64; ++i) {
        sim.step(movelab::cmd(0.0f));
        if (sim.ev.has(game::kPmEvFootstep)) ++steps;
    }
    REQUIRE(sim.s.velocity.x == 48.0f);
    CHECK(steps == 48);
}

// Kills: the eye smoothing floor "max(sv_duck_time, 0.001)" -> 0.002 (and
// -> 0.0005). The eye moves kDuckEyeTravel / (duck_time x slow) per second
// with duck_time floored at the cvar minimum of 1 ms, like the crouch
// transition. With the minimum duck time and the strongest fatigue (x10) a
// ground crouch reaches the crouched eye height in one tick (53 units of
// travel per tick); with an unsanitised duck_time of 0 and a x100 fatigue
// an air crouch lowers the eye by exactly 34 / 0.1 / 64 per tick.
TEST_CASE("pmove mutation: eye smoothing uses sv_duck_time floored at 1 ms") {
    {
        Sim sim(flat_world(), Vec3(0, 0, 40));
        sim.vars.duck_time = 0.001f;
        sim.vars.duck_fatigue_slow = 10.0f;
        REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, flat_world().pworld));
        sim.s.duck_fatigue_timer = 1.0f;
        sim.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck));
        REQUIRE(game::pmove_ducked(sim.s));
        CHECK(sim.s.view_offset == game::kEyeOffsetDuck);
    }
    {
        Sim sim(flat_world(), Vec3(0, 0, 1000));
        sim.vars.duck_time = 0.0f;
        sim.vars.duck_fatigue_slow = 100.0f;
        sim.s.duck_fatigue_timer = 1.0f;
        sim.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck));
        REQUIRE(game::pmove_ducked(sim.s));
        REQUIRE_FALSE(game::pmove_on_ground(sim.s));
        const f32 per_tick = 34.0f / (0.001f * 100.0f) * grim::kTickSecondsF;
        CHECK(sim.s.view_offset == doctest::Approx(game::kEyeOffsetStand - per_tick).epsilon(1e-5));
    }
}

// Kills: an expired water jump keeping its push ("s.water_jump_velocity =
// Vec3();" deleted at the timer). Ending the water jump clears all of its
// state (PmoveState is compared byte for byte by prediction).
TEST_CASE("pmove mutation: an expired water jump clears its push") {
    Sim sim(flat_world(), Vec3(0, 0, 500));
    sim.s.flags |= game::kPmWaterJump;
    sim.s.water_jump_timer = 0.5f * grim::kTickSecondsF;
    sim.s.water_jump_velocity = Vec3(50, 0, 0);
    sim.s.velocity = Vec3(50, 0, 100);
    sim.step(movelab::cmd(0.0f));
    CHECK((sim.s.flags & game::kPmWaterJump) == 0u);
    CHECK(sim.s.water_jump_timer == 0.0f);
    CHECK(sim.s.water_jump_velocity == Vec3());
}

// Kills: the stuck path not recording the buttons ("set_flag(s, kPmJumpHeld,
// ...)" / "kPmDuckHeld" deleted). A jump held while stuck is not a new press
// once the player is free again.
TEST_CASE("pmove mutation: buttons held while stuck are not new presses afterwards") {
    auto solid = make_world([](CollisionBuilder& b) { b.add_box(Vec3(-512, -512, -512), Vec3(512, 512, 512)); });
    Sim stuck(*solid);
    stuck.vars.autobunnyhop = 0;
    const game::UserCmd held = movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonJump | game::kButtonDuck);
    stuck.step(held);
    REQUIRE(stuck.ev.has(game::kPmEvStuck));
    CHECK((stuck.s.flags & game::kPmJumpHeld) != 0u);
    CHECK((stuck.s.flags & game::kPmDuckHeld) != 0u);

    // Freed (say the mover that crushed the player moved away), still holding jump.
    Sim freed(flat_world());
    freed.vars.autobunnyhop = 0;
    freed.s = stuck.s;
    freed.s.origin = Vec3(0, 0, 40);
    REQUIRE(game::pmove_drop_to_floor(freed.s, freed.vars, flat_world().pworld));
    freed.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    CHECK_FALSE(freed.ev.has(game::kPmEvJumped));
    CHECK(game::pmove_on_ground(freed.s));
    freed.step(movelab::cmd(0.0f));
    freed.step(movelab::cmd(0.0f, 0.0f, 0, 0, game::kButtonJump));
    CHECK(freed.ev.has(game::kPmEvJumped));  // a real new press jumps
}

// Kills: a failed water jump keeping its timer ("s.water_jump_timer = 0.0f;"
// deleted when falling back into the water). The timer only limits one water
// jump; after a failure (here: a low ceiling over the pool) the next one may
// start at once while jump is held.
TEST_CASE("pmove mutation: a failed water jump can be retried at once") {
    auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -512, -200), Vec3(220, 512, -80));  // pool floor
        b.add_box(Vec3(220, -512, -200), Vec3(1024, 512, -16));   // bank, top at z = -16
        b.add_box(Vec3(-1024, -512, -80), Vec3(220, 512, -30), gbsp::kContentsWater);
        b.add_box(Vec3(-1024, -512, -4), Vec3(1024, 512, 60));  // ceiling 4 units above the standing hull
    });
    Sim sim(*w, Vec3(150, 0, -40));
    REQUIRE(game::pmove_drop_to_floor(sim.s, sim.vars, w->pworld));
    for (int i = 0; i < 40; ++i) sim.step(movelab::cmd(0.0f, 0.0f, 127));
    REQUIRE(sim.s.water_level == 2u);
    REQUIRE(sim.s.origin.x > 200.0f);
    int water_jumps = 0;
    for (int i = 0; i < 32; ++i) {
        sim.step(movelab::cmd(0.0f, 0.0f, 127, 0, game::kButtonJump));
        if (sim.ev.has(game::kPmEvWaterJump)) ++water_jumps;
        if ((sim.s.flags & game::kPmWaterJump) == 0u) CHECK(sim.s.water_jump_timer == 0.0f);
    }
    CHECK(water_jumps >= 2);
}

// Kills: pmove_tag_factor's "tagging_time <= 0 || tag_timer <= 0" -> "&&".
// sv_tagging_time 0 disables tagging, even for a timer left from before.
TEST_CASE("pmove mutation: sv_tagging_time 0 disables a running tag") {
    game::PmoveState s;
    s.tag_timer = 0.3f;
    game::MoveVars vars{};
    CHECK(game::pmove_tag_factor(s, vars) < 1.0f);
    vars.tagging_time = 0.0f;
    CHECK(game::pmove_tag_factor(s, vars) == 1.0f);
}

// Kills: classify_hit's ceiling test "normal.z < -standable" -> "<=". A
// plane whose normal.z is exactly -standable_normal is a wall, mirroring
// the floor rule (pmove.h PmoveSlideResult: ceiling = normal.z < -standable).
TEST_CASE("pmove mutation: a plane exactly at minus the standable normal is a wall") {
    const f32 nz = -0.7f;
    const Vec3 n(0.0f, -std::sqrt(1.0f - nz * nz), nz);
    ScriptedWorld w({{0.5f, n}});
    Vec3 v(0, 100, 100);
    const game::PmoveSlideResult r = scripted_slide(w, v);
    CHECK(r.wall);
    CHECK_FALSE(r.ceiling);
    CHECK_FALSE(r.floor);
}

// Kills: the reversal stop "dot(velocity, primal) <= 0" -> "< 0". A velocity
// exactly perpendicular to the entry velocity also stops the move. Entry
// (100, 50, 0) clipped by a sloped ceiling gains a downward part; after
// progress two walls form a vertical crease, so the crease velocity is
// purely vertical: perpendicular to the entry velocity.
TEST_CASE("pmove mutation: a velocity perpendicular to the entry velocity stops the slide") {
    const Vec3 ceiling(-0.6f, 0.0f, -0.8f), wall_y(0, -1, 0), wall_x(-1, 0, 0);
    const Vec3 v0(100, 50, 0);
    ScriptedWorld w({{0.5f, ceiling}, {0.5f, wall_y}, {0.0f, wall_x}});
    Vec3 v = v0;
    Vec3 origin(0, 0, 100);
    game::pmove_slide_move(w, origin, v, game::kHullStandMins, game::kHullStandMaxs, 0.1f, gbsp::kMaskPlayerSolid,
                           0.7f);
    // Preconditions: the crease of the two walls is vertical and the velocity
    // along it (from the last progress) is not zero.
    const Vec3 v1 = clip(v0, ceiling);
    REQUIRE(v1.z < -1.0f);
    REQUIRE(dot(clip(v1, wall_y), wall_x) < 0.0f);
    REQUIRE(dot(clip(v1, wall_x), wall_y) < 0.0f);
    CHECK(v == Vec3());
    CHECK(w.calls() == 3u);
}

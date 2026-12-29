// The shared cast step (spell_step): charges, refire in sub-ticks, recharge, item switches, bursts, charge-ups,
// channels, spread by movement state, first-cast accuracy and drift. The shipped items cast once per press; casts that
// repeat while held, burst or charge up use the definitions below.
#include <doctest.h>

#include <cmath>
#include <initializer_list>
#include <memory>
#include <vector>

#include "engine/core/bit_equal.h"
#include "engine/core/rng.h"
#include "game/shared/items.h"
#include "game/shared/player_step.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_cast.h"
#include "test_support.h"

using namespace game;
using grim::Vec3;

namespace {

// hex_wand: a burst on the alt; fireball_staff: a charge-up on the alt; stormcaller_staff: repeats while held;
// warden_wand: a channel that spends one fuel per tick.
constexpr const char* kPrimitives = R"GDF(
item hex_wand {
    resource { type charges  charges 20  reserve 120  recharge_time 2.2 }
    primary_cast { delivery hitscan  interval 0.15  damage 14 }
    alt_cast { delivery hitscan  burst 3  burst_interval 0.06  interval 0.5  damage 14 }
}
item warden_wand {
    resource { type per_charge  charges 8  reserve 16  recharge_time 0.0625  recharge_start 0.5 }
    primary_cast { delivery stream  channel true  interval 0.0625  range 400  cone_angle 9  damage 6 }
}
item fireball_staff {
    resource { type charges  charges 4  reserve 12  recharge_time 2.8 }
    primary_cast { delivery projectile  interval 1.0  speed 1650  damage 32 }
    alt_cast { delivery projectile  charge_time 1.2  telegraph true  charges_used 2  speed 1100  damage 32 }
}
item stormcaller_staff {
    resource { type charges  charges 30  reserve 90  recharge_time 2.5 }
    primary_cast {
        delivery  hitscan
        interval  0.100
        automatic true
        damage    18
        spread    { stand 0.30  crouch 0.20  walk 1.10  run 6.0  air 14.0 }
        drift     "drift/storm"
    }
}
drift "drift/storm" {
    view_punch 0.5
    wander     0.35
    recovery   7.0
    pattern    [ 0 0  0.35 0  0.80 0.05  1.35 0.10  1.95 0.05  2.55 -0.05  3.10 -0.20  3.55 -0.35  3.90 -0.20  4.15 0.15 ]
}
)GDF";

// A caster on the ground that holds the first of `carried`.
struct Fixture {
    ItemTable items;
    std::unique_ptr<SpellTable> spells = std::make_unique<SpellTable>();
    MoveVars vars = move_vars_default();
    SpellCaster caster;
    PlayerSpellState st;
    u32 tick = 100;
    u32 number = 0;

    // `defs`: kPrimitives, or nullptr for the shipped items.
    Fixture(const char* defs, std::initializer_list<const char*> carried) {
        if (defs) {
            items.load_builtin();
            REQUIRE(spells->load_gdf(defs, "cast_primitives.gdf", items).ok());
        } else {
            const std::string text = grim_test::read_source_text("content/defs/items.gdf");
            REQUIRE(items.load_gdf(text, "items.gdf").ok());
            REQUIRE(spells->load_gdf(text, "items.gdf", items).ok());
        }
        CHECK(spells->warnings() == 0);
        caster.slot = 3;
        caster.pm = pmove_spawn_state(Vec3(0, 0, 36.03125f));
        caster.pm.flags |= kPmOnGround;
        for (const char* name : carried) {
            caster.inventory[caster.inventory_count++] = static_cast<u16>(items.find_id(name));
        }
        hold(0);
        spell_state_reset(*spells, caster.inventory, caster.inventory_count, caster.held_index, st);
    }

    void hold(u32 index, u32 deploy_ticks = 0) {
        caster.held_index = static_cast<u8>(index);
        caster.item_speed = items.at(caster.inventory[index]).move_speed;
        caster.item_switch_tick = tick + deploy_ticks;
    }
    const CastDef& cast(u32 k = 0) const { return spells->item(caster.inventory[caster.held_index])->cast[k]; }
    u16 charges() const { return st.charges[caster.held_index]; }

    SpellStepResult step(u16 buttons, u8 fire_fraction = 0, f32 pitch = 0.0f, f32 yaw = 0.0f) {
        UserCmd c{};
        c.command_number = ++number;
        c.tick = tick;
        usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
        c.buttons = buttons;
        c.fire_fraction = fire_fraction;
        SpellStepParams p;
        p.spells = spells.get();
        p.move_vars = &vars;
        p.seed = 0xABCDEF;
        p.tick = tick;
        SpellStepResult r;
        spell_step(p, caster, c, st, &r);
        ++tick;
        return r;
    }
    void wait(u32 ticks) {
        for (u32 i = 0; i < ticks; ++i) step(0);
    }
    // Runs `ticks` ticks with `buttons` held and appends the time of every shot.
    void run(u32 ticks, u16 buttons, std::vector<u64>& times) {
        for (u32 i = 0; i < ticks; ++i) {
            const SpellStepResult r = step(buttons);
            for (u32 k = 0; k < r.shot_count; ++k) times.push_back(r.shots[k].time);
        }
    }
};

f32 angle_between_deg(Vec3 a, Vec3 b) {
    const double d = grim::clamp(grim::dot(a, b), -1.0f, 1.0f);
    return static_cast<f32>(std::acos(d) * 180.0 / 3.14159265358979323846);
}

}  // namespace

TEST_CASE(
    "cast step: a semi-automatic item casts once per press, at the sub-tick of the press, at most every interval") {
    Fixture f(nullptr, {"fireball_staff"});
    const SpellStepResult a = f.step(kButtonCast, 200);
    REQUIRE(a.shot_count == 1);
    CHECK(a.shots[0].delivery == CastDelivery::Projectile);
    CHECK(a.shots[0].time == sub_ticks(f.tick - 1) + 200u);
    CHECK(a.shots[0].predict_id == spell_predict_id(f.number, 3));
    std::vector<u64> times;
    f.run(100, kButtonCast, times);  // holding does not repeat
    CHECK(times.empty());
    CHECK(f.charges() == 3);
    // A press every other tick: at the refire time when a press falls in its tick, else one tick later.
    times.clear();
    for (u32 t = 0; t < 64 * 2; ++t) f.run(1, t % 2 ? kButtonCast : 0, times);
    REQUIRE(times.size() == 3);
    const u32 interval = spell_seconds_to_subticks(0.75f);
    for (u32 i = 1; i < 3; ++i) {
        CHECK(times[i] - times[i - 1] >= interval);
        CHECK(times[i] - times[i - 1] <= interval + kSubTicks);
    }
    // No charge left: a dry fire, and the staff recharges by itself.
    CHECK(f.charges() == 0);
    f.st.recharge_end_tick = 0;
    f.wait(1);
    f.tick += 100;
    CHECK((f.step(kButtonCast).events & kStepDryFire) != 0);
    CHECK(f.st.recharge_end_tick != 0);
}

TEST_CASE("cast step: an automatic cast repeats at the sub-tick interval, recharges when empty and goes on") {
    Fixture f(kPrimitives, {"stormcaller_staff"});
    std::vector<u64> times;
    while (f.charges() > 0) f.run(1, kButtonCast, times);
    REQUIRE(times.size() == 30);
    for (size_t i = 1; i < times.size(); ++i) CHECK(times[i] - times[i - 1] == 1638u);  // 0.1 s = 1638.4 sub-ticks
    // The recharge starts once the refire time passed; holding the trigger casts nothing until it is done.
    bool started = false;
    u32 ticks_recharging = 0;
    SpellStepResult r;
    for (u32 t = 0; t < 64 * 4 && !(r.events & kStepRechargeDone); ++t) {
        CHECK(r.casts == 0);
        r = f.step(kButtonCast);
        started |= (r.events & kStepRechargeStart) != 0;
        if ((r.events & (kStepRecharging | kStepRechargeDone)) == kStepRecharging) ++ticks_recharging;
    }
    CHECK(started);
    CHECK(ticks_recharging == 160);  // 2.5 s
    CHECK(r.casts == 1);             // the refilled staff casts in the same tick
    CHECK(f.charges() == 29);
    CHECK(f.st.reserve[0] == 60);
}

TEST_CASE("cast step: a manual recharge; an item switch cancels it and the deploy blocks casts") {
    Fixture f(nullptr, {"stormcaller_staff", "fireball_staff"});
    f.step(kButtonCast);
    f.wait(40);
    const SpellStepResult r = f.step(kButtonRecharge);
    CHECK((r.events & kStepRechargeStart) != 0);
    CHECK(r.recharge_ticks == 160);
    f.hold(1, 32);
    const SpellStepResult s = f.step(0);
    CHECK((s.events & kStepSwitched) != 0);
    CHECK((s.events & kStepRechargeCancel) != 0);
    CHECK(f.st.recharge_end_tick == 0);
    std::vector<u64> times;
    for (u32 t = 0; t < 31; ++t) f.run(1, t % 2 ? kButtonCast : 0, times);
    CHECK(times.empty());
    f.wait(1);
    CHECK(f.step(kButtonCast).casts == 1);
    f.hold(0);
    f.wait(1);
    CHECK(f.charges() == 9);  // charges stay with their inventory slot
}

TEST_CASE("cast step: a burst, and a charge-up that casts on release or is cancelled") {
    Fixture f(kPrimitives, {"hex_wand", "fireball_staff"});
    std::vector<u64> times;
    f.run(1, kButtonAlt, times);
    f.run(30, 0, times);
    REQUIRE(times.size() == 3);
    CHECK(times[1] - times[0] == spell_seconds_to_subticks(0.06f));
    CHECK(times[2] - times[1] == spell_seconds_to_subticks(0.06f));
    CHECK(f.charges() == 17);

    f.hold(1);
    f.wait(1);
    const SpellStepResult start = f.step(kButtonAlt);
    CHECK((start.events & kStepChargeStart) != 0);
    CHECK(start.charge_ticks == 77);  // 1.2 s
    for (int t = 0; t < 30; ++t) CHECK((f.step(kButtonAlt).events & kStepCharging) != 0);
    const SpellStepResult cancel = f.step(0);
    CHECK((cancel.events & kStepChargeCancel) != 0);
    CHECK(cancel.casts == 0);
    for (int t = 0; t < 81; ++t) f.step(kButtonAlt);
    const SpellStepResult cast = f.step(0);
    REQUIRE(cast.shot_count == 1);
    CHECK(cast.shots[0].cast == 1);
    CHECK(f.charges() == 2);
}

TEST_CASE("cast step: a channel ticks every interval while held, spends one fuel per tick and needs a press") {
    Fixture f(kPrimitives, {"warden_wand"});
    REQUIRE(f.charges() == 8);
    for (u32 t = 0; t < 32; ++t) {
        const SpellStepResult r = f.step(kButtonCast);
        CAPTURE(t);
        CHECK(r.shot_count == (t % 4 == 0 ? 1u : 0u));
        CHECK((r.events & kStepChanneling) != 0);
        CHECK((r.events & kStepCast) == (t % 4 == 0 ? kStepCast : 0u));
    }
    CHECK(f.charges() == 0);
    // Empty: the channel is over and the refill starts (0.5 s + one charge = 36 ticks).
    const SpellStepResult empty = f.step(kButtonCast);
    CHECK(empty.shot_count == 0);
    CHECK((empty.events & kStepChanneling) == 0);
    CHECK(f.st.recharge_end_tick == f.tick - 1 + 36);
    // Fuel comes back while the trigger stays down, but the channel needs a new press.
    std::vector<u64> times;
    f.run(60, kButtonCast, times);
    CHECK(times.empty());
    CHECK(f.charges() > 0);
    f.wait(1);
    const SpellStepResult again = f.step(kButtonCast);
    CHECK(again.shot_count == 1);
    CHECK((again.events & kStepChanneling) != 0);
    CHECK((f.step(0).events & kStepChanneling) == 0);
}

TEST_CASE("cast step: fuel refills by itself after recharge_start; a press interrupts the refill") {
    Fixture f(kPrimitives, {"warden_wand"});
    std::vector<u64> times;
    f.run(8, kButtonCast, times);  // 2 ticks of fuel
    CHECK(f.charges() == 6);
    u32 start_tick = 0;
    for (u32 t = 0; t < 8 && !start_tick; ++t) {
        if (f.step(0).events & kStepRechargeStart) start_tick = f.tick - 1;
    }
    REQUIRE(start_tick != 0);
    while (f.tick <= start_tick + 36) f.step(0);  // 0.5 s + 1/16 s
    CHECK(f.charges() == 7);
    const SpellStepResult r = f.step(kButtonCast);
    CHECK(r.shot_count == 1);
    CHECK((r.events & kStepRechargeCancel) != 0);
    CHECK(f.charges() == 6);
}

TEST_CASE("cast step: the movement state picks the spread cone; shots are uniform over its disk") {
    Fixture f(nullptr, {"stormcaller_staff"});
    const CastDef& storm = f.cast();
    const f32 item = f.caster.item_speed;
    struct Case {
        SpellMoveState state;
        Vec3 velocity;
        u32 flags;
    };
    const Case cases[] = {
        {SpellMoveState::Stand, Vec3(item * 0.33f, 0, 0), kPmOnGround},
        {SpellMoveState::Crouch, Vec3(item * 0.3f, 0, 0), kPmOnGround | kPmDucked},
        {SpellMoveState::Walk, Vec3(item * 0.52f, 0, 0), kPmOnGround},
        {SpellMoveState::Run, Vec3(item, 0, 0), kPmOnGround},
        {SpellMoveState::Air, Vec3(item, 0, 100), 0},
    };
    for (const Case& c : cases) {
        f.caster.pm.velocity = c.velocity;
        f.caster.pm.flags = c.flags;
        const f32 spread = storm.spread.deg[static_cast<u32>(c.state)];
        const u32 n = 3000;
        double sum = 0.0, max = 0.0;
        u32 inner = 0;
        const PlayerSpellState saved = f.st;
        for (u32 i = 0; i < n; ++i) {
            f.st = saved;
            f.st.set_next_cast(sub_ticks(f.tick));  // can cast now
            f.st.drift_index = 1;                   // drift not settled: no first-cast accuracy
            const SpellStepResult r = f.step(kButtonCast, 0, 10.0f, 30.0f);
            REQUIRE(r.shot_count == 1);
            CHECK_FALSE(r.shots[0].first_cast);
            CHECK(r.shots[0].move_state == c.state);
            const f32 a = angle_between_deg(r.shots[0].dir, r.shots[0].aim);
            sum += a;
            max = a > max ? a : max;
            inner += a <= spread * 0.5f ? 1u : 0u;
        }
        f.st = saved;
        CAPTURE(spread);
        CHECK(max <= spread * 1.001 + 1e-3);
        CHECK(max >= spread * 0.97);
        // Uniform over the disk: mean = 2/3 of the radius, a quarter inside half the radius.
        CHECK(sum / n == doctest::Approx(spread * 2.0 / 3.0).epsilon(0.03));
        CHECK(static_cast<double>(inner) / n == doctest::Approx(0.25).epsilon(0.1));
    }
}

TEST_CASE("cast step: first-cast accuracy: standing, idle and the drift settled") {
    // Hitscan, beam and projectile alike.
    for (const char* item : {"stormcaller_staff", "chain_lightning_tome", "prism_wand"}) {
        CAPTURE(std::string(item));
        Fixture f(nullptr, {item});
        const CastDef& cd = f.cast();
        f.wait(29);
        const SpellStepResult first = f.step(kButtonCast, 0, 5.0f, 45.0f);
        REQUIRE(first.shot_count == 1);
        CHECK(first.shots[0].first_cast);
        CHECK(first.shots[0].spread == doctest::Approx(cd.first_cast_spread));
        f.wait(64 * 3);
        f.caster.pm.velocity = Vec3(f.caster.item_speed, 0, 0);
        const SpellStepResult running = f.step(kButtonCast);
        REQUIRE(running.shot_count == 1);
        CHECK_FALSE(running.shots[0].first_cast);
        CHECK(running.shots[0].spread == doctest::Approx(cd.spread.deg[static_cast<u32>(SpellMoveState::Run)]));
        CHECK(running.shots[0].spread > cd.first_cast_spread + 1.0f);
    }
    // Again as soon as the staff allows: idle long enough, but still drifting.
    Fixture f(nullptr, {"stormcaller_staff"});
    REQUIRE(f.cast().first_cast_idle < f.cast().interval);
    f.step(kButtonCast);
    f.wait(31);
    REQUIRE(f.st.drift_pitch > 0.0f);
    const SpellStepResult unsettled = f.step(kButtonCast);
    REQUIRE(unsettled.shot_count == 1);
    CHECK_FALSE(unsettled.shots[0].first_cast);
    CHECK(unsettled.shots[0].spread == doctest::Approx(f.cast().spread.deg[0]));
    // Recovered: perfect again, and on the crosshair.
    u32 waited = 0;
    for (; (f.st.drift_pitch != 0.0f || f.st.drift_yaw != 0.0f || f.st.drift_index != 0) && waited < 128; ++waited)
        f.step(0);
    REQUIRE(waited < 128);
    const SpellStepResult settled = f.step(kButtonCast, 0, 5.0f, 45.0f);
    REQUIRE(settled.shot_count == 1);
    CHECK(settled.shots[0].first_cast);
    CHECK(settled.shots[0].spread == 0.0f);
    CHECK(angle_between_deg(settled.shots[0].dir, grim::angles_forward(grim::Angles(5.0f, 45.0f, 0.0f))) < 0.01f);
    // A wand without drift casts first-cast shots at its refire rate.
    Fixture wand(nullptr, {"hex_wand"});
    u32 casts = 0;
    for (u32 t = 0; t < 64 * 2; ++t) {
        const SpellStepResult r = wand.step(t % 2 == 0 ? kButtonCast : 0);
        for (u32 i = 0; i < r.shot_count; ++i, ++casts) CHECK(r.shots[i].first_cast);
    }
    CHECK(casts >= 5);
}

TEST_CASE("cast step: casts leave from the camera eye part way through a crouch") {
    Fixture f(nullptr, {"stormcaller_staff"});
    f.caster.pm.view_offset = 6.0f;
    REQUIRE_FALSE(pmove_ducked(f.caster.pm));
    const SpellStepResult r = f.step(kButtonCast);
    REQUIRE(r.shot_count == 1);
    CHECK(grim::bit_equal(r.shots[0].origin, pmove_eye_position(f.caster.pm)));
    CHECK(r.shots[0].origin.z == doctest::Approx(f.caster.pm.origin.z + 6.0f));
}

TEST_CASE("cast step: drift follows its pattern, wanders beyond it and recovers") {
    Fixture f(kPrimitives, {"stormcaller_staff"});
    const DriftPattern* p = f.spells->drift(f.cast().drift);
    REQUIRE(p);
    std::vector<SpellShot> shots;
    while (shots.size() < p->count + 4) {
        const SpellStepResult r = f.step(kButtonCast);
        for (u32 i = 0; i < r.shot_count; ++i) shots.push_back(r.shots[i]);
        REQUIRE(f.tick < 1000);
    }
    for (u32 k = 0; k < p->count; ++k) {
        const grim::Angles a = grim::vec_to_angles(shots[k].aim);
        CAPTURE(k);
        CHECK(-a.pitch == doctest::Approx(p->up[k]).epsilon(0.001).scale(1.0));
        CHECK(-a.yaw == doctest::Approx(p->right[k]).epsilon(0.001).scale(1.0));
    }
    const grim::Angles last = grim::vec_to_angles(shots.back().aim);
    CHECK(grim::abs(-last.pitch - p->up[p->count - 1]) <= 4 * p->wander + 0.01f);
    // The camera shows half of the drift (view_punch 0.5).
    CHECK(f.step(0).punch.x == doctest::Approx(-f.st.drift_pitch * 0.5f));
    // 7 degrees per second once the trigger is released.
    const f32 mag = std::sqrt(f.st.drift_pitch * f.st.drift_pitch + f.st.drift_yaw * f.st.drift_yaw);
    f.wait(static_cast<u32>(mag / 7.0f * 64.0f) + 10);  // + the refire gap before recovery starts
    CHECK(f.st.drift_pitch == 0.0f);
    CHECK(f.st.drift_yaw == 0.0f);
    CHECK(f.st.drift_index == 0);
}

TEST_CASE("cast step: a copy of the state casts identically, as a predicting client does") {
    const auto carried = {"hex_wand", "warden_wand", "fireball_staff", "stormcaller_staff"};
    Fixture server(kPrimitives, carried), client(kPrimitives, carried);  // every kind of cast
    grim::Rng rng(77);
    u32 shots = 0;
    for (int t = 0; t < 4000; ++t) {
        constexpr u16 kButtons[] = {0, kButtonCast, kButtonCast, kButtonAlt, kButtonRecharge, kButtonCast | kButtonAlt};
        const u16 buttons = kButtons[rng.next_below(6)];
        const u8 fraction = static_cast<u8>(rng.next_below(256));
        const f32 pitch = rng.range_f32(-60.0f, 60.0f), yaw = rng.range_f32(0.0f, 360.0f);
        const Vec3 velocity(rng.range_f32(-300.0f, 300.0f), 0.0f, 0.0f);
        const bool on_ground = rng.next_below(5) != 0, switched = rng.next_below(40) == 0;
        const u32 index = rng.next_below(4);
        for (Fixture* f : {&server, &client}) {
            if (switched) f->hold(index, 32);
            f->caster.pm.velocity = velocity;
            f->caster.pm.flags = on_ground ? kPmOnGround : 0u;
        }
        if (t % 200 == 0) {  // full charges again
            const SpellCaster& c = server.caster;
            spell_state_reset(*server.spells, c.inventory, c.inventory_count, c.held_index, server.st);
        }
        client.st = server.st;
        const SpellStepResult a = server.step(buttons, fraction, pitch, yaw);
        const SpellStepResult b = client.step(buttons, fraction, pitch, yaw);
        REQUIRE(grim::bit_equal(server.st, client.st));
        REQUIRE(a.events == b.events);
        REQUIRE(a.shot_count == b.shot_count);
        for (u32 i = 0; i < a.shot_count; ++i, ++shots) {
            CHECK(grim::bit_equal(a.shots[i].dir, b.shots[i].dir));
            CHECK(a.shots[i].time == b.shots[i].time);
            CHECK(a.shots[i].predict_id == b.shots[i].predict_id);
        }
    }
    CHECK(shots > 100);
}

TEST_CASE("projectile trajectory honours the sub-tick launch time") {
    const Vec3 origin(10, 20, 30);
    for (const u32 frac : {0u, 64u, 128u, 255u}) {
        const u64 time = sub_ticks(500, frac);
        const f32 launch = 500.0f + static_cast<f32>(frac) / 256.0f;
        const Trajectory line = projectile_trajectory(origin, Vec3(1, 0, 0), 1650.0f, 0.0f, time);
        CHECK(line.start_tick == 500);
        CHECK(line.type == TrajectoryType::Linear);
        CHECK(grim::length(trajectory_position_at(line, launch) - origin) < 1e-3f);
        CHECK(trajectory_position_at(line, launch + 1.0f).x - origin.x == doctest::Approx(1650.0f / 64.0f));
        const Trajectory arc = projectile_trajectory(origin, grim::normalize(Vec3(1, 0, 1)), 1000.0f, 800.0f, time);
        CHECK(arc.type == TrajectoryType::Gravity);
        CHECK(grim::length(trajectory_position_at(arc, launch) - origin) < 1e-3f);
    }
}

TEST_CASE("cast step: the client's prediction of the zoom follows the server's") {
    Fixture f(nullptr, {"void_lance", "warden_wand"});
    PlayerSpellState predicted = f.st;
    grim::Rng rng(5, 1);
    u32 zoomed = 0;
    u16 buttons = 0;
    for (u32 i = 0; i < 4000; ++i) {
        if (rng.next_below(6) == 0) buttons = static_cast<u16>(buttons ^ kButtonAlt);
        if (rng.next_below(200) == 0) f.hold(1u - f.caster.held_index, 32);
        const ItemSpellDef& def = *f.spells->item(f.caster.inventory[f.caster.held_index]);
        const bool deployed = f.tick >= f.caster.item_switch_tick;
        UserCmd c{};
        c.buttons = buttons;
        // The wand's alt cast would empty it: a recharge is not predicted.
        if (spell_zoom_levels(def) == 0) c.buttons = 0;
        player_predict_zoom(predicted, c, static_cast<u8>(f.caster.held_index + 1u), deployed,
                            static_cast<u8>(spell_zoom_levels(def)));
        f.step(c.buttons);
        REQUIRE(predicted.zoom == f.st.zoom);
        REQUIRE((predicted.flags & ~kSpellFlagLastAlt) == (f.st.flags & ~kSpellFlagLastAlt));
        zoomed += predicted.zoom > 0 ? 1u : 0u;
    }
    CHECK(zoomed > 500);
}

TEST_CASE("cast step: times go on past the 32-bit sub-tick limit of three days on one map") {
    for (const u32 start : {100u, (1u << 24) - 40u, 1u << 24, 1u << 30}) {
        CAPTURE(start);
        Fixture f(nullptr, {"fireball_staff"});
        f.tick = start;
        f.hold(0);
        std::vector<u64> times;
        for (u32 i = 0; i < 3; ++i) {
            const SpellStepResult r = f.step(kButtonCast, 200);
            REQUIRE(r.shot_count == 1);
            times.push_back(r.shots[0].time);
            const Trajectory traj = projectile_trajectory(Vec3(), Vec3(1, 0, 0), 1000.0f, 0.0f, r.shots[0].time);
            CHECK(traj.start_tick == f.tick - 1);
            CHECK(f.step(0).shot_count == 0);
            CHECK(f.step(kButtonCast).shot_count == 0);  // not refired yet
            f.wait(80);
        }
        CHECK(times[0] == sub_ticks(start, 200));
        CHECK(times[2] - times[0] == 2 * 83 * kSubTicks);
    }
}

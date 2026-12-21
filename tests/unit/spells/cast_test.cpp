// The shared cast step: resources, refire, sub-tick casts, bursts, charge-ups,
// spread by movement state, drift, prediction equivalence. The shipped items
// cast once per press; the casts that repeat while held, burst or charge up
// are tested with the definitions of cast_primitives_gdf.h.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <vector>

#include "cast_primitives_gdf.h"
#include "engine/core/bit_equal.h"
#include "engine/core/rng.h"
#include "game/shared/items.h"
#include "game/shared/spell_cast.h"

using namespace game;
using grim::Vec3;

namespace {

struct Fixture {
    ItemTable items;
    SpellTable* spells = nullptr;
    MoveVars vars = move_vars_default();
    SpellCaster caster;
    PlayerSpellState st;
    u32 tick = 100;
    u32 number = 0;

    // `primitives`: the definitions of cast_primitives_gdf.h instead of the built-in (shipped) ones.
    explicit Fixture(bool primitives = false) {
        items.load_builtin();
        spells = new SpellTable;
        if (primitives) {
            REQUIRE(spells->load_gdf(cast_test::kPrimitiveItemsGdf, "cast_primitives.gdf", items).ok());
        } else {
            spells->load_builtin(items);
        }
        caster.slot = 3;
        caster.pm = pmove_spawn_state(Vec3(0, 0, 36.03125f));
        caster.pm.flags |= kPmOnGround;
        caster.inventory_count = static_cast<u8>(sandbox_loadout(items, caster.inventory, kMaxInventory));
        hold("stormcaller_staff");
        spell_state_reset(*spells, caster.inventory, caster.inventory_count, caster.held_index, st);
    }
    ~Fixture() { delete spells; }
    Fixture(const Fixture&) = delete;
    Fixture& operator=(const Fixture&) = delete;

    void hold(const char* name, u32 deploy_ticks = 0) {
        for (u32 i = 0; i < caster.inventory_count; ++i) {
            if (items.at(caster.inventory[i]).name.view() == name) {
                caster.held_index = static_cast<u8>(i);
                caster.item_speed = items.at(caster.inventory[i]).move_speed;
                caster.item_switch_tick = tick + deploy_ticks;
            }
        }
    }
    u32 held() const { return caster.held_index; }

    SpellStepResult step(u16 buttons, u8 fire_fraction = 0, f32 pitch = 0.0f, f32 yaw = 0.0f) {
        UserCmd c{};
        c.command_number = ++number;
        c.tick = tick;
        usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
        c.buttons = buttons;
        c.fire_fraction = fire_fraction;
        SpellStepParams p;
        p.spells = spells;
        p.move_vars = &vars;
        p.seed = 0xABCDEF;
        p.tick = tick;
        SpellStepResult r;
        spell_step(p, caster, c, st, &r);
        ++tick;
        return r;
    }
};

f32 angle_between_deg(Vec3 a, Vec3 b) {
    const double d = grim::clamp(grim::dot(a, b), -1.0f, 1.0f);
    return static_cast<f32>(std::acos(d) * 180.0 / 3.14159265358979323846);
}

}  // namespace

TEST_CASE("cast step: the stormcaller casts once per press, at most every 0.5 s (D-35)") {
    Fixture f;
    CHECK(f.st.charges[f.held()] == 10);
    CHECK(f.st.reserve[f.held()] == 30);
    // Holding the trigger casts once.
    u32 casts = 0;
    u32 first_time = 0;
    for (int t = 0; t < 64 * 2; ++t) {
        const SpellStepResult r = f.step(kButtonCast);
        if (r.shot_count > 0) first_time = r.shots[0].time;
        casts += r.casts;
    }
    CHECK(casts == 1);
    CHECK(f.st.charges[f.held()] == 9);
    // A press every other tick: one cast per 0.5 s (8192 sub-ticks), at the refire time exactly when a
    // press falls in its tick, else one tick later.
    std::vector<u32> times{first_time};
    for (int t = 0; t < 64 * 3 && times.size() < 5; ++t) {
        const SpellStepResult r = f.step((t % 2) == 0 ? kButtonCast : 0);
        for (u32 i = 0; i < r.shot_count; ++i) times.push_back(r.shots[i].time);
    }
    REQUIRE(times.size() == 5);
    for (size_t i = 2; i < times.size(); ++i) {
        CHECK(times[i] - times[i - 1] >= 8192u);
        CHECK(times[i] - times[i - 1] <= 8192u + kSubTicks);
    }
}

TEST_CASE("cast step: a cast that repeats while held: charges, refire in sub-ticks, auto recharge") {
    Fixture f(true);
    CHECK(f.st.charges[f.held()] == 30);
    CHECK(f.st.reserve[f.held()] == 90);
    std::vector<u32> times;
    for (int t = 0; t < 64 * 4 && times.size() < 30; ++t) {
        const SpellStepResult r = f.step(kButtonCast);
        for (u32 i = 0; i < r.shot_count; ++i) times.push_back(r.shots[i].time);
    }
    REQUIRE(times.size() == 30);
    // 0.100 s = 1638.4 sub-ticks -> 1638 between casts.
    for (size_t i = 1; i < times.size(); ++i) CHECK(times[i] - times[i - 1] == 1638u);
    CHECK(f.st.charges[f.held()] == 0);
    // Empty: the recharge starts once the refire time passed; holding the trigger casts nothing.
    bool started = false;
    u32 casts_during = 0, ticks_recharging = 0;
    u32 done_casts = 0;
    for (int t = 0; t < 64 * 4; ++t) {
        const SpellStepResult r = f.step(kButtonCast);
        started |= (r.events & kStepRechargeStart) != 0;
        if (r.events & kStepRechargeDone) {
            done_casts = r.casts;  // the refilled staff casts again in the same tick
            break;
        }
        casts_during += r.casts;
        if (r.events & kStepRecharging) ++ticks_recharging;
    }
    CHECK(started);
    CHECK(casts_during == 0);
    CHECK(ticks_recharging == 160);  // 2.5 s
    CHECK(done_casts == 1);
    CHECK(f.st.charges[f.held()] == 29);
    CHECK(f.st.reserve[f.held()] == 60);
}

TEST_CASE("cast step: manual recharge, item switch cancels it, deploy blocks casts") {
    Fixture f;
    for (int t = 0; t < 40; ++t) f.step(kButtonCast);
    const u16 left = f.st.charges[f.held()];
    CHECK(left == 9);
    f.step(0);
    const SpellStepResult r = f.step(kButtonRecharge);
    CHECK((r.events & kStepRechargeStart) != 0);
    CHECK(r.recharge_ticks == 160);
    // Switch to the fireball staff (deploy 0.5 s): the recharge is cancelled.
    f.hold("fireball_staff", 32);
    const SpellStepResult s = f.step(0);
    CHECK((s.events & kStepSwitched) != 0);
    CHECK((s.events & kStepRechargeCancel) != 0);
    CHECK(f.st.recharge_end_tick == 0);
    // Deploying: no cast for 32 ticks.
    u32 casts = 0;
    for (int t = 0; t < 31; ++t) casts += f.step(t % 2 ? kButtonCast : 0).casts;
    CHECK(casts == 0);
    f.step(0);
    CHECK(f.step(kButtonCast).casts == 1);
    // Charges per inventory slot persist across switches.
    f.hold("stormcaller_staff", 0);
    f.step(0);
    CHECK(f.st.charges[f.held()] == left);
}

TEST_CASE("cast step: semi-automatic fireball, interval and sub-tick press time") {
    Fixture f;
    f.hold("fireball_staff");
    f.step(0);
    const SpellStepResult a = f.step(kButtonCast, 200);
    REQUIRE(a.shot_count == 1);
    CHECK(a.shots[0].delivery == CastDelivery::Projectile);
    CHECK(a.shots[0].time == (f.tick - 1) * kSubTicks + 200u);
    CHECK(a.shots[0].predict_id == spell_predict_id(f.number, 3));
    // Holding does not repeat.
    u32 casts = 0;
    for (int t = 0; t < 100; ++t) casts += f.step(kButtonCast).casts;
    CHECK(casts == 0);
    // Pressing again before 0.75 s does nothing; after it, it casts.
    f.step(0);
    f.tick = (a.shots[0].time + spell_seconds_to_subticks(0.75f)) / kSubTicks - 2;  // just before the refire
    CHECK(f.step(kButtonCast).casts == 0);
    f.step(0);
    f.step(0);
    const SpellStepResult b = f.step(kButtonCast, 0);
    CHECK(b.casts == 1);
    CHECK(f.st.charges[f.held()] == 2);
    // Dry fire at 0 charges, then the auto recharge (2.8 s).
    f.step(0);
    f.tick += 100;
    f.step(kButtonCast);
    f.step(0);
    f.tick += 100;
    f.step(kButtonCast);  // last charge
    f.step(0);
    f.tick += 100;
    const SpellStepResult dry = f.step(kButtonCast);
    CHECK((dry.events & kStepDryFire) != 0);
    CHECK(((dry.events & kStepRechargeStart) != 0 || f.st.recharge_end_tick != 0));
}

TEST_CASE("cast step: no shipped item has an alt cast that bursts or charges up (D-35)") {
    Fixture f;
    // The Hex Wand has no alt; the Fireball Staff's Cinder Bomb casts once per press, on the press.
    const struct {
        const char* name;
        u32 casts;
    } cases[] = {{"hex_wand", 0}, {"fireball_staff", 1}};
    for (const auto& item : cases) {
        INFO(item.name);
        f.hold(item.name);
        f.step(0);
        u32 casts = 0;
        for (int t = 0; t < 100; ++t) casts += f.step(kButtonAlt).casts;
        CHECK((f.step(0).events & kStepChargeCancel) == 0);
        CHECK(casts == item.casts);
    }
}

TEST_CASE("cast step: a burst alt cast and a charge-up cast") {
    Fixture f(true);
    f.hold("hex_wand");
    f.step(0);
    std::vector<u32> times;
    for (int t = 0; t < 30; ++t) {
        const SpellStepResult r = f.step(t == 0 ? kButtonAlt : 0);
        for (u32 i = 0; i < r.shot_count; ++i) times.push_back(r.shots[i].time);
    }
    REQUIRE(times.size() == 3);
    CHECK(times[1] - times[0] == spell_seconds_to_subticks(0.06f));
    CHECK(times[2] - times[1] == spell_seconds_to_subticks(0.06f));
    CHECK(f.st.charges[f.held()] == 17);

    f.hold("fireball_staff");
    f.step(0);
    // Early release cancels.
    const SpellStepResult start = f.step(kButtonAlt);
    CHECK((start.events & kStepChargeStart) != 0);
    CHECK(start.charge_ticks == 77);  // 1.2 s
    for (int t = 0; t < 30; ++t) CHECK((f.step(kButtonAlt).events & kStepCharging) != 0);
    const SpellStepResult cancel = f.step(0);
    CHECK((cancel.events & kStepChargeCancel) != 0);
    CHECK(cancel.casts == 0);
    // A full charge casts the Greater Fireball on release, spending 2 charges.
    f.step(kButtonAlt);
    for (int t = 0; t < 80; ++t) f.step(kButtonAlt);
    const SpellStepResult cast = f.step(0);
    REQUIRE(cast.shot_count == 1);
    CHECK(cast.shots[0].cast == 1);
    CHECK(f.st.charges[f.held()] == 2);
}

TEST_CASE("cast step: movement states and spread cone statistics (seeded)") {
    Fixture f;
    const CastDef& storm = f.spells->item(f.caster.inventory[f.held()])->cast[0];
    struct Case {
        SpellMoveState state;
        Vec3 velocity;
        u32 flags;
    };
    const f32 item = f.caster.item_speed;  // 221
    const Case cases[] = {
        {SpellMoveState::Stand, Vec3(0, 0, 0), kPmOnGround},
        {SpellMoveState::Stand, Vec3(item * 0.33f, 0, 0), kPmOnGround},
        {SpellMoveState::Crouch, Vec3(item * 0.3f, 0, 0), kPmOnGround | kPmDucked},
        {SpellMoveState::Walk, Vec3(item * 0.52f, 0, 0), kPmOnGround},
        {SpellMoveState::Run, Vec3(item, 0, 0), kPmOnGround},
        {SpellMoveState::Air, Vec3(item, 0, 100), 0},
    };
    for (const Case& c : cases) {
        f.caster.pm.velocity = c.velocity;
        f.caster.pm.flags = c.flags;
        CHECK(spell_move_state(f.caster.pm, item, f.vars) == c.state);
        const f32 spread = storm.spread.deg[static_cast<u32>(c.state)];
        const u32 n = 3000;
        double sum = 0.0, max = 0.0;
        u32 inner = 0;
        for (u32 i = 0; i < n; ++i) {
            PlayerSpellState s = f.st;
            s.next_cast_tick = f.tick * kSubTicks;  // can cast now
            s.drift_index = 1;                      // drift not settled: no first-cast accuracy
            s.flags &= static_cast<u8>(~kSpellFlagPrimaryDown);
            PlayerSpellState saved = f.st;
            f.st = s;
            const SpellStepResult r = f.step(kButtonCast, 0, 10.0f, 30.0f);
            f.st = saved;
            REQUIRE(r.shot_count == 1);
            CHECK_FALSE(r.shots[0].first_cast);
            CHECK(r.shots[0].move_state == c.state);
            const f32 a = angle_between_deg(r.shots[0].dir, r.shots[0].aim);
            sum += a;
            max = a > max ? a : max;
            inner += a <= spread * 0.5f ? 1u : 0u;
        }
        INFO("state " << spell_move_state_name(c.state) << " spread " << spread);
        CHECK(max <= spread * 1.001 + 1e-3);
        CHECK(max >= spread * 0.97);
        // Uniform over the disk: mean = 2/3 of the radius, a quarter inside half the radius.
        CHECK(sum / n == doctest::Approx(spread * 2.0 / 3.0).epsilon(0.03));
        CHECK(static_cast<double>(inner) / n == doctest::Approx(0.25).epsilon(0.1));
    }
    // First-cast accuracy: standing still, idle for 0.2 s and the drift settled -> perfectly on target.
    f.caster.pm.velocity = Vec3();
    f.caster.pm.flags = kPmOnGround;
    f.step(0);
    f.tick += 64;
    const SpellStepResult first = f.step(kButtonCast, 0, 5.0f, 45.0f);
    REQUIRE(first.shot_count == 1);
    CHECK(first.shots[0].first_cast);
    CHECK(first.shots[0].spread == 0.0f);
    CHECK(angle_between_deg(first.shots[0].dir, first.shots[0].aim) < 1e-3f);
    // A second bolt as soon as the staff can cast again (0.5 s) is not a first cast: the drift of
    // the first one has not settled yet.
    f.step(0);
    f.tick += 32;
    const SpellStepResult second = f.step(kButtonCast);
    REQUIRE(second.shot_count == 1);
    CHECK_FALSE(second.shots[0].first_cast);
    CHECK(second.shots[0].spread == doctest::Approx(0.30f));
    // Moving cancels first-cast accuracy.
    f.step(0);
    f.tick += 64;
    f.caster.pm.velocity = Vec3(item, 0, 0);
    const SpellStepResult running = f.step(kButtonCast);
    CHECK_FALSE(running.shots[0].first_cast);
    CHECK(running.shots[0].spread == doctest::Approx(6.0f));
}

TEST_CASE("cast step: first-cast accuracy waits for the drift to settle, not only for idle_time") {
    Fixture f;
    const CastDef& storm = f.spells->item(f.caster.inventory[f.held()])->cast[0];
    REQUIRE(storm.first_cast_idle < storm.interval);  // every refire is past idle_time
    const SpellStepResult first = f.step(kButtonCast);
    REQUIRE(first.shot_count == 1);
    CHECK(first.shots[0].first_cast);
    // Cast again at the first sub-tick the staff allows: idle long enough, but still drifting.
    for (u32 i = 0; i < 31; ++i) f.step(0);
    REQUIRE(f.st.drift_pitch > 0.0f);
    const SpellStepResult unsettled = f.step(kButtonCast);
    REQUIRE(unsettled.shot_count == 1);
    CHECK_FALSE(unsettled.shots[0].first_cast);
    CHECK(unsettled.shots[0].spread == doctest::Approx(storm.spread.deg[0]));
    // Wait until the drift has recovered: the next cast is perfect again and on the crosshair.
    u32 waited = 0;
    while ((f.st.drift_pitch != 0.0f || f.st.drift_yaw != 0.0f || f.st.drift_index != 0) && waited < 64 * 2) {
        f.step(0);
        ++waited;
    }
    REQUIRE(waited < 64 * 2);
    const SpellStepResult settled = f.step(kButtonCast, 0, 5.0f, 45.0f);
    REQUIRE(settled.shot_count == 1);
    CHECK(settled.shots[0].first_cast);
    CHECK(settled.shots[0].spread == 0.0f);
    CHECK(angle_between_deg(settled.shots[0].dir, settled.shots[0].aim) < 1e-3f);
    CHECK(angle_between_deg(settled.shots[0].aim, grim::angles_forward(grim::Angles(5.0f, 45.0f, 0.0f))) < 0.01f);
}

TEST_CASE("cast step: a wand without drift casts first-cast shots at its refire rate (idle 0.2 s)") {
    Fixture f;
    f.hold("hex_wand");
    const ItemSpellDef* def = f.spells->item(f.caster.inventory[f.held()]);
    REQUIRE(def);
    REQUIRE(def->item_id == f.caster.inventory[f.held()]);
    const CastDef& wand = def->cast[0];
    REQUIRE(wand.first_cast_idle == doctest::Approx(0.2f));
    REQUIRE(wand.first_cast_idle < wand.interval);
    u32 casts = 0;
    for (u32 t = 0; t < 64 * 2; ++t) {
        const SpellStepResult r = f.step(t % 2 == 0 ? static_cast<u16>(kButtonCast) : u16{0});
        for (u32 i = 0; i < r.shot_count; ++i) {
            CHECK(r.shots[i].first_cast);
            CHECK(r.shots[i].spread == doctest::Approx(wand.first_cast_spread));
            ++casts;
        }
    }
    CHECK(casts >= 5);
}

TEST_CASE("cast step: casts leave from the camera eye while crouching or standing up") {
    Fixture f;
    // Part way through a crouch on the ground: the hull is still standing, the camera is lower.
    f.caster.pm.view_offset = 6.0f;
    REQUIRE_FALSE(pmove_ducked(f.caster.pm));
    const SpellStepResult r = f.step(kButtonCast);
    REQUIRE(r.shot_count == 1);
    CHECK(grim::bit_equal(r.shots[0].origin, pmove_eye_position(f.caster.pm)));
    CHECK(r.shots[0].origin.z == doctest::Approx(f.caster.pm.origin.z + 6.0f));
}

TEST_CASE("cast step: Arcane Drift follows the learnable pattern, then recovers") {
    Fixture f(true);
    const ItemSpellDef* d = f.spells->item(f.caster.inventory[f.held()]);
    const DriftPattern* p = f.spells->drift(d->cast[0].drift);
    REQUIRE(p);
    std::vector<SpellShot> shots;
    for (int t = 0; t < 64 * 3 && shots.size() < 24; ++t) {
        const SpellStepResult r = f.step(kButtonCast, 0, 0.0f, 0.0f);
        for (u32 i = 0; i < r.shot_count; ++i) shots.push_back(r.shots[i]);
    }
    REQUIRE(shots.size() == 24);
    for (u32 k = 0; k < p->count; ++k) {
        const grim::Angles a = grim::vec_to_angles(shots[k].aim);
        INFO("cast " << k);
        CHECK(-a.pitch == doctest::Approx(p->up[k]).epsilon(0.001).scale(1.0));
        CHECK(-a.yaw == doctest::Approx(p->right[k]).epsilon(0.001).scale(1.0));
    }
    // Beyond the pattern: a small seeded wander (bounded by wander per cast).
    const grim::Angles last = grim::vec_to_angles(shots[23].aim);
    CHECK(grim::abs(-last.pitch - p->up[p->count - 1]) <= 4 * p->wander + 0.01f);
    // The camera shows half of the drift (view_punch 0.5).
    const SpellStepResult r = f.step(0);
    CHECK(r.punch.x == doctest::Approx(-f.st.drift_pitch * 0.5f));
    // Recovery: 7 degrees per second once the trigger is released.
    const f32 mag = std::sqrt(f.st.drift_pitch * f.st.drift_pitch + f.st.drift_yaw * f.st.drift_yaw);
    const int need = static_cast<int>(mag / 7.0f * 64.0f) + 10;  // + the refire gap before recovery starts
    for (int t = 0; t < need; ++t) f.step(0);
    CHECK(f.st.drift_pitch == 0.0f);
    CHECK(f.st.drift_yaw == 0.0f);
    CHECK(f.st.drift_index == 0);
}

TEST_CASE("cast step: predicted cast equivalence (same state + command = identical result)") {
    Fixture a(true), b(true);  // every kind of cast
    grim::Rng rng(77);
    constexpr u16 kButtons[] = {0, kButtonCast, kButtonCast, kButtonAlt, kButtonRecharge, kButtonCast | kButtonAlt};
    for (int t = 0; t < 4000; ++t) {
        const u16 buttons = kButtons[rng.next_below(6)];
        const u8 ff = static_cast<u8>(rng.next_below(256));
        const f32 pitch = rng.range_f32(-60.0f, 60.0f);
        const f32 yaw = rng.range_f32(0.0f, 360.0f);
        if (rng.next_below(40) == 0) {
            const char* names[] = {"fireball_staff", "stormcaller_staff", "hex_wand", "dagger"};
            const char* n = names[rng.next_below(4)];
            a.hold(n, 32);
            b.hold(n, 32);
        }
        const Vec3 vel(rng.range_f32(-300.0f, 300.0f), 0.0f, 0.0f);
        a.caster.pm.velocity = b.caster.pm.velocity = vel;
        a.caster.pm.flags = b.caster.pm.flags = rng.next_below(5) == 0 ? 0u : kPmOnGround;
        // b runs from a copy of the replicated state, as a predicting client would.
        PlayerSpellState replicated;
        std::memcpy(&replicated, &a.st, sizeof(replicated));
        b.st = replicated;
        const SpellStepResult ra = a.step(buttons, ff, pitch, yaw);
        const SpellStepResult rb = b.step(buttons, ff, pitch, yaw);
        REQUIRE(grim::bit_equal(a.st, b.st));
        REQUIRE(ra.shot_count == rb.shot_count);
        REQUIRE(ra.events == rb.events);
        for (u32 i = 0; i < ra.shot_count; ++i) {
            CHECK(grim::bit_equal(ra.shots[i].dir, rb.shots[i].dir));
            CHECK(ra.shots[i].time == rb.shots[i].time);
            CHECK(ra.shots[i].predict_id == rb.shots[i].predict_id);
        }
    }
}

TEST_CASE("cast step: a caster built from the replicated PlayerState casts identically") {
    Fixture f;
    PlayerState ps;
    ps.pm = f.caster.pm;
    ps.slot = static_cast<u8>(f.caster.slot);
    ps.alive = 1;
    ps.inventory_count = f.caster.inventory_count;
    ps.held_index = f.caster.held_index;
    for (u32 i = 0; i < kMaxInventory; ++i)
        ps.inventory[i] = i < f.caster.inventory_count ? f.caster.inventory[i] + 1 : 0;
    ps.item_switch_tick = f.caster.item_switch_tick;
    ps.item_move_speed = f.caster.item_speed;
    const SpellCaster c = spell_caster_from_player_state(ps);
    CHECK(c.slot == f.caster.slot);
    CHECK(c.held_index == f.caster.held_index);
    for (u32 i = 0; i < f.caster.inventory_count; ++i) CHECK(c.inventory[i] == f.caster.inventory[i]);
    CHECK(grim::bit_equal(c.pm, f.caster.pm));
    CHECK(c.item_speed == f.caster.item_speed);
}

TEST_CASE("projectile trajectory honours the sub-tick launch time") {
    const Vec3 origin(10, 20, 30), dir(1, 0, 0);
    for (u32 frac : {0u, 64u, 128u, 255u}) {
        const u32 time = 500 * kSubTicks + frac;
        const Trajectory lin = projectile_trajectory(origin, dir, 1650.0f, 0.0f, time);
        CHECK(lin.start_tick == 500);
        CHECK(lin.type == TrajectoryType::Linear);
        const Vec3 at = trajectory_position_at(lin, 500.0f + static_cast<f32>(frac) / 256.0f);
        CHECK(grim::length(at - origin) < 1e-3f);
        const Trajectory grav = projectile_trajectory(origin, grim::normalize(Vec3(1, 0, 1)), 1000.0f, 800.0f, time);
        CHECK(grav.type == TrajectoryType::Gravity);
        const f32 tt = 500.0f + static_cast<f32>(frac) / 256.0f;
        CHECK(grim::length(trajectory_position_at(grav, tt) - origin) < 1e-3f);
    }
    // One tick of flight at 1650 u/s = 25.78 u.
    const Trajectory t = projectile_trajectory(origin, dir, 1650.0f, 0.0f, 10 * kSubTicks);
    CHECK(trajectory_position(t, 11).x - origin.x == doctest::Approx(1650.0f / 64.0f));
}

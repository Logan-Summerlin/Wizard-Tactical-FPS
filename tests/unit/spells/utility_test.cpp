// Utilities: throw strengths, thrown flight (bounce, rest, stick, impact, airburst, fuse), the flash table, and their
// interactions: fog extinguishes fire, Thunder parts fog, a Sunburst inside fog blinds only those inside, fire destroys
// wood.
#include <doctest.h>

#include "engine/core/bit_equal.h"
#include "game/shared/projectile.h"
#include "game/shared/thrown.h"
#include "spell_test_util.h"

using namespace game;
using doctest::Approx;
using stest::MapBuilder;
using stest::Vec3;

namespace {

// A room 1024 high; a wood and a stone breakable at +x; a wall slab at -x.
std::vector<u8> utility_map() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 1024));
    b.world_box(Vec3(-700, -200, 0), Vec3(-668, 200, 256));
    b.entity("func_breakable", b.model_box(Vec3(600, -40, 0), Vec3(616, 40, 96)), "material 0; health 500");
    b.entity("func_breakable", b.model_box(Vec3(600, 160, 0), Vec3(616, 240, 96)), "material 2; health 500");
    b.spawn(Vec3(0, 0, 40));
    return b.build();
}

struct World : stest::Sim {
    World() : Sim(utility_map()) {}

    // The first field with `tag`; `count`: how many there are.
    const FieldState* field_of(u8 tag, u32* count = nullptr) const {
        const FieldState* first = nullptr;
        u32 n = 0;
        for (const FieldState& f : sw->fields) {
            if (!f.entity.valid() || !(f.tag & tag)) continue;
            first = first ? first : &f;
            ++n;
        }
        if (count) *count = n;
        return first;
    }
    u32 fields(u8 tag) const {
        u32 n = 0;
        field_of(tag, &n);
        return n;
    }
    // Everybody looks at `target` for a tick (`away`: the other way).
    void all_look_at(Vec3 target, u32 away = kMaxPlayers) {
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (!w->player(slot)) continue;
            look_at(slot, slot == away ? eye(slot) * 2.0f - target : target);
        }
        run();
    }
    const BreakableComponent& breakable(u32 n) const {
        return *w->breakables().get(stest::find_entity(*w, "func_breakable", n));
    }
};

}  // namespace

TEST_CASE("utilities: primary throws long, alt short, both medium; the item leaves the inventory on the release") {
    World t;
    const u32 slot = t.add("thrower", Vec3(0, 0, 40));
    struct Case {
        u16 buttons;
        f32 factor;
    };
    for (const Case c : {Case{kButtonCast, 1.0f}, Case{kButtonAlt, 0.4f}, Case{kButtonCast | kButtonAlt, 0.65f}}) {
        CAPTURE(c.buttons);
        t.give(slot, "fog_scroll");
        const u32 thrown = t.seen[kSpellEvProjectile];
        t.cmds[slot] = stest::cmd(0.0f, -10.0f, 0, 0, c.buttons);
        t.run(4);
        CHECK(t.seen[kSpellEvProjectile] == thrown);
        t.cmds[slot].buttons = 0;
        t.run();
        const GameEvent* ev = t.event(kSpellEvProjectile);
        REQUIRE(ev);
        CHECK(ev->fparam == Approx(750.0f * c.factor));
        CHECK_FALSE(t.owns(slot, "fog_scroll"));
        t.run(64 * 4);
        CHECK(t.fields(kFieldTagFog) == 1);
        t.run(seconds_to_ticks(18.0f));
        CHECK(t.fields(kFieldTagFog) == 0);
    }
}

TEST_CASE("utilities: a thrown body bounces off a floor with friction and comes to rest; stick and impact stop it") {
    World t;
    t.sw->trace.use_live();
    const f32 gravity = t.w->move_vars().gravity;
    ThrownDef def;
    def.fuse = FuseKind::Rest;
    def.bounce = 0.5f;
    const u32 tick = t.w->tick();
    const ThrownBody launched =
        thrown_launch(Vec3(0, 0, 100), grim::normalize(Vec3(1, 0, -1)), 400.0f, Vec3(), gravity, tick * kSubTicks);

    // At the bounce the normal speed is reversed x bounce, the rest x friction.
    ThrownBody body = launched;
    u32 k = tick;
    ThrownEvent ev = ThrownEvent::None;
    Vec3 v_in;
    SpellHit hit;
    for (; k < tick + 64 && ev == ThrownEvent::None; ++k) {
        v_in = trajectory_velocity(body.traj, k);
        ev = thrown_advance(t.sw->trace, def, gravity, body, k, 0, &hit);
    }
    REQUIRE(ev == ThrownEvent::Bounce);
    CHECK(hit.normal.z == Approx(1.0f));
    CHECK(body.bounces == 1);
    const Vec3 v_out = trajectory_velocity(body.traj, k);
    CHECK(v_out.z == Approx(-v_in.z * def.bounce).epsilon(1e-3));
    CHECK(v_out.x == Approx(v_in.x * kThrownFriction).epsilon(1e-3));
    for (; k < tick + 64 * 8 && ev != ThrownEvent::Rest; ++k) {
        ev = thrown_advance(t.sw->trace, def, gravity, body, k, 0, nullptr);
    }
    REQUIRE(ev == ThrownEvent::Rest);
    CHECK(body.resting);
    CHECK(body.origin.z == Approx(kThrownRadius).epsilon(0.05));
    CHECK(body.bounces >= 2);
    CHECK(body.bounces <= kThrownMaxBounces);
    CHECK(thrown_advance(t.sw->trace, def, gravity, body, k, 0, nullptr) == ThrownEvent::None);
    // thrown_simulate (the bots' lineups) lands where the server's flight rests.
    Vec3 landed;
    REQUIRE(thrown_simulate(t.sw->trace, def, gravity, launched, tick, 0, &landed));
    CHECK(grim::bit_equal(landed, body.origin));

    ThrownDef stick = def;
    stick.stick = true;
    ThrownDef impact = def;
    impact.fuse = FuseKind::Impact;
    for (const ThrownDef* d : {&stick, &impact}) {
        ThrownBody b = launched;
        ThrownEvent e = ThrownEvent::None;
        for (u32 j = tick; j < tick + 64 && e == ThrownEvent::None; ++j) {
            e = thrown_advance(t.sw->trace, *d, gravity, b, j, 0, nullptr);
        }
        CHECK(e == (d == &stick ? ThrownEvent::Rest : ThrownEvent::Impact));
        CHECK(b.origin.z == Approx(kThrownRadius).epsilon(0.05));
        CHECK(b.bounces == 0);
    }
}

TEST_CASE("utilities: a fuse goes off 1.6 s after the throw; a flask shatters on impact or bursts in the air") {
    World t;
    const u32 slot = t.add("thrower", Vec3(0, 0, 40));
    t.give(slot, "sunburst_rune");
    t.cmds[slot] = stest::cmd(90.0f, -30.0f, 0, 0, kButtonCast);
    t.run();
    t.cmds[slot].buttons = 0;
    t.run();
    REQUIRE(t.event(kSpellEvProjectile));
    const u32 thrown_tick = t.w->tick() - 1;  // the tick the release ran in
    while (t.seen[kSpellEvExplosion] == 0 && t.w->tick() < thrown_tick + 64 * 3) t.run();
    CHECK(t.w->tick() - thrown_tick == seconds_to_ticks(1.6f));
    CHECK(t.w->projectiles().size() == 0);

    // Against the wall slab the flask shatters, and the pool spills to the floor below.
    t.sw->trace.use_live();
    const CastDef& flask = t.def("dragonfire_flask").cast[0];
    const f32 gravity = projectile_gravity(flask, t.w->move_vars().gravity);
    const ThrownBody at_wall = thrown_launch(Vec3(-400, 0, 200), Vec3(-1, 0, 0), 700.0f, Vec3(), gravity, 0);
    Vec3 burst;
    REQUIRE(thrown_simulate(t.sw->trace, flask.thrown, gravity, at_wall, 0, 0, &burst));
    CHECK(burst.x == Approx(-668.0f + kThrownRadius).epsilon(1e-3));
    CHECK(burst.z > 100.0f);
    t.go_off("dragonfire_flask", burst, Vec3(1, 0, 0));
    const FieldState* pool = t.field_of(kFieldTagFire);
    REQUIRE(pool);
    CHECK(pool->center.z == Approx(0.0f).epsilon(0.1));
    CHECK(pool->radius == 150.0f);
    // Thrown straight up it is still in the air after 2 s and bursts there.
    const ThrownBody up = thrown_launch(Vec3(0, 0, 100), Vec3(0, 0, 1), 800.0f, Vec3(), gravity, 0);
    REQUIRE(thrown_simulate(t.sw->trace, flask.thrown, gravity, up, 0, 0, &burst));
    CHECK(burst.z > 100.0f);
}

TEST_CASE("utilities: the flash angle and distance table") {
    BlindDef b;
    b.enabled = true;  // Sunburst: 4.5 s, range 2048, min_dot -0.2
    struct Row {
        f32 distance, dot, seconds;
    };
    // Full within a quarter of the range and 60 degrees of the view; linear to 0 at the range and
    // at min_dot; under 0.25 s nothing.
    const Row rows[] = {
        {100.0f, 1.0f, 4.5f},     {512.0f, 1.0f, 4.5f},  {1280.0f, 1.0f, 2.25f}, {1900.0f, 1.0f, 0.43359375f},
        {2000.0f, 1.0f, 0.0f},    {2048.0f, 1.0f, 0.0f}, {100.0f, 0.5f, 4.5f},   {100.0f, 0.15f, 2.25f},
        {1280.0f, 0.15f, 1.125f}, {100.0f, -0.2f, 0.0f}, {100.0f, -1.0f, 0.0f},  {0.0f, 1.0f, 4.5f},
    };
    for (const Row& r : rows) {
        INFO("distance " << r.distance << " dot " << r.dot);
        CHECK(spell_flash_duration(b, r.distance, r.dot) == Approx(r.seconds).epsilon(1e-4));
    }
    CHECK(spell_flash_duration(BlindDef(), 100.0f, 1.0f) == 0.0f);

    // In the world: a player facing the burst is blinded for the table's time, one facing away is not.
    World t;
    const u32 facing = t.add("facing", Vec3(-500, 0, 40));
    const u32 away = t.add("away", Vec3(-300, 300, 40));
    const Vec3 burst(0, 0, 8);
    t.all_look_at(burst, away);
    t.go_off("sunburst_rune", Vec3());
    CHECK_FALSE(t.has(away, kStatusBlind));
    REQUIRE(t.has(facing, kStatusBlind));
    const u32* ends = t.p(facing).status_end_tick;
    const f32 seconds = static_cast<f32>(ends[kStatusBlind] - t.w->tick()) * grim::kTickSecondsF;
    const BlindDef& def = t.def("sunburst_rune").cast[0].thrown.blind;
    CHECK(seconds == Approx(spell_flash_duration(def, grim::length(burst - t.eye(facing)), 1.0f)).epsilon(0.02));
    // The whiteout is full until the last second, then fades out.
    const f32 end = static_cast<f32>(ends[kStatusBlind]);
    CHECK(status_blind_whiteout(ends, static_cast<f32>(t.w->tick())) == 1.0f);
    CHECK(status_blind_whiteout(ends, end - 32.0f) == Approx(0.5f));
    CHECK(status_blind_whiteout(ends, end) == 0.0f);
}

TEST_CASE("utilities: fog extinguishes fire, and fire thrown into fog goes out") {
    World t;
    t.go_off("dragonfire_flask", Vec3(0, 0, 0));
    t.go_off("dragonfire_flask", Vec3(0, 600, 0));
    CHECK(t.fields(kFieldTagFire) == 2);
    t.go_off("fog_scroll", Vec3(60, 0, 0));
    CHECK(t.fields(kFieldTagFog) == 1);
    CHECK(t.fields(kFieldTagFire) == 1);
    CHECK(t.field_of(kFieldTagFire)->center.y == 600.0f);
    t.go_off("dragonfire_flask", Vec3(-40, 0, 0));
    CHECK(t.fields(kFieldTagFire) == 1);
    CHECK(t.event(kSpellEvFizzle));
    // When the fog is gone, fire burns there again.
    t.run(seconds_to_ticks(18.0f) + 1);
    CHECK(t.fields(kFieldTagFog) == 0);
    t.go_off("dragonfire_flask", Vec3(-40, 0, 0));
    CHECK(t.fields(kFieldTagFire) == 1);
}

TEST_CASE("utilities: fog blocks sight until Thunder parts it for 3 s") {
    World t;
    t.go_off("fog_scroll", Vec3());
    REQUIRE(t.field_of(kFieldTagFog));
    const EntityHandle cloud = t.field_of(kFieldTagFog)->entity;
    const Vec3 a(-400, 0, 64), b(400, 0, 64);
    CHECK(sv_vision_blocked(*t.w, a, b));
    CHECK_FALSE(sv_vision_blocked(*t.w, a, Vec3(-400, 400, 64)));  // misses the cloud
    t.go_off("thunder_rune", Vec3(300, 0, 0));
    t.run();
    CHECK_FALSE(sv_vision_blocked(*t.w, a, b));
    CHECK((t.w->entity(cloud)->effect_bits & kEfFieldParted) != 0);
    t.run(seconds_to_ticks(3.0f) - 2);
    CHECK_FALSE(sv_vision_blocked(*t.w, a, b));
    t.run(2);
    CHECK(sv_vision_blocked(*t.w, a, b));
    CHECK((t.w->entity(cloud)->effect_bits & kEfFieldParted) == 0);
    // A blast that does not reach the cloud parts nothing.
    t.go_off("thunder_rune", Vec3(-900, -900, 0));
    t.run();
    CHECK(sv_vision_blocked(*t.w, a, b));
}

TEST_CASE("utilities: a Sunburst inside fog blinds only the players inside the cloud") {
    World t;
    const u32 inside = t.add("inside", Vec3(60, 0, 40));
    const u32 outside = t.add("outside", Vec3(-500, 0, 40));
    const u32 behind = t.add("behind", Vec3(500, 0, 40));
    t.go_off("fog_scroll", Vec3());
    t.all_look_at(Vec3(0, 0, 8));
    t.go_off("sunburst_rune", Vec3());
    CHECK(t.has(inside, kStatusBlind));
    CHECK_FALSE(t.has(outside, kStatusBlind));
    CHECK_FALSE(t.has(behind, kStatusBlind));
    // Outside the cloud: players who see the burst are blinded, the cloud hides it from the rest.
    const Vec3 west(-300, 0, 0);
    t.all_look_at(west + Vec3(0, 0, 8));
    t.go_off("sunburst_rune", west);
    CHECK(t.has(outside, kStatusBlind));
    CHECK_FALSE(t.has(behind, kStatusBlind));
}

TEST_CASE("utilities: fire destroys wood breakables, not stone; the pool burns who stands in it") {
    World t;
    t.go_off("thunder_rune", Vec3(560, 0, 0));
    CHECK_FALSE(t.breakable(0).broken);  // only fire breaks wood
    t.go_off("dragonfire_flask", Vec3(560, 100, 0));
    CHECK(t.breakable(0).broken);
    CHECK_FALSE(t.breakable(1).broken);
    const u32 slot = t.add("burning", Vec3(500, 100, 40));
    t.run(64);  // 35 a second every 16 ticks, and Burn
    CHECK(t.health(slot) <= 100.0f - 35.0f);
    CHECK(t.health(slot) >= 100.0f - 35.0f * 1.25f - 8.0f);
    CHECK(t.has(slot, kStatusBurn));
    t.run(seconds_to_ticks(7.0f));
    CHECK(t.fields(kFieldTagFire) == 0);
}

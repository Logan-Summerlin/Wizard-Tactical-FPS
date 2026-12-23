// Utilities (MVP M6; docs/design/utilities.md): the four utilities'
// definitions, throw strengths, thrown flight (bounce, rest, stick, impact,
// airburst, fuse timer), the flash angle and distance table, and every
// interaction of MVP_PLAN 4.2: fog extinguishes fire, Thunder parts fog for
// 3 s, Sunburst inside fog blinds only those inside, fire destroys wood.
#include <doctest.h>

#include "engine/core/bit_equal.h"
#include "game/server/sv_combat.h"
#include "game/shared/effect_events.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"
#include "game/shared/thrown.h"
#include "spell_test_util.h"
#include "test_support.h"

using namespace game;
using stest::MapBuilder;
using stest::Vec3;

namespace {

// A 2048 x 2048 room, 1024 high; a wood and a stone breakable at +x; a wall slab at -x.
std::vector<grim::u8> build_utility_map() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 1024));
    b.world_box(Vec3(-700, -200, 0), Vec3(-668, 200, 256));
    const u32 wood = b.model_box(Vec3(600, -40, 0), Vec3(616, 40, 96));
    const u32 stone = b.model_box(Vec3(600, 160, 0), Vec3(616, 240, 96));
    b.entity(MapBuilder::kv("classname", "func_breakable") + MapBuilder::kv("model", "*" + std::to_string(wood)) +
             MapBuilder::kv("material", "0") + MapBuilder::kv("health", "500"));
    b.entity(MapBuilder::kv("classname", "func_breakable") + MapBuilder::kv("model", "*" + std::to_string(stone)) +
             MapBuilder::kv("material", "2") + MapBuilder::kv("health", "500"));
    b.spawn(Vec3(0, 0, 40), 0.0f);
    return b.build("utility_test", 0x6A6A);
}

// A sandbox world with the game's items (content/defs/items.gdf).
struct World {
    stest::SpellsOn on;
    std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    ItemTable items;
    std::unique_ptr<GameWorld> w;
    SpellWorld* sw = nullptr;
    u32 command = 0;

    World() {
        REQUIRE(items.load_gdf(defs, "items.gdf").ok());
        sv_spells_set_definitions_override(defs);
        GameWorldConfig cfg;
        cfg.items = &items;
        w = stest::make_world(build_utility_map(), cfg, "utility_test");
        sw = sv_spell_world(*w);
        REQUIRE(sw);
    }
    ~World() {
        w.reset();
        sv_spells_set_definitions_override({});
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    const ItemSpellDef& def(const char* name) const {
        const ItemSpellDef* d = sw->spells.item(static_cast<u32>(w->items().find_id(name)));
        REQUIRE(d);
        return *d;
    }
    u32 add(const char* name, Vec3 at) {
        const i32 slot = w->add_player(name, kTeamNone, false);
        REQUIRE(slot >= 0);
        stest::place(*w, static_cast<u32>(slot), at);
        return static_cast<u32>(slot);
    }
    // One tick in which every player looks at `target` (players at `away` look the other way).
    void look_at(Vec3 target, u32 away_slot = kMaxPlayers) {
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = w->player(slot);
            if (!p) continue;
            grim::Angles a = grim::vec_to_angles(target - spell_eye(p->pm));
            if (slot == away_slot) a.yaw += 180.0f;
            UserCmd c = stest::cmd(a.yaw, a.pitch);
            c.command_number = ++command;
            c.tick = w->tick();
            w->set_player_cmd(slot, c);
        }
        w->run_tick();
    }
    void go_off(const char* name, Vec3 at, Vec3 normal = Vec3(0, 0, 1)) {
        combat_go_off(*sw, kNullEntity, kNullEntity, def(name), at, normal);
    }
    u32 fields(u8 tag) const {
        u32 n = 0;
        for (const FieldState& f : sw->fields) n += (f.entity.valid() && (f.tag & tag)) ? 1u : 0u;
        return n;
    }
    const FieldState* field(u8 tag) const {
        for (const FieldState& f : sw->fields) {
            if (f.entity.valid() && (f.tag & tag)) return &f;
        }
        return nullptr;
    }
    bool blind(u32 slot) const { return status_active(w->player(slot)->status_end_tick, kStatusBlind, w->tick()); }
    f32 blind_seconds(u32 slot) const {
        const u32 end = w->player(slot)->status_end_tick[kStatusBlind];
        return end > w->tick() ? static_cast<f32>(end - w->tick()) * grim::kTickSecondsF : 0.0f;
    }
    void run(u32 ticks) {
        for (u32 i = 0; i < ticks; ++i) w->run_tick();
    }
};

// The item's events of `kind` in the last tick.
const GameEvent* spell_event(const GameWorld& w, u8 kind) {
    for (const GameEvent& e : w.events()) {
        if (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kind) return &e;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("utilities: the utilities parse into thrown definitions; later utilities are not executable") {
    World t;
    const CastDef& fog = t.def("fog_scroll").cast[0];
    CHECK(fog.delivery == CastDelivery::Thrown);
    CHECK(cast_executable(fog));
    CHECK(fog.thrown.fuse == FuseKind::Rest);
    CHECK(fog.thrown.field.enabled);
    CHECK(fog.thrown.field.blocks_vision);
    CHECK(fog.thrown.field.tag == kFieldTagFog);
    CHECK(fog.thrown.field.radius == 144.0f);
    CHECK(fog.thrown.field.duration == 18.0f);
    CHECK(fog.thrown.extinguishes == kFieldTagFire);
    CHECK(fog.thrown.strength[0] == 1.0f);
    CHECK(fog.thrown.strength[1] == 0.65f);
    CHECK(fog.thrown.strength[2] == 0.4f);
    CHECK(fog.speed == 750.0f);
    CHECK(fog.gravity == 0.55f);  // x the world's: a long throw reaches about 1,400 u on the flat

    const CastDef& sun = t.def("sunburst_rune").cast[0];
    CHECK(cast_executable(sun));
    CHECK(sun.thrown.fuse == FuseKind::Timer);
    CHECK(sun.thrown.fuse_time == 1.6f);
    CHECK(sun.thrown.blind.enabled);
    CHECK(sun.thrown.blind.max_duration == 4.5f);
    CHECK_FALSE(sun.thrown.field.enabled);

    const CastDef& fire = t.def("dragonfire_flask").cast[0];
    CHECK(cast_executable(fire));
    CHECK(fire.thrown.fuse == FuseKind::Impact);
    CHECK(fire.thrown.airburst == 2.0f);
    CHECK(fire.thrown.field.tag == kFieldTagFire);
    CHECK(fire.thrown.field.dps == 35.0f);
    CHECK(fire.thrown.field.touch_status == kStatusBurn);
    CHECK(fire.thrown.field.touch_seconds == 3.0f);
    CHECK(fire.breaks == kMaterialWood);

    const CastDef& thunder = t.def("thunder_rune").cast[0];
    CHECK(cast_executable(thunder));
    CHECK(thunder.thrown.fuse == FuseKind::Timer);
    CHECK(thunder.splash.enabled);
    CHECK(thunder.splash.radius == 350.0f);
    CHECK(thunder.splash.damage == 98.0f);
    CHECK(thunder.ward_pen == 0.6f);
    CHECK(thunder.thrown.parts_fog == 3.0f);

    // Utilities whose effects belong to later phases are parsed but neither executed nor sold.
    CHECK(t.def("scrying_eye").cast[0].delivery == CastDelivery::Thrown);
    CHECK_FALSE(cast_executable(t.def("scrying_eye").cast[0]));
    // The Rime Rune is real since arsenal v2 stage B (2.8): a slowing, grounding frost field.
    const CastDef& rime = t.def("rime_rune").cast[0];
    CHECK(cast_executable(rime));
    CHECK(rime.thrown.field.slow);
    CHECK(rime.thrown.field.no_jump);
    CHECK(rime.thrown.field.tag == kFieldTagFrost);
    CHECK(rime.thrown.extinguishes == kFieldTagFire);
    // The Grave Bell (MVP M8): rests, then raises two skeletons that advance 1,500 u.
    const CastDef& bell = t.def("grave_bell").cast[0];
    CHECK(cast_executable(bell));
    CHECK(bell.thrown.fuse == FuseKind::Rest);
    CHECK(bell.thrown.summon.enabled);
    CHECK(bell.thrown.summon.minion.view() == "skeleton");
    CHECK(bell.thrown.summon.count == 2);
    CHECK(bell.thrown.summon.lifetime == 20.0f);
    CHECK(bell.thrown.summon.advance == 1500.0f);
}

TEST_CASE("utilities: primary throws long, alt short, both medium; the item leaves the inventory") {
    CHECK(spell_throw_strength(true, false) == ThrowStrength::Long);
    CHECK(spell_throw_strength(false, true) == ThrowStrength::Short);
    CHECK(spell_throw_strength(true, true) == ThrowStrength::Medium);

    World t;
    const u32 slot = t.add("thrower", Vec3(0, 0, 40));
    const u16 fog = static_cast<u16>(t.w->items().find_id("fog_scroll"));
    struct Case {
        u16 buttons;
        f32 factor;
    };
    for (const Case c : {Case{kButtonCast, 1.0f}, Case{kButtonAlt, 0.4f}, Case{kButtonCast | kButtonAlt, 0.65f}}) {
        INFO("buttons " << c.buttons);
        REQUIRE(t.w->add_inventory_item(slot, fog) >= 0);
        REQUIRE(stest::select_item(*t.w, static_cast<i32>(slot), "fog_scroll"));
        // Wind up for a few ticks, then release: the throw leaves on the release.
        for (int i = 0; i < 4; ++i) {
            stest::tick(*t.w, static_cast<i32>(slot), stest::cmd(0.0f, -10.0f, 0, 0, c.buttons));
            CHECK(stest::count_spell_events(*t.w, kSpellEvProjectile) == 0);
        }
        stest::tick(*t.w, static_cast<i32>(slot), stest::cmd(0.0f, -10.0f));
        const GameEvent* ev = spell_event(*t.w, kSpellEvProjectile);
        REQUIRE(ev);
        CHECK(ev->fparam == doctest::Approx(750.0f * c.factor));
        CHECK(t.w->find_inventory_item(slot, fog) < 0);
        // Let it land and bloom; clear the field for the next throw.
        t.run(64 * 4);
        CHECK(t.fields(kFieldTagFog) == 1);
        for (FieldState& f : t.sw->fields) {
            if (f.entity.valid()) f.end_tick = t.w->tick();
        }
        t.run(1);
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
    const Vec3 dir = grim::normalize(Vec3(1.0f, 0.0f, -1.0f));
    const u32 tick = t.w->tick();
    ThrownBody body = thrown_launch(Vec3(0, 0, 100), dir, 400.0f, Vec3(), gravity, tick * kSubTicks);

    // Flies until the floor, then bounces: the normal speed reversed x bounce, the rest x friction.
    u32 k = tick;
    ThrownEvent ev = ThrownEvent::None;
    Vec3 v_in;
    SpellHit hit;
    for (; k < tick + 64 && ev == ThrownEvent::None; ++k) {
        v_in = trajectory_velocity(body.traj, k);
        ev = thrown_advance(t.sw->trace, def, gravity, body, k, 0, &hit);
    }
    REQUIRE(ev == ThrownEvent::Bounce);
    CHECK(hit.normal.z == doctest::Approx(1.0f));
    CHECK(body.bounces == 1);
    const Vec3 v_out = trajectory_velocity(body.traj, k);
    CHECK(v_out.z == doctest::Approx(-v_in.z * def.bounce).epsilon(1e-3));
    CHECK(v_out.x == doctest::Approx(v_in.x * kThrownFriction).epsilon(1e-3));
    // It keeps bouncing lower until it rests on the floor.
    for (; k < tick + 64 * 8 && ev != ThrownEvent::Rest; ++k)
        ev = thrown_advance(t.sw->trace, def, gravity, body, k, 0, nullptr);
    REQUIRE(ev == ThrownEvent::Rest);
    CHECK(body.resting);
    CHECK(body.origin.z == doctest::Approx(kThrownRadius).epsilon(0.05));
    CHECK(body.bounces >= 2);
    CHECK(body.bounces <= kThrownMaxBounces);
    CHECK(thrown_advance(t.sw->trace, def, gravity, body, k, 0, nullptr) == ThrownEvent::None);

    // `stick` stops it where it first hits; an impact fuse reports the impact.
    ThrownDef stick = def;
    stick.stick = true;
    ThrownDef impact = def;
    impact.fuse = FuseKind::Impact;
    for (const ThrownDef* d : {&stick, &impact}) {
        ThrownBody b = thrown_launch(Vec3(0, 0, 100), dir, 400.0f, Vec3(), gravity, tick * kSubTicks);
        ThrownEvent e = ThrownEvent::None;
        for (u32 j = tick; j < tick + 64 && e == ThrownEvent::None; ++j)
            e = thrown_advance(t.sw->trace, *d, gravity, b, j, 0, nullptr);
        CHECK(e == (d == &stick ? ThrownEvent::Rest : ThrownEvent::Impact));
        CHECK(b.origin.z == doctest::Approx(kThrownRadius).epsilon(0.05));
        CHECK(b.bounces == 0);
    }

    // thrown_simulate (the bots' lineups) lands where the server's flight rests.
    ThrownBody again = thrown_launch(Vec3(0, 0, 100), dir, 400.0f, Vec3(), gravity, tick * kSubTicks);
    Vec3 landed;
    REQUIRE(thrown_simulate(t.sw->trace, def, gravity, again, tick, 0, &landed));
    CHECK(grim::bit_equal(landed, body.origin));
}

TEST_CASE("utilities: a fuse goes off 1.6 s after the throw; a flask shatters on impact or bursts in the air") {
    World t;
    const u32 slot = t.add("thrower", Vec3(0, 0, 40));
    const u16 rune = static_cast<u16>(t.w->items().find_id("sunburst_rune"));
    REQUIRE(t.w->add_inventory_item(slot, rune) >= 0);
    REQUIRE(stest::select_item(*t.w, static_cast<i32>(slot), "sunburst_rune"));
    stest::tick(*t.w, static_cast<i32>(slot), stest::cmd(90.0f, -30.0f, 0, 0, kButtonCast));
    stest::tick(*t.w, static_cast<i32>(slot), stest::cmd(90.0f, -30.0f));
    REQUIRE(spell_event(*t.w, kSpellEvProjectile));
    const u32 thrown_tick = t.w->tick() - 1;  // the tick the release ran in
    u32 burst_tick = 0;
    for (u32 i = 0; i < 64 * 3 && !burst_tick; ++i) {
        t.w->run_tick();
        if (spell_event(*t.w, kSpellEvExplosion)) burst_tick = t.w->tick();
    }
    REQUIRE(burst_tick);
    // It goes off in the tick that ends 1.6 s after the start of the throw's tick.
    CHECK(burst_tick - thrown_tick == seconds_to_ticks(1.6f));
    CHECK(t.w->projectiles().size() == 0);

    // The flask against the wall slab: it shatters there, and the pool spills to the floor below.
    t.sw->trace.use_live();
    const CastDef& flask = t.def("dragonfire_flask").cast[0];
    const f32 gravity = projectile_gravity(flask, t.w->move_vars().gravity);
    const ThrownBody at_wall = thrown_launch(Vec3(-400, 0, 200), Vec3(-1, 0, 0), 700.0f, Vec3(), gravity, 0);
    Vec3 burst;
    REQUIRE(thrown_simulate(t.sw->trace, flask.thrown, gravity, at_wall, 0, 0, &burst));
    CHECK(burst.x == doctest::Approx(-668.0f + kThrownRadius).epsilon(1e-3));
    CHECK(burst.z > 100.0f);
    t.go_off("dragonfire_flask", burst, Vec3(1, 0, 0));
    const FieldState* pool = t.field(kFieldTagFire);
    REQUIRE(pool);
    CHECK(pool->center.z == doctest::Approx(0.0f).epsilon(0.1));
    CHECK(pool->radius == 150.0f);

    // Straight up under a high ceiling: it is still in the air after 2 s and bursts there.
    ThrownDef high = flask.thrown;
    const ThrownBody up = thrown_launch(Vec3(0, 0, 100), Vec3(0, 0, 1), 800.0f, Vec3(), gravity, 0);
    REQUIRE(thrown_simulate(t.sw->trace, high, gravity, up, 0, 0, &burst));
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
        CHECK(spell_flash_duration(b, r.distance, r.dot) == doctest::Approx(r.seconds).epsilon(1e-4));
    }
    BlindDef off;
    CHECK(spell_flash_duration(off, 100.0f, 1.0f) == 0.0f);

    // In the world: a player facing the burst is blinded for the table's time, one facing away is not.
    World t;
    const u32 facing = t.add("facing", Vec3(-500, 0, 40));
    const u32 away = t.add("away", Vec3(-300, 300, 40));
    const Vec3 at(0, 0, 0);
    t.look_at(at + Vec3(0, 0, 8), away);
    t.go_off("sunburst_rune", at);
    CHECK(t.blind(facing));
    CHECK_FALSE(t.blind(away));
    const f32 dist = grim::length(at + Vec3(0, 0, 8) - spell_eye(t.w->player(facing)->pm));
    CHECK(t.blind_seconds(facing) ==
          doctest::Approx(spell_flash_duration(t.def("sunburst_rune").cast[0].thrown.blind, dist, 1.0f)).epsilon(0.02));
    // The whiteout is full until the last second, then fades out.
    const u32* ends = t.w->player(facing)->status_end_tick;
    const f32 end = static_cast<f32>(ends[kStatusBlind]);
    CHECK(status_blind_whiteout(ends, static_cast<f32>(t.w->tick())) == 1.0f);
    CHECK(status_blind_whiteout(ends, end - 32.0f) == doctest::Approx(0.5f));
    CHECK(status_blind_whiteout(ends, end) == 0.0f);
}

TEST_CASE("utilities: fog extinguishes fire, and fire thrown into fog goes out") {
    World t;
    // Fire first, then fog over it: the pool goes out; a pool outside the cloud keeps burning.
    t.go_off("dragonfire_flask", Vec3(0, 0, 0));
    t.go_off("dragonfire_flask", Vec3(0, 600, 0));
    CHECK(t.fields(kFieldTagFire) == 2);
    t.go_off("fog_scroll", Vec3(60, 0, 0));
    CHECK(t.fields(kFieldTagFog) == 1);
    CHECK(t.fields(kFieldTagFire) == 1);
    CHECK(t.field(kFieldTagFire)->center.y == 600.0f);

    // Fog first, then fire into it: it fizzles at once.
    t.go_off("dragonfire_flask", Vec3(-40, 0, 0));
    CHECK(t.fields(kFieldTagFire) == 1);
    CHECK(spell_event(*t.w, kSpellEvFizzle) != nullptr);
    // When the fog is gone, fire burns there again.
    t.run(seconds_to_ticks(18.0f) + 1);
    CHECK(t.fields(kFieldTagFog) == 0);
    t.go_off("dragonfire_flask", Vec3(-40, 0, 0));
    CHECK(t.fields(kFieldTagFire) == 1);
}

TEST_CASE("utilities: fog blocks sight until Thunder parts it for 3 s") {
    World t;
    t.go_off("fog_scroll", Vec3(0, 0, 0));
    const FieldState* fog = t.field(kFieldTagFog);
    REQUIRE(fog);
    const EntityHandle cloud = fog->entity;
    const Vec3 a(-400, 0, 64), b(400, 0, 64), past(-400, 400, 64);
    CHECK(sv_vision_blocked(*t.w, a, b));
    CHECK_FALSE(sv_vision_blocked(*t.w, a, past));  // misses the cloud
    // A thunder blast reaching the cloud parts it: sight passes for 3 s, then the fog closes again.
    t.go_off("thunder_rune", Vec3(300, 0, 0));
    t.run(1);
    CHECK_FALSE(sv_vision_blocked(*t.w, a, b));
    CHECK((t.w->entity(cloud)->effect_bits & kEfFieldParted) != 0);
    t.run(seconds_to_ticks(3.0f) - 2);
    CHECK_FALSE(sv_vision_blocked(*t.w, a, b));
    t.run(2);
    CHECK(sv_vision_blocked(*t.w, a, b));
    CHECK((t.w->entity(cloud)->effect_bits & kEfFieldParted) == 0);
    // A blast that does not reach the cloud parts nothing.
    t.go_off("thunder_rune", Vec3(-900, -900, 0));
    t.run(1);
    CHECK(sv_vision_blocked(*t.w, a, b));
}

TEST_CASE("utilities: a Sunburst inside fog blinds only the players inside the cloud") {
    World t;
    const u32 inside = t.add("inside", Vec3(60, 0, 40));
    const u32 outside = t.add("outside", Vec3(-500, 0, 40));
    const u32 behind = t.add("behind", Vec3(500, 0, 40));
    t.go_off("fog_scroll", Vec3(0, 0, 0));
    const Vec3 burst(0, 0, 0);
    t.look_at(burst + Vec3(0, 0, 8));
    t.go_off("sunburst_rune", burst);
    CHECK(t.blind(inside));
    CHECK_FALSE(t.blind(outside));
    CHECK_FALSE(t.blind(behind));

    // Outside the cloud: players who see the burst are blinded, the cloud hides it from the rest.
    for (u32 slot : {inside, outside, behind}) t.w->player(slot)->status_end_tick[kStatusBlind] = 0;
    const Vec3 west(-300, 0, 0);
    t.look_at(west + Vec3(0, 0, 8));
    t.go_off("sunburst_rune", west);
    CHECK(t.blind(outside));
    CHECK_FALSE(t.blind(behind));  // the cloud is between the burst and them
}

TEST_CASE("utilities: fire destroys wood breakables, not stone; the pool burns who stands in it") {
    {
        // A thunder blast does not break wood (only fire does).
        World u;
        u.go_off("thunder_rune", Vec3(560, 0, 0));
        for (u32 i = 0; i < u.w->entities().high_water(); ++i) {
            if (const BreakableComponent* b = u.w->breakables().get(i)) CHECK_FALSE(b->broken);
        }
    }
    World t;
    auto breakable = [&](u8 material) -> const BreakableComponent* {
        for (u32 i = 0; i < t.w->entities().high_water(); ++i) {
            const BreakableComponent* b = t.w->breakables().get(i);
            if (b && b->material == material) return b;
        }
        return nullptr;
    };
    REQUIRE(breakable(0));
    REQUIRE(breakable(2));
    t.go_off("dragonfire_flask", Vec3(560, 100, 0));
    CHECK(breakable(0)->broken);
    CHECK_FALSE(breakable(2)->broken);

    // Standing in the pool: dps 35 every 16 ticks, and Burn.
    const u32 slot = t.add("burning", Vec3(500, 100, 40));
    const f32 before = t.w->player(slot)->health;
    t.run(64);
    const f32 lost = before - t.w->player(slot)->health;
    CHECK(lost >= 35.0f);
    CHECK(lost <= 35.0f * 1.25f + 8.0f);
    // Regression: kStatusBurn is 0, so the field's status is keyed on its seconds.
    CHECK(status_active(t.w->player(slot)->status_end_tick, kStatusBurn, t.w->tick()));
    // The pool ends after 7 s.
    t.run(seconds_to_ticks(7.0f));
    CHECK(t.fields(kFieldTagFire) == 0);
}

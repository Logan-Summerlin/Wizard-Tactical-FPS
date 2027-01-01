// Spells in a GameWorld: the fireball's flight and impact, splash falloff, burn, hit groups, the golden
// state hash of a fight, no allocation per tick, and reloading the definitions.
#include <doctest.h>

#include <cstdio>

#include "engine/core/bit_equal.h"
#include "spell_test_util.h"

using namespace game;
using doctest::Approx;
using stest::MapBuilder;
using stest::Sim;
using stest::Vec3;

namespace {

// The player at (-1000, 0) faces +X; a wall slab at x = 0..32 (y -200..200, z 0..256).
MapBuilder wall_map() {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 768));
    b.world_box(Vec3(0, -200, 0), Vec3(32, 200, 256));
    b.spawn(Vec3(-1000, 0, 40));
    return b;
}

}  // namespace

TEST_CASE("world spells: the fireball flies along its replicated trajectory and explodes on the wall") {
    Sim t(wall_map().build());
    const u32 slot = t.add("caster", Vec3(-1000, 0, 40));
    t.give(slot, "fireball_staff");
    const Vec3 eye = t.eye(slot);
    t.cmds[slot] = stest::cmd(0.0f);
    t.cmds[slot].fire_fraction = 128;
    t.tap(slot, kButtonCast);
    CHECK(t.events(kSpellEvCast) == 1);
    CHECK(t.events(kSpellEvProjectile) == 1);
    CHECK(t.w->events().count_of(GameEventType::Fx) >= 1);
    CHECK(t.w->events().count_of(GameEventType::Sound) >= 1);
    REQUIRE(t.w->projectiles().size() == 1);
    const u32 index = t.w->projectiles().dense_entity(0);
    const ProjectileComponent pc = *t.w->projectiles().get(index);
    CHECK(pc.predict_id == spell_predict_id(t.p(slot).last_cmd.command_number, slot));
    CHECK(pc.traj.type == TrajectoryType::Linear);
    CHECK(pc.radius == 8.0f);
    // It left the eye half way through the cast tick.
    CHECK(grim::length(trajectory_position_at(pc.traj, static_cast<f32>(pc.traj.start_tick) + 0.5f) - eye) < 1e-3f);
    EntityState es;
    REQUIRE(t.w->fill_entity_state(index, es));
    const ConfigStrings& cs = t.w->config_strings();
    CHECK(es.type == static_cast<u8>(EntityType::Projectile));
    CHECK(grim::bit_equal(es.pos, pc.traj));
    CHECK(es.anim_seq == cs.find_fx("fireball"));
    CHECK(es.loop_sound == cs.find_sound("spells/fireball_loop"));
    CHECK(es.anim_cycle == cs.find_fx("ember"));
    CHECK(es.event_type == static_cast<u8>(GameEventType::Spell));
    CHECK(es.event_parm == t.id("fireball_staff") * 2);
    // Each tick the entity sits exactly on the trajectory; it explodes in the first tick that ends beyond the face.
    const f32 face = -8.0f - grim::kDistEpsilon;
    for (int k = 0; k < 64 && t.seen[kSpellEvExplosion] == 0; ++k) {
        CHECK(grim::bit_equal(t.w->entities().at(index).origin, trajectory_position(pc.traj, t.w->tick())));
        CHECK(trajectory_position(pc.traj, t.w->tick()).x < face);
        t.run();
    }
    CHECK(trajectory_position(pc.traj, t.w->tick()).x >= face);
    const GameEvent* e = t.event(kSpellEvExplosion);
    REQUIRE(e);
    CHECK(e->normal.x == Approx(-1.0f));
    CHECK(e->id == cs.find_fx("explosion_fire"));
    CHECK(e->fparam == Approx(160.0f));
    CHECK(grim::length(e->position - Vec3(face, eye.y, eye.z)) < 1e-2f);
    CHECK(t.w->projectiles().size() == 0);
}

TEST_CASE("world spells: splash falloff, line of sight, ward, self damage and knockback") {
    MapBuilder b = wall_map();
    // Around the explosion at (-8, 0, 64); the fourth has a ward, the last stands behind the wall.
    for (const Vec3 at : {Vec3(-40, 0, 40), Vec3(-40, -80, 40), Vec3(-40, 112, 40)}) {
        b.entity_at("info_target_dummy", at, 180.0f, "ward 0");
    }
    b.entity_at("info_target_dummy", Vec3(-40, -160, 40), 180.0f, "ward 1");
    b.entity_at("info_target_dummy", Vec3(80, 0, 40), 180.0f, "ward 0");
    Sim t(b.build());
    const u32 slot = t.add("caster", Vec3(-60, 60, 40));
    t.run();
    const Vec3 center(-8, 0, 64);
    auto falloff = [&](u32 entity) {
        const grim::Bounds box = t.w->entities().at(entity).abs_bounds();
        const Vec3 nearest(grim::clamp(center.x, box.mins.x, box.maxs.x), grim::clamp(center.y, box.mins.y, box.maxs.y),
                           grim::clamp(center.z, box.mins.z, box.maxs.z));
        return radius_damage_falloff(grim::length(center - nearest), 160.0f);
    };
    const f32 self = falloff(t.handle(slot).index());
    const ItemSpellDef& fireball = t.def("fireball_staff");
    combat_explode(*t.sw, t.handle(slot), kNullEntity, fireball, fireball.cast[0], center, Vec3(-1, 0, 0), true);
    for (u32 n = 0; n < 5; ++n) {
        CAPTURE(n);
        const u32 entity = stest::find_entity(*t.w, "info_target_dummy", n);
        const DummyComponent& d = *t.w->dummies().get(entity);
        const f32 raw = n == 4 ? 0.0f : 27.5f * falloff(entity);  // items.gdf: splash 27.5
        CHECK(d.max_health - d.health == Approx(raw * (d.max_ward > 0.0f ? 0.7f : 1.0f)).epsilon(1e-5));
        CHECK(d.max_ward - d.ward == Approx(d.max_ward > 0.0f ? raw * 0.3f * 0.5f : 0.0f).epsilon(1e-5));
    }
    CHECK(100.0f - t.health(slot) == Approx(27.5f * self * 0.45f).epsilon(1e-4));
    CHECK(grim::length(t.p(slot).pm.velocity) == Approx(400.0f * self).epsilon(1e-3));
    CHECK(t.events(kSpellEvExplosion) == 1);
}

TEST_CASE("world spells: two players who kill each other in one tick both die, in any slot; the dead cast nothing") {
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.spawn(Vec3(-200, 0, 40));
    b.spawn(Vec3(200, 0, 40));
    for (const bool same_tick : {true, false}) {
        CAPTURE(same_tick);
        Sim t(b.build());
        const u32 low = t.add("low", Vec3(-200, 0, 40), kTeamWardens);
        const u32 high = t.add("high", Vec3(200, 0, 40), kTeamCovenant);
        t.give(low, "warden_wand");
        t.give(high, "warden_wand");
        t.p(low).health = t.p(high).health = 1.0f;
        t.look_at(low, t.eye(high), kButtonCast);
        t.look_at(high, t.eye(low));
        if (same_tick) t.cmds[high].buttons = kButtonCast;
        t.run();
        u32 deaths = 0;
        for (const GameEvent& e : t.w->events()) deaths += e.type == GameEventType::Kill ? 1u : 0u;
        CHECK(deaths == (same_tick ? 2u : 1u));
        CHECK(t.p(low).alive == !same_tick);
        CHECK(t.p(low).kills == 1);
        CHECK_FALSE(t.p(high).alive);
        CHECK(t.p(high).kills == (same_tick ? 1 : 0));
        if (same_tick) continue;
        // One tick later is too late.
        t.look_at(high, t.eye(low), kButtonCast);
        t.run();
        CHECK(t.p(low).health == 1.0f);
        CHECK(t.events(kSpellEvCast) == 0);
    }
}

TEST_CASE("world spells: a direct fireball burns for 12 over 3 s; bolts hit the aimed hit group of the model boxes") {
    MapBuilder b;
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 512));
    b.spawn(Vec3(-400, 0, 40));
    b.entity("info_target_dummy", "origin 0 0 40; angle 180; health 100000");
    Sim t(b.build());
    const u32 slot = t.add("caster", Vec3(-400, 0, 40));
    const u32 dummy = stest::find_entity(*t.w, "info_target_dummy");
    const DummyComponent& d = *t.w->dummies().get(dummy);
    t.give(slot, "fireball_staff");
    t.look_at(slot, Vec3(0, 0, 50));
    t.tap(slot, kButtonCast);
    while (t.seen[kSpellEvExplosion] == 0 && t.w->tick() < 1000) t.run();
    const f32 after_hit = d.health;
    CHECK(100000.0f - after_hit == Approx(60.0f).epsilon(0.05));  // direct 32.5 + splash 27.5
    t.run(64 * 4);
    CHECK(after_hit - d.health == Approx(12.0f));

    t.give(slot, "stormcaller_staff");
    CharacterHitboxSet set;
    REQUIRE(ServerSpellTraceWorld::live_boxes(*t.w, *t.sw->hitboxes, dummy, set));
    CHECK(set.count == 16);
    struct Aim {
        u32 box;
        u8 group;
        f32 mult;
    };
    for (const Aim& a :
         {Aim{0, kHitHead, 4.0f}, Aim{1, kHitChest, 1.0f}, Aim{3, kHitStomach, 1.25f}, Aim{10, kHitLeg, 0.75f}}) {
        CAPTURE(int(a.group));
        t.look_at(slot, set.boxes[a.box].center);
        t.run(52);  // idle: first-cast accuracy
        t.tap(slot, kButtonCast);
        CHECK(t.w->events().count_of(GameEventType::DamageTaken) == 1);
        for (const GameEvent& e : t.w->events()) {
            if (e.type != GameEventType::DamageTaken) continue;
            CHECK((e.iparam & 0xFF) == a.group);
            CHECK((((e.iparam >> 8) & kDmgEvHeadshot) != 0) == (a.group == kHitHead));
            const f32 distance = grim::length(e.position - t.eye(slot));
            CHECK(e.fparam == Approx(56.0f * spell_falloff(0.98f, distance, 500.0f) * a.mult).epsilon(1e-5));
        }
        CHECK(t.events(kSpellEvTracer) == 1);
        CHECK(t.w->events().count_of(GameEventType::Impact) == 1);
        CHECK(t.events(kSpellEvStatus) == 1);  // Shock is a status of players only; the event is still sent
    }
}

namespace {

// Final state hash of a scripted 12 s spell fight on the range map with the built-in definitions (two casters, lag
// compensation, fireball jumps): the same on every compiler.
constexpr u64 kGoldenSpellHash = 0x8cfb11f974098689ull;

// Two players "a" and "b" fight for 12 s in `w`.
void scripted_fight(GameWorld& w) {
    REQUIRE(w.add_player("a", kTeamNone, false) == 0);
    REQUIRE(w.add_player("b", kTeamNone, false) == 1);
    stest::place(w, 1, Vec3(-1400, 300, 40));
    for (u32 t = 0; t < 64 * 12; ++t) {
        UserCmd a = stest::cmd(-30.0f + static_cast<f32>(t % 60), 1.5f, static_cast<grim::i8>(t % 128 < 64 ? 0 : 60), 0,
                               (t % 40) < 25 ? kButtonCast : 0);
        if (t == 0) a.item_select = 2;
        if (t == 400) a.item_select = 3;
        a.fire_fraction = static_cast<u8>(t * 29);
        UserCmd b = stest::cmd(static_cast<f32>(t % 90) - 45.0f, t % 150 < 20 ? 89.0f : 0.0f, 0, 0,
                               (t % 75) == 3 ? static_cast<u16>(kButtonCast | kButtonJump) : 0);
        if (t == 500) b.buttons |= kButtonAlt;
        a.command_number = b.command_number = t + 1;
        a.tick = w.tick() - 3;  // a client 3 ticks behind
        b.tick = w.tick();
        w.set_player_cmd(0, a);
        w.set_player_cmd(1, b);
        w.run_tick();
    }
}

}  // namespace

TEST_CASE("world spells: cross-compiler determinism (golden state hash)") {
    const stest::SystemsOn systems;
    const auto map = stest::build_range_map();
    const auto golden = stest::make_world(map, GameWorldConfig(), "spike_d_test");
    scripted_fight(*golden);
    char text[32];
    std::snprintf(text, sizeof(text), "0x%016llxull", static_cast<unsigned long long>(golden->state_hash()));
    if (grim_test::g_update_goldens) {
        MESSAGE("scripted spell fight state hash: " << text);
    } else {
        INFO("state hash " << text);
        CHECK(golden->state_hash() == kGoldenSpellHash);
    }
    CHECK(sv_spell_world(*golden)->stats.casts > 10);
    CHECK(sv_spell_world(*golden)->stats.rewinds > 0);
    CHECK(sv_spell_world(*golden)->stats.explosions > 0);
}

TEST_CASE("world spells: casting, projectiles, explosions and lag compensation never allocate per tick") {
    const stest::SystemsOn systems;
    const auto w = stest::make_world(stest::build_range_map());
    REQUIRE(w->add_player("caster", kTeamNone, false) == 0);
    stest::run(*w, 0, UserCmd(), 8);
    u32 allocs = 0;
    for (u32 t = 0; t < 64 * 10; ++t) {
        // A press every 4 ticks: each item casts as often as it can.
        UserCmd c = stest::cmd(-40.0f + static_cast<f32>(t % 80), 1.0f, 0, 0, (t % 4) < 2 ? kButtonCast : 0);
        if (t == 0) c.item_select = 2;    // stormcaller staff
        if (t == 200) c.item_select = 1;  // fireball staff
        if (t == 450) c.item_select = 3;  // hex wand
        if (t % 9 == 0) c.buttons |= kButtonAlt;
        c.fire_fraction = static_cast<u8>(t * 13);
        c.command_number = t + 1;
        c.tick = w->tick() - 4;  // a client 4 ticks behind
        grim::mem_begin_frame();
        w->set_player_cmd(0, c);
        w->run_tick();
        allocs += grim::mem_frame_alloc_count();
    }
    const CombatStats& stats = sv_spell_world(*w)->stats;
    CHECK(stats.casts > 10);
    CHECK(stats.rewinds > 0);
    CHECK(stats.explosions > 0);
    CHECK(allocs == 0);
}

TEST_CASE("world spells: reload_defs: new numbers apply to the running world; a syntax error keeps the built-ins") {
    Sim t(wall_map().build());
    std::string tuned = t.item_text;
    const std::string key = "direct_damage   32.5";
    REQUIRE(tuned.find(key) != std::string::npos);
    tuned.replace(tuned.find(key), key.size(), "direct_damage   70");
    CHECK(sv_spells_reload(*t.w, tuned, "items.gdf (tuned)"));
    CHECK(t.def("fireball_staff").cast[0].damage == Approx(70.0f));
    t.run(10);
    CHECK_FALSE(sv_spells_reload(*t.w, "item fireball_staff { primary_cast { ", "broken.gdf"));
    CHECK(t.def("fireball_staff").cast[0].damage == Approx(32.5f));
    t.run(10);
}

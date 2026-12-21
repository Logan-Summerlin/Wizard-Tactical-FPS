// Spells in a GameWorld: Fireball flight and impact, splash falloff, line of
// sight, self-knockback, burn, hit boxes, events, determinism and demos.
#include <doctest.h>

#include <cstring>

#include "engine/core/bit_equal.h"
#include "engine/core/time.h"
#include "game/server/sv_demo.h"
#include "game/shared/effect_events.h"
#include "game/shared/status.h"
#include "spell_test_util.h"
#include "test_support.h"

using namespace game;
using stest::MapBuilder;
using stest::Vec3;

namespace {

// A 4096 x 2048 room; the player at (-1000, 0) faces +X; a wall slab at x = 0..32 (y -200..200, z 0..256).
std::vector<grim::u8> build_wall_map(bool with_dummies) {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 768));
    b.world_box(Vec3(0, -200, 0), Vec3(32, 200, 256));
    b.spawn(Vec3(-1000, 0, 40), 0.0f);
    if (with_dummies) {
        // Dummies near the wall's front face (x = 0) for splash tests: distances to their hulls
        // from an explosion centre at (-8, 0, 64) are 0, 32, 64, 96, 128, 200 along -Y... placed along y.
        b.dummy(Vec3(-40, 0, 40), 180.0f, 0);
        b.dummy(Vec3(-40, -80, 40), 180.0f, 0);
        b.dummy(Vec3(-40, 112, 40), 180.0f, 0);
        b.dummy(Vec3(-40, -160, 40), 180.0f, 1);
        b.dummy(Vec3(-200, 900, 40), 180.0f, 0);  // out of range
        b.dummy(Vec3(80, 0, 40), 180.0f, 0);      // behind the wall: no line of sight
    }
    return b.build("wall_test", 0x77);
}

PlayerComponent& add_shooter(GameWorld& w, i32* slot_out) {
    const i32 slot = w.add_player("caster", kTeamNone, false);
    REQUIRE(slot >= 0);
    *slot_out = slot;
    return *w.player(static_cast<u32>(slot));
}

}  // namespace

TEST_CASE("world spells: the fireball flies along its replicated trajectory and explodes on the wall") {
    stest::SpellsOn on;
    const auto map = build_wall_map(false);
    auto w = stest::make_world(map);
    REQUIRE(sv_spell_world(*w));
    i32 slot = -1;
    PlayerComponent& p = add_shooter(*w, &slot);
    REQUIRE(stest::select_item(*w, slot, "fireball_staff"));
    for (int i = 0; i < 40; ++i) stest::tick(*w, slot, stest::cmd(0.0f));
    const Vec3 eye = spell_eye(p.pm);
    game::UserCmd c = stest::cmd(0.0f, 0.0f, 0, 0, kButtonCast);
    c.fire_fraction = 128;
    stest::tick(*w, slot, c);
    CHECK(stest::count_spell_events(*w, kSpellEvCast) == 1);
    CHECK(stest::count_spell_events(*w, kSpellEvProjectile) == 1);
    CHECK(w->events().count_of(GameEventType::Fx) >= 1);
    CHECK(w->events().count_of(GameEventType::Sound) >= 1);
    REQUIRE(w->projectiles().size() == 1);
    const u32 index = w->projectiles().dense_entity(0);
    const ProjectileComponent pc = *w->projectiles().get(index);
    CHECK(pc.predict_id ==
          spell_predict_id(w->player(static_cast<u32>(slot))->last_cmd.command_number, static_cast<u32>(slot)));
    CHECK(pc.traj.type == TrajectoryType::Linear);
    CHECK(pc.radius == 8.0f);
    // Sub-tick launch: exactly at the eye half way through the cast tick.
    CHECK(grim::length(trajectory_position_at(pc.traj, static_cast<f32>(pc.traj.start_tick) + 0.5f) - eye) < 1e-3f);
    EntityState es;
    REQUIRE(w->fill_entity_state(index, es));
    CHECK(es.type == static_cast<u8>(EntityType::Projectile));
    CHECK(grim::bit_equal(es.pos, pc.traj));
    CHECK(es.anim_seq == w->config_strings().find_fx("fireball"));
    CHECK(es.loop_sound == w->config_strings().find_sound("spells/fireball_loop"));
    CHECK(es.anim_cycle == w->config_strings().find_fx("ember"));
    CHECK(es.event_type == static_cast<u8>(GameEventType::Spell));
    CHECK(es.event_parm == w->items().find_id("fireball_staff") * 2);
    // Each tick the entity sits exactly on the trajectory until it hits the wall face x = 0.
    bool exploded = false;
    Vec3 center;
    for (int t = 0; t < 64 && !exploded; ++t) {
        const u32 now = w->tick();
        const Vec3 expected = trajectory_position(pc.traj, now);
        if (w->entities().live(index) && w->projectiles().get(index)) {
            CHECK(grim::bit_equal(w->entities().at(index).origin, expected));
        }
        stest::tick(*w, slot, stest::cmd(0.0f));
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kSpellEvExplosion) {
                exploded = true;
                center = e.position;
                CHECK(e.normal.x == doctest::Approx(-1.0f));
                CHECK(e.id == w->config_strings().find_fx("explosion_fire"));
                CHECK(e.fparam == doctest::Approx(160.0f));
            }
        }
    }
    REQUIRE(exploded);
    CHECK(center.x == doctest::Approx(-8.0f - grim::kDistEpsilon).epsilon(1e-4));
    CHECK(center.y == doctest::Approx(eye.y).epsilon(1e-4));
    CHECK(center.z == doctest::Approx(eye.z).epsilon(1e-4));
    CHECK(w->projectiles().size() == 0);
    // It exploded during the first tick whose end position passes the wall face (minus the radius).
    u32 k = pc.traj.start_tick + 1;
    while (trajectory_position(pc.traj, k).x < -8.0f - grim::kDistEpsilon) ++k;
    CHECK(w->tick() == k);
}

TEST_CASE("world spells: splash falloff, line of sight, ward and self damage") {
    stest::SpellsOn on;
    const auto map = build_wall_map(true);
    auto w = stest::make_world(map);
    SpellWorld* sw = sv_spell_world(*w);
    REQUIRE(sw);
    i32 slot = -1;
    PlayerComponent& p = add_shooter(*w, &slot);
    stest::place(*w, static_cast<u32>(slot), Vec3(-60, 60, 40));  // within the splash: self damage + knockback
    stest::tick(*w, slot, stest::cmd(0.0f));
    const ItemSpellDef* fb = sw->spells.item(static_cast<u32>(w->items().find_id("fireball_staff")));
    REQUIRE(fb);
    const CastDef& cd = fb->cast[0];
    const Vec3 center(-8, 0, 64);
    struct Before {
        u32 index;
        f32 health, ward;
        grim::Bounds bounds;
    };
    Before before[8];
    u32 n = 0;
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        if (const DummyComponent* d = w->dummies().get(i))
            before[n++] = {i, d->health, d->ward, w->entities().at(i).abs_bounds()};
    }
    REQUIRE(n == 6);
    const f32 hp0 = p.health;
    const grim::Bounds pb = w->entities().at(w->player_handle(static_cast<u32>(slot)).index()).abs_bounds();
    combat_explode(*sw, w->player_handle(static_cast<u32>(slot)), kNullEntity, *fb, cd, center, Vec3(-1, 0, 0), true);
    auto dist = [&](const grim::Bounds& b) {
        const Vec3 q(grim::clamp(center.x, b.mins.x, b.maxs.x), grim::clamp(center.y, b.mins.y, b.maxs.y),
                     grim::clamp(center.z, b.mins.z, b.maxs.z));
        return grim::length(center - q);
    };
    for (u32 k = 0; k < n; ++k) {
        const DummyComponent* d = w->dummies().get(before[k].index);
        const f32 dd = dist(before[k].bounds);
        const f32 raw = 27.5f * radius_damage_falloff(dd, 160.0f);  // items.gdf: splash 27.5
        const f32 got = before[k].health - d->health;
        INFO("dummy " << before[k].index << " at " << dd << " u");
        const Vec3 origin = w->entities().at(before[k].index).origin;
        if (origin.x > 0.0f) {
            CHECK(got == 0.0f);  // behind the wall
        } else if (d->max_ward > 0.0f) {
            CHECK(got == doctest::Approx(raw * 0.7f).epsilon(1e-5));
            CHECK(before[k].ward - d->ward == doctest::Approx(raw * 0.3f * 0.5f).epsilon(1e-5));
        } else {
            CHECK(got == doctest::Approx(raw).epsilon(1e-5));
        }
    }
    // The caster: 27.5 x falloff x 0.45 self damage, knockback away from the centre at 400 x falloff.
    const f32 fall = radius_damage_falloff(dist(pb), 160.0f);
    CHECK(hp0 - p.health == doctest::Approx(27.5f * fall * 0.45f).epsilon(1e-4));
    CHECK(grim::length(p.pm.velocity) == doctest::Approx(400.0f * fall).epsilon(1e-3));
    CHECK(stest::count_spell_events(*w, kSpellEvExplosion) == 1);
}

TEST_CASE("world spells: direct fireball hit burns: 12 damage over 3 s") {
    stest::SpellsOn on;
    MapBuilder b;
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 512));
    b.spawn(Vec3(-600, 0, 40), 0.0f);
    b.dummy(Vec3(0, 0, 40), 180.0f, 0, 5.0f);
    b.entity(MapBuilder::kv("classname", "info_target_dummy") + MapBuilder::kv("origin", "0 300 40") +
             MapBuilder::kv("health", "1000"));
    const auto map = b.build("burn_test");
    auto w = stest::make_world(map);
    i32 slot = -1;
    add_shooter(*w, &slot);
    REQUIRE(stest::select_item(*w, slot, "fireball_staff"));
    // Aim at the 1000-health dummy at (0, 300).
    u32 target = 0;
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        if (w->dummies().get(i) && w->dummies().get(i)->max_health > 500.0f) target = i;
    }
    REQUIRE(target);
    const Vec3 eye = spell_eye(w->player(static_cast<u32>(slot))->pm);
    const grim::Angles a = grim::vec_to_angles(w->entities().at(target).origin + Vec3(0, 0, 10) - eye);
    stest::tick(*w, slot, stest::cmd(a.yaw, a.pitch, 0, 0, kButtonCast));
    f32 after_hit = 0.0f;
    u32 hit_tick = 0;
    for (int t = 0; t < 64 * 5; ++t) {
        stest::tick(*w, slot, stest::cmd(a.yaw, a.pitch));
        const DummyComponent* d = w->dummies().get(target);
        if (!hit_tick && d->health < 1000.0f) {
            hit_tick = w->tick();
            after_hit = d->health;
        }
    }
    REQUIRE(hit_tick);
    CHECK(1000.0f - after_hit == doctest::Approx(60.0f).epsilon(0.05));  // direct 32.5 + splash 27.5
    CHECK(after_hit - w->dummies().get(target)->health == doctest::Approx(12.0f));
}

TEST_CASE("world spells: stormcaller bolts hit the aimed hit group of the model boxes") {
    stest::SpellsOn on;
    MapBuilder b;
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 512));
    b.spawn(Vec3(-400, 0, 40), 0.0f);
    b.entity(MapBuilder::kv("classname", "info_target_dummy") + MapBuilder::kv("origin", "0 0 40") +
             MapBuilder::kv("angle", "180") + MapBuilder::kv("health", "100000"));
    const auto map = b.build("group_test");
    auto w = stest::make_world(map);
    SpellWorld* sw = sv_spell_world(*w);
    i32 slot = -1;
    add_shooter(*w, &slot);
    REQUIRE(stest::select_item(*w, slot, "stormcaller_staff"));
    u32 dummy = 0;
    for (u32 i = 0; i < w->entities().high_water(); ++i) dummy = w->dummies().get(i) ? i : dummy;
    CharacterHitboxSet set;
    REQUIRE(ServerSpellTraceWorld::live_boxes(*w, *sw->hitboxes, dummy, set));
    CHECK(set.count == 16);
    const u32 boxes[] = {0, 1, 3, 10};
    const u8 groups[] = {kHitHead, kHitChest, kHitStomach, kHitLeg};
    const f32 mult[] = {4.0f, 1.0f, 1.25f, 0.75f};
    for (u32 k = 0; k < 4; ++k) {
        const Vec3 eye = spell_eye(w->player(static_cast<u32>(slot))->pm);
        const grim::Angles a = grim::vec_to_angles(set.boxes[boxes[k]].center - eye);
        for (int t = 0; t < 52; ++t) stest::tick(*w, slot, stest::cmd(a.yaw, a.pitch));  // idle: first-cast accuracy
        stest::tick(*w, slot, stest::cmd(a.yaw, a.pitch, 0, 0, kButtonCast));
        bool found = false;
        for (const GameEvent& e : w->events()) {
            if (e.type != GameEventType::DamageTaken) continue;
            found = true;
            CHECK((e.iparam & 0xFF) == groups[k]);
            const f32 dist = grim::length(e.position - eye);
            CHECK(e.fparam == doctest::Approx(56.0f * spell_falloff(0.98f, dist, 500.0f) * mult[k]).epsilon(1e-5));
            if (groups[k] == kHitHead) CHECK(((e.iparam >> 8) & kDmgEvHeadshot) != 0);
        }
        CHECK(found);
        CHECK(stest::count_spell_events(*w, kSpellEvTracer) == 1);
        CHECK(w->events().count_of(GameEventType::Impact) == 1);
        // Shock (0.10 s) is a status of players only; the event is still sent.
        CHECK(stest::count_spell_events(*w, kSpellEvStatus) == 1);
    }
}

TEST_CASE("world spells: identical inputs give identical states, demos replay deterministically") {
    stest::SpellsOn on;
    const auto map = stest::build_range_map();
    // The recipe of sv_demo.h: restart, add players, open the recorder with the header, attach it.
    auto run = [&](GameWorld& w, std::vector<u64>* hashes) {
        const i32 slot = 0;
        u32 number = 0;
        for (u32 t = 0; t < 64 * 12; ++t) {
            game::UserCmd c = stest::cmd(-30.0f + static_cast<f32>(t % 120) * 0.5f, 2.0f,
                                         static_cast<grim::i8>((t / 64) % 2 ? 127 : 0), 0, 0);
            if ((t % 50) < 30) c.buttons |= kButtonCast;
            if (t == 300) c.item_select = 1;  // fireball staff
            if (t == 600) c.item_select = 2;  // back to the stormcaller
            if ((t % 37) == 0) c.buttons |= kButtonJump;
            c.fire_fraction = static_cast<u8>((t * 37) & 0xFF);
            stest::tick(w, slot, c, &number);
            hashes->push_back(w.state_hash());
        }
    };
    auto a = stest::make_world(map, GameWorldConfig(), "spike_d_test");
    auto b = stest::make_world(map, GameWorldConfig(), "spike_d_test");
    std::vector<u64> ha, hb;
    grim::Array<grim::u8> bytes(grim::MemTag::Demo);
    DemoRecorder rec;
    REQUIRE(a->restart(GameWorldConfig()).ok());
    REQUIRE(a->add_player("caster", kTeamNone, false) == 0);
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*a)).ok());
    a->set_recorder(&rec);
    run(*a, &ha);
    a->set_recorder(nullptr);
    REQUIRE(rec.finish(a->state_hash()));
    REQUIRE(b->add_player("caster", kTeamNone, false) == 0);
    run(*b, &hb);
    REQUIRE(ha.size() == hb.size());
    u32 differ = 0;
    for (size_t i = 0; i < ha.size(); ++i) differ += ha[i] != hb[i] ? 1u : 0u;
    CHECK(differ == 0);
    const SpellWorld* sa = sv_spell_world(*a);
    REQUIRE(sa);
    CHECK(sa->stats.casts > 10);
    CHECK(sa->stats.character_hits + sa->stats.world_hits > 10);
    // Replay the demo in a third world.
    auto c = stest::make_world(map, GameWorldConfig(), "spike_d_test");
    DemoPlayback play;
    REQUIRE(play.begin(*c, grim::Span<const grim::u8>(bytes.data(), bytes.size()), GameWorldConfig()).ok());
    DemoPlayback::Step step = DemoPlayback::Step::Tick;
    while ((step = play.step()) == DemoPlayback::Step::Tick) {
    }
    if (step == DemoPlayback::Step::Error) FAIL_CHECK(play.error().error().message);
    const DemoPlaybackReport r = play.report();
    play.end();
    CHECK(r.complete);
    CHECK(r.mismatches == 0);
    CHECK(r.final_hash == r.recorded_final_hash);
    CHECK(r.ticks == 64 * 12);
}

TEST_CASE("world spells: casting, projectiles, explosions and lag compensation never allocate per tick") {
    stest::SpellsOn on;
    const auto map = stest::build_range_map();
    auto w = stest::make_world(map);
    const i32 slot = w->add_player("caster", kTeamNone, false);
    REQUIRE(slot == 0);
    for (int t = 0; t < 8; ++t) stest::tick(*w, slot, stest::cmd(0.0f));
    u32 allocs = 0;
    u32 number = 1000;
    for (u32 t = 0; t < 64 * 10; ++t) {
        // A press every 4 ticks: each item casts as often as it can.
        game::UserCmd c = stest::cmd(-40.0f + static_cast<f32>(t % 80), 1.0f, 0, 0, (t % 4) < 2 ? kButtonCast : 0);
        if (t == 0) c.item_select = 2;    // stormcaller staff
        if (t == 200) c.item_select = 1;  // fireball staff
        if (t == 450) c.item_select = 3;  // hex wand
        if (t % 9 == 0) c.buttons |= kButtonAlt;
        c.interp_ticks = 4;  // human player: lag compensation rewinds
        c.fire_fraction = static_cast<u8>(t * 13);
        grim::mem_begin_frame();
        stest::tick(*w, slot, c, &number);
        allocs += grim::mem_frame_alloc_count();
    }
    const SpellWorld* sw = sv_spell_world(*w);
    REQUIRE(sw);
    CHECK(sw->stats.casts > 10);
    CHECK(sw->stats.rewinds > 0);
    CHECK(sw->stats.explosions > 0);
    CHECK(allocs == 0);
}

TEST_CASE("world spells: tick cost with 10 casting players (informational)") {
    stest::SpellsOn on;
    const auto map = stest::build_range_map(3.0f);
    auto w = stest::make_world(map);
    i32 slots[10];
    for (int i = 0; i < 10; ++i) {
        slots[i] = w->add_player("caster", kTeamNone, false);
        REQUIRE(slots[i] >= 0);
        stest::place(*w, static_cast<u32>(slots[i]), Vec3(-1500.0f, -400.0f + 80.0f * static_cast<f32>(i), 40.0f));
    }
    u32 numbers[10] = {};
    const u32 ticks = 64 * 10;
    const grim::f64 t0 = grim::time_seconds();
    for (u32 t = 0; t < ticks; ++t) {
        for (int i = 0; i < 10; ++i) {
            // Stormcallers press as fast as the staff casts; fireball casters once per 70 ticks.
            const u16 b = ((i % 2) == 0 ? (t % 4) < 2 : (t % 70) < 2) ? kButtonCast : 0;
            game::UserCmd c = stest::cmd(-35.0f + static_cast<f32>((t + 7 * static_cast<u32>(i)) % 70), 1.0f, 0, 0, b);
            if (t == 0) c.item_select = (i % 2) ? 1 : 2;  // half fireballs, half stormcallers
            c.command_number = ++numbers[i];
            c.tick = w->tick();
            c.interp_ticks = 2;
            w->set_player_cmd(static_cast<u32>(slots[i]), c);
        }
        w->run_tick();
    }
    const grim::f64 ms = (grim::time_seconds() - t0) * 1000.0 / ticks;
    const SpellWorld* sw = sv_spell_world(*w);
    MESSAGE("10 casting players: " << ms << " ms per tick (" << sw->stats.casts << " casts, " << sw->stats.projectiles
                                   << " projectiles, " << sw->stats.rewinds << " rewinds, " << sw->stats.character_hits
                                   << " character hits)");
    // Informational only: wall-clock budgets are not asserted in unit tests
    // (ADR-0012: performance gates run on the hardware lab; sanitizer and
    // shared CI runners make timings meaningless). The 2 ms tick budget of
    // PROJECT_PLAN 5.4 is tracked by the grim_bench benchmarks instead.
}

namespace {

// Final state hash of a scripted 12 s spell fight on the range map (two casters, every
// primitive, lag compensation, fireball jumps). The same value on GCC, Clang and MSVC proves
// cross-compiler determinism; update only with a reviewed behaviour change
// (grim_tests_spells --update-goldens prints the new value).
constexpr u64 kGoldenSpellHash = 0x9bcbd792dc9bd993ull;

u64 scripted_fight_hash() {
    const auto map = stest::build_range_map();
    auto w = stest::make_world(map, GameWorldConfig(), "spike_d_test");
    const i32 a = w->add_player("a", kTeamNone, false);
    const i32 b = w->add_player("b", kTeamNone, false);
    stest::place(*w, static_cast<u32>(b), Vec3(-1400, 300, 40));
    u32 na = 0, nb = 0;
    for (u32 t = 0; t < 64 * 12; ++t) {
        game::UserCmd ca = stest::cmd(-30.0f + static_cast<f32>(t % 60), 1.5f,
                                      static_cast<grim::i8>(t % 128 < 64 ? 0 : 60), 0, (t % 40) < 25 ? kButtonCast : 0);
        if (t == 0) ca.item_select = 2;
        if (t == 400) ca.item_select = 3;
        ca.fire_fraction = static_cast<u8>(t * 29);
        ca.interp_ticks = 3;
        game::UserCmd cb = stest::cmd(static_cast<f32>(t % 90) - 45.0f, t % 150 < 20 ? 89.0f : 0.0f, 0, 0,
                                      (t % 75) == 3 ? static_cast<u16>(kButtonCast | kButtonJump) : 0);
        if (t == 500) cb.buttons |= kButtonAlt;
        ca.command_number = ++na;
        cb.command_number = ++nb;
        ca.tick = cb.tick = w->tick();
        w->set_player_cmd(static_cast<u32>(a), ca);
        w->set_player_cmd(static_cast<u32>(b), cb);
        w->run_tick();
    }
    return w->state_hash();
}

}  // namespace

TEST_CASE("world spells: cross-compiler determinism (golden state hash)") {
    stest::SpellsOn on;
    const u64 h1 = scripted_fight_hash();
    const u64 h2 = scripted_fight_hash();
    CHECK(h1 == h2);
    char text[32];
    std::snprintf(text, sizeof(text), "0x%016llxull", static_cast<unsigned long long>(h1));
    if (grim_test::g_update_goldens || kGoldenSpellHash == 0) {
        MESSAGE("scripted spell fight state hash: " << text);
    } else {
        INFO("state hash " << text);
        CHECK(h1 == kGoldenSpellHash);
    }
}

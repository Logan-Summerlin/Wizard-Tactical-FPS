// Damage model numbers (PROJECT_PLAN 9.6): hit groups, wards, penetration,
// hood, ward break, self/friendly scaling, fall damage, radius damage,
// knockback and tagging, through the pure functions and the world.
#include <doctest.h>

#include <limits>

#include "game/server/game_system.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

TEST_CASE("damage: hit group multipliers") {
    CHECK(hit_group_multiplier(kHitHead, 0.0f) == 4.0f);
    CHECK(hit_group_multiplier(kHitHead, 3.0f) == 3.0f);
    CHECK(hit_group_multiplier(kHitHead, 1.5f) == 1.5f);
    CHECK(hit_group_multiplier(kHitChest, 4.0f) == 1.0f);
    CHECK(hit_group_multiplier(kHitArm, 0.0f) == 1.0f);
    CHECK(hit_group_multiplier(kHitStomach, 0.0f) == 1.25f);
    CHECK(hit_group_multiplier(kHitLeg, 0.0f) == 0.75f);
    CHECK(hit_group_multiplier(kHitGeneric, 4.0f) == 1.0f);
}

TEST_CASE("damage: ward with penetration (PROJECT_PLAN 9.6 rule)") {
    SUBCASE("no ward: everything to health") {
        f32 hp = 100.0f, ward = 0.0f;
        const DamageResult r = damage_apply_ward(36.0f, kHitChest, 0.775f, false, &hp, &ward);
        CHECK(r.to_health == 36.0f);
        CHECK(hp == 64.0f);
        CHECK_FALSE(r.ward_hit);
    }
    SUBCASE("stormcaller body hit on 100 ward: 77.5% passes, ward drains at half rate") {
        f32 hp = 100.0f, ward = 100.0f;
        const DamageResult r = damage_apply_ward(36.0f, kHitChest, 0.775f, false, &hp, &ward);
        // absorbed = 36 * 0.225 = 8.1, ward cost = 4.05, health = 36 - 8.1 = 27.9
        CHECK(r.absorbed == doctest::Approx(8.1f));
        CHECK(r.to_ward == doctest::Approx(4.05f));
        CHECK(r.to_health == doctest::Approx(27.9f));
        CHECK(hp == doctest::Approx(72.1f));
        CHECK(ward == doctest::Approx(95.95f));
        CHECK(r.ward_hit);
        CHECK_FALSE(r.ward_broke);
    }
    SUBCASE("head hits bypass a ward without hood") {
        f32 hp = 100.0f, ward = 100.0f;
        const DamageResult r = damage_apply_ward(144.0f, kHitHead, 0.775f, false, &hp, &ward);
        CHECK(r.to_health == 144.0f);
        CHECK(ward == 100.0f);
        CHECK(r.killed);
    }
    SUBCASE("the hood covers the head") {
        f32 hp = 100.0f, ward = 100.0f;
        const DamageResult r = damage_apply_ward(144.0f, kHitHead, 0.775f, true, &hp, &ward);
        CHECK(r.to_health == doctest::Approx(144.0f - 144.0f * 0.225f));  // 111.6: still lethal
        CHECK(r.killed);
        CHECK(ward == doctest::Approx(100.0f - 144.0f * 0.225f * 0.5f));
    }
    SUBCASE("ward breaks mid-hit") {
        f32 hp = 100.0f, ward = 2.0f;
        const DamageResult r = damage_apply_ward(65.0f, kHitChest, 0.0f, false, &hp, &ward);
        // full absorb wanted 65 (cost 32.5) but only 2 ward: absorbs 4.
        CHECK(r.absorbed == doctest::Approx(4.0f));
        CHECK(r.to_health == doctest::Approx(61.0f));
        CHECK(ward == 0.0f);
        CHECK(r.ward_broke);
    }
    SUBCASE("generic area damage is covered by a body ward") {
        f32 hp = 100.0f, ward = 50.0f;
        const DamageResult r = damage_apply_ward(55.0f, kHitGeneric, 0.70f, false, &hp, &ward);
        CHECK(r.to_health == doctest::Approx(55.0f - 55.0f * 0.3f));
    }
    SUBCASE("hostile numbers are sanitised") {
        f32 hp = 100.0f, ward = 10.0f;
        damage_apply_ward(-5.0f, kHitChest, 2.0f, false, &hp, &ward);
        CHECK(hp == 100.0f);
        const DamageResult r = damage_apply_ward(10.0f, kHitChest, std::numeric_limits<f32>::quiet_NaN(), false, &hp, &ward);  // NaN pen
        CHECK(r.to_health == 10.0f);
    }
    CHECK(radius_damage_falloff(0.0f, 160.0f) == 1.0f);
    CHECK(radius_damage_falloff(80.0f, 160.0f) == doctest::Approx(0.5f));
    CHECK(radius_damage_falloff(200.0f, 160.0f) == 0.0f);
    CHECK(radius_damage_falloff(10.0f, 0.0f) == 0.0f);
}

namespace {

// Flat room with two players (slots 0 and 1) and a dummy with a ward + hood.
std::unique_ptr<GameWorld> damage_world(GameRules rules = GameRules()) {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "-512 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "-256 0 40"));
    b.entity(MapBuilder::kv("classname", "info_target_dummy") + MapBuilder::kv("origin", "256 256 40") +
             MapBuilder::kv("ward", "2") + MapBuilder::kv("health", "100") + MapBuilder::kv("respawn", "1"));
    GameWorldConfig cfg;
    cfg.rules = rules;
    cfg.rules.cheats = 1;
    return gtest::make_world(b.build(), cfg);
}

EntityHandle first_dummy(GameWorld& w) {
    for (u32 i = 0; i < w.entities().high_water(); ++i) {
        if (w.dummies().has(i)) return w.entities().handle_of(i);
    }
    return kNullEntity;
}

}  // namespace

TEST_CASE("damage: players, self damage, friendly fire, god, death and respawn") {
    auto w = damage_world();
    const i32 a = w->add_player("alice", kTeamCovenant, false);
    const i32 b = w->add_player("bob", kTeamCovenant, false);
    REQUIRE(a == 0);
    REQUIRE(b == 1);
    const EntityHandle ha = w->player_handle(0);
    const EntityHandle hb = w->player_handle(1);
    w->run_tick();

    SUBCASE("hit groups on a player without ward") {
        DamageInfo info;
        info.amount = 28.0f;  // hex wand
        info.hit_group = kHitStomach;
        info.ward_penetration = 0.47f;
        const DamageResult r = w->apply_damage(hb, info);
        CHECK(r.applied);
        CHECK(r.to_health == doctest::Approx(35.0f));
        CHECK(w->player(1)->health == doctest::Approx(65.0f));
        CHECK(w->events().count_of(GameEventType::DamageTaken) == 1);
        // Tagging slows the victim (pmove tag timer restarted).
        CHECK(w->player(1)->pm.tag_timer > 0.0f);
    }
    SUBCASE("self damage scale (fireball 0.45)") {
        DamageInfo info;
        info.amount = 55.0f;
        info.attacker = ha;
        info.flags = kDamageArea;
        info.self_damage_scale = 0.45f;
        const DamageResult r = w->apply_damage(ha, info);
        CHECK(r.to_health == doctest::Approx(24.75f));  // "about 25 HP" (items.gdf)
    }
    SUBCASE("friendly fire: 33% direct, 50% area, off") {
        DamageInfo info;
        info.amount = 30.0f;
        info.attacker = ha;
        info.hit_group = kHitChest;
        CHECK(w->apply_damage(hb, info).to_health == doctest::Approx(9.9f));
        info.flags = kDamageArea;
        CHECK(w->apply_damage(hb, info).to_health == doctest::Approx(15.0f));
        GameRules r = w->rules();
        r.friendly_fire = 0;
        w->set_rules(r);
        CHECK(w->apply_damage(hb, info).to_health == 0.0f);
        // Enemies take full damage.
        w->player(1)->team = kTeamWardens;
        w->entity(hb)->team = kTeamWardens;
        CHECK(w->apply_damage(hb, info).to_health == doctest::Approx(30.0f));
    }
    SUBCASE("god mode ignores damage, not out-of-bounds") {
        REQUIRE(w->set_player_cheats(1, kEntGod));
        DamageInfo info;
        info.amount = 500.0f;
        CHECK_FALSE(w->apply_damage(hb, info).applied);
        CHECK(w->player(1)->alive);
        info.flags = kDamageIgnoreGod | kDamageInstantKill;
        CHECK(w->apply_damage(hb, info).killed);
        CHECK_FALSE(w->player(1)->alive);
    }
    SUBCASE("death, kill credit, events and respawn after sv_respawn_time") {
        DamageInfo info;
        info.amount = 40.0f;
        info.attacker = ha;
        info.hit_group = kHitHead;
        info.headshot_mult = 4.0f;
        w->player(1)->team = kTeamWardens;
        w->entity(hb)->team = kTeamWardens;
        const DamageResult r = w->apply_damage(hb, info);
        CHECK(r.killed);
        CHECK_FALSE(w->player(1)->alive);
        CHECK(w->player(0)->kills == 1);
        CHECK(w->player(1)->deaths == 1);
        CHECK(w->events().count_of(GameEventType::Kill) == 1);
        CHECK((w->entity(hb)->flags & kEntDead) != 0);
        // Dead players take no damage and are not solid.
        CHECK_FALSE(w->apply_damage(hb, info).applied);
        const u32 respawn = w->player(1)->respawn_tick;
        CHECK(respawn == w->tick() + seconds_to_ticks(w->rules().respawn_time));
        gtest::run(*w, -1, UserCmd{}, respawn - w->tick() + 1);
        CHECK(w->player(1)->alive);
        CHECK(w->player(1)->health == 100.0f);
    }
}

TEST_CASE("damage: training dummy with ward and hood reports hits, dies, respawns") {
    auto w = damage_world();
    const EntityHandle d = first_dummy(*w);
    REQUIRE(d.valid());
    DummyComponent* dc = w->dummies().get(d.index());
    CHECK(dc->ward == 100.0f);
    CHECK(dc->hood);
    DamageInfo info;
    info.amount = 36.0f;
    info.hit_group = kHitHead;
    info.ward_penetration = 0.775f;
    const DamageResult r = w->apply_damage(d, info);
    // Head x4 = 144, hood covers: absorbed 32.4, health 111.6 -> dead.
    CHECK(r.scaled == doctest::Approx(144.0f));
    CHECK(r.to_health == doctest::Approx(111.6f));
    CHECK(r.killed);
    CHECK(dc->dead);
    CHECK(dc->hits == 1);
    CHECK(dc->last_group == kHitHead);
    CHECK(dc->last_raw == doctest::Approx(144.0f));
    // Respawns after its "respawn" key (1 s).
    gtest::run(*w, -1, UserCmd{}, 70);
    CHECK_FALSE(dc->dead);
    CHECK(dc->health == 100.0f);
    CHECK(dc->ward == 100.0f);
}

TEST_CASE("damage: fall damage through pmove (sv_fall_* curve)") {
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 1500));
    b.world_box(Vec3(-512, -512, 0), Vec3(-256, 512, 448));  // a 448-unit tower
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "-384 0 488"));
    auto w = gtest::make_world(b.build());
    REQUIRE(w->add_player("faller", kTeamNone, false) == 0);
    // Walk off the tower east.
    for (u32 i = 0; i < 200 && w->player(0)->alive; ++i) {
        w->set_player_cmd(0, gtest::cmd(0.0f, 0.0f, 127));
        w->run_tick();
        if (w->events().count_of(GameEventType::Land) && w->player(0)->pm.origin.z < 100.0f) break;
    }
    // A 448 drop lands at ~ sqrt(2*800*448) = 847 u/s: (847-580)/(1024-580)*100 = 60 HP.
    CHECK(w->player(0)->alive);
    CHECK(w->player(0)->health < 50.0f);
    CHECK(w->player(0)->health > 30.0f);
    GameRules r = w->rules();
    r.fall_damage = 0;
    w->set_rules(r);
    CHECK(w->rules().fall_damage == 0);
}

TEST_CASE("damage: radius damage, line of sight, self knockback (fireball jumping)") {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.world_box(Vec3(100, -512, 0), Vec3(132, 512, 512));  // a wall at x 100..132
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "0 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "150 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "0 100 40"));
    GameWorldConfig cfg;
    auto w = gtest::make_world(b.build(), cfg);
    REQUIRE(w->add_player("caster", kTeamNone, false) == 0);
    REQUIRE(w->add_player("behind_wall", kTeamNone, false) == 1);
    REQUIRE(w->add_player("near", kTeamNone, false) == 2);
    w->run_tick();
    const Vec3 feet = w->player(0)->pm.origin - Vec3(0, 0, 36);
    GameWorld::RadiusDamage rd;
    rd.center = feet + Vec3(0, 0, 8);
    rd.radius = 160.0f;
    rd.damage = 55.0f;
    rd.knockback = 300.0f;
    rd.self_knockback = 400.0f;
    rd.self_damage_scale = 0.45f;
    rd.ward_penetration = 0.7f;
    rd.attacker = w->player_handle(0);
    rd.type = DamageType::Fire;
    const u32 hit = w->apply_radius_damage(rd);
    CHECK(hit == 2);                                // caster + near; the wall shields slot 1 (in range)
    CHECK(w->player(1)->health == 100.0f);
    CHECK(w->player(0)->health < 100.0f);
    CHECK(w->player(0)->health > 70.0f);            // ~25 HP self damage at point blank
    CHECK(w->player(0)->pm.velocity.z > 180.0f);    // launched (fireball jump)
    CHECK_FALSE(pmove_on_ground(w->player(0)->pm));
    CHECK(w->player(2)->health < 100.0f);
    // The caster flies up on the next ticks.
    const f32 z0 = w->player(0)->pm.origin.z;
    gtest::run(*w, 0, gtest::cmd(0.0f), 10);
    CHECK(w->player(0)->pm.origin.z > z0 + 20.0f);
}

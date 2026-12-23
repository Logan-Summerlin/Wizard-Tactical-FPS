// Damage: hit groups, wards with penetration and hood, self and friendly scaling, fall damage, radius damage with
// knockback, through the pure functions and the world.
#include <doctest.h>

#include <cmath>
#include <limits>

#include "engine/core/rng.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

constexpr f32 kNan = std::numeric_limits<f32>::quiet_NaN(), kInf = std::numeric_limits<f32>::infinity();

DamageInfo hit(f32 amount, u8 group = kHitGeneric, EntityHandle attacker = kNullEntity, u32 flags = 0) {
    DamageInfo info;
    info.amount = amount;
    info.hit_group = group;
    info.attacker = attacker;
    info.flags = flags;
    return info;
}

// A flat room with cheats: players "alice" (slot 0) and "bob" (slot 1) of the Covenant, and a dummy with ward and hood.
std::unique_ptr<GameWorld> damage_world() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.spawn(Vec3(-512, 0, 40));
    b.spawn(Vec3(-256, 0, 40));
    b.entity("info_target_dummy", "origin 256 256 40; ward 2; health 100; respawn 1");
    GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    auto w = gtest::make_world(b.build(), cfg);
    REQUIRE(w->add_player("alice", kTeamCovenant, false) == 0);
    REQUIRE(w->add_player("bob", kTeamCovenant, false) == 1);
    w->run_tick();
    return w;
}

}  // namespace

TEST_CASE("damage: hit group multipliers and radius falloff") {
    CHECK(hit_group_multiplier(kHitHead, 0.0f) == 4.0f);
    CHECK(hit_group_multiplier(kHitHead, 1.5f) == 1.5f);
    CHECK(hit_group_multiplier(kHitChest, 4.0f) == 1.0f);
    CHECK(hit_group_multiplier(kHitArm, 0.0f) == 1.0f);
    CHECK(hit_group_multiplier(kHitStomach, 0.0f) == 1.25f);
    CHECK(hit_group_multiplier(kHitLeg, 0.0f) == 0.75f);
    CHECK(hit_group_multiplier(kHitGeneric, 4.0f) == 1.0f);
    CHECK(radius_damage_falloff(0.0f, 160.0f) == 1.0f);
    CHECK(radius_damage_falloff(80.0f, 160.0f) == doctest::Approx(0.5f));
    CHECK(radius_damage_falloff(200.0f, 160.0f) == 0.0f);
    CHECK(radius_damage_falloff(10.0f, 0.0f) == 0.0f);
}

TEST_CASE("damage: a ward absorbs what does not penetrate, at half cost, and covers the head only with a hood") {
    struct Case {
        const char* what;
        f32 damage;
        u8 group;
        f32 penetration;
        bool hood;
        f32 ward;
        f32 to_health, to_ward;
    };
    for (const Case& c : {
             Case{"no ward", 36, kHitChest, 0.775f, false, 0, 36, 0},
             Case{"body hit", 36, kHitChest, 0.775f, false, 100, 27.9f, 4.05f},
             Case{"head without hood", 144, kHitHead, 0.775f, false, 100, 144, 0},
             Case{"head with hood", 144, kHitHead, 0.775f, true, 100, 111.6f, 16.2f},
             Case{"the ward breaks mid-hit", 65, kHitChest, 0, false, 2, 61, 2},
             Case{"area damage", 55, kHitGeneric, 0.7f, false, 50, 38.5f, 8.25f},
             Case{"negative damage", -5, kHitChest, 2, false, 10, 0, 0},
             Case{"penetration that is no number", 10, kHitChest, kNan, false, 10, 10, 0},
         }) {
        CAPTURE(std::string(c.what));
        f32 health = 100.0f, ward = c.ward;
        const DamageResult r = damage_apply_ward(c.damage, c.group, c.penetration, c.hood, &health, &ward);
        CHECK(r.to_health == doctest::Approx(c.to_health));
        CHECK(r.to_ward == doctest::Approx(c.to_ward));
        CHECK(health == doctest::Approx(100.0f - c.to_health));
        CHECK(ward == doctest::Approx(c.ward - c.to_ward));
        CHECK(r.killed == (c.to_health >= 100.0f));
        CHECK(r.ward_hit == (c.to_ward > 0.0f));
        CHECK(r.ward_broke == (c.to_ward > 0.0f && ward == 0.0f));
    }
    // More damage or more penetration never means less damage to health, and never more than the damage.
    grim::Rng rng(55, 2);
    for (int i = 0; i < 5000; ++i) {
        const f32 d = rng.range_f32(0.0f, 300.0f), p = rng.range_f32(0.0f, 1.0f), ward0 = rng.range_f32(0.0f, 100.0f);
        const bool hood = rng.next_bool();
        const u8 group = static_cast<u8>(rng.next_below(6));
        auto to_health = [&](f32 damage, f32 penetration) {
            f32 health = 100.0f, ward = ward0;
            return damage_apply_ward(damage, group, penetration, hood, &health, &ward).to_health;
        };
        const f32 base = to_health(d, p);
        CHECK(base <= d + 1e-4f);
        CHECK(to_health(d + 20.0f, p) + 1e-4f >= base);
        CHECK(to_health(d, std::fmin(p + 0.2f, 1.0f)) + 1e-4f >= base);
    }
}

TEST_CASE("damage: the ward split conserves damage, and hostile numbers stay finite and in bounds") {
    const f32 hostile[] = {kNan, kInf, -kInf, 0.0f, -1.0f, 1.0e30f};
    for (const f32 distance : hostile) {
        for (const f32 radius : hostile) {
            const f32 f = radius_damage_falloff(distance, radius);
            CHECK(f >= 0.0f);
            CHECK(f <= 1.0f);
        }
    }
    grim::Rng rng(1, 7);
    const auto number = [&](f32 lo, f32 hi) {
        return rng.next_below(8) == 0 ? hostile[rng.next_below(6)] : rng.range_f32(lo, hi);
    };
    for (int i = 0; i < 20000; ++i) {
        const f32 damage = number(0.0f, 400.0f), penetration = number(-0.5f, 1.5f);
        const u8 group = static_cast<u8>(rng.next_below(8));  // 6 and 7 are unknown groups
        const bool hood = rng.next_bool();
        const f32 health0 = rng.range_f32(1.0f, 100.0f);
        const f32 ward0 = rng.next_below(4) == 0 ? 0.0f : rng.range_f32(0.0f, kMaxWard);
        f32 health = health0, ward = ward0;
        const DamageResult r = damage_apply_ward(damage, group, penetration, hood, &health, &ward);
        CAPTURE(damage);
        CAPTURE(penetration);
        for (const f32 v : {r.to_health, r.to_ward, r.absorbed, r.scaled}) {
            REQUIRE(std::isfinite(v));
            REQUIRE(v >= 0.0f);
        }
        REQUIRE(std::fabs(r.to_health + r.absorbed - r.scaled) <= 1e-5f * (1.0f + r.scaled));
        REQUIRE(health == health0 - r.to_health);
        REQUIRE(ward >= 0.0f);
        REQUIRE(std::fabs(ward0 - ward - r.to_ward) <= 1e-4f);
        REQUIRE(r.killed == (health <= 0.0f));
        if (ward0 == 0.0f || (group == kHitHead && !hood)) REQUIRE(r.absorbed == 0.0f);
        else if (r.ward_broke) REQUIRE(r.to_ward == ward0);
        else REQUIRE(std::fabs(r.to_ward - r.absorbed * kWardDrainRate) <= 1e-5f * (1.0f + r.absorbed));
    }
}

TEST_CASE("damage: a hit in the world is scaled for self and friendly fire, tags and is reported") {
    auto w = damage_world();
    const EntityHandle alice = w->player_handle(0), bob = w->player_handle(1);
    DamageInfo info = hit(28.0f, kHitStomach);
    info.ward_penetration = 0.47f;
    CHECK(w->apply_damage(bob, info).to_health == doctest::Approx(35.0f));
    CHECK(w->player(1)->health == doctest::Approx(65.0f));
    CHECK(w->events().count_of(GameEventType::DamageTaken) == 1);
    CHECK(w->player(1)->pm.tag_timer > 0.0f);
    // A fireball at the own feet.
    info = hit(55.0f, kHitGeneric, alice, kDamageArea);
    info.self_damage_scale = 0.45f;
    CHECK(w->apply_damage(alice, info).to_health == doctest::Approx(24.75f));
    // Team mates: 33% direct, 50% area, or none.
    CHECK(w->apply_damage(bob, hit(30.0f, kHitChest, alice)).to_health == doctest::Approx(9.9f));
    CHECK(w->apply_damage(bob, hit(30.0f, kHitChest, alice, kDamageArea)).to_health == doctest::Approx(15.0f));
    GameRules r = w->rules();
    r.friendly_fire = 0;
    w->set_rules(r);
    CHECK(w->apply_damage(bob, hit(30.0f, kHitChest, alice)).to_health == 0.0f);
    w->set_player_team(1, kTeamWardens);
    CHECK(w->apply_damage(bob, hit(30.0f, kHitChest, alice)).to_health == doctest::Approx(30.0f));
    // God mode ignores damage, not out-of-bounds.
    w->player(1)->health = 100.0f;
    REQUIRE(w->set_player_cheats(1, kEntGod));
    CHECK_FALSE(w->apply_damage(bob, hit(500.0f)).applied);
    CHECK(w->apply_damage(bob, hit(500.0f, kHitGeneric, kNullEntity, kDamageIgnoreGod | kDamageInstantKill)).killed);
    CHECK_FALSE(w->player(1)->alive);
}

TEST_CASE("damage: the world applies, counts and reports exactly the split it returns, scaled as the rules say") {
    auto w = damage_world();
    REQUIRE(w->add_player("enemy", kTeamWardens, false) == 2);
    grim::Rng rng(2024, 9);
    u32 kills = 0, hits[4] = {};  // by attacker slot, 3 is the world
    for (int i = 0; i < 4000; ++i) {
        CAPTURE(i);
        GameRules rules = w->rules();
        rules.friendly_fire = rng.next_below(2);
        rules.friendly_fire_direct = rng.range_f32(0.0f, 1.0f);
        rules.friendly_fire_area = rng.range_f32(0.0f, 1.0f);
        w->set_rules(rules);
        if (!w->player(0)->alive) {
            w->remove_player(0);
            REQUIRE(w->add_player("alice", kTeamCovenant, false) == 0);
        }
        PlayerComponent& v = *w->player(0);
        v.health = rng.range_f32(1.0f, 100.0f);
        v.ward = rng.next_bool() ? 0.0f : rng.range_f32(0.0f, 100.0f);
        v.has_hood = rng.next_bool();
        const u32 by = rng.next_below(4);
        u32 flags = kDamageNoKnockback;
        for (const u32 flag : {kDamageArea, kDamageNoWard, kDamageNoSelfScale, kDamageNoFriendlyScale}) {
            if (rng.next_below(4) == 0) flags |= flag;
        }
        DamageInfo info = hit(rng.range_f32(0.0f, 120.0f), static_cast<u8>(rng.next_below(7)),
                              by < 3 ? w->player_handle(by) : kNullEntity, flags);
        info.ward_penetration = rng.range_f32(0.0f, 1.0f);
        info.headshot_mult = rng.next_bool() ? 0.0f : rng.range_f32(1.0f, 4.0f);
        info.self_damage_scale = rng.range_f32(0.0f, 1.0f);
        const f32 health0 = v.health, ward0 = v.ward, taken0 = v.damage_taken;
        const f32 dealt0 = by < 3 ? w->player(by)->damage_dealt : 0.0f;
        const u32 events0 = w->events().count_of(GameEventType::DamageTaken);
        const DamageResult r = w->apply_damage(w->player_handle(0), info);
        ++hits[by];
        kills += r.killed;

        const bool area = (flags & kDamageArea) != 0;
        f32 scaled = info.amount * hit_group_multiplier(area ? u8{kHitGeneric} : info.hit_group, info.headshot_mult);
        if (by == 0 && !(flags & kDamageNoSelfScale)) scaled *= info.self_damage_scale;
        if (by == 1 && !(flags & kDamageNoFriendlyScale)) {
            scaled *= !rules.friendly_fire ? 0.0f : area ? rules.friendly_fire_area : rules.friendly_fire_direct;
        }
        CHECK(r.applied);
        CHECK(r.scaled == doctest::Approx(scaled).epsilon(1e-4));
        CHECK(r.to_health + r.absorbed == doctest::Approx(r.scaled).epsilon(1e-4));
        if (flags & kDamageNoWard) CHECK(r.to_ward == 0.0f);
        CHECK(v.alive == !r.killed);
        CHECK(v.health == (r.killed ? 0.0f : health0 - r.to_health));
        CHECK(std::fabs(ward0 - v.ward - r.to_ward) <= 1e-4f);
        CHECK(v.damage_taken == taken0 + r.to_health);
        if (by == 1 || by == 2) CHECK(w->player(by)->damage_dealt == dealt0 + r.to_health);
        CHECK(w->events().count_of(GameEventType::DamageTaken) == events0 + 1);
        const GameEvent& e = w->events()[w->events().size() - 1];
        if (!r.killed) {
            CHECK(e.type == GameEventType::DamageTaken);
            CHECK(e.fparam == r.to_health);
            CHECK(e.fparam2 == r.to_ward);
        }
        if (i % 50 == 0) w->run_tick();  // clears the events
    }
    CHECK(kills > 100);
    for (const u32 n : hits) CHECK(n > 500);
}

TEST_CASE("damage: death gives kill credit; the dead take no damage and respawn after sv_respawn_time") {
    auto w = damage_world();
    w->set_player_team(1, kTeamWardens);
    const EntityHandle bob = w->player_handle(1);
    CHECK(w->apply_damage(bob, hit(40.0f, kHitHead, w->player_handle(0))).killed);
    CHECK_FALSE(w->player(1)->alive);
    CHECK(w->player(0)->kills == 1);
    CHECK(w->player(1)->deaths == 1);
    CHECK(w->events().count_of(GameEventType::Kill) == 1);
    CHECK((w->entity(bob)->flags & kEntDead) != 0);
    CHECK_FALSE(w->apply_damage(bob, hit(40.0f)).applied);
    const u32 respawn = w->player(1)->respawn_tick;
    CHECK(respawn == w->tick() + seconds_to_ticks(w->rules().respawn_time));
    gtest::run(*w, -1, UserCmd{}, respawn - w->tick() + 1);
    CHECK(w->player(1)->alive);
    CHECK(w->player(1)->health == 100.0f);
}

TEST_CASE("damage: an amount that overflows is lethal and finite; an infinite multiplier of nothing is nothing") {
    for (const u32 flags : {0u, static_cast<u32>(kDamageInstantKill), static_cast<u32>(kDamageNoWard)}) {
        CAPTURE(flags);
        auto w = damage_world();
        w->player(0)->ward = 50.0f;
        const DamageResult r = w->apply_damage(w->player_handle(0), hit(3.0e38f, kHitHead, kNullEntity, flags));
        CHECK(r.killed);
        CHECK(std::isfinite(r.scaled));
        CHECK(std::isfinite(r.to_health));
        CHECK(std::isfinite(r.to_ward));
    }
    auto w = damage_world();
    DamageInfo info = hit(10.0f, kHitHead, w->player_handle(0));
    info.headshot_mult = std::numeric_limits<f32>::infinity();
    info.self_damage_scale = 0.0f;
    CHECK(w->apply_damage(w->player_handle(0), info).scaled == 0.0f);
    CHECK(w->player(0)->health == 100.0f);
}

TEST_CASE("damage: a training dummy with ward and hood reports hits, dies and respawns") {
    auto w = damage_world();
    const EntityHandle dummy = w->entities().handle_of(gtest::find_entity(*w, "info_target_dummy"));
    const DummyComponent* d = w->dummies().get(dummy.index());
    REQUIRE(d);
    CHECK(d->ward == 100.0f);
    CHECK(d->hood);
    DamageInfo info = hit(36.0f, kHitHead);
    info.ward_penetration = 0.775f;
    CHECK(w->apply_damage(dummy, info).to_health == doctest::Approx(111.6f));
    CHECK(d->dead);
    CHECK(d->hits == 1);
    CHECK(d->last_group == kHitHead);
    CHECK(d->last_raw == doctest::Approx(144.0f));
    gtest::run(*w, -1, UserCmd{}, 70);
    CHECK_FALSE(d->dead);
    CHECK(d->health == 100.0f);
    CHECK(d->ward == 100.0f);
}

TEST_CASE("damage: falling off a 448-unit tower costs about 60 health, or none with sv_fall_damage 0") {
    for (const u32 fall_damage : {1u, 0u}) {
        MapBuilder b;
        b.room(Vec3(-512, -512, 0), Vec3(512, 512, 1500));
        b.world_box(Vec3(-512, -512, 0), Vec3(-256, 512, 448));
        b.spawn(Vec3(-384, 0, 488));
        GameWorldConfig cfg;
        cfg.rules.fall_damage = fall_damage;
        auto w = gtest::make_world(b.build(), cfg);
        REQUIRE(w->add_player("faller", kTeamNone, false) == 0);
        gtest::run(*w, 0, gtest::cmd(0.0f, 0.0f, 127), 200);
        CHECK(w->player(0)->pm.origin.z < 100.0f);
        CHECK(w->player(0)->health == doctest::Approx(fall_damage ? 40.0f : 100.0f).epsilon(0.1));
    }
}

TEST_CASE("damage: a blast hits in line of sight and launches the caster (fireball jump)") {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.world_box(Vec3(100, -512, 0), Vec3(132, 512, 512));
    b.spawn(Vec3(0, 0, 40));
    b.spawn(Vec3(150, 0, 40));  // behind the wall
    b.spawn(Vec3(0, 100, 40));
    auto w = gtest::make_world(b.build());
    for (i32 slot = 0; slot < 3; ++slot) REQUIRE(w->add_player("p", kTeamNone, false) == slot);
    w->run_tick();
    GameWorld::RadiusDamage rd;
    rd.center = w->player(0)->pm.origin - Vec3(0, 0, 28);
    rd.radius = 160.0f;
    rd.damage = 55.0f;
    rd.knockback = 300.0f;
    rd.self_knockback = 400.0f;
    rd.self_damage_scale = 0.45f;
    rd.ward_penetration = 0.7f;
    rd.attacker = w->player_handle(0);
    rd.type = DamageType::Fire;
    CHECK(w->apply_radius_damage(rd) == 2);
    CHECK(w->player(0)->health < 100.0f);
    CHECK(w->player(0)->health > 70.0f);
    CHECK(w->player(1)->health == 100.0f);
    CHECK(w->player(2)->health < 100.0f);
    CHECK(w->player(0)->pm.velocity.z > 180.0f);
    CHECK_FALSE(pmove_on_ground(w->player(0)->pm));
    const f32 z0 = w->player(0)->pm.origin.z;
    gtest::run(*w, 0, gtest::cmd(0.0f), 10);
    CHECK(w->player(0)->pm.origin.z > z0 + 20.0f);
}

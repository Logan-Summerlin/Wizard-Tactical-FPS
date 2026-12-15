// Damage model properties (QA principles section 6, "Physics"/gameplay
// numbers; PROJECT_PLAN 9.6): seeded random inputs, including hostile ones,
// against invariants rather than examples.
//
//   * radius falloff is in [0, 1], 1 at the centre, 0 at and beyond the
//     radius, and never increases with distance;
//   * damage_apply_ward results are finite and non-negative, the split
//     conserves the damage (to_health + absorbed == scaled), health and ward
//     change by exactly the reported amounts, the ward never goes negative,
//     the ward pays half of what it absorbs (or exactly what it had left
//     when it breaks), and more damage or more penetration never means less
//     damage to health;
//   * GameWorld::apply_damage keeps the accounting consistent (player
//     health/ward, damage_taken, the attacker's damage_dealt, the
//     DamageTaken event), and self/friendly scaling stays within its bounds.
#include <doctest.h>

#include <cmath>
#include <limits>

#include "engine/core/rng.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

f32 hostile_f32(grim::Rng& rng, f32 lo, f32 hi) {
    switch (rng.next_below(12)) {
        case 0: return std::numeric_limits<f32>::quiet_NaN();
        case 1: return std::numeric_limits<f32>::infinity();
        case 2: return -std::numeric_limits<f32>::infinity();
        case 3: return -rng.range_f32(0.0f, hi);
        case 4: return 0.0f;
        case 5: return 3.0e38f;
        default: return rng.range_f32(lo, hi);
    }
}

bool finite_nonneg(f32 v) { return std::isfinite(v) && v >= 0.0f; }

}  // namespace

TEST_CASE("damage property: radius falloff is bounded and monotonic in distance") {
    grim::Rng rng(101, 1);
    u32 failures = 0;
    for (int i = 0; i < 20000; ++i) {
        const f32 r = rng.range_f32(1.0f, 1000.0f);
        const f32 d1 = rng.range_f32(-50.0f, 1200.0f);
        const f32 d2 = d1 + rng.range_f32(0.0f, 300.0f);
        const f32 f1 = radius_damage_falloff(d1, r);
        const f32 f2 = radius_damage_falloff(d2, r);
        failures += (f1 >= 0.0f && f1 <= 1.0f && f2 >= 0.0f && f2 <= 1.0f) ? 0u : 1u;
        failures += f2 <= f1 ? 0u : 1u;
        if (d1 >= r) failures += f1 == 0.0f ? 0u : 1u;
        if (d1 <= 0.0f) failures += f1 == 1.0f ? 0u : 1u;
    }
    CHECK(failures == 0);
    // Hostile numbers: never NaN, never outside [0, 1].
    const f32 bad[] = {std::numeric_limits<f32>::quiet_NaN(),
                       std::numeric_limits<f32>::infinity(),
                       -std::numeric_limits<f32>::infinity(),
                       0.0f,
                       -1.0f,
                       1.0e30f};
    for (f32 d : bad) {
        for (f32 r : bad) {
            const f32 f = radius_damage_falloff(d, r);
            CHECK(f >= 0.0f);
            CHECK(f <= 1.0f);
        }
    }
}

TEST_CASE("damage property: the ward split conserves damage and stays finite under hostile input") {
    for (u64 seed : {1ull, 2ull, 3ull}) {
        CAPTURE(seed);
        grim::Rng rng(seed, 7);
        u32 failures = 0;
        for (int i = 0; i < 50000; ++i) {
            const f32 dmg = hostile_f32(rng, 0.0f, 400.0f);
            const u8 group = static_cast<u8>(rng.next_below(8));  // 6, 7 are unknown groups
            const f32 pen = hostile_f32(rng, -0.5f, 1.5f);
            const bool hood = rng.next_bool();
            const f32 health0 = rng.range_f32(1.0f, 100.0f);
            const f32 ward0 = rng.next_below(4) == 0 ? 0.0f : rng.range_f32(0.0f, kMaxWard);
            f32 health = health0;
            f32 ward = ward0;
            CAPTURE(dmg);
            CAPTURE(group);
            CAPTURE(pen);
            const DamageResult r = damage_apply_ward(dmg, group, pen, hood, &health, &ward);
            failures += finite_nonneg(r.to_health) ? 0u : 1u;
            failures += finite_nonneg(r.to_ward) ? 0u : 1u;
            failures += finite_nonneg(r.absorbed) ? 0u : 1u;
            failures += finite_nonneg(r.scaled) ? 0u : 1u;
            failures += std::isfinite(health) && std::isfinite(ward) ? 0u : 1u;
            // Conservation and exact accounting.
            failures += std::fabs(r.to_health + r.absorbed - r.scaled) <= 1e-5f * (1.0f + r.scaled) ? 0u : 1u;
            failures += health == health0 - r.to_health ? 0u : 1u;
            failures += ward >= 0.0f ? 0u : 1u;
            failures += std::fabs((ward0 - ward) - r.to_ward) <= 1e-4f ? 0u : 1u;
            failures += r.absorbed <= r.scaled ? 0u : 1u;
            const bool covered = ward0 > 0.0f && (group != kHitHead || hood);
            if (!covered) {
                failures += (r.absorbed == 0.0f && r.to_ward == 0.0f && !r.ward_hit && !r.ward_broke) ? 0u : 1u;
            } else if (r.ward_broke) {
                failures += (ward == 0.0f && r.to_ward == ward0) ? 0u : 1u;
            } else {
                failures += std::fabs(r.to_ward - r.absorbed * kWardDrainRate) <= 1e-5f * (1.0f + r.absorbed) ? 0u : 1u;
            }
            failures += r.killed == (health <= 0.0f) ? 0u : 1u;
            failures += r.applied ? 0u : 1u;
        }
        CHECK(failures == 0);
    }
}

TEST_CASE("damage property: more damage or more penetration never means less damage to health") {
    grim::Rng rng(55, 2);
    u32 failures = 0;
    for (int i = 0; i < 30000; ++i) {
        const f32 d1 = rng.range_f32(0.0f, 300.0f);
        const f32 d2 = d1 + rng.range_f32(0.0f, 100.0f);
        const f32 p1 = rng.range_f32(0.0f, 1.0f);
        const f32 p2 = grim::clamp(p1 + rng.range_f32(0.0f, 0.5f), 0.0f, 1.0f);
        const u8 group = static_cast<u8>(rng.next_below(6));
        const bool hood = rng.next_bool();
        const f32 ward0 = rng.range_f32(0.0f, kMaxWard);
        auto to_health = [&](f32 dmg, f32 pen) {
            f32 hp = 100.0f, w = ward0;
            return damage_apply_ward(dmg, group, pen, hood, &hp, &w).to_health;
        };
        // A tolerance of a few ulps: the break point compares a product with the ward.
        failures += to_health(d2, p1) + 1e-4f >= to_health(d1, p1) ? 0u : 1u;
        failures += to_health(d1, p2) + 1e-4f >= to_health(d1, p1) ? 0u : 1u;
        // And never more than the damage itself.
        failures += to_health(d1, p1) <= d1 + 1e-4f ? 0u : 1u;
    }
    CHECK(failures == 0);
}

namespace {

std::unique_ptr<GameWorld> two_player_world() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "-512 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "-256 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "256 0 40"));
    GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    return gtest::make_world(b.build("damage_prop"), cfg, "damage_prop");
}

}  // namespace

TEST_CASE("damage property: apply_damage accounting and self/friendly scaling bounds in the world") {
    auto w = two_player_world();
    REQUIRE(w->add_player("victim", kTeamCovenant, false, 0) == 0);
    REQUIRE(w->add_player("mate", kTeamCovenant, false, 1) == 1);
    REQUIRE(w->add_player("enemy", kTeamWardens, false, 2) == 2);
    w->run_tick();
    grim::Rng rng(2024, 9);
    u32 failures = 0;
    // Records the first few failing lines (with the case index) for diagnosis.
    // NOLINTNEXTLINE(cppcoreguidelines-macro-usage): needs __LINE__ and the expression text; undefined after the loop
#define EXPECT(cond)                                                                                     \
    do {                                                                                                 \
        if (!(cond)) {                                                                                   \
            if (++failures <= 5) MESSAGE("case " << i << ": failed at line " << __LINE__ << ": " #cond); \
        }                                                                                                \
    } while (0)
    u32 kills = 0, self_hits = 0, friendly_hits = 0, god_cases = 0;
    for (int i = 0; i < 4000; ++i) {
        CAPTURE(i);
        // Random (sanitised) rules.
        GameRules rules = w->rules();
        rules.friendly_fire = rng.next_bool() ? 1u : 0u;
        rules.friendly_fire_direct = rng.range_f32(-0.5f, 1.5f);
        rules.friendly_fire_area = rng.range_f32(-0.5f, 1.5f);
        game_rules_sanitize(rules);
        w->set_rules(rules);
        // Victim state.
        PlayerComponent* v = w->player(0);
        if (!v || !v->alive) {
            w->remove_player(0);
            REQUIRE(w->add_player("victim", kTeamCovenant, false, 0) == 0);
            v = w->player(0);
        }
        v->health = rng.range_f32(1.0f, 100.0f);
        v->ward = rng.next_bool() ? 0.0f : rng.range_f32(0.0f, 100.0f);
        v->has_hood = rng.next_bool();
        const bool god = rng.next_below(10) == 0;
        v->cheats = god ? static_cast<u16>(kEntGod) : 0;
        god_cases += god ? 1u : 0u;
        const u32 attacker_slot = rng.next_below(4);  // 3 = the world
        const EntityHandle victim = w->player_handle(0);
        DamageInfo info;
        info.amount = hostile_f32(rng, 0.0f, 200.0f);
        info.attacker = attacker_slot < 3 ? w->player_handle(attacker_slot) : kNullEntity;
        info.hit_group = static_cast<u8>(rng.next_below(7));
        info.ward_penetration = rng.range_f32(0.0f, 1.0f);
        info.headshot_mult = rng.next_bool() ? 0.0f : rng.range_f32(1.0f, 4.0f);
        info.self_damage_scale = rng.range_f32(0.0f, 1.0f);
        info.flags = 0;
        if (rng.next_below(4) == 0) info.flags |= kDamageArea;
        if (rng.next_below(8) == 0) info.flags |= kDamageNoWard;
        if (rng.next_below(10) == 0) info.flags |= kDamageNoSelfScale;
        if (rng.next_below(10) == 0) info.flags |= kDamageNoFriendlyScale;
        if (rng.next_below(25) == 0) info.flags |= kDamageInstantKill;
        if (rng.next_below(10) == 0) info.flags |= kDamageIgnoreGod;
        info.flags |= kDamageNoKnockback;
        const f32 health0 = v->health, ward0 = v->ward, taken0 = v->damage_taken;
        const f32 dealt0 = attacker_slot < 3 ? w->player(attacker_slot)->damage_dealt : 0.0f;
        const u32 events0 = w->events().count_of(GameEventType::DamageTaken);
        const DamageResult r = w->apply_damage(victim, info);
        if (god && !(info.flags & kDamageIgnoreGod)) {
            EXPECT((!r.applied && v->health == health0 && v->ward == ward0));
            continue;
        }
        EXPECT(r.applied);
        EXPECT(finite_nonneg(r.to_health) && finite_nonneg(r.to_ward) && finite_nonneg(r.scaled));
        // The world applied exactly the reported numbers.
        if (r.killed) {
            ++kills;
            EXPECT((!v->alive && v->health == 0.0f));
        } else {
            EXPECT(v->health == health0 - r.to_health);
        }
        EXPECT(std::fabs((ward0 - v->ward) - r.to_ward) <= 1e-4f);
        EXPECT(v->ward >= 0.0f);
        EXPECT(v->damage_taken == taken0 + r.to_health);
        const bool self_hit = attacker_slot == 0;
        if (attacker_slot < 3 && !self_hit) {
            EXPECT(w->player(attacker_slot)->damage_dealt == dealt0 + r.to_health);
        }
        // One DamageTaken event carrying the same split.
        EXPECT(w->events().count_of(GameEventType::DamageTaken) == events0 + 1);
        const GameEvent& ev = w->events()[w->events().size() - 1];
        if (!r.killed)
            EXPECT((ev.type == GameEventType::DamageTaken && ev.fparam == r.to_health && ev.fparam2 == r.to_ward));
        // Scaling bounds (finite amounts only; hostile amounts become 0).
        const f32 amount = std::isfinite(info.amount) && info.amount > 0.0f ? info.amount : 0.0f;
        const u8 group = (info.flags & kDamageArea) ? static_cast<u8>(kHitGeneric) : info.hit_group;
        const f32 base = amount * hit_group_multiplier(group, info.headshot_mult);
        f32 expect = base;
        if (self_hit) {
            ++self_hits;
            if (!(info.flags & kDamageNoSelfScale)) expect = base * info.self_damage_scale;
        } else if (attacker_slot == 1) {
            ++friendly_hits;
            if (!(info.flags & kDamageNoFriendlyScale)) {
                const f32 ff = rules.friendly_fire ? ((info.flags & kDamageArea) ? rules.friendly_fire_area
                                                                                 : rules.friendly_fire_direct)
                                                   : 0.0f;
                EXPECT((ff >= 0.0f && ff <= 1.0f));
                expect = base * ff;
            }
        }
        // An overflowing product is the largest finite damage, NaN (inf x 0) none (regression).
        if (!(expect >= 0.0f)) expect = 0.0f;
        if (expect > std::numeric_limits<f32>::max()) expect = std::numeric_limits<f32>::max();
        // scaled == the multiplied damage (before the ward), never above the unscaled damage.
        EXPECT(std::fabs(r.scaled - expect) <= 1e-4f * (1.0f + expect));
        EXPECT(r.scaled <= base + 1e-4f * (1.0f + base));
        if (!(info.flags & kDamageInstantKill)) {
            EXPECT(std::fabs(r.to_health + r.absorbed - r.scaled) <= 1e-4f * (1.0f + r.scaled));
            if (info.flags & kDamageNoWard) EXPECT((r.to_ward == 0.0f && v->ward == ward0));
        }
        if (i % 50 == 0) w->run_tick();  // events clear, respawns happen
    }
    MESSAGE("apply_damage cases: kills " << kills << ", self " << self_hits << ", friendly " << friendly_hits
                                         << ", god " << god_cases);
    CHECK(kills > 0);
    CHECK(self_hits > 500);
    CHECK(friendly_hits > 500);
    CHECK(failures == 0);
#undef EXPECT
}

TEST_CASE("damage property: an overflowing multiplied amount is lethal and finite (regression)") {
    // 3e38 x 4 (head) overflowed to +inf: the ward step dropped it as "not
    // finite" (no damage at all), and the instant-kill path reported an
    // infinite DamageResult::scaled.
    auto w = two_player_world();
    REQUIRE(w->add_player("victim", kTeamCovenant, false, 0) == 0);
    w->run_tick();
    for (u32 flags : {0u, static_cast<u32>(kDamageInstantKill), static_cast<u32>(kDamageNoWard)}) {
        CAPTURE(flags);
        if (!w->player(0)->alive) {
            w->remove_player(0);
            REQUIRE(w->add_player("victim", kTeamCovenant, false, 0) == 0);
        }
        w->player(0)->ward = 50.0f;
        DamageInfo info;
        info.amount = 3.0e38f;
        info.hit_group = kHitHead;
        info.headshot_mult = 4.0f;
        info.flags = flags | kDamageNoKnockback;
        const DamageResult r = w->apply_damage(w->player_handle(0), info);
        CHECK(r.applied);
        CHECK(r.killed);
        CHECK(std::isfinite(r.scaled));
        CHECK(std::isfinite(r.to_health));
        CHECK(std::isfinite(r.to_ward));
        CHECK_FALSE(w->player(0)->alive);
    }
    // An infinite multiplier times a zero self-damage scale is no damage, not NaN.
    if (!w->player(0)->alive) {
        w->remove_player(0);
        REQUIRE(w->add_player("victim", kTeamCovenant, false, 0) == 0);
    }
    DamageInfo info;
    info.amount = 10.0f;
    info.attacker = w->player_handle(0);
    info.hit_group = kHitHead;
    info.headshot_mult = std::numeric_limits<f32>::infinity();
    info.self_damage_scale = 0.0f;
    info.flags = kDamageNoKnockback;
    const DamageResult r = w->apply_damage(w->player_handle(0), info);
    CHECK(r.scaled == 0.0f);
    CHECK(w->player(0)->health == 100.0f);
}

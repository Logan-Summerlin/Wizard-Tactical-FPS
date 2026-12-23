// Shots and time to kill of every weapon, without a ward, with one, and with ward and hood: the shipped definitions go
// through the game's own damage rules, so a changed number or rule fails here. Change this table only with the balance.
#include <doctest.h>

#include <memory>

#include "game/shared/damage.h"
#include "game/shared/items.h"
#include "game/shared/spell_defs.h"
#include "test_support.h"

using namespace game;

namespace {

struct Row {
    const char* item;
    u32 cast;                       // 0 primary, 1 alt
    f32 interval;                   // seconds between casts: the time to kill is (shots - 1) x interval
    u32 none[4], ward[4], hood[4];  // shots to kill: head, chest and arms, stomach, legs
};

constexpr Row kRows[] = {
    {"dagger", 0, 0.4f, {8, 8, 8, 8}, {10, 10, 10, 10}, {10, 10, 10, 10}},
    {"dagger", 1, 1.0f, {4, 4, 4, 4}, {4, 4, 4, 4}, {4, 4, 4, 4}},
    {"arming_sword", 0, 0.55f, {5, 5, 5, 5}, {6, 6, 6, 6}, {6, 6, 6, 6}},
    {"arming_sword", 1, 1.1f, {2, 2, 2, 2}, {3, 3, 3, 3}, {3, 3, 3, 3}},
    {"hex_wand", 0, 0.375f, {1, 4, 3, 5}, {1, 8, 7, 11}, {2, 8, 7, 11}},
    {"warden_wand", 0, 0.43f, {1, 3, 3, 4}, {1, 6, 5, 8}, {2, 6, 5, 8}},
    {"prism_wand", 0, 0.5f, {2, 3, 3, 4}, {2, 5, 4, 7}, {2, 5, 4, 7}},
    {"hand_crossbow", 0, 1.6f, {1, 3, 3, 4}, {1, 4, 4, 6}, {2, 4, 4, 6}},
    {"thunder_rod", 0, 0.6f, {1, 2, 2, 3}, {1, 2, 2, 3}, {1, 2, 2, 3}},
    {"frostshard_staff", 0, 0.3f, {1, 3, 3, 4}, {1, 5, 4, 7}, {2, 5, 4, 7}},
    {"hellfire_censer", 0, 0.0625f, {17, 17, 17, 17}, {34, 34, 34, 34}, {34, 34, 34, 34}},
    {"gale_staff", 0, 0.75f, {2, 2, 2, 3}, {2, 4, 3, 5}, {3, 4, 3, 5}},
    {"hunters_longbow", 0, 1.2f, {1, 2, 1, 2}, {1, 2, 2, 2}, {1, 2, 2, 2}},
    {"fireball_staff", 0, 0.75f, {2, 2, 2, 2}, {3, 3, 3, 3}, {3, 3, 3, 3}},
    {"fireball_staff", 1, 0.9f, {2, 2, 2, 2}, {3, 3, 3, 3}, {3, 3, 3, 3}},
    {"stormcaller_staff", 0, 0.5f, {1, 2, 2, 3}, {1, 3, 2, 4}, {1, 3, 2, 4}},
    {"arcane_lancet", 0, 0.46f, {1, 2, 2, 3}, {1, 3, 3, 4}, {1, 3, 3, 4}},
    {"arcane_lancet", 1, 0.9f, {2, 2, 2, 2}, {3, 3, 3, 3}, {3, 3, 3, 3}},
    {"chain_lightning_tome", 0, 0.0625f, {13, 19, 15, 25}, {13, 23, 19, 31}, {16, 23, 19, 31}},
    {"void_lance", 0, 1.5f, {1, 1, 1, 2}, {1, 1, 1, 2}, {1, 1, 1, 2}},
};

// Casts of `cast` that each hit `group` with every pellet until a target of 100 health dies.
u32 shots_to_kill(const CastDef& cast, u8 group, f32 ward, bool hood) {
    // A direct projectile hit also takes the splash at its centre.
    const f32 damage = cast.damage + (cast.splash.radius > 0.0f ? cast.splash.damage : 0.0f);
    if (!cast.hit_groups) group = kHitGeneric;
    const f32 raw = damage * (cast.hit_groups ? hit_group_multiplier(group, cast.headshot_mult) : 1.0f);
    f32 health = 100.0f;
    for (u32 shot = 1; shot <= 400; ++shot) {
        for (u32 pellet = 0; pellet < cast.pellets; ++pellet) {
            damage_apply_ward(raw, group, cast.ward_pen, hood, &health, &ward);
        }
        if (health <= 0.0f) return shot;
    }
    return 0;
}

}  // namespace

TEST_CASE("ttk: every weapon's shots and time to kill") {
    const std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    const auto items = std::make_unique<ItemTable>();
    const auto spells = std::make_unique<SpellTable>();
    REQUIRE(items->load_gdf(defs, "items.gdf").ok());
    REQUIRE(spells->load_gdf(defs, "items.gdf", *items).ok());
    constexpr u8 kGroups[4] = {kHitHead, kHitChest, kHitStomach, kHitLeg};
    for (const Row& row : kRows) {
        INFO(std::string(row.item) << " cast " << row.cast);
        const i32 id = items->find_id(row.item);
        REQUIRE(id >= 0);
        const CastDef& cast = spells->item(static_cast<u32>(id))->cast[row.cast];
        REQUIRE(cast.defined);
        CHECK(cast.interval == doctest::Approx(row.interval));
        for (u32 g = 0; g < 4; ++g) {
            CAPTURE(g);
            CHECK(shots_to_kill(cast, kGroups[g], 0.0f, false) == row.none[g]);
            CHECK(shots_to_kill(cast, kGroups[g], 100.0f, false) == row.ward[g]);
            CHECK(shots_to_kill(cast, kGroups[g], 100.0f, true) == row.hood[g]);
        }
    }
}

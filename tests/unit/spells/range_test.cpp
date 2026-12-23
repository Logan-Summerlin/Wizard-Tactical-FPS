// The spell range (game/server/sv_spell_range.h): a scripted shooter casts the Stormcaller and the Fireball at 15
// training dummies (5 distances x no ward, ward, ward + hood); the hits to kill and the damage match these tables.
#include <doctest.h>

#include <memory>

#include "game/server/sv_spell_range.h"
#include "spell_test_util.h"

using namespace game;
using doctest::Approx;

TEST_CASE("spell range: stormcaller and fireball against training dummies") {
    const stest::SystemsOn systems;
    const auto w = stest::make_world(stest::build_range_map());
    const auto rep = std::make_unique<RangeReport>();
    CHECK(spike_d_range_run(*w, "all", rep.get()) == 0);  // no mismatch with its own float model
    spike_d_range_print(*rep);
    CHECK(rep->dummies == 15);
    CHECK(rep->skipped_dummies == 0);

    // Bolts to kill, by ward level. The falloff (0.98 a 500 u) costs a bolt at 3,000 u.
    constexpr u32 kChest[3] = {2, 3, 3}, kChestFar[3] = {3, 3, 3};
    constexpr u32 kStomach[3] = {2, 2, 2}, kStomachFar[3] = {2, 3, 3};
    constexpr u32 kLegs[3] = {3, 4, 4};
    constexpr f32 kBolt = 56.0f, kDirect = 32.5f, kSplash = 27.5f;  // items.gdf
    u32 storm_rows = 0, fireball_rows = 0;
    for (u32 i = 0; i < rep->rows; ++i) {
        const RangeRow& r = rep->row[i];
        INFO(std::string(r.item.c_str()) << " ward " << int(r.ward) << " group " << int(r.group) << " distance "
                                         << r.distance);
        const bool storm = r.item.view() == "stormcaller_staff";
        if (storm && r.rapid) {
            CHECK(r.hits == 2);
            CHECK(r.ttk == Approx(0.5).epsilon(0.01));
        } else if (storm) {
            ++storm_rows;
            const bool far = r.distance > 2900.0f;
            if (r.group == kHitHead) CHECK(r.hits == 1);
            if (r.group == kHitStomach) CHECK(r.hits == (far ? kStomachFar : kStomach)[r.ward]);
            if (r.group == kHitLeg && r.distance < 1100.0f) CHECK(r.hits == kLegs[r.ward]);
            if (r.group == kHitChest) {
                CHECK(r.hits == (far ? kChestFar : kChest)[r.ward]);
                const f32 raw = kBolt * spell_falloff(0.98f, r.distance, 500.0f);
                CHECK(r.first_health == Approx(r.ward ? raw * 0.775f : raw).epsilon(0.001));
                if (r.ward) CHECK(r.first_ward == Approx(raw * 0.225f * 0.5f).epsilon(0.001));
            }
        } else if (r.item.view() == "fireball_staff" && !r.splash_only) {
            ++fireball_rows;
            CHECK(r.hits == (r.ward ? 3u : 2u));
            // The splash may start up to a tenth of its radius from the body.
            const f32 through = r.ward ? 0.7f : 1.0f;
            CHECK(r.first_health <= (kDirect + kSplash) * through + 0.01f);
            CHECK(r.first_health >= (kDirect + kSplash * 0.9f) * through);
            if (r.ward) CHECK(r.first_ward <= (kDirect + kSplash) * 0.3f * 0.5f + 0.01f);
        }
    }
    CHECK(storm_rows == 60);
    CHECK(fireball_rows == 15);

    // Fireball jumping: about 12 health and a useful height.
    REQUIRE(rep->jump_done);
    CHECK(rep->jump_self_damage == Approx(kSplash * 0.45f).epsilon(0.05));
    CHECK(rep->blast_self_damage == Approx(kSplash * 0.45f).epsilon(0.05));
    CHECK(rep->jump_height > rep->jump_plain_height + 100.0f);
    CHECK(rep->blast_height > 60.0f);
}

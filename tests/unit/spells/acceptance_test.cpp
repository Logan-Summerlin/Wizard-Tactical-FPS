// Spike D acceptance: a scripted shooter casts the Stormcaller and the
// Fireball at 15 training dummies (5 ranges x 3 ward levels) in the gray-box
// range and the damage log must match ttk-tables.md (docs/design/spike-d.md).
#include <doctest.h>

#include "engine/core/log.h"
#include "game/server/sv_spell_range.h"
#include "spell_test_util.h"

using namespace game;
using stest::Vec3;

namespace {

// ttk-tables.md section 6.1 (Stormcaller falloff table): bolts to kill at
// the nominal distances 250 / 500 / 1000 / 2000 / 3000 u.
struct Expect {
    f32 distance;
    u32 chest[3];    // none, ward, ward + hood
    u32 stomach[3];
    u32 head[3];
};
constexpr Expect kStormExpect[] = {
    {250.0f, {3, 4, 4}, {3, 3, 3}, {1, 1, 1}},  {500.0f, {3, 4, 4}, {3, 3, 3}, {1, 1, 1}},
    {1000.0f, {3, 4, 4}, {3, 3, 3}, {1, 1, 1}}, {2000.0f, {4, 4, 4}, {3, 4, 4}, {1, 1, 1}},
    {3000.0f, {4, 5, 5}, {3, 4, 4}, {1, 1, 2}},
};

const Expect* expect_for(f32 distance) {
    for (const Expect& e : kStormExpect) {
        if (grim::abs(distance - e.distance) < 60.0f) return &e;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("spike d acceptance: stormcaller and fireball vs training dummies match the TTK tables") {
    stest::SpellsOn spells;
    const std::vector<grim::u8> map = stest::build_range_map();
    auto w = stest::make_world(map);
    RangeReport* rep = new RangeReport;
    const u32 mismatches = spike_d_range_run(*w, "all", rep);
    spike_d_range_print(*rep);
    CHECK(rep->dummies == 15);
    CHECK(rep->skipped_dummies == 0);
    CHECK(mismatches == 0);

    // Independent check against the numbers printed in ttk-tables.md.
    u32 storm_rows = 0, fireball_rows = 0;
    for (u32 i = 0; i < rep->rows; ++i) {
        const RangeRow& r = rep->row[i];
        INFO("row " << i << " item " << r.item.c_str() << " dummy " << r.dummy << " ward " << int(r.ward) << " group "
                    << int(r.group) << " distance " << r.distance);
        if (r.item.view() == "stormcaller_staff" && !r.spray) {
            ++storm_rows;
            const Expect* e = expect_for(r.distance);
            REQUIRE(e);
            if (r.group == kHitChest) CHECK(r.hits == e->chest[r.ward]);
            if (r.group == kHitStomach) CHECK(r.hits == e->stomach[r.ward]);
            if (r.group == kHitHead) CHECK(r.hits == e->head[r.ward]);
            if (r.group == kHitLeg && r.ward == 0 && r.distance < 1100.0f) CHECK(r.hits == 4u);  // ttk-tables 3: legs 4
            if (r.group == kHitLeg && r.ward == 1 && r.distance < 1100.0f) CHECK(r.hits == 5u);  // ttk-tables 4: legs 5
            // Per-hit numbers (ttk-tables 2 and 6.1): chest 36 x 0.98^(d/500); warded chest x 0.775.
            if (r.group == kHitChest) {
                const f32 raw = 36.0f * spell_falloff(0.98f, r.distance, 500.0f);
                CHECK(r.first_health == doctest::Approx(r.ward ? raw * 0.775f : raw).epsilon(0.001));
                if (r.ward) CHECK(r.first_ward == doctest::Approx(raw * 0.225f * 0.5f).epsilon(0.001));
            }
        }
        if (r.item.view() == "stormcaller_staff" && r.spray) {
            // 3 bolts at 0.100 s: the killing bolt 0.2 s after the first (ttk-tables 3).
            CHECK(r.hits == 3u);
            CHECK(r.ttk == doctest::Approx(0.2).epsilon(0.01));
        }
        if (r.item.view() == "fireball_staff" && !r.splash_only) {
            ++fireball_rows;
            // ttk-tables 9: direct 65 + splash up to 55 = 120 kills unwarded; warded targets keep 16 HP
            // (84 to health, 18 to ward) when the splash is at full strength. The splash is measured to the
            // dummy's hull, so a fireball touching a hand or the head box outside the hull loses a little.
            CHECK(r.hits == (r.ward ? 2u : 1u));
            if (r.ward) {
                CHECK(r.first_health <= 84.0f + 0.01f);
                CHECK(r.first_health >= 84.0f - 0.7f * 55.0f * 0.1f);
                CHECK(r.first_ward <= 18.0f + 0.01f);
            } else {
                CHECK(r.first_health <= 120.0f + 0.01f);
                CHECK(r.first_health >= 120.0f - 55.0f * 0.1f);
            }
        }
    }
    CHECK(storm_rows == 60);
    CHECK(fireball_rows == 15);

    // Fireball jumping (PROJECT_PLAN 7.7): about 25 HP and a useful height.
    REQUIRE(rep->jump_done);
    MESSAGE("fireball jump: plain jump " << rep->jump_plain_height << " u; fireball at the feet: +" << rep->blast_height
                                         << " u, " << rep->blast_self_damage << " HP; jump + fireball: +"
                                         << rep->jump_height << " u, " << rep->jump_self_damage << " HP + "
                                         << rep->jump_fall_damage << " HP fall damage");
    CHECK(rep->jump_self_damage == doctest::Approx(24.75f).epsilon(0.05));
    CHECK(rep->blast_self_damage == doctest::Approx(24.75f).epsilon(0.05));
    CHECK(rep->jump_height > rep->jump_plain_height + 100.0f);
    CHECK(rep->blast_height > 60.0f);
    delete rep;
}

// Damage model acceptance run: a scripted shooter casts the Stormcaller and the Fireball at every training dummy of the
// loaded map and checks the damage against the model, then measures a Fireball jump.
#pragma once

#include <string_view>

#include "game/server/game_world.h"

namespace game {

inline constexpr u32 kMaxRangeRows = 160;

struct RangeRow {
    grim::FixedString<32> item;
    u32 dummy = 0;     // entity index
    u8 ward = 0;       // 0 none, 1 ward, 2 ward + hood
    u8 group = 0;      // aimed hit group (kHitGeneric for Fireball)
    u8 hit_group = 0;  // group actually reported by the first hit
    bool splash_only = false;
    bool rapid = false;   // tapped at the refire rate instead of with first-cast accuracy
    f32 distance = 0.0f;  // eye to first impact
    u32 casts = 0;
    u32 hits = 0;           // hits until the kill (or until the trial ended)
    u32 expected_hits = 0;  // float model
    bool killed = false;
    f32 first_health = 0.0f;  // health damage of the first hit (Fireball: direct + splash)
    f32 first_ward = 0.0f;
    f32 expected_first_health = 0.0f;
    f32 ttk = 0.0f;  // seconds from the first to the killing cast (sub-tick exact)
    bool ok = false;
};

struct RangeReport {
    u32 rows = 0;
    RangeRow row[kMaxRangeRows];
    u32 mismatches = 0;
    u32 dummies = 0;
    u32 skipped_dummies = 0;  // not visible from the shooter
    // Fireball jump.
    bool jump_done = false;
    f32 jump_height = 0.0f;        // highest feet position above the start (jump + fireball)
    f32 jump_self_damage = 0.0f;   // splash self damage (fall damage excluded)
    f32 jump_fall_damage = 0.0f;   // fall damage when landing back on the starting floor
    f32 jump_plain_height = 0.0f;  // the same jump without the fireball
    f32 blast_height = 0.0f;       // standing (no jump) fireball at the feet
    f32 blast_self_damage = 0.0f;
    u32 ticks = 0;  // ticks simulated
};

// Runs the harness on a loaded world (with the "spells" system registered).
// `what`: "all", "storm", "fireball", "jump". Returns the mismatch count.
u32 spike_d_range_run(GameWorld& world, std::string_view what, RangeReport* report);
// Logs the report as a table.
void spike_d_range_print(const RangeReport& report);

}  // namespace game

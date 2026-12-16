// GameRules helpers.
#include "game/shared/game_rules.h"

#include <cstddef>
#include <cstring>

#include "engine/core/bit_equal.h"
#include "engine/core/hash.h"
#include "engine/core/math.h"

namespace game {

u64 game_rules_hash(const GameRules& rules) {
    u8 bytes[sizeof(GameRules)];
    std::memcpy(bytes, &rules, sizeof(GameRules));  // 4-byte fields, no padding; little-endian targets
    // The Sunder block is read only in Sunder: the sandbox hashes the Phase 1 fields (as before it existed).
    const usize n = game_rules_sunder(rules) ? offsetof(GameRules, archetypes) : kGameRulesPhase1FieldCount * 4u;
    const u64 h = grim::hash_bytes(bytes, n, 0x52554C4553303031ull);  // "RULES001"
    // The archetype fields only when archetypes are on, so Classic hashes stay as they were.
    if (!game_rules_archetypes(rules)) return h;
    return grim::hash_bytes(bytes + offsetof(GameRules, archetypes), sizeof(GameRules) - offsetof(GameRules, archetypes),
                            h);
}

namespace {

bool fix(f32& v, f32 fallback, f32 lo, f32 hi) {
    const f32 old = v;
    if (!grim::is_finite(v)) v = fallback;
    v = grim::clamp(v, lo, hi);
    return !grim::bit_equal(old, v);
}

bool fix_bool(u32& v) {
    const u32 old = v;
    v = v ? 1u : 0u;
    return old != v;
}

bool fix_u32(u32& v, u32 lo, u32 hi) {
    const u32 old = v;
    v = v < lo ? lo : (v > hi ? hi : v);
    return old != v;
}

// The Sunder block: times within a day, gold within the 16,000 cap's range.
bool sanitize_sunder(SunderRules& s) {
    const SunderRules d;
    bool changed = false;
    changed |= fix(s.warmup_time, d.warmup_time, 0.0f, 3600.0f);
    changed |= fix(s.countdown_time, d.countdown_time, 0.0f, 600.0f);
    changed |= fix(s.freeze_time, d.freeze_time, 0.0f, 600.0f);
    changed |= fix(s.buy_time, d.buy_time, 0.0f, 600.0f);
    changed |= fix(s.round_time, d.round_time, 5.0f, 3600.0f);
    changed |= fix(s.plant_time, d.plant_time, 0.1f, 60.0f);
    changed |= fix(s.rift_timer, d.rift_timer, 1.0f, 600.0f);
    changed |= fix(s.seal_time, d.seal_time, 0.1f, 120.0f);
    changed |= fix(s.seal_time_sigil, d.seal_time_sigil, 0.1f, 120.0f);
    changed |= fix(s.seal_checkpoint, d.seal_checkpoint, 0.0f, 1.0f);
    changed |= fix(s.round_end_delay, d.round_end_delay, 0.0f, 120.0f);
    changed |= fix(s.halftime_duration, d.halftime_duration, 0.0f, 600.0f);
    changed |= fix(s.overtime_intro, d.overtime_intro, 0.0f, 600.0f);
    changed |= fix(s.match_end_duration, d.match_end_duration, 0.0f, 600.0f);
    changed |= fix(s.seed_pickup_delay, d.seed_pickup_delay, 0.0f, 10.0f);
    changed |= fix_u32(s.max_rounds, 2, 98);
    if (s.max_rounds % 2) {
        ++s.max_rounds;
        changed = true;
    }
    changed |= fix_bool(s.overtime_enable);
    changed |= fix_u32(s.overtime_max_rounds, 2, 30);
    if (s.overtime_max_rounds % 2) {
        ++s.overtime_max_rounds;
        changed = true;
    }
    changed |= fix_bool(s.match_can_clinch);
    changed |= fix_bool(s.channel_interrupt_on_damage);
    changed |= fix(s.rift_radius, d.rift_radius, 0.0f, 16384.0f);
    changed |= fix(s.rift_damage, d.rift_damage, 0.0f, 10000.0f);
    changed |= fix_bool(s.rift_timer_hud);
    constexpr u32 kGoldLimit = 65535;  // PlayerState carries gold in 16 bits
    changed |= fix_u32(s.max_money, 0, kGoldLimit);
    changed |= fix_u32(s.start_money, 0, s.max_money);
    changed |= fix_u32(s.overtime_start_money, 0, s.max_money);
    changed |= fix_u32(s.warmup_money, 0, s.max_money);
    changed |= fix_u32(s.starting_loss_level, 0, kLossBonusLevels - 1);
    changed |= fix_bool(s.buy_refund);
    for (u32* v : {&s.win_elimination, &s.win_time, &s.win_eruption, &s.win_seal, &s.loss_after_plant, &s.plant_reward,
                   &s.seal_reward, &s.kill_reward_default, &s.teamkill_penalty}) {
        changed |= fix_u32(*v, 0, kGoldLimit);
    }
    for (u32& v : s.loss_bonus) changed |= fix_u32(v, 0, kGoldLimit);
    return changed;
}

}  // namespace

bool game_rules_sanitize(GameRules& rules) {
    const GameRules defaults;
    bool changed = false;
    if (rules.mode != static_cast<u32>(GameMode::Sandbox) && rules.mode != static_cast<u32>(GameMode::Sunder)) {
        rules.mode = static_cast<u32>(GameMode::Sandbox);
        changed = true;
    }
    changed |= fix(rules.respawn_time, defaults.respawn_time, -1.0f, 3600.0f);
    changed |= fix_bool(rules.friendly_fire);
    changed |= fix(rules.friendly_fire_direct, defaults.friendly_fire_direct, 0.0f, 1.0f);
    changed |= fix(rules.friendly_fire_area, defaults.friendly_fire_area, 0.0f, 1.0f);
    changed |= fix_bool(rules.fall_damage);
    changed |= fix_bool(rules.cheats);
    changed |= fix(rules.dummy_respawn_scale, defaults.dummy_respawn_scale, 0.0f, 100.0f);
    changed |= sanitize_sunder(rules.sunder);
    changed |= fix_bool(rules.archetypes);
    changed |= fix_u32(rules.archetype_limit, 1, 5);
    return changed;
}

}  // namespace game

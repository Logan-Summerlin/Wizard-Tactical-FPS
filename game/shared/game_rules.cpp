// GameRules helpers.
#include "game/shared/game_rules.h"

#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>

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
    return grim::hash_bytes(bytes + offsetof(GameRules, archetypes),
                            sizeof(GameRules) - offsetof(GameRules, archetypes), h);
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

#define GAME_RULE_INFO(type, field, def, lo, hi, file, key, ...) \
    {key, RuleFile::file, std::is_same_v<type, u32>, static_cast<u32>(offsetof(SunderRules, field)), 1, lo, hi},
#define GAME_RULE_LIST_INFO(type, field, count, lo, hi, file, key, ...) \
    {key, RuleFile::file, std::is_same_v<type, u32>, static_cast<u32>(offsetof(SunderRules, field)), count, lo, hi},
constexpr SunderRuleInfo kRules[kSunderRuleCount] = {
    GAME_SUNDER_RULES(GAME_RULE_INFO, GAME_RULE_INFO, GAME_RULE_LIST_INFO)};
#undef GAME_RULE_INFO
#undef GAME_RULE_LIST_INFO

bool make_even(u32& v) {
    if (v % 2 == 0) return false;
    ++v;
    return true;
}

bool sanitize_sunder(SunderRules& s) {
    const SunderRules defaults;
    bool changed = false;
    for (const SunderRuleInfo& info : kRules) {
        for (u32 i = 0; i < info.count; ++i) {
            const usize at = info.offset + i * 4u;
            unsigned char* const p = reinterpret_cast<unsigned char*>(&s) + at;
            if (info.is_u32) {
                u32 v = 0;
                std::memcpy(&v, p, 4);
                changed |= fix_u32(v, static_cast<u32>(info.min_value), static_cast<u32>(info.max_value));
                std::memcpy(p, &v, 4);
            } else {
                f32 v = 0.0f, fallback = 0.0f;
                std::memcpy(&v, p, 4);
                std::memcpy(&fallback, reinterpret_cast<const unsigned char*>(&defaults) + at, 4);
                changed |= fix(v, fallback, info.min_value, info.max_value);
                std::memcpy(p, &v, 4);
            }
        }
    }
    // Rules between two rows.
    changed |= make_even(s.max_rounds);
    changed |= make_even(s.overtime_max_rounds);
    for (u32* v : {&s.start_money, &s.overtime_start_money, &s.warmup_money}) changed |= fix_u32(*v, 0, s.max_money);
    return changed;
}

}  // namespace

const SunderRuleInfo& sunder_rule_info(SunderRuleIndex rule) {
    GRIM_ASSERT(rule < kSunderRuleCount);
    return kRules[rule];
}

SunderRuleIndex sunder_rule_find(RuleFile file, std::string_view key) {
    for (u32 i = 0; i < kSunderRuleCount; ++i) {
        if (kRules[i].file == file && kRules[i].key == key) return static_cast<SunderRuleIndex>(i);
    }
    return kSunderRuleCount;
}

void sunder_rule_set(SunderRules& rules, SunderRuleIndex rule, u32 element, f32 value) {
    const SunderRuleInfo& info = sunder_rule_info(rule);
    if (element >= info.count) return;
    const f32 v = value >= info.min_value ? grim::min(value, info.max_value) : info.min_value;
    const u32 bits = info.is_u32 ? static_cast<u32>(v) : std::bit_cast<u32>(v);
    std::memcpy(reinterpret_cast<unsigned char*>(&rules) + info.offset + element * 4u, &bits, 4);
}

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

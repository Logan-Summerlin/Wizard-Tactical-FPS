// GameRules helpers.
#include "game/shared/game_rules.h"

#include <cstring>

#include "engine/core/bit_equal.h"
#include "engine/core/hash.h"
#include "engine/core/math.h"

namespace game {

u64 game_rules_hash(const GameRules& rules) {
    u8 bytes[sizeof(GameRules)];
    std::memcpy(bytes, &rules, sizeof(GameRules));  // 4-byte fields, no padding; little-endian targets
    return grim::hash_bytes(bytes, sizeof(bytes), 0x52554C4553303031ull);  // "RULES001"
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

}  // namespace

bool game_rules_sanitize(GameRules& rules) {
    const GameRules defaults;
    bool changed = false;
    if (rules.mode != static_cast<u32>(GameMode::Sandbox)) {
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
    return changed;
}

}  // namespace game

// MoveVars helpers (see move_vars.h).
#include "game/shared/move_vars.h"

#include <cmath>
#include <cstddef>
#include <cstring>
#include <type_traits>

#include "engine/core/hash.h"
#include "engine/core/math.h"

namespace game {

namespace {

#define GAME_MOVE_VAR_INFO(type, field, def, def_text, cvar, lo, hi, help) \
    MoveVarInfo{                                                           \
        #field, cvar, def_text, help, lo, hi, static_cast<u32>(offsetof(MoveVars, field)), std::is_same_v<type, u32>},
const MoveVarInfo kInfos[kMoveVarCount] = {GAME_MOVE_VARS(GAME_MOVE_VAR_INFO)};
#undef GAME_MOVE_VAR_INFO

u32 read_bits(const MoveVars& vars, u32 index) {
    u32 bits = 0;
    std::memcpy(&bits, reinterpret_cast<const unsigned char*>(&vars) + kInfos[index].offset, 4);
    return bits;
}

void write_bits(MoveVars& vars, u32 index, u32 bits) {
    std::memcpy(reinterpret_cast<unsigned char*>(&vars) + kInfos[index].offset, &bits, 4);
}

}  // namespace

const MoveVarInfo* move_var_infos() { return kInfos; }

f32 move_var_get(const MoveVars& vars, u32 index) {
    if (index >= kMoveVarCount) return 0.0f;
    const u32 bits = read_bits(vars, index);
    if (kInfos[index].is_u32) return static_cast<f32>(bits);
    f32 value = 0.0f;
    std::memcpy(&value, &bits, 4);
    return value;
}

void move_var_set(MoveVars& vars, u32 index, f32 value) {
    if (index >= kMoveVarCount) return;
    if (kInfos[index].is_u32) {
        // Round half up, clamp to [0, 2^31) without float->int UB.
        f32 v = (value == value) ? value : 0.0f;
        v = grim::clamp(v, 0.0f, 2147483520.0f);
        write_bits(vars, index, static_cast<u32>(grim::round_to_i32(v)));
        return;
    }
    u32 bits = 0;
    std::memcpy(&bits, &value, 4);
    write_bits(vars, index, bits);
}

u64 move_vars_hash(const MoveVars& vars) {
    unsigned char bytes[4 + kMoveVarCount * 4];
    usize n = 0;
    auto put = [&](u32 v) {
        for (u32 i = 0; i < 4; ++i) bytes[n++] = static_cast<unsigned char>(v >> (8 * i));
    };
    put(kMoveVarsVersion);
    for (u32 i = 0; i < kMoveVarCount; ++i) put(read_bits(vars, i));
    return grim::hash_bytes(bytes, n, 0x6d6f766576617273ull /* "movevars" */);
}

bool move_vars_sanitize(MoveVars& vars) {
    static const MoveVars kDefaults{};
    bool changed = false;
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        const MoveVarInfo& info = kInfos[i];
        const f32 value = move_var_get(vars, i);
        f32 fixed = value;
        if (!std::isfinite(fixed)) fixed = move_var_get(kDefaults, i);
        fixed = grim::clamp(fixed, info.min_value, info.max_value);
        if (info.is_u32) {
            const u32 before = read_bits(vars, i);
            move_var_set(vars, i, fixed);
            if (read_bits(vars, i) != before) changed = true;
        } else if (!(fixed == value)) {  // also catches NaN
            move_var_set(vars, i, fixed);
            changed = true;
        }
    }
    // Cross-field rule: the lethal speed must be above the safe speed. Both stay
    // in range: at the top of sv_fall_fatal's range the safe speed gives way
    // (fall_safe + 1 could exceed it; found by tests/fuzz netproto).
    if (!(vars.fall_fatal > vars.fall_safe)) {
        f32 fatal_max = 0.0f;
        for (u32 i = 0; i < kMoveVarCount; ++i) {
            if (kInfos[i].offset == offsetof(MoveVars, fall_fatal)) fatal_max = kInfos[i].max_value;
        }
        if (vars.fall_safe + 1.0f > fatal_max) vars.fall_safe = fatal_max - 1.0f;
        vars.fall_fatal = vars.fall_safe + 1.0f;
        changed = true;
    }
    return changed;
}

bool move_vars_equal(const MoveVars& a, const MoveVars& b) {
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        if (read_bits(a, i) != read_bits(b, i)) return false;
    }
    return true;
}

}  // namespace game

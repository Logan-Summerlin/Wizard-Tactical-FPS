// Helpers shared by the game protocol fuzz targets (netproto, snapshot, usercmd, demo): netfield-table invariants, field
// edits driven by the input, deterministic random states and message mutation.
#pragma once

#include <bit>
#include <string>

#include "engine/core/rng.h"
#include "game/shared/config_strings.h"
#include "game/shared/game_rules.h"
#include "game/shared/move_vars.h"
#include "game/shared/net_fields.h"
#include "game/shared/usercmd.h"
#include "tests/fuzz/fuzz_common.h"

namespace grim_fuzz {

// ---- Netfield tables ----

inline bool stored_as_float(game::NetFieldKind kind) {
    return kind == game::NetFieldKind::Float || kind == game::NetFieldKind::Fixed ||
           kind == game::NetFieldKind::Angle16 || kind == game::NetFieldKind::Angle8;
}

inline float load_float(const void* object, const game::NetField& f) {
    float v = 0.0f;
    std::memcpy(&v, static_cast<const uint8_t*>(object) + f.offset, sizeof(v));
    return v;
}

// A decoder only stores finite values.
inline bool float_fields_finite(const game::NetFieldTable& table, const void* object) {
    for (uint32_t i = 0; i < table.count; ++i) {
        const game::NetField& f = table.fields[i];
        if (stored_as_float(f.kind) && !std::isfinite(load_float(object, f))) return false;
    }
    return true;
}

// Zeroes non-finite Float fields: decoders reject them, so a server never sends them.
inline void finitize(const game::NetFieldTable& table, void* object) {
    for (uint32_t i = 0; i < table.count; ++i) {
        const game::NetField& f = table.fields[i];
        if (f.kind == game::NetFieldKind::Float && !std::isfinite(load_float(object, f))) {
            std::memset(static_cast<uint8_t*>(object) + f.offset, 0, sizeof(float));
        }
    }
}

// Equal wire values for every field of the table (what the codec promises to reproduce).
inline bool wire_equal(const game::NetFieldTable& table, const void* a, const void* b) {
    return game::net_first_difference(table, a, b) == nullptr;
}

// Overwrites up to `max_edits` fields of `object` (a struct described by `table`) with values from the input.
inline void edit_fields(Reader& in, const game::NetFieldTable& table, void* object, uint32_t max_edits) {
    const uint32_t n = in.u8() % (max_edits + 1);
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t sel = in.u8();
        const game::NetField& f = table.fields[(sel & 0x7Fu) % table.count];
        uint32_t bits = 0;
        if ((sel & 0x80u) == 0) {
            bits = in.u32();
        } else {
            const auto small = static_cast<int8_t>(in.u8());
            bits = stored_as_float(f.kind) ? std::bit_cast<uint32_t>(static_cast<float>(small))
                                           : static_cast<uint32_t>(static_cast<int32_t>(small));
        }
        std::memcpy(static_cast<uint8_t*>(object) + f.offset, &bits, f.size);  // little-endian: the low bytes
    }
}

// A finite float with an interesting distribution (zero, -0, integers, fractions).
inline float random_float(grim::Rng& rng) {
    switch (rng.next_below(5)) {
        case 0: return 0.0f;
        case 1: return -0.0f;
        case 2: return static_cast<float>(rng.range_i32(-5000, 5000));
        case 3: return rng.range_f32(-1.0f, 1.0f);
        default: return rng.range_f32(-20000.0f, 20000.0f);
    }
}

// Fills about 3/4 of the table's fields with random wire values (through net_field_store: quantised and finite).
inline void random_fields(grim::Rng& rng, const game::NetFieldTable& table, void* object) {
    for (uint32_t i = 0; i < table.count; ++i) {
        const game::NetField& f = table.fields[i];
        if (rng.next_below(4) == 0) continue;
        uint32_t wire = 0;
        if (f.kind == game::NetFieldKind::Float) {
            wire = std::bit_cast<uint32_t>(random_float(rng));
        } else {
            const bool var = f.kind == game::NetFieldKind::VarUInt || f.kind == game::NetFieldKind::VarDelta;
            const uint32_t shift = rng.next_below(var ? 32 : 24);
            wire = rng.next_u32() >> shift;
        }
        check(game::net_field_store(f, object, wire));
    }
}

// An entity state of random fields.
inline void random_entity(grim::Rng& rng, uint32_t number, game::EntityState* out) {
    *out = game::EntityState{};
    random_fields(rng, game::entity_state_fields(), out);
    out->number = static_cast<uint16_t>(number);
}

// ---- Settings blocks ----

// MoveVars as a sanitiser leaves them: finite, inside their documented ranges, and unchanged by sanitising again.
inline bool move_vars_sane(game::MoveVars v) {
    const game::MoveVarInfo* infos = game::move_var_infos();
    for (uint32_t i = 0; i < game::kMoveVarCount; ++i) {
        const float x = game::move_var_get(v, i);
        if (!(x >= infos[i].min_value && x <= infos[i].max_value)) return false;
    }
    return v.fall_fatal > v.fall_safe && !game::move_vars_sanitize(v);
}

inline bool rules_sane(game::GameRules r) { return !game::game_rules_sanitize(r); }

// The codecs promise the same 32-bit patterns, not equal floats (-0.0, NaN).
inline bool rules_bits_equal(const game::GameRules& a, const game::GameRules& b) {
    return std::memcmp(static_cast<const void*>(&a), &b, 4 * game::kGameRulesFieldCount) == 0;
}

// Overwrites up to 7 MoveVars / GameRules words with raw input bits.
inline void edit_move_vars(Reader& in, game::MoveVars& v) {
    const uint32_t n = in.u8() % 8;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t index = in.u8() % game::kMoveVarCount;
        const uint32_t bits = in.u32();
        std::memcpy(reinterpret_cast<uint8_t*>(&v) + game::move_var_infos()[index].offset, &bits, sizeof(bits));
    }
}

inline void edit_rules(Reader& in, game::GameRules& r) {
    const uint32_t n = in.u8() % 8;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t index = in.u8() % game::kGameRulesFieldCount;
        const uint32_t bits = in.u32();
        std::memcpy(reinterpret_cast<uint8_t*>(&r) + 4 * index, &bits, sizeof(bits));
    }
}

// ---- Text ----

inline bool printable(std::string_view s) {
    for (const char c : s) {
        if (c < 0x20 || c >= 0x7F) return false;
    }
    return true;
}

// What the game decoders make of a string from the network: cut at the first NUL, other bytes replaced with '?'.
inline std::string net_text(std::string_view s) {
    std::string out(s.substr(0, s.find('\0')));
    for (char& c : out) {
        if (!printable(std::string_view(&c, 1))) c = '?';
    }
    return out;
}

// Up to `max_sets` config strings from the input.
inline void read_config_strings(Reader& in, uint32_t max_sets, uint32_t index_range, game::ConfigStrings* cs) {
    cs->clear();
    const uint32_t sets = in.u8() % max_sets;
    for (uint32_t i = 0; i < sets; ++i) {
        const uint32_t index = in.u16() % index_range;
        cs->set(index, in.chunk8());
    }
}

// ---- Commands and mutation ----

inline game::UserCmd read_cmd(Reader& in) {
    game::UserCmd c;
    c.command_number = in.u32();
    c.tick = in.u32();
    c.pitch = in.u16();
    c.yaw = in.u16();
    c.forward = static_cast<int8_t>(in.u8());
    c.side = static_cast<int8_t>(in.u8());
    c.up = static_cast<int8_t>(in.u8());
    c.fire_fraction = in.u8();
    c.buttons = in.u16();
    c.item_select = in.u8();
    c.interp_ticks = in.u8();
    return c;
}

// Applies up to 16 mutations described by the input to buf[0..*size): flip a bit, store a byte, or truncate.
inline void mutate(Reader& in, uint8_t* buf, uint32_t* size) {
    const uint32_t n = in.u8() % 17;
    for (uint32_t i = 0; i < n && *size > 0; ++i) {
        const uint8_t op = in.u8();
        const uint32_t pos = in.u32() % *size;
        switch (op % 3) {
            case 0: buf[pos] = static_cast<uint8_t>(buf[pos] ^ (1u << ((op >> 2) & 7u))); break;
            case 1: buf[pos] = in.u8(); break;
            default: *size = pos; break;
        }
    }
}

}  // namespace grim_fuzz

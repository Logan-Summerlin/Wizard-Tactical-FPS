// Helpers shared by the game protocol fuzz targets (netproto, snapshot,
// usercmd, demo): netfield-table invariants, fuzz-driven field edits,
// deterministic random replicated states, message mutation and the seed
// writer. See fuzz_common.h for the general rules of a target.
//
// Seeds: the game targets build their seeds with the real encoders. With
// GRIM_FUZZ_WRITE_SEEDS=<dir> in the environment, LLVMFuzzerInitialize writes
// the target's seed inputs to <dir>/<name> and exits (both drivers; the
// input arguments are then ignored). tests/fuzz/make_seeds.py runs this and
// copies the files to tests/fuzz/corpus/<target>/seed_<name>.
#pragma once

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/rng.h"
#include "game/shared/game_rules.h"
#include "game/shared/move_vars.h"
#include "game/shared/net_fields.h"
#include "game/shared/usercmd.h"
#include "tests/fuzz/fuzz_common.h"

namespace game_fuzz {

// A broken invariant: libFuzzer records the input.
inline void check(bool ok) {
    if (!ok) std::abort();
}

// ---- Netfield tables -------------------------------------------------------------------------------

// Fields stored as f32 in the struct.
inline bool stored_as_float(game::NetFieldKind kind) {
    return kind == game::NetFieldKind::Float || kind == game::NetFieldKind::Fixed ||
           kind == game::NetFieldKind::Angle16 || kind == game::NetFieldKind::Angle8;
}

inline float load_float(const void* object, const game::NetField& f) {
    float v = 0.0f;
    std::memcpy(&v, static_cast<const uint8_t*>(object) + f.offset, sizeof(v));
    return v;
}

// Every float-valued field finite (a decoder only stores finite values).
inline bool float_fields_finite(const game::NetFieldTable& table, const void* object) {
    for (uint32_t i = 0; i < table.count; ++i) {
        const game::NetField& f = table.fields[i];
        if (stored_as_float(f.kind) && !std::isfinite(load_float(object, f))) return false;
    }
    return true;
}

// Non-finite Float fields -> 0 (an encoder input a decoder can accept: the
// codec documents that decoders reject NaN/infinity, so a server never sends
// them).
inline void finitize(const game::NetFieldTable& table, void* object) {
    for (uint32_t i = 0; i < table.count; ++i) {
        const game::NetField& f = table.fields[i];
        if (f.kind != game::NetFieldKind::Float || std::isfinite(load_float(object, f))) continue;
        const float zero = 0.0f;
        std::memcpy(static_cast<uint8_t*>(object) + f.offset, &zero, sizeof(zero));
    }
}

// Equal wire values for every field of the table (what the codec promises to reproduce).
inline bool wire_equal(const game::NetFieldTable& table, const void* a, const void* b) {
    return game::net_first_difference(table, a, b) == nullptr;
}

inline void store_int(uint8_t* p, uint32_t size, uint32_t value) {
    if (size == 1) {
        p[0] = static_cast<uint8_t>(value);
    } else if (size == 2) {
        const auto v = static_cast<uint16_t>(value);
        std::memcpy(p, &v, sizeof(v));
    } else {
        std::memcpy(p, &value, sizeof(value));
    }
}

// Overwrites up to `max_edits` fields of `object` (a struct described by
// `table`) with values from the input. Per edit: one selector byte (field
// index; bit 7 set: a small integer follows, one byte) and the value (raw
// 32-bit pattern, so floats can be anything, NaN included).
inline void edit_fields(grim_fuzz::Reader& in, const game::NetFieldTable& table, void* object, uint32_t max_edits) {
    const uint32_t n = in.u8() % (max_edits + 1);
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t sel = in.u8();
        const game::NetField& f = table.fields[(sel & 0x7Fu) % table.count];
        uint8_t* p = static_cast<uint8_t*>(object) + f.offset;
        if ((sel & 0x80u) != 0) {
            const auto small = static_cast<int8_t>(in.u8());
            if (stored_as_float(f.kind)) {
                const auto v = static_cast<float>(small);
                std::memcpy(p, &v, sizeof(v));
            } else {
                store_int(p, f.size, static_cast<uint32_t>(static_cast<int32_t>(small)));
            }
        } else {
            store_int(p, f.size, in.u32());
        }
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

// Fills about 3/4 of the table's fields with random wire values (stored
// through net_field_store, so the result is already quantised and finite).
inline void random_fields(grim::Rng& rng, const game::NetFieldTable& table, void* object) {
    for (uint32_t i = 0; i < table.count; ++i) {
        const game::NetField& f = table.fields[i];
        if (rng.next_below(4) == 0) continue;
        uint32_t wire = 0;
        switch (f.kind) {
            case game::NetFieldKind::Float: wire = std::bit_cast<uint32_t>(random_float(rng)); break;
            case game::NetFieldKind::VarUInt:
            case game::NetFieldKind::VarDelta: {
                const uint32_t shift = rng.next_below(32);
                wire = rng.next_u32() >> shift;
                break;
            }
            default: {
                const uint32_t shift = rng.next_below(24);
                wire = rng.next_u32() >> shift;
                break;
            }
        }
        check(game::net_field_store(f, object, wire));
    }
}

// ---- Settings blocks -----------------------------------------------------------------------------

// MoveVars as a sanitiser leaves them: every field finite and inside its
// documented [min, max] range, fall_fatal above fall_safe, and sanitising
// again changes nothing.
inline bool move_vars_sane(const game::MoveVars& v) {
    const game::MoveVarInfo* infos = game::move_var_infos();
    for (uint32_t i = 0; i < game::kMoveVarCount; ++i) {
        const float x = game::move_var_get(v, i);
        if (!std::isfinite(x) || x < infos[i].min_value || x > infos[i].max_value) return false;
    }
    if (!(v.fall_fatal > v.fall_safe)) return false;
    game::MoveVars again = v;
    return !game::move_vars_sanitize(again);
}

// Bit-exact equality of two GameRules (memcmp is not meaningful for floats:
// -0.0 / NaN; the codecs promise the same 32-bit patterns).
inline bool rules_bits_equal(const game::GameRules& a, const game::GameRules& b) {
    uint32_t wa[game::kGameRulesFieldCount];
    uint32_t wb[game::kGameRulesFieldCount];
    std::memcpy(wa, &a, sizeof(wa));
    std::memcpy(wb, &b, sizeof(wb));
    for (uint32_t i = 0; i < game::kGameRulesFieldCount; ++i) {
        if (wa[i] != wb[i]) return false;
    }
    return true;
}

inline bool rules_sane(const game::GameRules& r) {
    game::GameRules again = r;
    return !game::game_rules_sanitize(again);
}

// Overwrites up to 7 MoveVars / GameRules words with raw input bits.
inline void edit_move_vars(grim_fuzz::Reader& in, game::MoveVars& v) {
    const uint32_t n = in.u8() % 8;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t index = in.u8() % game::kMoveVarCount;
        const uint32_t bits = in.u32();
        std::memcpy(reinterpret_cast<uint8_t*>(&v) + game::move_var_infos()[index].offset, &bits, sizeof(bits));
    }
}

inline void edit_rules(grim_fuzz::Reader& in, game::GameRules& r) {
    const uint32_t n = in.u8() % 8;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t index = in.u8() % game::kGameRulesFieldCount;
        const uint32_t bits = in.u32();
        std::memcpy(reinterpret_cast<uint8_t*>(&r) + 4 * index, &bits, sizeof(bits));
    }
}

// ---- Text -------------------------------------------------------------------------------------------------

// What the game decoders make of a string from the network: cut at the
// first NUL, control and non-ASCII bytes replaced with '?'.
inline std::string net_text(std::string_view s) {
    std::string out(s.substr(0, s.find('\0')));
    for (char& c : out) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u >= 0x7F) c = '?';
    }
    return out;
}

inline bool printable(std::string_view s) {
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u >= 0x7F) return false;
    }
    return true;
}

// ---- UserCmd -------------------------------------------------------------------------------------------------

inline game::UserCmd read_cmd(grim_fuzz::Reader& in) {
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

// ---- Mutation ---------------------------------------------------------------------------------------------

// Applies up to 16 mutations described by the input to buf[0..*size): flip a
// bit, store a byte, or truncate.
inline void mutate(grim_fuzz::Reader& in, uint8_t* buf, uint32_t* size) {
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

// ---- Seeds ----------------------------------------------------------------------------------------------

// Byte builder mirroring grim_fuzz::Reader (little-endian).
struct SeedBytes {
    std::vector<uint8_t> v;

    void u8(uint32_t x) { v.push_back(static_cast<uint8_t>(x)); }
    void u16(uint32_t x) {
        u8(x);
        u8(x >> 8);
    }
    void u32(uint32_t x) {
        u16(x);
        u16(x >> 16);
    }
    void u64(uint64_t x) {
        u32(static_cast<uint32_t>(x));
        u32(static_cast<uint32_t>(x >> 32));
    }
    void f32(float x) { u32(std::bit_cast<uint32_t>(x)); }
    void bytes(const void* data, size_t n) {
        const auto* p = static_cast<const uint8_t*>(data);
        v.insert(v.end(), p, p + n);
    }
    void chunk8(std::string_view s) {
        u8(static_cast<uint32_t>(s.size()));
        bytes(s.data(), s.size());
    }
    void cmd(const game::UserCmd& c) {
        u32(c.command_number);
        u32(c.tick);
        u16(c.pitch);
        u16(c.yaw);
        u8(static_cast<uint8_t>(c.forward));
        u8(static_cast<uint8_t>(c.side));
        u8(static_cast<uint8_t>(c.up));
        u8(c.fire_fraction);
        u16(c.buttons);
        u8(c.item_select);
        u8(c.interp_ticks);
    }
};

// The seed output directory (GRIM_FUZZ_WRITE_SEEDS), or nullptr.
inline const char* seed_dir() {
    const char* dir = std::getenv("GRIM_FUZZ_WRITE_SEEDS");
    return dir && dir[0] ? dir : nullptr;
}

inline void write_seed(const char* dir, const char* name, const void* data, size_t size) {
    const std::string path = std::string(dir) + "/" + name;
    std::FILE* f = std::fopen(path.c_str(), "wb");
    const bool ok = f && std::fwrite(data, 1, size, f) == size;
    const bool closed = f && std::fclose(f) == 0;
    if (!ok || !closed) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        std::abort();
    }
}

// Ends the process after the seeds were written (from LLVMFuzzerInitialize).
[[noreturn]] inline void seeds_written() {
    std::fflush(stdout);
    std::_Exit(0);
}

inline void write_seed(const char* dir, const char* name, const SeedBytes& b) {
    write_seed(dir, name, b.v.data(), b.v.size());
}

}  // namespace game_fuzz

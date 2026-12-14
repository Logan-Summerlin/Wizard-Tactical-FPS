// Netfield tables: field-by-field descriptions of the replicated PODs and the
// Quake 3 style delta codec built on them (PROJECT_PLAN 5.7, 8.4;
// docs/design/netcode.md 3).
//
// A NetFieldTable lists the fields of one trivially copyable struct
// (EntityState, PlayerState, GameEvent, UserCmd) with their byte offset, size
// and wire encoding (NetFieldKind + bit count + scale). Fields are ordered by
// how often they change, so the "last changed field" index of a delta is
// usually small.
//
// Delta encoding of `next` against `base` (both structs of the table's type):
//
//   lc          index of the last changed field + 1 (0 = identical), table.lc_bits wide
//   per field i < lc:
//     changed   1 bit
//     if changed:
//       nonzero 1 bit (0 = the new value is zero: nothing else is written)
//       value   kind-specific encoding (below)
//
// Fields are compared after quantisation (two values that quantise to the same
// wire value are "unchanged"), so a decoder that copies the base and stores
// dequantised changed fields reproduces exactly what the encoder's peer would
// compute. Fields after `lc` and unchanged fields keep the base value.
//
// Encodings (NetFieldKind):
//   UInt      unsigned integer in `bits` (1..32); larger values saturate
//   SInt      two's complement integer in `bits`; out-of-range values saturate
//   Float     exact f32: a 0 bit + 13-bit biased integer when the value is an
//             integer in [-4096, 4095] whose bit pattern round-trips (so -0.0
//             is not compacted), else a 1 bit + the 32 raw bits. Decoders reject
//             NaN and infinities (malformed input).
//   Fixed     f32 as round(v * scale) in a signed `bits` field (saturating):
//             positions use scale 8, 18 bits (1/8 unit, +-16384 units);
//             velocities scale 8, 16 bits (1/8 u/s, +-4096 u/s)
//   Angle16   f32 degrees as a 16-bit angle (360/65536 steps); decodes to [0, 360)
//   Angle8    f32 degrees as an 8-bit angle (360/256 steps)
//   VarUInt   u32 as a var_u32 (7-bit groups)
//   VarDelta  u32 as zig-zag var_i32 of (value - base value), modulo 2^32:
//             counters that grow by small steps (command numbers, ticks)
//
// Every decoder is bounds-checked (grim::BitReader sticky errors) and
// validates what it stores; a malformed delta returns false and the partially
// decoded output must be discarded. Nothing allocates.
#pragma once

#include <cstddef>

#include "engine/core/bitstream.h"
#include "engine/core/types.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/usercmd.h"

namespace game {

enum class NetFieldKind : u8 {
    UInt,
    SInt,
    Float,
    Fixed,
    Angle16,
    Angle8,
    VarUInt,
    VarDelta,
};

const char* net_field_kind_name(NetFieldKind kind);

struct NetField {
    const char* name;       // "origin.x" (diagnostics, cl_showerror)
    u32 offset;             // byte offset in the struct
    u8 size;                // field size in bytes: 1, 2 or 4
    u8 bits;                // UInt/SInt/Fixed: wire bits (1..32); ignored otherwise
    NetFieldKind kind;
    f32 scale;              // Fixed: steps per unit (8 = 1/8 unit resolution)
};

struct NetFieldTable {
    const char* name;       // "EntityState"
    const NetField* fields;
    u32 count;
    u32 struct_size;        // sizeof the described struct
    u32 lc_bits;            // bits of the "last changed" index (count fits)
};

// The built-in tables (static data, validated by net_fields_self_check()).
const NetFieldTable& entity_state_fields();
const NetFieldTable& player_state_fields();
const NetFieldTable& game_event_fields();   // GameEvent without `tick` (written per tick group)
const NetFieldTable& usercmd_fields();

// Validates every built-in table: offsets/sizes inside the struct, no field
// overlaps, bit counts in range, lc_bits wide enough. Returns false (and
// logs) on a programming error. Tests call it; the codecs assume it holds.
bool net_fields_self_check();

// ---- Per-field helpers ----------------------------------------------------------------------

// The wire value of field `f` of `object` (quantised, as a 32-bit pattern):
// equality of wire values is what "unchanged" means.
u32 net_field_wire(const NetField& f, const void* object);
// Stores a wire value into the field (dequantising). Returns false when the
// value is not acceptable for the field (non-finite Float).
bool net_field_store(const NetField& f, void* object, u32 wire);

// ---- Delta codec ------------------------------------------------------------------------------

// Number of fields whose wire values differ (0 = identical for the table).
u32 net_delta_changed_fields(const NetFieldTable& table, const void* base, const void* next);
// Index of the last differing field + 1 (0 = identical).
u32 net_delta_last_changed(const NetFieldTable& table, const void* base, const void* next);

// Writes the delta of `next` against `base` (both table.struct_size bytes).
// Returns the number of fields written as changed. Check writer.overflowed().
u32 net_delta_write(grim::BitWriter& writer, const NetFieldTable& table, const void* base, const void* next);

// Reads a delta: `out` = base with the changed fields replaced. `base` and
// `out` may alias. Returns false (reader error set; discard `out`) on
// malformed input: lc out of range, a non-finite Float, or truncation.
bool net_delta_read(grim::BitReader& reader, const NetFieldTable& table, const void* base, void* out);

// Copies `src` with every field quantised exactly as the codec would deliver
// it (what a client holds after decoding). Fields not in the table are copied
// unchanged. Used by tests and to compare server values with client values.
void net_quantize_copy(const NetFieldTable& table, const void* src, void* out);

// First field whose wire values differ, or nullptr. For cl_showerror.
const NetField* net_first_difference(const NetFieldTable& table, const void* a, const void* b);

// ---- Typed conveniences --------------------------------------------------------------------------

inline u32 net_delta_write(grim::BitWriter& w, const EntityState& base, const EntityState& next) {
    return net_delta_write(w, entity_state_fields(), &base, &next);
}
inline bool net_delta_read(grim::BitReader& r, const EntityState& base, EntityState& out) {
    return net_delta_read(r, entity_state_fields(), &base, &out);
}
inline u32 net_delta_write(grim::BitWriter& w, const PlayerState& base, const PlayerState& next) {
    return net_delta_write(w, player_state_fields(), &base, &next);
}
inline bool net_delta_read(grim::BitReader& r, const PlayerState& base, PlayerState& out) {
    return net_delta_read(r, player_state_fields(), &base, &out);
}
inline u32 net_delta_write(grim::BitWriter& w, const UserCmd& base, const UserCmd& next) {
    return net_delta_write(w, usercmd_fields(), &base, &next);
}
inline bool net_delta_read(grim::BitReader& r, const UserCmd& base, UserCmd& out) {
    return net_delta_read(r, usercmd_fields(), &base, &out);
}

// ---- Bit writer rewind ------------------------------------------------------------------------------

// A saved BitWriter position. restore() rewinds the writer to it and clears
// the partially written byte's discarded bits, so writing can continue as if
// nothing had been written after the mark (budgeted snapshot encoding:
// "try to add this entity, undo if it does not fit").
class BitMark {
public:
    BitMark() = default;
    BitMark(grim::BitWriter& writer, u8* buffer) : saved_(writer), buffer_(buffer) {}
    void restore(grim::BitWriter& writer) const;
    usize bits() const { return saved_.bits_written(); }

private:
    grim::BitWriter saved_;
    u8* buffer_ = nullptr;
};

}  // namespace game

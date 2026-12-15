// PVS row run-length coding shared by the .gbsp loader (engine/bsp) and the
// map compiler (tools/grimc).
//
// A decompressed PVS row is `row_bytes` bytes; bit c (byte c >> 3, bit c & 7)
// set means cluster c is potentially visible. Rows are compressed the Quake
// way (engine/formats/gbsp.h VisHeader): a non-zero byte is copied as is; a
// zero byte is followed by a count byte (1..255) giving the number of zero
// bytes to emit.
#pragma once

#include "engine/core/array.h"
#include "engine/core/types.h"

namespace grim {

// Decompresses one row starting at `src[offset]` into `out` (row_bytes).
// Strict: fails (returns false) if the data ends before the row is complete
// or a zero run would write past the end of the row. On success `*consumed`
// (optional) receives the number of compressed bytes read.
bool vis_decompress_row(Span<const u8> src, usize offset, u8* out, u32 row_bytes, usize* consumed = nullptr);

// Appends the compressed form of `row` (row_bytes bytes) to `out`.
void vis_compress_row(const u8* row, u32 row_bytes, Array<u8>& out);

// Upper bound of the compressed size of one row (worst case: alternating
// zero and non-zero bytes produce 3 bytes per 2 input bytes).
constexpr usize vis_compressed_row_bound(u32 row_bytes) { return static_cast<usize>(row_bytes) * 3 / 2 + 2; }

// Number of set bits among the first `bit_count` bits of a row.
u32 vis_count_bits(const u8* row, u32 bit_count);

}  // namespace grim

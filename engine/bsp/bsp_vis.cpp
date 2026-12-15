// PVS rows: run-length compression, decompression and bit counting (see bsp_vis.h).
#include "engine/bsp/bsp_vis.h"

#include <bit>
#include <cstring>

namespace grim {

bool vis_decompress_row(Span<const u8> src, usize offset, u8* out, u32 row_bytes, usize* consumed) {
    usize in = offset;
    u32 written = 0;
    while (written < row_bytes) {
        if (in >= src.size()) return false;
        const u8 b = src[in++];
        if (b != 0) {
            out[written++] = b;
            continue;
        }
        if (in >= src.size()) return false;
        const u32 run = src[in++];
        if (run > row_bytes - written) return false;
        std::memset(out + written, 0, run);
        written += run;
        // A zero-length run is legal but pointless; it cannot loop forever
        // because every iteration consumes input.
    }
    if (consumed) *consumed = in - offset;
    return true;
}

void vis_compress_row(const u8* row, u32 row_bytes, Array<u8>& out) {
    u32 i = 0;
    while (i < row_bytes) {
        if (row[i] != 0) {
            out.push_back(row[i]);
            ++i;
            continue;
        }
        u32 run = 0;
        while (i < row_bytes && row[i] == 0 && run < 255) {
            ++run;
            ++i;
        }
        out.push_back(0);
        out.push_back(static_cast<u8>(run));
    }
}

u32 vis_count_bits(const u8* row, u32 bit_count) {
    u32 count = 0;
    const u32 full = bit_count >> 3;
    for (u32 i = 0; i < full; ++i) count += static_cast<u32>(std::popcount(static_cast<unsigned>(row[i])));
    const u32 rest = bit_count & 7u;
    if (rest) count += static_cast<u32>(std::popcount(static_cast<unsigned>(row[full] & ((1u << rest) - 1u))));
    return count;
}

}  // namespace grim

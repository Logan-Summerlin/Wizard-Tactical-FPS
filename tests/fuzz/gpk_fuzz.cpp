// Fuzz target: .gpk pack reader from memory (engine/fs/gpk_reader.h).
//
// Input: byte 0 = flags, then the pack image.
//   flags & 1  fix-up: recompute every in-range entry's path_hash from its
//              name, sort the TOC by path_hash and recompute the manifest
//              checksum, so mutations get past the hash checks and reach the
//              structural validation, lookup and decompression code;
//   flags & 2  fix-up also recomputes content_hash of stored entries;
//   flags & 4  open_memory(copy = true) instead of reading in place;
//   flags & 8  read() verifies content hashes.
// For a pack that opens: every entry's name is found again by find(), its
// data is read (LZ4 entries decompressed into a buffer of exactly `size`
// bytes) and read_into() rejects a too-small buffer. Nothing touches the
// filesystem.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "engine/core/hash.h"
#include "engine/formats/gpk.h"
#include "engine/fs/gpk_reader.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

void fixup(u8* data, usize size, bool content) {
    if (size < sizeof(gpk::Header)) return;
    gpk::Header h;
    std::memcpy(&h, data, sizeof(h));
    const u64 toc_bytes = static_cast<u64>(h.file_count) * sizeof(gpk::TocEntry);
    if (h.toc_offset % 8 != 0 || h.toc_offset < sizeof(h) || h.toc_offset > size || toc_bytes > size - h.toc_offset)
        return;
    auto* toc = reinterpret_cast<gpk::TocEntry*>(data + h.toc_offset);
    const bool names_ok = h.names_offset <= size && h.names_size <= size - h.names_offset;
    for (u32 i = 0; i < h.file_count; ++i) {
        gpk::TocEntry& e = toc[i];
        if (names_ok && e.name_offset < h.names_size) {
            const char* name = reinterpret_cast<const char*>(data + h.names_offset + e.name_offset);
            const usize room = static_cast<usize>(h.names_size - e.name_offset);
            const void* nul = std::memchr(name, '\0', room);
            const usize len = nul ? static_cast<usize>(static_cast<const char*>(nul) - name) : room;
            e.path_hash = hash_bytes(name, len);
        }
        if (content && !(e.flags & gpk::kEntryLz4) && e.data_offset <= size && e.stored_size <= size - e.data_offset) {
            e.content_hash = hash_bytes(data + e.data_offset, e.stored_size);
        }
    }
    std::sort(toc, toc + h.file_count,
              [](const gpk::TocEntry& a, const gpk::TocEntry& b) { return a.path_hash < b.path_hash; });
    h.manifest_checksum = hash_bytes(toc, static_cast<usize>(toc_bytes));
    std::memcpy(data, &h, sizeof(h));
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    const u8 flags = data[0];
    const usize n = size - 1;
    // 8-byte aligned copy (the reader accesses the TOC in place).
    std::vector<u64> storage((n + 7) / 8 + 1);
    u8* image = reinterpret_cast<u8*>(storage.data());
    if (n) std::memcpy(image, data + 1, n);
    if (flags & 1) fixup(image, n, (flags & 2) != 0);

    GpkReader reader;
    if (!reader.open_memory(n ? image : nullptr, n, (flags & 4) != 0)) {
        check(!reader.is_open() && reader.file_count() == 0);
        return 0;
    }
    check(reader.is_open());
    const bool verify = (flags & 8) != 0;
    const u32 count = reader.file_count() < 512 ? reader.file_count() : 512;
    std::vector<u8> small;
    for (u32 i = 0; i < count; ++i) {
        const char* name = reader.name(i);
        const usize len = std::strlen(name);
        check(len > 0 && len < kGpkMaxPath);
        const i32 found = reader.find(name);
        check(found >= 0 && std::strcmp(reader.name(static_cast<u32>(found)), name) == 0);
        const gpk::TocEntry& e = reader.entry(i);
        check(reader.stored_bytes(i).size() == e.stored_size);
        Result<Blob> blob = reader.read(i, MemTag::Temp, verify, (i & 1) != 0);
        if (blob) check(blob->size() == e.size);
        if (e.size > 0) {
            small.assign(e.size - 1, 0);
            check(!reader.read_into(i, small.data(), small.size(), false));
        }
    }
    check(reader.find("") < 0);
    check(reader.find("no/such/file.txt") < 0 || reader.file_count() > 0);
    reader.close();
    check(!reader.is_open());
    return 0;
}

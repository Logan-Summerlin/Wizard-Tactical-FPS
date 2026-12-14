// .gpk: Grimoire pack file, version 1. Written by `pakc`, read by engine/fs.
//
//   Header
//   TocEntry[file_count]   sorted by path_hash ascending (binary search)
//   names                  NUL-terminated normalised paths ("textures/gb_floor.gtex")
//   data                   file blobs, each 16-byte aligned, LZ4 block-compressed or stored
//
// Path normalisation (fs::normalize_path): lower-case, '/' separators, no
// leading "./" or '/', no ".." segments. path_hash = xxh64(normalised, seed 0).
// manifest_checksum = xxh64 over the TocEntry array; servers advertise it for
// sv_pure (PROJECT_PLAN §5.8).
#pragma once

#include <cstdint>

namespace grim::gpk {

constexpr uint32_t kMagic   = 0x314B5047u;  // "GPK1"
constexpr uint32_t kVersion = 1;

struct Header {
    uint32_t magic;
    uint32_t version;
    uint32_t file_count;
    uint32_t flags;               // reserved, 0
    uint64_t toc_offset;
    uint64_t names_offset;
    uint64_t names_size;
    uint64_t manifest_checksum;   // xxh64 of the TOC bytes
};

enum EntryFlags : uint32_t {
    kEntryLz4 = 1u << 0,          // data is one LZ4 block (LZ4_decompress_safe) of stored_size bytes
};

struct TocEntry {
    uint64_t path_hash;           // xxh64 of the normalised path
    uint64_t data_offset;         // from the start of the pack
    uint64_t content_hash;        // xxh64 of the uncompressed bytes
    uint32_t stored_size;         // bytes on disk
    uint32_t size;                // uncompressed bytes
    uint32_t name_offset;         // into the names block
    uint32_t flags;               // EntryFlags
};
static_assert(sizeof(TocEntry) == 40, "gpk::TocEntry layout");

}  // namespace grim::gpk

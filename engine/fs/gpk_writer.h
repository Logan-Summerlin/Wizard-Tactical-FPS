// GpkWriter: builds .gpk packs (engine/formats/gpk.h). Used by the pakc tool and by tests; runtime code may use it too
// (it follows the runtime rules: no exceptions, engine containers, tracked memory with MemTag::Tools by default).
#pragma once

#include <span>
#include <string_view>

#include "engine/core/array.h"
#include "engine/core/hash_map.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

struct GpkWriteStats {
    u32 file_count = 0;
    u32 compressed_count = 0;
    u64 total_size = 0;    // sum of uncompressed sizes
    u64 total_stored = 0;  // sum of stored sizes
    u64 pack_size = 0;     // bytes of the whole pack
    u64 manifest_checksum = 0;
};

class GpkWriter {
public:
    static constexpr int kDefaultLevel = 9;

    explicit GpkWriter(MemTag tag = MemTag::Tools);
    ~GpkWriter();
    GpkWriter(const GpkWriter&) = delete;
    GpkWriter& operator=(const GpkWriter&) = delete;

    // LZ4-HC level for subsequent add_file calls (clamped to 2..12).
    void set_level(int level);
    int level() const { return level_; }

    // Adds one file; `data` is copied (or compressed) immediately.
    Status add_file(std::string_view path, const void* data, usize size, bool compress = true);
    Status add_file(std::string_view path, std::span<const u8> bytes, bool compress = true) {
        return add_file(path, bytes.data(), bytes.size(), compress);
    }
    // True when a file with this (normalised) path was added.
    bool contains(std::string_view path) const;
    u32 file_count() const { return static_cast<u32>(files_.size()); }
    void clear();

    // Builds the pack image in memory (replaces the contents of `out`).
    Status build(Array<u8>& out, GpkWriteStats* stats = nullptr) const;
    // Writes the pack to `out_path` through a temporary file in the same
    // directory that is synced and renamed over the target.
    Status write(const char* out_path, GpkWriteStats* stats = nullptr) const;

private:
    struct Pending {
        u32 name_offset;  // into names_
        u32 name_length;
        u64 path_hash;
        u64 content_hash;
        u32 size;
        u32 stored_size;
        u32 flags;
        u8* stored;  // mem_alloc'd stored bytes (nullptr when empty)
    };
    using SinkFn = bool (*)(const void* data, usize size, void* user);
    Status emit(SinkFn sink, void* user, GpkWriteStats* stats) const;
    const char* name_of(const Pending& p) const { return names_.data() + p.name_offset; }

    MemTag tag_;
    int level_ = kDefaultLevel;
    Array<Pending> files_;
    Array<char> names_;          // NUL-separated normalised paths (add order)
    HashMap<u64, u32> by_hash_;  // path_hash -> index in files_
};

}  // namespace grim

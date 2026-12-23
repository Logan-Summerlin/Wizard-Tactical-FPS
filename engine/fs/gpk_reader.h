// GpkReader: opens and validates one .gpk pack (engine/formats/gpk.h) and reads its files. Used by the VFS mount table
// and by tools (pakc list / extract / verify). Opening TOC: 8-byte aligned, after the header, inside the file; its
// xxh64 must equal header.manifest_checksum.
#pragma once

#include <span>
#include <string_view>

#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/formats/gpk.h"
#include "engine/fs/blob.h"
#include "engine/fs/fs_os.h"

namespace grim {

inline constexpr u32 kGpkMaxFiles = 1u << 20;  // 1,048,576 entries per pack
inline constexpr usize kGpkMaxPath = 1024;     // max normalised path length + 1
inline constexpr usize kGpkDataAlign = 16;     // writer alignment of file data

class GpkReader {
public:
    GpkReader() = default;
    ~GpkReader() { close(); }
    GpkReader(const GpkReader&) = delete;
    GpkReader& operator=(const GpkReader&) = delete;

    // Opens and validates a pack file. Closes any previously opened pack.
    Status open(const char* real_path);
    // Validates a pack image in memory. With copy == false the caller keeps
    // `data` alive (and unchanged) until close().
    Status open_memory(const void* data, usize size, bool copy = true);
    void close();
    bool is_open() const { return data_ != nullptr; }

    u32 file_count() const { return file_count_; }
    u64 manifest_checksum() const { return manifest_; }
    // Real path given to open(), or "<memory>".
    const char* path() const { return path_; }
    // True when the pack is memory-mapped (false: read into memory or a buffer).
    bool is_mapped() const { return mapping_.data != nullptr; }
    u64 byte_size() const { return size_; }

    // Entry index for an already normalised path (see normalize_path), or -1.
    i32 find(std::string_view normalized_path) const;
    // Same with a precomputed hash_bytes(normalized_path).
    i32 find(std::string_view normalized_path, u64 path_hash) const;

    // Accessors for index < file_count() (asserted).
    const gpk::TocEntry& entry(u32 index) const;
    // Validated, NUL-terminated, normalised path of an entry.
    const char* name(u32 index) const;
    bool is_compressed(u32 index) const { return (entry(index).flags & gpk::kEntryLz4) != 0; }
    // Raw stored bytes of an entry (compressed or not).
    std::span<const u8> stored_bytes(u32 index) const;

    // Reads (and decompresses) an entry into a new Blob. With verify the
    // content_hash is checked. nul_terminate adds a terminator after size().
    Result<Blob> read(u32 index, MemTag tag, bool verify, bool nul_terminate = false) const;
    // Reads into caller memory of at least entry(index).size bytes.
    Status read_into(u32 index, void* dst, usize dst_capacity, bool verify) const;

private:
    Status validate();

    const u8* data_ = nullptr;
    u64 size_ = 0;
    const gpk::TocEntry* toc_ = nullptr;
    const char* names_ = nullptr;
    u64 names_size_ = 0;
    u32 file_count_ = 0;
    u64 manifest_ = 0;
    u8* owned_ = nullptr;  // read-into-memory fallback or open_memory copy
    fs_os::Mapping mapping_{};
    char path_[fs_os::kMaxRealPath] = "<memory>";
};

}  // namespace grim

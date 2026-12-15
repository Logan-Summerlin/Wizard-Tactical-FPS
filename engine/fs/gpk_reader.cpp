// .gpk pack reader: validation, lookup and decompression (see gpk_reader.h).
#include "engine/fs/gpk_reader.h"

#include <bit>
#include <cstring>

#include <lz4.h>

#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

static_assert(std::endian::native == std::endian::little, ".gpk is little-endian; big-endian hosts need byte swapping");
static_assert(sizeof(gpk::Header) == 48, "gpk::Header layout");
static_assert(alignof(gpk::TocEntry) == 8, "gpk::TocEntry alignment");

namespace {

// Upper bound of the LZ4 block expansion ratio (each 255-valued length byte
// expands to at most 255 output bytes) plus slack for tiny blocks. Prevents
// a corrupt TOC from making read() allocate gigabytes for a few stored bytes.
constexpr u64 kLz4MaxRatio = 256;
constexpr u64 kLz4RatioSlack = 64;

}  // namespace

Status GpkReader::open(const char* real_path) {
    close();
    if (!real_path || real_path[0] == '\0') return make_error(ErrorCode::InvalidArgument, "gpk: empty path");
    if (std::strlen(real_path) >= sizeof(path_)) return make_error(ErrorCode::InvalidArgument, "gpk: path too long");

    fs_os::Mapping mapping;
    if (fs_os::map_file(real_path, &mapping)) {
        mapping_ = mapping;
        data_ = mapping.data;
        size_ = mapping.size;
    } else {
        // Fallback: read the whole file (also handles zero-length files, which
        // cannot be mapped, so they fail validation with a proper message).
        fs_os::File file;
        u64 size = 0;
        if (!fs_os::open_read(real_path, &file, &size)) {
            return make_error(ErrorCode::NotFound, "gpk: cannot open '%s'", real_path);
        }
        if (size > static_cast<u64>(static_cast<usize>(-1) / 2)) {
            fs_os::close(&file);
            return make_error(ErrorCode::LimitExceeded, "gpk: '%s' is too large", real_path);
        }
        if (size > 0) log_warn("gpk: memory-mapping '%s' failed; reading it into memory", real_path);
        u8* buffer = static_cast<u8*>(mem_alloc(static_cast<usize>(size), kMemMinAlign, MemTag::Core));
        if (!buffer) {
            fs_os::close(&file);
            return make_error(ErrorCode::OutOfMemory, "gpk: no memory for '%s' (%llu bytes)", real_path,
                              static_cast<unsigned long long>(size));
        }
        const bool ok = fs_os::read_exact(file, buffer, static_cast<usize>(size));
        fs_os::close(&file);
        if (!ok) {
            mem_free(buffer);
            return make_error(ErrorCode::Io, "gpk: read error in '%s'", real_path);
        }
        owned_ = buffer;
        data_ = buffer;
        size_ = size;
    }
    str_copy(path_, sizeof(path_), real_path);

    Status status = validate();
    if (!status) {
        Error e = error_with_context(status.error(), real_path);
        close();
        return e;
    }
    return {};
}

Status GpkReader::open_memory(const void* data, usize size, bool copy) {
    close();
    if (!data && size > 0) return make_error(ErrorCode::InvalidArgument, "gpk: null buffer");
    // The TOC is accessed in place, so an unaligned caller buffer is copied.
    if (data && reinterpret_cast<uintptr_t>(data) % alignof(gpk::TocEntry) != 0) copy = true;
    if (copy) {
        u8* buffer = static_cast<u8*>(mem_alloc(size, kMemMinAlign, MemTag::Core));
        if (!buffer) return make_error(ErrorCode::OutOfMemory, "gpk: no memory for a %zu byte pack", size);
        if (size > 0) std::memcpy(buffer, data, size);
        owned_ = buffer;
        data_ = buffer;
    } else {
        // A zero-length caller buffer still needs a non-null data_ for is_open().
        static const u8 kEmpty[1] = {0};
        data_ = data ? static_cast<const u8*>(data) : kEmpty;
    }
    size_ = size;
    str_copy(path_, sizeof(path_), "<memory>");
    Status status = validate();
    if (!status) {
        close();
        return status;
    }
    return {};
}

void GpkReader::close() {
    if (mapping_.data) fs_os::unmap_file(&mapping_);
    if (owned_) mem_free(owned_);
    owned_ = nullptr;
    data_ = nullptr;
    size_ = 0;
    toc_ = nullptr;
    names_ = nullptr;
    names_size_ = 0;
    file_count_ = 0;
    manifest_ = 0;
    str_copy(path_, sizeof(path_), "<memory>");
}

Status GpkReader::validate() {
    const u64 size = size_;
    if (size < sizeof(gpk::Header)) {
        return make_error(ErrorCode::Corrupt, "truncated pack (%llu bytes, header needs %zu)",
                          static_cast<unsigned long long>(size), sizeof(gpk::Header));
    }
    gpk::Header h;
    std::memcpy(&h, data_, sizeof(h));
    if (h.magic != gpk::kMagic) return make_error(ErrorCode::Corrupt, "bad magic 0x%08x (not a .gpk)", h.magic);
    if (h.version != gpk::kVersion) return make_error(ErrorCode::Unsupported, "unsupported .gpk version %u", h.version);
    if (h.flags != 0) return make_error(ErrorCode::Unsupported, "unknown header flags 0x%08x", h.flags);
    if (h.file_count > kGpkMaxFiles) {
        return make_error(ErrorCode::Corrupt, "file count %u exceeds the limit %u", h.file_count, kGpkMaxFiles);
    }

    // TOC: aligned (zero-copy access), after the header, inside the file.
    const u64 toc_bytes = static_cast<u64>(h.file_count) * sizeof(gpk::TocEntry);  // <= 40 MiB, no overflow
    if (h.toc_offset % alignof(gpk::TocEntry) != 0 || h.toc_offset < sizeof(gpk::Header) || h.toc_offset > size ||
        toc_bytes > size - h.toc_offset) {
        return make_error(ErrorCode::Corrupt, "TOC (offset %llu, %u entries) outside the file",
                          static_cast<unsigned long long>(h.toc_offset), h.file_count);
    }
    // Names block inside the file; terminated so every in-range name_offset
    // yields a NUL-terminated string inside the block.
    if (h.names_offset > size || h.names_size > size - h.names_offset) {
        return make_error(ErrorCode::Corrupt, "names block (offset %llu, %llu bytes) outside the file",
                          static_cast<unsigned long long>(h.names_offset),
                          static_cast<unsigned long long>(h.names_size));
    }
    const char* names = reinterpret_cast<const char*>(data_ + h.names_offset);
    if (h.file_count > 0 && (h.names_size == 0 || names[h.names_size - 1] != '\0')) {
        return make_error(ErrorCode::Corrupt, "names block is empty or not NUL-terminated");
    }
    const auto* toc = reinterpret_cast<const gpk::TocEntry*>(data_ + h.toc_offset);
    const u64 manifest = hash_bytes(toc, static_cast<usize>(toc_bytes));
    if (manifest != h.manifest_checksum) {
        return make_error(ErrorCode::Corrupt, "manifest checksum mismatch (TOC is damaged)");
    }

    u64 run_start = 0;  // first index of the current equal-hash run
    for (u32 i = 0; i < h.file_count; ++i) {
        const gpk::TocEntry& e = toc[i];
        if ((e.flags & ~static_cast<u32>(gpk::kEntryLz4)) != 0) {
            return make_error(ErrorCode::Unsupported, "entry %u: unknown flags 0x%08x", i, e.flags);
        }
        // Name.
        if (e.name_offset >= h.names_size) {
            return make_error(ErrorCode::Corrupt, "entry %u: name offset %u outside the names block", i, e.name_offset);
        }
        const char* name = names + e.name_offset;
        const u64 room = h.names_size - e.name_offset;
        const usize scan = static_cast<usize>(room < kGpkMaxPath ? room : kGpkMaxPath);
        const void* nul = std::memchr(name, '\0', scan);
        if (!nul) return make_error(ErrorCode::Corrupt, "entry %u: name is unterminated or too long", i);
        const usize len = static_cast<usize>(static_cast<const char*>(nul) - name);
        if (len == 0) return make_error(ErrorCode::Corrupt, "entry %u: empty name", i);
        char normalized[kGpkMaxPath];
        if (!normalize_path(std::string_view(name, len), normalized, sizeof(normalized)) ||
            std::memcmp(normalized, name, len + 1) != 0) {
            return make_error(ErrorCode::Corrupt, "entry %u: name is not a normalised path", i);
        }
        if (hash_bytes(name, len) != e.path_hash) {
            return make_error(ErrorCode::Corrupt, "entry %u ('%.64s'): path hash mismatch", i, name);
        }
        // Order (binary search) and uniqueness inside equal-hash runs.
        if (i > 0) {
            const u64 prev = toc[i - 1].path_hash;
            if (e.path_hash < prev)
                return make_error(ErrorCode::Corrupt, "entry %u: TOC is not sorted by path hash", i);
            if (e.path_hash != prev) {
                run_start = i;
            } else {
                for (u64 j = run_start; j < i; ++j) {
                    if (std::strcmp(names + toc[j].name_offset, name) == 0) {
                        return make_error(ErrorCode::Corrupt, "entry %u: duplicate path '%.64s'", i, name);
                    }
                }
            }
        }
        // Data range.
        if (e.data_offset > size || e.stored_size > size - e.data_offset) {
            return make_error(ErrorCode::Corrupt, "entry %u ('%.64s'): data outside the file", i, name);
        }
        // Sizes.
        if ((e.flags & gpk::kEntryLz4) != 0) {
            if (e.size == 0 || e.size > static_cast<u32>(LZ4_MAX_INPUT_SIZE) || e.stored_size == 0 ||
                e.stored_size > static_cast<u32>(LZ4_COMPRESSBOUND(e.size)) ||
                static_cast<u64>(e.size) > static_cast<u64>(e.stored_size) * kLz4MaxRatio + kLz4RatioSlack) {
                return make_error(ErrorCode::Corrupt, "entry %u ('%.64s'): implausible LZ4 sizes %u -> %u", i, name,
                                  e.stored_size, e.size);
            }
        } else if (e.stored_size != e.size) {
            return make_error(ErrorCode::Corrupt, "entry %u ('%.64s'): stored size %u != size %u", i, name,
                              e.stored_size, e.size);
        }
    }

    toc_ = toc;
    names_ = names;
    names_size_ = h.names_size;
    file_count_ = h.file_count;
    manifest_ = h.manifest_checksum;
    return {};
}

i32 GpkReader::find(std::string_view normalized_path) const {
    return find(normalized_path, hash_bytes(normalized_path.data(), normalized_path.size()));
}

i32 GpkReader::find(std::string_view normalized_path, u64 path_hash) const {
    if (!toc_ || file_count_ == 0) return -1;
    // Lower bound of path_hash.
    u32 lo = 0;
    u32 hi = file_count_;
    while (lo < hi) {
        const u32 mid = lo + (hi - lo) / 2;
        if (toc_[mid].path_hash < path_hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    // Compare names over the (normally one-entry) run of equal hashes.
    for (u32 i = lo; i < file_count_ && toc_[i].path_hash == path_hash; ++i) {
        const char* name = names_ + toc_[i].name_offset;
        if (std::strlen(name) == normalized_path.size() &&
            std::memcmp(name, normalized_path.data(), normalized_path.size()) == 0) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

const gpk::TocEntry& GpkReader::entry(u32 index) const {
    GRIM_ASSERTF(index < file_count_, "gpk entry %u out of range (%u)", index, file_count_);
    return toc_[index];
}

const char* GpkReader::name(u32 index) const { return names_ + entry(index).name_offset; }

std::span<const u8> GpkReader::stored_bytes(u32 index) const {
    const gpk::TocEntry& e = entry(index);
    return std::span<const u8>(data_ + e.data_offset, e.stored_size);
}

Status GpkReader::read_into(u32 index, void* dst, usize dst_capacity, bool verify) const {
    if (index >= file_count_) return make_error(ErrorCode::InvalidArgument, "gpk: entry %u out of range", index);
    const gpk::TocEntry& e = toc_[index];
    if (dst_capacity < e.size || (!dst && e.size > 0)) {
        return make_error(ErrorCode::InvalidArgument, "gpk: buffer too small for '%s'", name(index));
    }
    const u8* src = data_ + e.data_offset;
    if ((e.flags & gpk::kEntryLz4) != 0) {
        const int got = LZ4_decompress_safe(reinterpret_cast<const char*>(src), static_cast<char*>(dst),
                                            static_cast<int>(e.stored_size), static_cast<int>(e.size));
        if (got < 0) return make_error(ErrorCode::Corrupt, "'%s': damaged LZ4 data", name(index));
        if (static_cast<u32>(got) != e.size) {
            return make_error(ErrorCode::Corrupt, "'%s': decompressed %d bytes, expected %u", name(index), got, e.size);
        }
    } else if (e.size > 0) {
        std::memcpy(dst, src, e.size);
    }
    if (verify && hash_bytes(dst, e.size) != e.content_hash) {
        return make_error(ErrorCode::Corrupt, "'%s': content hash mismatch", name(index));
    }
    return {};
}

Result<Blob> GpkReader::read(u32 index, MemTag tag, bool verify, bool nul_terminate) const {
    if (index >= file_count_) return make_error(ErrorCode::InvalidArgument, "gpk: entry %u out of range", index);
    const gpk::TocEntry& e = toc_[index];
    Blob blob = Blob::allocate(e.size, tag, nul_terminate);
    if (!blob.valid()) return make_error(ErrorCode::OutOfMemory, "'%s': no memory for %u bytes", name(index), e.size);
    Status status = read_into(index, blob.data(), blob.size(), verify);
    if (!status) return status.error();
    return blob;
}

}  // namespace grim

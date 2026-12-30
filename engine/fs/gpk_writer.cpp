// .gpk pack writer (see gpk_writer.h).
#include "engine/fs/gpk_writer.h"

#include <algorithm>
#include <cstring>

#include <lz4.h>
#include <lz4hc.h>

#include "engine/core/hash.h"
#include "engine/core/os.h"
#include "engine/core/string_util.h"
#include "engine/formats/gpk.h"
#include "engine/fs/fs_os.h"
#include "engine/fs/gpk_reader.h"

namespace grim {

namespace {

constexpr u64 kAlign = kGpkDataAlign;

u64 align_u64(u64 v, u64 a) { return (v + (a - 1)) & ~(a - 1); }

bool sink_array(const void* data, usize size, void* user) {
    auto* out = static_cast<Array<u8>*>(user);
    out->append(Span<const u8>(static_cast<const u8*>(data), size));
    return true;
}

bool sink_file(const void* data, usize size, void* user) {
    return fs_os::write_all(*static_cast<fs_os::File*>(user), data, size);
}

}  // namespace

GpkWriter::GpkWriter(MemTag tag) : tag_(tag), files_(tag), names_(tag), by_hash_(tag) {}

GpkWriter::~GpkWriter() { clear(); }

void GpkWriter::set_level(int level) {
    if (level < LZ4HC_CLEVEL_MIN) level = LZ4HC_CLEVEL_MIN;
    if (level > LZ4HC_CLEVEL_MAX) level = LZ4HC_CLEVEL_MAX;
    level_ = level;
}

void GpkWriter::clear() {
    for (Pending& p : files_) mem_free(p.stored);
    files_.clear();
    names_.clear();
    by_hash_.clear();
}

bool GpkWriter::contains(std::string_view path) const {
    char normalized[kGpkMaxPath];
    if (!normalize_path(path, normalized, sizeof(normalized))) return false;
    const usize len = std::strlen(normalized);
    const u32* index = by_hash_.find(hash_bytes(normalized, len));
    return index && std::strcmp(name_of(files_[*index]), normalized) == 0;
}

Status GpkWriter::add_file(std::string_view path, const void* data, usize size, bool compress) {
    char normalized[kGpkMaxPath];
    if (!normalize_path(path, normalized, sizeof(normalized))) {
        return make_error(ErrorCode::InvalidArgument, "gpk: invalid pack path '%.*s'",
                          static_cast<int>(path.size() > 200 ? 200 : path.size()), path.data());
    }
    if (files_.size() >= kGpkMaxFiles) {
        return make_error(ErrorCode::LimitExceeded, "gpk: more than %u files", kGpkMaxFiles);
    }
    if (size > 0xFFFFFFFFull) {
        return make_error(ErrorCode::LimitExceeded, "gpk: '%s' is larger than 4 GiB", normalized);
    }
    if (!data && size > 0) return make_error(ErrorCode::InvalidArgument, "gpk: '%s': null data", normalized);

    const usize len = std::strlen(normalized);
    const u64 path_hash = hash_bytes(normalized, len);
    if (const u32* existing = by_hash_.find(path_hash)) {
        const char* other = name_of(files_[*existing]);
        if (std::strcmp(other, normalized) == 0) {
            return make_error(ErrorCode::InvalidArgument, "gpk: duplicate path '%s'", normalized);
        }
        return make_error(ErrorCode::Unsupported, "gpk: path hash collision between '%s' and '%s'", normalized, other);
    }

    Pending p{};
    p.path_hash = path_hash;
    p.content_hash = hash_bytes(data, size);
    p.size = static_cast<u32>(size);
    p.flags = 0;

    // Try LZ4-HC; keep the result only if strictly smaller.
    if (compress && size > 0 && size <= static_cast<usize>(LZ4_MAX_INPUT_SIZE)) {
        const int bound = LZ4_compressBound(static_cast<int>(size));
        u8* scratch = static_cast<u8*>(mem_alloc(static_cast<usize>(bound), kMemMinAlign, tag_));
        if (!scratch) return make_error(ErrorCode::OutOfMemory, "gpk: no memory to compress '%s'", normalized);
        const int csize = LZ4_compress_HC(static_cast<const char*>(data), reinterpret_cast<char*>(scratch),
                                          static_cast<int>(size), bound, level_);
        if (csize > 0 && static_cast<usize>(csize) < size) {
            p.stored = static_cast<u8*>(mem_alloc(static_cast<usize>(csize), kMemMinAlign, tag_));
            if (!p.stored) {
                mem_free(scratch);
                return make_error(ErrorCode::OutOfMemory, "gpk: no memory for '%s'", normalized);
            }
            std::memcpy(p.stored, scratch, static_cast<usize>(csize));
            p.stored_size = static_cast<u32>(csize);
            p.flags = gpk::kEntryLz4;
        }
        mem_free(scratch);
    }
    if (p.flags == 0) {
        p.stored_size = p.size;
        if (size > 0) {
            p.stored = static_cast<u8*>(mem_alloc(size, kMemMinAlign, tag_));
            if (!p.stored) return make_error(ErrorCode::OutOfMemory, "gpk: no memory for '%s'", normalized);
            std::memcpy(p.stored, data, size);
        }
    }

    p.name_offset = static_cast<u32>(names_.size());
    p.name_length = static_cast<u32>(len);
    names_.append(Span<const char>(normalized, len + 1));
    by_hash_.insert(path_hash, static_cast<u32>(files_.size()));
    files_.push_back(p);
    return {};
}

Status GpkWriter::emit(SinkFn sink, void* user, GpkWriteStats* stats) const {
    const u32 n = static_cast<u32>(files_.size());

    // TOC order: path hash (names break ties for determinism).
    Array<u32> by_hash(tag_);
    Array<u32> by_name(tag_);
    by_hash.resize(n);
    by_name.resize(n);
    for (u32 i = 0; i < n; ++i) by_hash[i] = by_name[i] = i;
    std::sort(by_hash.begin(), by_hash.end(), [this](u32 a, u32 b) {
        if (files_[a].path_hash != files_[b].path_hash) return files_[a].path_hash < files_[b].path_hash;
        return std::strcmp(name_of(files_[a]), name_of(files_[b])) < 0;
    });
    // Data order: path order, so a directory's files are contiguous.
    std::sort(by_name.begin(), by_name.end(),
              [this](u32 a, u32 b) { return std::strcmp(name_of(files_[a]), name_of(files_[b])) < 0; });

    const u64 toc_offset = sizeof(gpk::Header);
    const u64 names_offset = toc_offset + static_cast<u64>(n) * sizeof(gpk::TocEntry);
    u64 names_size = 0;
    for (u32 i = 0; i < n; ++i) names_size += files_[i].name_length + 1u;
    if (names_size > 0xFFFFFFFFull) return make_error(ErrorCode::LimitExceeded, "gpk: names block exceeds 4 GiB");

    // Data offsets.
    Array<u64> data_offset(tag_);
    data_offset.resize(n);
    u64 cursor = align_u64(names_offset + names_size, kAlign);
    for (u32 k = 0; k < n; ++k) {
        const u32 i = by_name[k];
        cursor = align_u64(cursor, kAlign);
        data_offset[i] = cursor;
        cursor += files_[i].stored_size;
    }
    const u64 pack_size = cursor;

    // TOC.
    Array<gpk::TocEntry> toc(tag_);
    toc.resize(n);
    u32 name_cursor = 0;
    GpkWriteStats st;
    for (u32 k = 0; k < n; ++k) {
        const Pending& p = files_[by_hash[k]];
        gpk::TocEntry& e = toc[k];
        std::memset(&e, 0, sizeof(e));
        e.path_hash = p.path_hash;
        e.data_offset = data_offset[by_hash[k]];
        e.content_hash = p.content_hash;
        e.stored_size = p.stored_size;
        e.size = p.size;
        e.name_offset = name_cursor;
        e.flags = p.flags;
        name_cursor += p.name_length + 1;
        st.total_size += p.size;
        st.total_stored += p.stored_size;
        if (p.flags & gpk::kEntryLz4) ++st.compressed_count;
    }

    gpk::Header h;
    std::memset(&h, 0, sizeof(h));
    h.magic = gpk::kMagic;
    h.version = gpk::kVersion;
    h.file_count = n;
    h.flags = 0;
    h.toc_offset = toc_offset;
    h.names_offset = names_offset;
    h.names_size = names_size;
    h.manifest_checksum = hash_bytes(toc.data(), toc.size_bytes());

    st.file_count = n;
    st.pack_size = pack_size;
    st.manifest_checksum = h.manifest_checksum;

    // Emit: header, TOC, names, data with zero padding.
    static const u8 kZeros[kAlign] = {};
    if (!sink(&h, sizeof(h), user)) return make_error(ErrorCode::Io, "gpk: write failed");
    if (n > 0 && !sink(toc.data(), toc.size_bytes(), user)) return make_error(ErrorCode::Io, "gpk: write failed");
    for (u32 k = 0; k < n; ++k) {
        const Pending& p = files_[by_hash[k]];
        if (!sink(name_of(p), p.name_length + 1u, user)) return make_error(ErrorCode::Io, "gpk: write failed");
    }
    u64 written = names_offset + names_size;
    for (u32 k = 0; k < n; ++k) {
        const u32 i = by_name[k];
        const Pending& p = files_[i];
        const u64 pad = data_offset[i] - written;
        if (pad > 0 && !sink(kZeros, static_cast<usize>(pad), user))
            return make_error(ErrorCode::Io, "gpk: write failed");
        if (p.stored_size > 0 && !sink(p.stored, p.stored_size, user))
            return make_error(ErrorCode::Io, "gpk: write failed");
        written = data_offset[i] + p.stored_size;
    }
    GRIM_ASSERT(written == pack_size || n == 0);
    if (stats) *stats = st;
    return {};
}

Status GpkWriter::build(Array<u8>& out, GpkWriteStats* stats) const {
    out.clear();
    return emit(&sink_array, &out, stats);
}

Status GpkWriter::write(const char* out_path, GpkWriteStats* stats) const {
    if (!out_path || out_path[0] == '\0') return make_error(ErrorCode::InvalidArgument, "gpk: empty output path");
    // Temporary sibling "<dir>/.<name>.tmp<pid>": same filesystem (atomic
    // rename), hidden, and not matched by the *.gpk mount scan.
    char temp[fs_os::kMaxRealPath];
    const char* slash = std::strrchr(out_path, '/');
#if GRIM_PLATFORM_WINDOWS
    const char* bslash = std::strrchr(out_path, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
#endif
    const int dir_len = slash ? static_cast<int>(slash - out_path + 1) : 0;
    if (str_format(temp, sizeof(temp), "%.*s.%s.tmp%u", dir_len, out_path, out_path + dir_len, fs_os::process_id()) >=
        sizeof(temp) - 1) {
        return make_error(ErrorCode::InvalidArgument, "gpk: output path too long");
    }
    fs_os::File file;
    if (!fs_os::open_write(temp, &file)) return make_error(ErrorCode::Io, "gpk: cannot create '%s'", temp);
    Status status = emit(&sink_file, &file, stats);
    if (status && !fs_os::sync(file)) status = make_error(ErrorCode::Io, "gpk: cannot sync '%s'", temp);
    fs_os::close(&file);
    if (status && !os_rename_replace(temp, out_path)) {
        status = make_error(ErrorCode::Io, "gpk: cannot rename '%s' to '%s'", temp, out_path);
    }
    if (!status) fs_os::remove_file(temp);
    return status;
}

}  // namespace grim

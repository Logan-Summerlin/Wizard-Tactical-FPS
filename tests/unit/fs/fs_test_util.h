// Helpers shared by the engine/fs unit tests: temporary directories, file
// helpers, log capture and a pack builder.
#pragma once

#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/core/array.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/formats/gpk.h"
#include "engine/fs/fs.h"
#include "engine/fs/gpk_writer.h"

namespace fs_test {

namespace stdfs = std::filesystem;

// Unique empty directory below the system temp dir, removed on destruction.
class TempDir {
public:
    explicit TempDir(const char* tag) {
        static std::atomic<unsigned> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = stdfs::temp_directory_path() /
                ("grim_fs_" + std::string(tag) + "_" + std::to_string(static_cast<unsigned long long>(stamp)) + "_" +
                 std::to_string(counter++));
        stdfs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        stdfs::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const stdfs::path& path() const { return path_; }
    std::string str() const { return path_.generic_string(); }
    std::string sub(const std::string& rel) const { return (path_ / rel).generic_string(); }

private:
    stdfs::path path_;
};

inline void write_file(const stdfs::path& path, const std::string& content) {
    stdfs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

inline void write_bytes(const stdfs::path& path, const std::vector<unsigned char>& bytes) {
    stdfs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    out.close();
    // Fail loudly: on Windows a file that is still open or mapped cannot be
    // replaced, and a silently failed write makes later checks meaningless.
    if (!out) throw std::runtime_error("write_bytes: cannot write " + path.string());
}

inline std::string read_file(const stdfs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

inline std::string blob_string(const grim::Blob& blob) { return std::string(blob.text()); }

// Reads a whole virtual file as a string ("<error: ...>" on failure).
inline std::string vfs_string(const char* path) {
    grim::Result<grim::Blob> r = grim::fs_read(path);
    if (!r) return std::string("<error: ") + r.error().message + ">";
    return blob_string(r.value());
}

// Highly compressible text of `n` bytes.
inline std::string repetitive(size_t n, const char* word = "grimoire ") {
    std::string s;
    while (s.size() < n) s += word;
    s.resize(n);
    return s;
}

// Builds a pack image in memory from (path, content, compress) triples.
struct PackFile {
    std::string path;
    std::string content;
    bool compress = true;
};

inline std::vector<unsigned char> build_pack(const std::vector<PackFile>& files) {
    grim::GpkWriter writer;
    for (const PackFile& f : files) {
        grim::Status st = writer.add_file(f.path, f.content.data(), f.content.size(), f.compress);
        if (!st) return {};
    }
    grim::Array<grim::u8> image(grim::MemTag::Tools);
    if (!writer.build(image)) return {};
    return std::vector<unsigned char>(image.begin(), image.end());
}

inline void write_pack(const stdfs::path& path, const std::vector<PackFile>& files) {
    write_bytes(path, build_pack(files));
}

// Header / TOC access for corruption tests.
inline grim::gpk::Header read_header(const std::vector<unsigned char>& pack) {
    grim::gpk::Header h;
    std::memcpy(&h, pack.data(), sizeof(h));
    return h;
}
inline void store_header(std::vector<unsigned char>& pack, const grim::gpk::Header& h) {
    std::memcpy(pack.data(), &h, sizeof(h));
}
inline grim::gpk::TocEntry read_entry(const std::vector<unsigned char>& pack, unsigned index) {
    const grim::gpk::Header h = read_header(pack);
    grim::gpk::TocEntry e;
    std::memcpy(&e, pack.data() + h.toc_offset + index * sizeof(e), sizeof(e));
    return e;
}
inline void store_entry(std::vector<unsigned char>& pack, unsigned index, const grim::gpk::TocEntry& e) {
    const grim::gpk::Header h = read_header(pack);
    std::memcpy(pack.data() + h.toc_offset + index * sizeof(e), &e, sizeof(e));
}
// Recomputes header.manifest_checksum so a deliberately edited TOC gets past
// the manifest check and exercises the deeper validation.
// Does nothing when the (possibly damaged) header points outside the image.
inline void fix_manifest(std::vector<unsigned char>& pack) {
    if (pack.size() < sizeof(grim::gpk::Header)) return;
    grim::gpk::Header h = read_header(pack);
    const unsigned long long toc_bytes = static_cast<unsigned long long>(h.file_count) * sizeof(grim::gpk::TocEntry);
    if (h.toc_offset > pack.size() || toc_bytes > pack.size() - h.toc_offset) return;
    h.manifest_checksum = grim::hash_bytes(pack.data() + h.toc_offset, static_cast<size_t>(toc_bytes));
    store_header(pack, h);
}
// Index of the TOC entry for a normalised path (-1 if absent).
inline int entry_index(const std::vector<unsigned char>& pack, const char* path) {
    const grim::gpk::Header h = read_header(pack);
    const grim::u64 hash = grim::hash_path(path);
    for (unsigned i = 0; i < h.file_count; ++i) {
        if (read_entry(pack, i).path_hash == hash) return static_cast<int>(i);
    }
    return -1;
}

// Silences the engine log (and records lines) while alive.
class QuietLog {
public:
    QuietLog() {
        grim::log_set_stdout_enabled(false);
        grim::log_add_sink(&QuietLog::sink, this);
    }
    ~QuietLog() {
        grim::log_remove_sink(&QuietLog::sink, this);
        grim::log_set_stdout_enabled(true);
    }
    QuietLog(const QuietLog&) = delete;
    QuietLog& operator=(const QuietLog&) = delete;

    bool contains(const std::string& needle) const {
        for (const std::string& l : lines) {
            if (l.find(needle) != std::string::npos) return true;
        }
        return false;
    }
    std::vector<std::string> lines;

private:
    static void sink(grim::LogLevel, const char* line, void* user) {
        static_cast<QuietLog*>(user)->lines.emplace_back(line);
    }
};

// Shuts the VFS down at scope exit so one test cannot leak mounts into the next.
struct FsGuard {
    FsGuard(const FsGuard&) = delete;
    FsGuard& operator=(const FsGuard&) = delete;
    FsGuard() { grim::fs_shutdown(); }
    ~FsGuard() { grim::fs_shutdown(); }
};

}  // namespace fs_test

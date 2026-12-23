// Helpers shared by the engine/fs unit tests: whole virtual files as strings, a pack builder and a clean VFS per test.
#pragma once

#include <string>
#include <vector>

#include "engine/core/array.h"
#include "engine/fs/fs.h"
#include "engine/fs/gpk_writer.h"
#include "unit/core/core_test_util.h"
#include "unit/tool_test_util.h"

namespace fs_test {

namespace stdfs = std::filesystem;
using grim_test::read_file;
using grim_test::TempDir;
using grim_test::write_bytes;
using grim_test::write_file;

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

// Shuts the VFS down at scope exit so one test cannot leak mounts into the next.
struct FsGuard {
    FsGuard(const FsGuard&) = delete;
    FsGuard& operator=(const FsGuard&) = delete;
    FsGuard() { grim::fs_shutdown(); }
    ~FsGuard() { grim::fs_shutdown(); }
};

}  // namespace fs_test

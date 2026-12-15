// .gpk writer/reader: round trips, layout invariants and corruption
// robustness (truncation, bad header fields, damaged TOC, lying sizes and
// seeded random byte flips). None of the corrupt inputs may crash or read out
// of bounds (run under the linux-asan preset as well).
#include <doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "engine/core/hash.h"
#include "engine/core/rng.h"
#include "engine/formats/gpk.h"
#include "engine/fs/gpk_reader.h"
#include "engine/fs/gpk_writer.h"
#include "unit/fs/fs_test_util.h"

using namespace fs_test;

namespace {

std::vector<PackFile> sample_files() {
    std::string random_bytes;
    grim::Rng rng(1234);
    for (int i = 0; i < 3000; ++i) random_bytes.push_back(static_cast<char>(rng.next_u32() & 0xFF));
    return {
        {"textures/gb_floor.gtex", repetitive(20000), true},          // compresses well
        {"sounds/step1.wav", random_bytes, true},                     // incompressible -> stored
        {"defs/items.gdf", repetitive(500, "item x { a 1 }\n"), false},  // forced store
        {"cfg/empty.cfg", "", true},                                  // empty file
        {"maps/a/b/c/deep/nested.gbsp", repetitive(4096, "BSP!"), true},
        {"default.cfg", "bind w +forward\n", true},
    };
}

grim::Status open_image(grim::GpkReader& reader, const std::vector<unsigned char>& image) {
    return reader.open_memory(image.data(), image.size(), true);
}

// Opens and reads every entry (with and without verification). Returns the
// number of entries read successfully with verification.
int exercise(const std::vector<unsigned char>& image) {
    grim::GpkReader reader;
    if (!reader.open_memory(image.data(), image.size(), true)) return -1;
    int ok = 0;
    for (grim::u32 i = 0; i < reader.file_count(); ++i) {
        grim::Result<grim::Blob> a = reader.read(i, grim::MemTag::Temp, false);
        grim::Result<grim::Blob> b = reader.read(i, grim::MemTag::Temp, true);
        if (b) ++ok;
        (void)reader.find(reader.name(i));
    }
    (void)reader.find("does/not/exist.txt");
    return ok;
}

}  // namespace

TEST_CASE("gpk: round trip with compressed, stored, empty and nested files") {
    const std::vector<PackFile> files = sample_files();
    const std::vector<unsigned char> image = build_pack(files);
    REQUIRE(!image.empty());

    grim::GpkReader reader;
    grim::Status st = open_image(reader, image);
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    CHECK(reader.file_count() == files.size());

    for (const PackFile& f : files) {
        const grim::i32 index = reader.find(f.path);
        REQUIRE_MESSAGE(index >= 0, f.path);
        const grim::gpk::TocEntry& e = reader.entry(static_cast<grim::u32>(index));
        CHECK(std::string(reader.name(static_cast<grim::u32>(index))) == f.path);
        CHECK(e.size == f.content.size());
        CHECK(e.content_hash == grim::hash_bytes(f.content.data(), f.content.size()));
        CHECK(e.data_offset % grim::kGpkDataAlign == 0);
        grim::Result<grim::Blob> data = reader.read(static_cast<grim::u32>(index), grim::MemTag::Temp, true);
        REQUIRE(data.ok());
        CHECK(blob_string(data.value()) == f.content);
        grim::Result<grim::Blob> text = reader.read(static_cast<grim::u32>(index), grim::MemTag::Temp, true, true);
        REQUIRE(text.ok());
        CHECK(text.value().size() == f.content.size());
        CHECK(text.value().c_str()[f.content.size()] == '\0');
    }
    // Compression decisions.
    CHECK(reader.is_compressed(static_cast<grim::u32>(reader.find("textures/gb_floor.gtex"))));
    CHECK(reader.is_compressed(static_cast<grim::u32>(reader.find("maps/a/b/c/deep/nested.gbsp"))));
    CHECK_FALSE(reader.is_compressed(static_cast<grim::u32>(reader.find("sounds/step1.wav"))));
    CHECK_FALSE(reader.is_compressed(static_cast<grim::u32>(reader.find("defs/items.gdf"))));
    CHECK_FALSE(reader.is_compressed(static_cast<grim::u32>(reader.find("cfg/empty.cfg"))));
    CHECK(reader.find("missing.txt") == -1);
    CHECK(reader.find("Textures/GB_Floor.gtex") == -1);  // the reader expects normalised paths

    // Header invariants.
    const grim::gpk::Header h = read_header(image);
    CHECK(h.magic == grim::gpk::kMagic);
    CHECK(h.version == grim::gpk::kVersion);
    CHECK(h.flags == 0);
    CHECK(h.toc_offset == sizeof(grim::gpk::Header));
    CHECK(h.manifest_checksum == grim::hash_bytes(image.data() + h.toc_offset, h.file_count * 40));
    CHECK(reader.manifest_checksum() == h.manifest_checksum);
    for (unsigned i = 1; i < h.file_count; ++i) CHECK(read_entry(image, i - 1).path_hash < read_entry(image, i).path_hash);
}

TEST_CASE("gpk: output is deterministic regardless of add order") {
    std::vector<PackFile> files = sample_files();
    const std::vector<unsigned char> a = build_pack(files);
    std::reverse(files.begin(), files.end());
    const std::vector<unsigned char> b = build_pack(files);
    CHECK(a == b);
}

TEST_CASE("gpk: empty pack") {
    const std::vector<unsigned char> image = build_pack({});
    REQUIRE(image.size() == sizeof(grim::gpk::Header));
    grim::GpkReader reader;
    REQUIRE(open_image(reader, image).ok());
    CHECK(reader.file_count() == 0);
    CHECK(reader.find("x") == -1);
}

TEST_CASE("gpk: writer refuses bad input") {
    grim::GpkWriter w;
    CHECK(w.add_file("a/b.txt", "x", 1).ok());
    CHECK(w.contains("A\\B.TXT"));
    CHECK(w.add_file("A/B.TXT", "y", 1).code() == grim::ErrorCode::InvalidArgument);  // duplicate after normalisation
    CHECK(w.add_file("../escape.txt", "x", 1).code() == grim::ErrorCode::InvalidArgument);
    CHECK(w.add_file("c:/abs.txt", "x", 1).code() == grim::ErrorCode::InvalidArgument);
    CHECK(w.add_file("", "x", 1).code() == grim::ErrorCode::InvalidArgument);
    CHECK(w.add_file("x.bin", nullptr, 4).code() == grim::ErrorCode::InvalidArgument);
    CHECK(w.file_count() == 1);
    w.set_level(100);
    CHECK(w.level() == 12);
    w.set_level(-5);
    CHECK(w.level() == 2);
}

TEST_CASE("gpk: write to disk and memory-map") {
    TempDir dir("gpk_write");
    grim::GpkWriter w;
    for (const PackFile& f : sample_files()) REQUIRE(w.add_file(f.path, f.content.data(), f.content.size(), f.compress).ok());
    const std::string path = dir.sub("out/pak0.gpk");
    stdfs::create_directories(dir.path() / "out");
    grim::GpkWriteStats stats;
    REQUIRE(w.write(path.c_str(), &stats).ok());
    CHECK(stats.file_count == 6);
    CHECK(stats.compressed_count == 2);
    CHECK(stats.pack_size == stdfs::file_size(path));
    // No temporary files left behind.
    int entries = 0;
    for (const auto& e : stdfs::directory_iterator(dir.path() / "out")) {
        (void)e;
        ++entries;
    }
    CHECK(entries == 1);

    grim::GpkReader reader;
    REQUIRE(reader.open(path.c_str()).ok());
    CHECK(reader.is_mapped());
    CHECK(reader.manifest_checksum() == stats.manifest_checksum);
    for (const PackFile& f : sample_files()) {
        const grim::i32 index = reader.find(f.path);
        REQUIRE(index >= 0);
        grim::Result<grim::Blob> data = reader.read(static_cast<grim::u32>(index), grim::MemTag::Temp, true);
        REQUIRE(data.ok());
        CHECK(blob_string(data.value()) == f.content);
    }
    CHECK(reader.open((dir.str() + "/missing.gpk").c_str()).code() == grim::ErrorCode::NotFound);
    CHECK_FALSE(reader.is_open());
}

TEST_CASE("gpk: zero-length and truncated files are rejected") {
    TempDir dir("gpk_trunc");
    const std::vector<unsigned char> image = build_pack(sample_files());
    REQUIRE(!image.empty());

    write_bytes(dir.path() / "zero.gpk", {});
    grim::GpkReader reader;
    CHECK(reader.open(dir.sub("zero.gpk").c_str()).code() == grim::ErrorCode::Corrupt);

    // Every proper prefix must fail validation (the last data block ends at EOF).
    for (size_t len = 0; len < image.size(); ++len) {
        grim::Status st = reader.open_memory(image.data(), len, true);
        CHECK_MESSAGE(!st.ok(), "prefix of " << len << " bytes was accepted");
    }
    // Truncated file on disk (mapped path).
    std::vector<unsigned char> cut(image.begin(), image.begin() + static_cast<long>(image.size() / 2));
    write_bytes(dir.path() / "cut.gpk", cut);
    CHECK(reader.open(dir.sub("cut.gpk").c_str()).code() == grim::ErrorCode::Corrupt);
}

TEST_CASE("gpk: header corruption") {
    const std::vector<unsigned char> good = build_pack(sample_files());
    grim::GpkReader reader;

    SUBCASE("bad magic") {
        std::vector<unsigned char> p = good;
        p[0] ^= 0xFF;
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("unsupported version") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.version = 2;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Unsupported);
    }
    SUBCASE("reserved flags") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.flags = 1;
        store_header(p, h);
        CHECK_FALSE(open_image(reader, p).ok());
    }
    SUBCASE("huge file count") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.file_count = 0xFFFFFFFFu;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("file count larger than the TOC") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.file_count = 100000;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("TOC offset beyond EOF") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.toc_offset = p.size() + 4096;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
        h.toc_offset = 0xFFFFFFFFFFFFFFF8ull;  // overflow bait
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("misaligned or overlapping TOC") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.toc_offset = 52;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
        h.toc_offset = 0;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("names block beyond EOF") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.names_size = p.size();
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
        h.names_offset = 0xFFFFFFFFFFFFFF00ull;
        h.names_size = 0x200;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("names block not terminated") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.names_size -= 1;  // last byte is no longer the final NUL
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("manifest checksum mismatch") {
        std::vector<unsigned char> p = good;
        grim::gpk::Header h = read_header(p);
        h.manifest_checksum ^= 1;
        store_header(p, h);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
}

TEST_CASE("gpk: TOC entry corruption") {
    const std::vector<unsigned char> good = build_pack(sample_files());
    const int floor = entry_index(good, "textures/gb_floor.gtex");  // compressed
    const int wav = entry_index(good, "sounds/step1.wav");          // stored
    REQUIRE(floor >= 0);
    REQUIRE(wav >= 0);
    grim::GpkReader reader;

    SUBCASE("unsorted TOC") {
        std::vector<unsigned char> p = good;
        const grim::gpk::TocEntry a = read_entry(p, 0);
        const grim::gpk::TocEntry b = read_entry(p, 1);
        store_entry(p, 0, b);
        store_entry(p, 1, a);
        fix_manifest(p);
        grim::Status st = open_image(reader, p);
        REQUIRE(!st.ok());
        CHECK(std::string(st.error().message).find("sorted") != std::string::npos);
    }
    SUBCASE("duplicate entry") {
        std::vector<unsigned char> p = good;
        store_entry(p, 1, read_entry(p, 0));
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("name offset outside the names block") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, 2);
        e.name_offset = 0xFFFFFFF0u;
        store_entry(p, 2, e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("name offset into the middle of a name (hash mismatch)") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, 2);
        e.name_offset += 1;
        store_entry(p, 2, e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("name offset at the final NUL (empty name)") {
        std::vector<unsigned char> p = good;
        const grim::gpk::Header h = read_header(p);
        grim::gpk::TocEntry e = read_entry(p, 2);
        e.name_offset = static_cast<grim::u32>(h.names_size - 1);
        store_entry(p, 2, e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("non-normalised stored name") {
        std::vector<unsigned char> p = good;
        const grim::gpk::Header h = read_header(p);
        const grim::gpk::TocEntry e = read_entry(p, 0);
        p[h.names_offset + e.name_offset] = 'X';  // upper case
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("unknown entry flags") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, 0);
        e.flags |= 0x80u;
        store_entry(p, 0, e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Unsupported);
    }
    SUBCASE("data offset beyond EOF") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(wav));
        e.data_offset = p.size();  // with stored_size > 0 this runs past the end
        store_entry(p, static_cast<unsigned>(wav), e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
        e.data_offset = 0xFFFFFFFFFFFFFFF0ull;  // overflow bait
        store_entry(p, static_cast<unsigned>(wav), e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("stored size beyond EOF") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(floor));
        e.stored_size = 0xFFFFFF00u;
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("stored entry with stored_size != size") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(wav));
        e.size += 10;
        store_entry(p, static_cast<unsigned>(wav), e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("implausible LZ4 ratio (allocation bomb)") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(floor));
        e.size = 0x7E000000u;  // 2 GB claimed from a few hundred bytes
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        CHECK(open_image(reader, p).code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("compressed size lies (too small, still in range)") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(floor));
        e.stored_size -= 1;  // the LZ4 block loses its last byte
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        REQUIRE(open_image(reader, p).ok());
        grim::Result<grim::Blob> r = reader.read(static_cast<grim::u32>(reader.find("textures/gb_floor.gtex")),
                                                 grim::MemTag::Temp, false);
        CHECK(r.code() == grim::ErrorCode::Corrupt);
        // Halving it is caught either by the ratio check at open or by LZ4.
        e.stored_size /= 2;
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        if (open_image(reader, p).ok()) {
            r = reader.read(static_cast<grim::u32>(reader.find("textures/gb_floor.gtex")), grim::MemTag::Temp, false);
            CHECK(r.code() == grim::ErrorCode::Corrupt);
        }
    }
    SUBCASE("compressed size lies (too large, still inside the file)") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(floor));
        const grim::u64 room = p.size() - e.data_offset;
        e.stored_size = static_cast<grim::u32>(std::min<grim::u64>(room, e.stored_size + 64));
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        if (open_image(reader, p).ok()) {
            // LZ4 may stop once the output is complete and ignore trailing
            // bytes; reads stay inside [data_offset, data_offset + stored_size)
            // either way, and a verified read is the original or an error.
            const grim::u32 index = static_cast<grim::u32>(reader.find("textures/gb_floor.gtex"));
            (void)reader.read(index, grim::MemTag::Temp, false);
            grim::Result<grim::Blob> r = reader.read(index, grim::MemTag::Temp, true);
            if (r.ok()) {
                CHECK(blob_string(r.value()) == repetitive(20000));
            } else {
                CHECK(r.code() == grim::ErrorCode::Corrupt);
            }
        }
    }
    SUBCASE("decompressed size mismatch") {
        std::vector<unsigned char> p = good;
        grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(floor));
        e.size += 100;  // still a plausible ratio
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        REQUIRE(open_image(reader, p).ok());
        grim::Result<grim::Blob> r = reader.read(static_cast<grim::u32>(reader.find("textures/gb_floor.gtex")),
                                                 grim::MemTag::Temp, false);
        REQUIRE(!r.ok());
        CHECK(r.code() == grim::ErrorCode::Corrupt);
        e.size -= 200;  // smaller than the real content: LZ4 output does not fit
        store_entry(p, static_cast<unsigned>(floor), e);
        fix_manifest(p);
        REQUIRE(open_image(reader, p).ok());
        r = reader.read(static_cast<grim::u32>(reader.find("textures/gb_floor.gtex")), grim::MemTag::Temp, false);
        CHECK(r.code() == grim::ErrorCode::Corrupt);
    }
    SUBCASE("content hash mismatch is caught by verification only") {
        std::vector<unsigned char> p = good;
        const grim::gpk::TocEntry e = read_entry(p, static_cast<unsigned>(wav));
        p[e.data_offset + 10] ^= 0x55;  // flip a byte of stored data
        REQUIRE(open_image(reader, p).ok());
        const grim::u32 index = static_cast<grim::u32>(reader.find("sounds/step1.wav"));
        CHECK(reader.read(index, grim::MemTag::Temp, false).ok());
        CHECK(reader.read(index, grim::MemTag::Temp, true).code() == grim::ErrorCode::Corrupt);
    }
}

TEST_CASE("gpk: hash collisions are resolved by name comparison") {
    // Two entries with the same (forced) hash: the reader must return the one
    // whose stored name matches, never the other. Build a pack, then give a
    // second entry the hash of the first and patch the names accordingly is
    // impossible (names are hash-checked), so exercise find() directly: a
    // lookup with the right hash but a different name must fail.
    const std::vector<unsigned char> image = build_pack(sample_files());
    grim::GpkReader reader;
    REQUIRE(open_image(reader, image).ok());
    const grim::u64 hash = grim::hash_path("default.cfg");
    CHECK(reader.find("default.cfg", hash) >= 0);
    CHECK(reader.find("default.cfx", hash) == -1);  // same hash bucket, different name
}

TEST_CASE("gpk: seeded random byte flips never crash") {
    const std::vector<unsigned char> good = build_pack(sample_files());
    REQUIRE(!good.empty());
    const std::vector<PackFile> files = sample_files();
    grim::Rng rng(0x5EEDu);
    int opened = 0;
    int all_verified = 0;
    for (int iter = 0; iter < 1000; ++iter) {
        std::vector<unsigned char> p = good;
        const int flips = 1 + static_cast<int>(rng.next_below(8));
        for (int k = 0; k < flips; ++k) {
            const grim::u32 pos = rng.next_below(static_cast<grim::u32>(p.size()));
            p[pos] ^= static_cast<unsigned char>(1u + rng.next_below(255));
        }
        // Half of the iterations also repair the manifest so the TOC/name
        // validation behind it gets exercised with damaged entries.
        if (iter % 2 == 1) fix_manifest(p);
        grim::GpkReader reader;
        if (!reader.open_memory(p.data(), p.size(), true)) continue;
        ++opened;
        bool every_ok = true;
        for (grim::u32 i = 0; i < reader.file_count(); ++i) {
            grim::Result<grim::Blob> unverified = reader.read(i, grim::MemTag::Temp, false);
            grim::Result<grim::Blob> verified = reader.read(i, grim::MemTag::Temp, true);
            if (!verified) {
                every_ok = false;
                continue;
            }
            // Anything that passes verification must be the original content.
            const std::string name = reader.name(i);
            for (const PackFile& f : files) {
                if (f.path == name) CHECK(blob_string(verified.value()) == f.content);
            }
            (void)unverified;
        }
        if (every_ok) ++all_verified;
        CHECK(exercise(p) >= 0);
    }
    MESSAGE("random flips: " << opened << " of 1000 damaged packs opened, " << all_verified << " fully verified");
}

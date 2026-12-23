// .gpk writer/reader: round trips, layout invariants and damaged packs, which must be refused without a crash or an
// out-of-bounds read (the sanitizer builds and grim_fuzz_gpk run this code too).
#include <doctest.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "engine/core/hash.h"
#include "engine/core/rng.h"
#include "engine/formats/gpk.h"
#include "engine/fs/gpk_reader.h"
#include "engine/fs/gpk_writer.h"
#include "unit/fs/fs_test_util.h"

using namespace fs_test;
using grim::ErrorCode;
using grim::u32;
using grim::gpk::Header;
using grim::gpk::TocEntry;

namespace {

using Image = std::vector<unsigned char>;

const char* const kFloor = "textures/gb_floor.gtex";  // compressed
const char* const kWav = "sounds/step1.wav";          // stored

std::vector<PackFile> sample_files() {
    std::string random_bytes;
    grim::Rng rng(1234);
    for (int i = 0; i < 3000; ++i) random_bytes.push_back(static_cast<char>(rng.next_u32() & 0xFF));
    return {
        {kFloor, repetitive(20000), true},                               // compresses well
        {kWav, random_bytes, true},                                      // incompressible -> stored
        {"defs/items.gdf", repetitive(500, "item x { a 1 }\n"), false},  // forced store
        {"cfg/empty.cfg", "", true},
        {"maps/a/b/c/deep/nested.gbsp", repetitive(4096, "BSP!"), true},
        {"default.cfg", "bind w +forward\n", true},
    };
}

ErrorCode open_code(grim::GpkReader& reader, const Image& image) {
    return reader.open_memory(image.data(), image.size(), true).code();
}

u32 index_of(const grim::GpkReader& reader, const char* path) {
    const grim::i32 index = reader.find(path);
    REQUIRE_MESSAGE(index >= 0, path);
    return static_cast<u32>(index);
}

template <typename T>
T load(const Image& image, size_t offset) {
    T value;
    std::memcpy(&value, image.data() + offset, sizeof(T));
    return value;
}

size_t entry_offset(const Image& image, u32 index) {
    return load<Header>(image, 0).toc_offset + index * sizeof(TocEntry);
}

// The image with an edited header.
Image with_header(Image image, const std::function<void(Header&)>& edit) {
    Header h = load<Header>(image, 0);
    edit(h);
    std::memcpy(image.data(), &h, sizeof(h));
    return image;
}

// The image with an edited TOC entry and a repaired manifest checksum, so that the deeper validation runs.
Image with_entry(Image image, u32 index, const std::function<void(TocEntry&)>& edit) {
    const size_t at = entry_offset(image, index);
    TocEntry e = load<TocEntry>(image, at);
    edit(e);
    std::memcpy(image.data() + at, &e, sizeof(e));
    return with_header(image, [&image](Header& h) {
        h.manifest_checksum = grim::hash_bytes(image.data() + h.toc_offset, h.file_count * sizeof(TocEntry));
    });
}

}  // namespace

TEST_CASE("gpk: round trip with compressed, stored, empty and nested files") {
    const std::vector<PackFile> files = sample_files();
    const Image image = build_pack(files);
    grim::GpkReader reader;
    REQUIRE(open_code(reader, image) == ErrorCode::None);
    CHECK(reader.file_count() == files.size());
    for (const PackFile& f : files) {
        const u32 index = index_of(reader, f.path.c_str());
        const TocEntry& e = reader.entry(index);
        CHECK(std::string(reader.name(index)) == f.path);
        CHECK(e.size == f.content.size());
        CHECK(e.content_hash == grim::hash_bytes(f.content.data(), f.content.size()));
        CHECK(e.data_offset % grim::kGpkDataAlign == 0);
        for (const bool text : {false, true}) {
            const grim::Result<grim::Blob> data = reader.read(index, grim::MemTag::Temp, true, text);
            REQUIRE(data.ok());
            CHECK(blob_string(data.value()) == f.content);
            if (text) CHECK(data.value().c_str()[f.content.size()] == '\0');
        }
        const bool compressed = f.path == kFloor || f.path == "maps/a/b/c/deep/nested.gbsp";
        CHECK(((e.flags & grim::gpk::kEntryLz4) != 0) == compressed);
    }
    CHECK(reader.find("missing.txt") == -1);
    CHECK(reader.find("Textures/GB_Floor.gtex") == -1);                         // the reader expects normalised paths
    CHECK(reader.find("default.cfx", grim::hash_string("default.cfg")) == -1);  // same hash, another name

    const Header h = load<Header>(image, 0);
    CHECK(h.magic == grim::gpk::kMagic);
    CHECK(h.version == grim::gpk::kVersion);
    CHECK(h.toc_offset == sizeof(Header));
    CHECK(h.manifest_checksum == grim::hash_bytes(image.data() + h.toc_offset, h.file_count * sizeof(TocEntry)));
    CHECK(reader.manifest_checksum() == h.manifest_checksum);
}

TEST_CASE("gpk: output does not depend on the add order; an empty pack is valid") {
    std::vector<PackFile> files = sample_files();
    const Image a = build_pack(files);
    std::reverse(files.begin(), files.end());
    CHECK(a == build_pack(files));

    grim::GpkReader reader;
    REQUIRE(open_code(reader, build_pack({})) == ErrorCode::None);
    CHECK(reader.file_count() == 0);
    CHECK(reader.find("x") == -1);
}

TEST_CASE("gpk: writer refuses bad input") {
    grim::GpkWriter w;
    CHECK(w.add_file("a/b.txt", "x", 1).ok());
    CHECK(w.contains("A\\B.TXT"));
    for (const char* bad : {"A/B.TXT" /* duplicate after normalisation */, "../escape.txt", "c:/abs.txt", ""}) {
        CHECK_MESSAGE(w.add_file(bad, "x", 1).code() == ErrorCode::InvalidArgument, bad);
    }
    CHECK(w.add_file("x.bin", nullptr, 4).code() == ErrorCode::InvalidArgument);
    CHECK(w.file_count() == 1);
    w.set_level(100);
    CHECK(w.level() == 12);
    w.set_level(-5);
    CHECK(w.level() == 2);
}

TEST_CASE("gpk: write to disk and memory-map") {
    TempDir dir("gpk_write");
    grim::GpkWriter w;
    for (const PackFile& f : sample_files()) {
        REQUIRE(w.add_file(f.path, f.content.data(), f.content.size(), f.compress).ok());
    }
    const std::string path = dir.sub("pak0.gpk");
    grim::GpkWriteStats stats;
    REQUIRE(w.write(path.c_str(), &stats).ok());
    CHECK(stats.file_count == 6);
    CHECK(stats.compressed_count == 2);
    CHECK(stats.pack_size == stdfs::file_size(path));
    CHECK(std::distance(stdfs::directory_iterator(dir.path()), stdfs::directory_iterator()) == 1);  // no temporary left

    grim::GpkReader reader;
    REQUIRE(reader.open(path.c_str()).ok());
    CHECK(reader.is_mapped());
    CHECK(reader.manifest_checksum() == stats.manifest_checksum);
    const grim::Result<grim::Blob> data = reader.read(index_of(reader, kFloor), grim::MemTag::Temp, true);
    REQUIRE(data.ok());
    CHECK(blob_string(data.value()) == repetitive(20000));
    CHECK(reader.open(dir.sub("missing.gpk").c_str()).code() == ErrorCode::NotFound);
    CHECK_FALSE(reader.is_open());
    write_bytes(dir.path() / "zero.gpk", {});
    CHECK(reader.open(dir.sub("zero.gpk").c_str()).code() == ErrorCode::Corrupt);
}

TEST_CASE("gpk: every truncation is rejected") {
    const Image image = build_pack(sample_files());
    grim::GpkReader reader;
    for (size_t len = 0; len < image.size(); ++len) {
        CHECK_MESSAGE(!reader.open_memory(image.data(), len, true).ok(), "prefix of " << len << " bytes was accepted");
    }
}

TEST_CASE("gpk: a damaged header is rejected") {
    const Image good = build_pack(sample_files());
    const struct {
        const char* what;
        ErrorCode code;
        std::function<void(Header&)> edit;
    } cases[] = {
        {"magic", ErrorCode::Corrupt, [](Header& h) { h.magic ^= 0xFF; }},
        {"version", ErrorCode::Unsupported, [](Header& h) { h.version = 2; }},
        {"reserved flags", ErrorCode::Unsupported, [](Header& h) { h.flags = 1; }},
        {"huge file count", ErrorCode::Corrupt, [](Header& h) { h.file_count = 0xFFFFFFFFu; }},
        {"file count above the TOC", ErrorCode::Corrupt, [](Header& h) { h.file_count = 100000; }},
        {"TOC beyond EOF", ErrorCode::Corrupt, [&](Header& h) { h.toc_offset = good.size() + 4096; }},
        {"TOC offset overflow", ErrorCode::Corrupt, [](Header& h) { h.toc_offset = ~7ull; }},
        {"misaligned TOC", ErrorCode::Corrupt, [](Header& h) { h.toc_offset = 52; }},
        {"TOC over the header", ErrorCode::Corrupt, [](Header& h) { h.toc_offset = 0; }},
        {"names beyond EOF", ErrorCode::Corrupt, [&](Header& h) { h.names_size = good.size(); }},
        {"names offset overflow", ErrorCode::Corrupt,
         [](Header& h) {
             h.names_offset = ~0xFFull;
             h.names_size = 0x200;
         }},
        {"names not terminated", ErrorCode::Corrupt, [](Header& h) { h.names_size -= 1; }},
        {"manifest checksum", ErrorCode::Corrupt, [](Header& h) { h.manifest_checksum ^= 1; }},
    };
    for (const auto& c : cases) {
        grim::GpkReader reader;
        CHECK_MESSAGE(open_code(reader, with_header(good, c.edit)) == c.code, c.what);
    }
}

TEST_CASE("gpk: damaged TOC entries are rejected") {
    const Image good = build_pack(sample_files());
    grim::GpkReader reader;
    REQUIRE(open_code(reader, good) == ErrorCode::None);
    const u32 floor = index_of(reader, kFloor);
    const u32 wav = index_of(reader, kWav);
    const TocEntry first = reader.entry(0);
    const TocEntry floor_entry = reader.entry(floor);
    const u32 names_size = static_cast<u32>(load<Header>(good, 0).names_size);

    const struct {
        const char* what;
        ErrorCode open, read;  // read: of the entry, after a successful open
        u32 entry;
        std::function<void(TocEntry&)> edit;
    } cases[] = {
        {"duplicate", ErrorCode::Corrupt, {}, 1, [&](TocEntry& e) { e = first; }},
        {"name outside the block", ErrorCode::Corrupt, {}, 2, [](TocEntry& e) { e.name_offset = 0xFFFFFFF0u; }},
        {"name hash mismatch", ErrorCode::Corrupt, {}, 2, [](TocEntry& e) { e.name_offset += 1; }},
        {"empty name", ErrorCode::Corrupt, {}, 2, [&](TocEntry& e) { e.name_offset = names_size - 1; }},
        {"unknown flags", ErrorCode::Unsupported, {}, 0, [](TocEntry& e) { e.flags |= 0x80u; }},
        {"data beyond EOF", ErrorCode::Corrupt, {}, wav, [&](TocEntry& e) { e.data_offset = good.size(); }},
        {"data offset overflow", ErrorCode::Corrupt, {}, wav, [](TocEntry& e) { e.data_offset = ~0xFull; }},
        {"stored size beyond EOF", ErrorCode::Corrupt, {}, floor, [](TocEntry& e) { e.stored_size = ~0xFFu; }},
        {"stored entry sizes differ", ErrorCode::Corrupt, {}, wav, [](TocEntry& e) { e.size += 10; }},
        {"implausible LZ4 ratio", ErrorCode::Corrupt, {}, floor, [](TocEntry& e) { e.size = 0x7E000000u; }},
        // Only decompression notices these.
        {"LZ4 block cut", ErrorCode::None, ErrorCode::Corrupt, floor, [](TocEntry& e) { e.stored_size -= 1; }},
        {"content shorter than size", ErrorCode::None, ErrorCode::Corrupt, floor, [](TocEntry& e) { e.size += 100; }},
        {"content longer than size", ErrorCode::None, ErrorCode::Corrupt, floor, [](TocEntry& e) { e.size -= 100; }},
    };
    for (const auto& c : cases) {
        CAPTURE(c.what);
        const Image damaged = with_entry(good, c.entry, c.edit);
        CHECK(open_code(reader, damaged) == c.open);
        if (reader.is_open()) CHECK(reader.read(c.entry, grim::MemTag::Temp, false).code() == c.read);
    }

    const TocEntry second = load<TocEntry>(good, entry_offset(good, 1));
    const Image unsorted =
        with_entry(with_entry(good, 0, [&](TocEntry& e) { e = second; }), 1, [&](TocEntry& e) { e = first; });
    CHECK(open_code(reader, unsorted) == ErrorCode::Corrupt);

    Image upper = good;  // a stored name that is not normalised
    upper[load<Header>(good, 0).names_offset + first.name_offset] = 'X';
    CHECK(open_code(reader, upper) == ErrorCode::Corrupt);

    Image flipped = good;  // changed content: caught by verification only
    flipped[load<TocEntry>(good, entry_offset(good, wav)).data_offset + 10] ^= 0x55;
    REQUIRE(open_code(reader, flipped) == ErrorCode::None);
    CHECK(reader.read(wav, grim::MemTag::Temp, false).ok());
    CHECK(reader.read(wav, grim::MemTag::Temp, true).code() == ErrorCode::Corrupt);
    CHECK(floor_entry.stored_size < floor_entry.size);
}

// Fuzz target: the .gpk pack reader from memory (engine/fs/gpk_reader.h). Input: a flags byte (1: fix the TOC's path
// hashes, order and checksum so mutated packs get past the header checks; 2: fix the content hashes too; 4: reader's
// verify option; 8: verify on read), then the pack image.
#include "engine/fs/gpk_reader.h"

#include <algorithm>
#include <span>
#include <vector>

#include "engine/core/hash.h"
#include "engine/formats/gpk.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

// [offset, offset + bytes) lies inside `size` bytes.
bool in_range(u64 offset, u64 bytes, u64 size) { return offset <= size && bytes <= size - offset; }

void fix_hashes(u8* data, usize size, bool content) {
    gpk::Header h;
    if (size < sizeof(h)) return;
    std::memcpy(&h, data, sizeof(h));
    const u64 toc_bytes = static_cast<u64>(h.file_count) * sizeof(gpk::TocEntry);
    if (h.toc_offset % 8 != 0 || h.toc_offset < sizeof(h) || !in_range(h.toc_offset, toc_bytes, size)) return;
    auto* toc = reinterpret_cast<gpk::TocEntry*>(data + h.toc_offset);
    for (gpk::TocEntry& e : std::span<gpk::TocEntry>(toc, h.file_count)) {
        if (in_range(h.names_offset, h.names_size, size) && e.name_offset < h.names_size) {
            const std::string_view names = as_text(data + h.names_offset, h.names_size).substr(e.name_offset);
            const std::string_view name = names.substr(0, names.find('\0'));
            e.path_hash = hash_bytes(name.data(), name.size());
        }
        if (content && !(e.flags & gpk::kEntryLz4) && in_range(e.data_offset, e.stored_size, size)) {
            e.content_hash = hash_bytes(data + e.data_offset, e.stored_size);
        }
    }
    std::sort(toc, toc + h.file_count,
              [](const gpk::TocEntry& a, const gpk::TocEntry& b) { return a.path_hash < b.path_hash; });
    h.manifest_checksum = hash_bytes(toc, static_cast<usize>(toc_bytes));
    std::memcpy(data, &h, sizeof(h));
}

void check_entry(GpkReader& reader, u32 i, bool verify) {
    const char* name = reader.name(i);
    check(name[0] != '\0' && std::strlen(name) < kGpkMaxPath);
    const i32 found = reader.find(name);
    check(found >= 0 && std::strcmp(reader.name(static_cast<u32>(found)), name) == 0);
    const gpk::TocEntry& e = reader.entry(i);
    const Result<Blob> blob = reader.read(i, MemTag::Temp, verify, (i & 1) != 0);
    if (blob) check(blob->size() == e.size);
    if (e.size > 0) {
        std::vector<u8> small(e.size - 1);
        check(!reader.read_into(i, small.data(), small.size(), false));
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    const u8 flags = data[0];
    const usize n = size - 1;
    std::vector<u64> storage((n + 7) / 8 + 1);  // 8-byte aligned copy: the reader accesses the TOC in place
    u8* image = reinterpret_cast<u8*>(storage.data());
    std::memcpy(image, data + 1, n);
    if (flags & 1) fix_hashes(image, n, (flags & 2) != 0);

    GpkReader reader;
    if (!reader.open_memory(n ? image : nullptr, n, (flags & 4) != 0)) {
        check(!reader.is_open() && reader.file_count() == 0);
        return 0;
    }
    check(reader.is_open());
    for (u32 i = 0; i < std::min(reader.file_count(), 512u); ++i) check_entry(reader, i, (flags & 8) != 0);
    check(reader.find("") < 0);
    reader.close();
    check(!reader.is_open());
    return 0;
}

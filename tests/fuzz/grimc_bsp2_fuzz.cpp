// Fuzz target: grimc's BSP2 reader and the bridge converter behind it
// (tools/grimc/bsp2.h, convert.h): the files ericw-tools writes, turned into
// .gbsp by `grimc convert` / `grimc bridge`.
//
// Input layout: byte 0 = flags (bit 0: build the light grid), u32 n (little
// endian), n bytes of .map text (the source map the converter pairs brush
// models and entities with), then the BSP2 file. read_bsp2 validates the
// BSP2; face_vertices and q1_decompress_vis run on what it accepts. When the
// map text also parses, convert_bsp runs (single-threaded, empty material
// database, miptex entries without a size get 64x64 so no texture directory
// is consulted) and its output must load with the engine's BspMap loader:
// grimc must never write a .gbsp the engine rejects. convert_bsp checks that
// itself and throws; the target accepts that rejection only for values that
// overflow float once offset or scaled (absurd magnitudes in the BSP2: the
// engine reports non-finite values or bounds). Any other reason means grimc
// built inconsistent data from a BSP2 that read_bsp2 accepted.
//
// Expected rejections are grimc::Error; any other exception escapes and is a
// finding.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "tests/fuzz/fuzz_common.h"
#include "tools/grimc/bsp2.h"
#include "tools/grimc/convert.h"
#include "tools/grimc/grimc_common.h"
#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace {

void check(bool ok) {
    if (!ok) std::abort();
}

std::vector<std::string> g_warnings;

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    grimc::set_quiet(true);
    grimc::set_warning_capture(&g_warnings);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim_fuzz::Reader in(data, size);
    const uint8_t flags = in.u8();
    const std::string_view map_text = in.bytes(in.u32());
    const std::string_view bsp_bytes = in.rest();
    g_warnings.clear();
    grimc::reset_warning_count();

    const std::vector<grimc::u8> bytes(bsp_bytes.begin(), bsp_bytes.end());
    grimc::Bsp2File bsp;
    try {
        bsp = grimc::read_bsp2(bytes, "fuzz.bsp");
    } catch (const grimc::Error&) {
        return 0;
    }
    for (size_t f = 0; f < bsp.faces.size() && f < 4096; ++f) {
        const std::vector<grimc::u32> verts = bsp.face_vertices(bsp.faces[f]);
        for (grimc::u32 v : verts) check(v < bsp.vertices.size());
    }
    if (!bsp.leafs.empty()) {
        const grimc::u32 row_bytes = static_cast<grimc::u32>((bsp.leafs.size() + 7) / 8);
        std::vector<grimc::u8> row(row_bytes);
        for (size_t l = 1; l < bsp.leafs.size() && l < 256; ++l) {
            const grimc::i32 ofs = bsp.leafs[l].visofs;
            if (ofs >= 0)
                grim_fuzz::consume(
                    grimc::q1_decompress_vis(bsp.visibility, static_cast<size_t>(ofs), row.data(), row_bytes));
        }
    }

    grimc::MapFile map;
    try {
        map = grimc::parse_map(map_text, "fuzz.map");
    } catch (const grimc::Error&) {
        return 0;
    }
    for (grimc::Bsp2Miptex& mt : bsp.miptex) {
        if (mt.width == 0 || mt.height == 0) mt.width = mt.height = 64;  // no texture directory lookups
    }
    grimc::MaterialDb materials;
    grimc::ConvertOptions options;
    options.name = "fuzz";
    options.light_grid = (flags & 1u) != 0;
    options.threads = 1;
    grimc::ConvertResult result;
    try {
        result = grimc::convert_bsp(bsp, map, materials, options);
    } catch (const grimc::Error& e) {
        const std::string_view what = e.what();
        if (what.find("fails the engine's validation") != std::string_view::npos) {
            const bool overflow = what.find("finite") != std::string_view::npos ||
                                  what.find("bounds") != std::string_view::npos ||
                                  what.find("origin/cell size") != std::string_view::npos;
            if (!overflow && std::getenv("GRIM_FUZZ_VERBOSE")) std::fprintf(stderr, "%s\n", e.what());
            check(overflow);
        }
        return 0;
    }
    grim::BspMap loaded;
    const grim::Status st =
        loaded.load(grim::Span<const grim::u8>(result.file.data(), result.file.size()), grim::MemTag::Temp);
    if (!st && std::getenv("GRIM_FUZZ_VERBOSE"))
        std::fprintf(stderr, "converted map rejected: %s\n", st.error().message);
    check(static_cast<bool>(st));  // grimc wrote a .gbsp the engine rejects
    return 0;
}

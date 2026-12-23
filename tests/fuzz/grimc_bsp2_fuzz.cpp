// Fuzz target: grimc's BSP2 reader and the converter behind it (tools/grimc/bsp2.h, convert.h): the files ericw-tools
// writes, turned into .gbsp. Input: a flags byte, a length and the .map text, then the BSP2 file. The engine must load
// what grimc converts from a BSP2 that read_bsp2 accepted.
#include "tools/grimc/bsp2.h"

#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "tests/fuzz/fuzz_common.h"
#include "tools/grimc/convert.h"
#include "tools/grimc/grimc_common.h"
#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace {

using namespace grim_fuzz;

std::vector<std::string> g_warnings;

// Accessors of an accepted file stay inside it.
void check_bsp2(const grimc::Bsp2File& bsp) {
    for (size_t f = 0; f < bsp.faces.size() && f < 4096; ++f) {
        for (const grimc::u32 v : bsp.face_vertices(bsp.faces[f])) check(v < bsp.vertices.size());
    }
    std::vector<grimc::u8> row((bsp.leafs.size() + 7) / 8);
    for (size_t l = 1; l < bsp.leafs.size() && l < 256; ++l) {
        const grimc::i32 offset = bsp.leafs[l].visofs;
        if (offset < 0) continue;
        consume(grimc::q1_decompress_vis(bsp.visibility, static_cast<size_t>(offset), row.data(),
                                         static_cast<grimc::u32>(row.size())));
    }
}

// Numeric overflow is the only acceptable reason for a conversion the engine's validation rejects; any other means grimc
// built inconsistent data.
void check_convert_error(const std::string& what) {
    if (what.find("fails the engine's validation") == std::string::npos) return;
    check(what.find("finite") != std::string::npos || what.find("bounds") != std::string::npos ||
          what.find("origin/cell size") != std::string::npos);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    grimc::set_quiet(true);
    grimc::set_warning_capture(&g_warnings);
    return init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in(data, size);
    const uint8_t flags = in.u8();
    const uint32_t map_size = in.u32();
    const std::string_view map_text = in.bytes(map_size);
    const std::string_view bsp_bytes = in.rest();
    g_warnings.clear();
    grimc::Bsp2File bsp;
    grimc::MapFile map;
    try {
        bsp = grimc::read_bsp2(std::vector<grimc::u8>(bsp_bytes.begin(), bsp_bytes.end()), "fuzz.bsp");
        check_bsp2(bsp);
        map = grimc::parse_map(map_text, "fuzz.map");
    } catch (const grimc::Error&) {
        return 0;
    }
    for (grimc::Bsp2Miptex& mt : bsp.miptex) {
        if (mt.width == 0 || mt.height == 0) mt.width = mt.height = 64;  // no texture directory lookups
    }
    const grimc::MaterialDb materials;
    grimc::ConvertOptions options;
    options.name = "fuzz";
    options.light_grid = (flags & 1u) != 0;
    options.threads = 1;
    grimc::ConvertResult result;
    try {
        result = grimc::convert_bsp(bsp, map, materials, options);
    } catch (const grimc::Error& e) {
        check_convert_error(e.what());
        return 0;
    }
    grim::BspMap loaded;
    check(static_cast<bool>(
        loaded.load(grim::Span<const grim::u8>(result.file.data(), result.file.size()), grim::MemTag::Temp)));
    return 0;
}

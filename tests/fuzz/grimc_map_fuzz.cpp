// Fuzz target: grimc's .map parser and what the bridge does with a parsed map (tools/grimc/map_file.h,
// bridge_translate.h, map_brushes.h). Input: .map text.
#include "tools/grimc/map_file.h"

#include <string>
#include <vector>

#include "tests/fuzz/fuzz_common.h"
#include "tools/grimc/bridge_translate.h"
#include "tools/grimc/grimc_common.h"
#include "tools/grimc/map_brushes.h"
#include "tools/grimc/materials.h"

using namespace grim_fuzz;

namespace {

std::vector<std::string> g_warnings;

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    grimc::set_quiet(true);
    grimc::set_warning_capture(&g_warnings);
    return init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    g_warnings.clear();
    grimc::MapFile map;
    try {
        map = grimc::parse_map(as_text(data, size), "fuzz.map");
    } catch (const grimc::Error&) {
        return 0;
    }
    check(!map.entities.empty() && map.entities[0].classname() == "worldspawn");
    for (const grimc::MapEntity& e : map.entities) {
        for (const grimc::MapBrush& b : e.brushes) {
            for (const grimc::MapFace& f : b.faces) consume(f.plane().dist);
        }
    }

    // What the writer makes of the map parses again (an Error here escapes: a crash) and writes the same text.
    const std::string written = grimc::write_map(map, "fuzz");
    const grimc::MapFile again = grimc::parse_map(written, "fuzz-written.map");
    check(again.format == map.format && again.entities.size() == map.entities.size());
    for (size_t e = 0; e < map.entities.size(); ++e) {
        check(again.entities[e].keys == map.entities[e].keys);
        check(again.entities[e].brushes.size() == map.entities[e].brushes.size());
    }
    check(grimc::write_map(again, "fuzz") == written);

    grimc::MaterialDb materials;
    try {
        grimc::MapFile copy = map;
        consume(grimc::translate_for_ericw(copy, materials).textures.size());
    } catch (const grimc::Error&) {
    }
    try {
        const grimc::CollisionBuild cb = grimc::build_collision(map, materials);
        check(!cb.models.empty());
        for (const grimc::CollisionModel& m : cb.models) {
            for (const grimc::CollisionBrush& b : m.brushes) check(!b.sides.empty());
        }
    } catch (const grimc::Error&) {
    }
    return 0;
}

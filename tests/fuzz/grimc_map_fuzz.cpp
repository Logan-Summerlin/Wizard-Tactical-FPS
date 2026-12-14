// Fuzz target: grimc .map parser and what the bridge does with a parsed map
// (tools/grimc/map_file.h, bridge_translate.h, map_brushes.h).
//
// Input: .map text (Quake or Valve 220). grimc is tool code: malformed input
// throws grimc::Error, which is the expected rejection; any other exception
// (std::out_of_range, std::length_error, std::bad_alloc, ...) escapes and is
// a finding. For a map that parses:
//   * write_map() output parses again to the same entities, keys, brushes and
//     faces (point text, texture, tail) -- the bridge relies on this to hand
//     ericw-tools an edited copy of the source;
//   * translate_for_ericw() on a copy (light entity rewriting, texture name
//     rules) and build_collision() (brush polytopes, bevels, contents) run
//     with an empty material database.
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "tests/fuzz/fuzz_common.h"
#include "tools/grimc/bridge_translate.h"
#include "tools/grimc/grimc_common.h"
#include "tools/grimc/map_brushes.h"
#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace {

void check(bool ok) {
    if (!ok) std::abort();
}

std::vector<std::string> g_warnings;

void check_same(const grimc::MapFile& a, const grimc::MapFile& b) {
    check(a.entities.size() == b.entities.size());
    check(a.format == b.format);
    for (size_t e = 0; e < a.entities.size(); ++e) {
        const grimc::MapEntity& x = a.entities[e];
        const grimc::MapEntity& y = b.entities[e];
        check(x.keys == y.keys);
        check(x.brushes.size() == y.brushes.size());
        for (size_t i = 0; i < x.brushes.size(); ++i) {
            const auto& fx = x.brushes[i].faces;
            const auto& fy = y.brushes[i].faces;
            check(fx.size() == fy.size());
            for (size_t f = 0; f < fx.size(); ++f) {
                check(fx[f].texture == fy[f].texture);
                check(fx[f].tail == fy[f].tail);
                check(fx[f].valve == fy[f].valve);
                for (int k = 0; k < 3; ++k) {
                    check(fx[f].point_text[k] == fy[f].point_text[k]);
                    // NaN-safe equality of the parsed points.
                    const grimc::DVec3 p = fx[f].points[k];
                    const grimc::DVec3 q = fy[f].points[k];
                    check((p.x == q.x || (p.x != p.x && q.x != q.x)) && (p.y == q.y || (p.y != p.y && q.y != q.y)) &&
                          (p.z == q.z || (p.z != p.z && q.z != q.z)));
                }
            }
        }
    }
}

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
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    g_warnings.clear();
    grimc::reset_warning_count();
    grimc::MapFile map;
    try {
        map = grimc::parse_map(text, "fuzz.map");
    } catch (const grimc::Error&) {
        return 0;
    }
    check(!map.entities.empty() && map.entities[0].classname() == "worldspawn");
    for (const grimc::MapEntity& e : map.entities) {
        grim_fuzz::consume(e.has("origin"));
        grim_fuzz::consume(e.get("classname").size());
        for (const grimc::MapBrush& b : e.brushes) {
            for (const grimc::MapFace& f : b.faces) grim_fuzz::consume(f.plane().dist);
        }
    }

    // Round trip through the writer.
    const std::string written = grimc::write_map(map, "fuzz");
    grimc::MapFile again;
    try {
        again = grimc::parse_map(written, "fuzz-written.map");
    } catch (const grimc::Error&) {
        check(false);  // the writer produced text its own parser rejects
    }
    check_same(map, again);

    grimc::MaterialDb materials;
    try {
        grimc::MapFile copy = map;
        const grimc::TranslateResult tr = grimc::translate_for_ericw(copy, materials);
        grim_fuzz::consume(tr.textures.size());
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

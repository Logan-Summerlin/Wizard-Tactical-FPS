// `grimc bridge`: .map -> ericw-tools (qbsp, vis, light) -> .gbsp.
//
// Steps (tools/content_gen/mapgen/README.md, ADR-0005):
//   1. parse the .map, translate it for ericw-tools into <work>/<name>.map
//      (bridge_translate.h) and write <work>/grim_bridge.wad;
//   2. qbsp -bsp2 -notex -wadpath <work> <work>/<name>.map
//      vis [-fast] [-threads N] <work>/<name>.bsp
//      light -bspxlit [-extra4 -bounce] [-lit] [-threads N] <work>/<name>.bsp
//      (--fast: vis -fast and light -bspxlit only), each with
//      LD_LIBRARY_PATH=<ericw> on Linux and the working directory <work>;
//      stdout/stderr of every tool go to <work>/<name>.log;
//      (a light inside a brush is found before, compile_advice.h);
//   3. fail on a non-zero exit code, a leak (<work>/<name>.pts or qbsp
//      output with "Reached occupant", "Leak file written" or "LEAK"), and on
//      WARNING/ERROR lines other than the harmless qbsp ones (unless
//      --allow-warnings), saying which brush or light is at fault (compile_advice.h);
//   4. convert (convert.h) and write the .gbsp.
// With --reuse, steps whose input did not change since the last compile in the same work directory
// are skipped (compile_cache.h); the .gbsp is the one a full compile writes.
#pragma once

#include <string>

#include "tools/grimc/convert.h"

namespace grimc {

struct BridgeOptions {
    fs::path map_path;
    fs::path out_path;
    fs::path textures_dir;
    fs::path ericw_dir;
    fs::path work_dir;       // empty: <temp>/grimc_work
    fs::path materials_gdf;  // empty: <textures>/../defs/materials.gdf
    bool fast = false;
    bool keep = false;       // keep .prt/.lit intermediates
    bool write_lit = false;  // also run light with -lit (writes <name>.lit)
    bool allow_warnings = false;
    bool reuse = false;  // skip the steps the last compile in work_dir already did
    bool light_grid = true;
    int threads = 0;
    fs::path project_gdf;  // game.gdf: its `nav` block bakes the navmesh ("" = none)
    fs::path schema_gdf;   // entity schema: the class roles the bake uses ("" = none)
};

// Throws Error on any failure.
ConvertStats run_bridge(const BridgeOptions& options);

// Shared by bridge and convert: materials.gdf next to the textures directory.
fs::path default_materials_path(const fs::path& textures_dir);

// Lines of a tool's output that are warnings the bridge does not accept.
std::vector<std::string> unexpected_warnings(const std::string& tool, const std::string& output);

}  // namespace grimc

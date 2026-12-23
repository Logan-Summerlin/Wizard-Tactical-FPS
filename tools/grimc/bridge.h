// `grimc bridge`: .map -> ericw-tools (qbsp, vis, light) -> .gbsp.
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

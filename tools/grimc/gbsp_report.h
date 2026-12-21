// `grimc info` and `grimc validate` for .gbsp files.
//
// validate loads the file with grim::BspMap (full structural validation) and
// checks the project's budget profile (`--project game.gdf`; without one the
// defaults below, which are SPELLSTRIKE's min_spec_720p): map data, lightmap
// pages, entities, and the light floor (luxels of drawn, lit, non-sky,
// non-liquid faces at nominal style brightness below the profile's
// light_floor_percent of 1.0; 12%, byte < 15.36, by default). With a schema (--schema), the entities must pass the entity schema
// (entity_check.h; errors are hard failures, warnings notes) and every point
// of a `role spawn_point` class must stand in an open (non-solid) leaf. When
// the manifest has a `nav` block, the map must carry a navmesh that loads,
// and every spawn point must be on it and reach every other one.
// Exit status 1 on any hard failure.
#pragma once

#include <string>
#include <vector>

#include "engine/core/project.h"
#include "engine/formats/gbsp.h"
#include "tools/grimc/grimc_common.h"

namespace grim {
class BspMap;
}

namespace grimc {

struct ValidateOptions {
    u64 max_map_bytes = 48ull * 1024 * 1024;
    u32 max_lightmap_pages = 8;
    u32 max_entities = 512;
    // Lightmap byte value: the engine's default light floor (12%) unless the budget profile sets one.
    double light_floor = grim::kDefaultLightFloorPercent / 100.0 * static_cast<double>(grim::gbsp::kLuxelOne);
    std::string budget_profile;              // the manifest's profile the limits come from ("" = defaults)
    double max_dark_percent = 1.0;           // hard failure above this share of dark luxels
    std::string schema_path;                 // entity schema to check the entities against ("" = skip)
    std::vector<std::string> spawn_classes;  // classes checked as spawn points (the schema's roles)
    bool require_navmesh = false;            // the project bakes navmeshes (manifest `nav` block)
};

struct GbspReport {
    // Statistics shared by info and validate.
    size_t file_bytes = 0;
    size_t map_memory_bytes = 0;    // file copy + PVS (BspMap::memory_bytes)
    size_t gpu_lightmap_bytes = 0;  // pages as RGBA8
    size_t gpu_geometry_bytes = 0;  // vertex + index buffers
    u32 static_pages = 0, dynamic_pages = 0;
    u32 entities = 0;
    double avg_visible_clusters = 0, avg_visible_percent = 0;
    u32 max_visible_clusters = 0;
    u64 floor_luxels = 0, dark_luxels = 0;
    double dark_percent = 0;
    double min_luxel = 0, mean_luxel = 0;
    u32 spawns = 0, spawns_in_solid = 0;
    u32 nav_polys = 0, nav_reachable_polys = 0, spawns_off_nav = 0, spawns_unconnected = 0;
    double spawn_visible_percent = 100.0;  // average PVS share visible from spawn clusters
    std::vector<std::string> failures;     // hard failures (validate)
    std::vector<std::string> notes;
};

// Computes the report for a loaded map (pure function, used by tests).
GbspReport analyse_gbsp(const grim::BspMap& map, const ValidateOptions& options);

// CLI entry points; return the process exit code.
int cmd_info(const fs::path& path);
int cmd_validate(const fs::path& path, const ValidateOptions& options);

}  // namespace grimc

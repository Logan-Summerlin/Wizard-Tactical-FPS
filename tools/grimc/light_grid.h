// Light grid computation for the bridge (gbsp.h LightGridHeader/Cell).
#pragma once

#include <functional>
#include <vector>

#include "engine/formats/gbsp.h"
#include "tools/grimc/grimc_common.h"
#include "tools/grimc/map_file.h"

namespace grimc {

struct GridLight {
    DVec3 origin;
    DVec3 color{1, 1, 1};  // normalised: max component 1
    double light = 300;    // ericw "light"
    double wait = 1;       // fade distance scale
    int delay = 0;         // falloff formula
    double falloff = 0;    // _falloff (linear only)
    bool spot = false;
    DVec3 spot_dir;  // unit direction the spot shines
    double cone_outer_cos = -1;
    double cone_inner_cos = -1;
};

struct GridSun {
    bool enabled = false;
    DVec3 to_sun{0, 0, 1};  // unit vector toward the sun
    DVec3 color{1, 1, 1};
    double intensity = 0;  // ericw _sunlight
    double dome = 0;       // ericw _sunlight2
    DVec3 dome_color{1, 1, 1};
};

struct LightGridParams {
    DBounds world_bounds;
    DVec3 cell_size{64, 64, 128};
    size_t max_cells = 131072;  // 1 MB of cells
    std::vector<GridLight> lights;
    GridSun sun;
    DVec3 min_light;           // floor in byte units (already * range scale * colour)
    double range_scale = 0.5;  // ericw -rangescale default
    double bounce_scale = 0.5;
    int threads = 0;  // 0 = hardware concurrency
};

struct LightGridCallbacks {
    // True if p is in solid (or sky) space.
    std::function<bool(DVec3 p)> point_solid;
    // True if a solid brush blocks the segment.
    std::function<bool(DVec3 a, DVec3 b)> blocked;
    // True if a ray from p toward `dir` reaches a sky brush or leaves the world.
    std::function<bool(DVec3 p, DVec3 dir)> sees_sky;
    // Static (style 0) light of the first lit surface along a->b, in luxel
    // bytes; false if no lit surface is hit.
    std::function<bool(DVec3 a, DVec3 b, DVec3* rgb)> surface_light;
};

struct LightGridResult {
    grim::gbsp::LightGridHeader header{};
    std::vector<grim::gbsp::LightGridCell> cells;
    size_t solid_cells = 0;
    size_t nudged_cells = 0;
};

// Light sources from the SOURCE map entities (Grimoire semantics: light,
// light_spot, light_environment, worldspawn _minlight / _minlight_color).
void collect_grid_lights(const MapFile& source, LightGridParams* params, int* skipped_styled);

LightGridResult build_light_grid(const LightGridParams& params, const LightGridCallbacks& cb);

// Encodes a unit direction (gbsp.h dir_lat / dir_lon).
void encode_grid_direction(DVec3 dir, u8* lat, u8* lon);

// ericw-style light value at a distance (before colour and range scale).
double light_value_at(const GridLight& l, double dist);

}  // namespace grimc

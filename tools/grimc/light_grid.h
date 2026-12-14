// Light grid computation for the bridge (gbsp.h LightGridHeader/Cell).
//
// Model (documented in docs/design/grimc.md, "Light grid"):
//   * Cells of 64 x 64 x 128 units over the world bounds; the cell size is
//     scaled up uniformly until the grid has at most max_cells cells (~1 MB).
//     Cell (x, y, z) centre = origin + (x, y, z) * cell_size, origin = world
//     mins + cell_size / 2.
//   * A cell whose centre is in solid is moved to the first open point among
//     a few nudged positions inside the cell; if none is open the cell is
//     solid and written as 8 zero bytes (skipped by samplers).
//   * Direct light from 'light' / 'light_spot' entities with style 0 (and no
//     targetname: switchable lights are excluded): ericw falloff formulas
//     (delay 0 linear "light - dist * wait" or _falloff, 1 inverse, 2 inverse
//     square, 3 none, 5 inverse square offset by 128 units), _color
//     normalised to a maximum of 1, spot cones with _softangle. A light
//     counts when the segment cell -> light misses every solid brush.
//   * Sun (light_environment / worldspawn _sunlight): counts when a ray
//     toward the sun reaches a sky brush or leaves the world.
//   * Everything is in lightmap byte units with ericw's 0.5 range scale
//     (value / 2; 128 = 1.0), the same scale as the luxels.
//   * Directed = sum of visible lights and sun; direction = their unit
//     vectors weighted by luminance.
//   * Ambient = max(_minlight floor, bounce + sky dome) per channel, where
//     bounce = bounce_scale * average static luxel of the surfaces hit by 6
//     axis rays, and the sky dome = _sunlight2 (light_environment _ambient)
//     times the fraction of 16 upper-hemisphere rays that reach the sky.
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
    DVec3 spot_dir;        // unit direction the spot shines
    double cone_outer_cos = -1;
    double cone_inner_cos = -1;
};

struct GridSun {
    bool enabled = false;
    DVec3 to_sun{0, 0, 1};  // unit vector toward the sun
    DVec3 color{1, 1, 1};
    double intensity = 0;   // ericw _sunlight
    double dome = 0;        // ericw _sunlight2
    DVec3 dome_color{1, 1, 1};
};

struct LightGridParams {
    DBounds world_bounds;
    DVec3 cell_size{64, 64, 128};
    size_t max_cells = 131072;  // 1 MB of cells
    std::vector<GridLight> lights;
    GridSun sun;
    DVec3 min_light;            // floor in byte units (already * range scale * colour)
    double range_scale = 0.5;   // ericw -rangescale default
    double bounce_scale = 0.5;
    int threads = 0;            // 0 = hardware concurrency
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

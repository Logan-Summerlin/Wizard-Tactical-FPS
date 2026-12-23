// Navmesh bake: the NavMesh lump of a compiled map.
#pragma once

#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/core/project.h"
#include "tools/grimc/grimc_common.h"

namespace grimc {

struct NavBakeOptions {
    grim::ProjectNav agent;
    std::vector<std::string> blocker_classes;  // brush entity classes that are walls for the navmesh
    std::vector<std::string> spawn_classes;    // point classes the reachable part of the mesh grows from
};

struct NavBakeResult {
    std::vector<u8> lump;  // gbsp::NavMeshHeader + tile; empty when nothing is walkable
    size_t triangles = 0;  // input triangles
    size_t polys = 0;      // polygons in the tile
    size_t reachable_polys = 0;
    size_t spawns = 0;           // spawn points found
    size_t spawns_off_mesh = 0;  // spawn points with no polygon below them
};

NavBakeResult bake_navmesh(const grim::BspMap& map, const NavBakeOptions& options);

// A copy of a .gbsp file image with one lump replaced (every other lump,
// the flags and the source name are kept). Throws on a file that does not load.
std::vector<u8> gbsp_with_lump(const std::vector<u8>& file, u32 lump, const std::vector<u8>& bytes);

}  // namespace grimc

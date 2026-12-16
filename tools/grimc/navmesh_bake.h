// Navmesh bake: the NavMesh lump of a compiled map (docs/design/nav.md 1).
//
//   NavBakeOptions o;  o.agent = manifest.nav;  o.blocker_classes = {...};  o.spawn_classes = {...};
//   NavBakeResult r = bake_navmesh(map, o);         // map: a loaded grim::BspMap
//   std::vector<u8> file = gbsp_with_lump(gbsp_bytes, grim::gbsp::kLumpNavMesh, r.lump);
//
// The walkable surface is the collision geometry players stand on: the
// polygons of every player-solid brush (kMaskPlayerSolid) of the world model
// and of the brush entities whose class is a nav blocker (the schema's `role
// nav_blocker`; other brush entities such as doors stay passable).
// Recast voxelises them for the agent of the project manifest (radius,
// height, climb, slope, cell sizes) and Detour builds one tile. Polygons no
// spawn point can reach (roofs, the outside of the hull) keep flag 0, which
// the default query filter excludes, so queries and paths never use them.
// Without spawn points every polygon is kept. Deterministic: the same map
// and options give the same bytes. Throws grimc::Error on a Recast failure;
// a map with nothing walkable gives an empty lump.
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

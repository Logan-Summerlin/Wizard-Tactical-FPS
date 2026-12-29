// NavMesh: path queries on a map's navigation mesh. The mesh is the NavMesh lump of a .gbsp (engine/formats/gbsp.h): a
// header and one Detour tile that grimc baked from the map's collision brushes for one agent (radius, height, climb,
// slope from the project manifest).
#pragma once

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/formats/gbsp.h"

class dtNavMesh;       // NOLINT(readability-identifier-naming): Detour's name
class dtNavMeshQuery;  // NOLINT(readability-identifier-naming): Detour's name

namespace grim {

// A polygon of the mesh (0 = none). Valid until the mesh is unloaded.
using NavPolyRef = u32;

struct NavPath {
    u32 count = 0;         // corners written (0: no path, start or goal off the mesh)
    bool partial = false;  // the goal is unreachable: the path ends at the closest reachable point
    f32 length = 0.0f;     // sum of the corner-to-corner distances
};

class NavMesh {
public:
    static constexpr u32 kMaxSearchNodes = 4096;  // A* node pool (Detour), allocated at load
    static constexpr u32 kMaxPathPolys = 512;     // polygon corridor of one path query
    // How far find_nearest and the path queries look for the mesh around a
    // point: half extents in world units (x, y, z).
    static constexpr Vec3 kDefaultSearchExtents{64.0f, 64.0f, 96.0f};

    NavMesh();
    ~NavMesh();
    NavMesh(const NavMesh&) = delete;
    NavMesh& operator=(const NavMesh&) = delete;

    // Loads a NavMesh lump. An empty span unloads and succeeds (a map without a navmesh); anything malformed is Corrupt
    // / Unsupported and leaves the mesh unloaded.
    Status load(Span<const u8> lump);
    void unload();
    bool loaded() const { return mesh_ != nullptr; }
    // The lump header (zeroes when not loaded).
    const gbsp::NavMeshHeader& header() const { return header_; }
    u32 poly_count() const;
    usize memory_bytes() const { return data_size_; }

    // The closest point of the mesh within `extents` of `p` (half sizes):
    // false when there is none. `ref` (optional) receives its polygon.
    bool find_nearest(Vec3 p, Vec3 extents, Vec3* out, NavPolyRef* ref = nullptr) const;
    bool find_nearest(Vec3 p, Vec3* out) const { return find_nearest(p, kDefaultSearchExtents, out); }

    // A path of straight segments from `start` to `goal` (both snapped onto the mesh within kDefaultSearchExtents). A
    // path with more corners than fit is cut (count == out.size(), not partial): query again from the last corner.
    NavPath find_path(Vec3 start, Vec3 goal, Span<Vec3> out) const;
    // Length of the path from `start` to `goal`; a negative value when there
    // is no complete path.
    f32 path_length(Vec3 start, Vec3 goal) const;

    // Walks the mesh surface in a straight line from `start` toward `end`: true when nothing (a wall, the mesh edge) is
    // in the way. `fraction` (optional) receives how far along it got (1 = all the way).
    bool raycast(Vec3 start, Vec3 end, f32* fraction = nullptr) const;

    // Number of polygons reachable from the polygon at `p` (a flood fill of
    // the mesh's links; 0 when `p` is off the mesh). For coverage checks.
    u32 reachable_poly_count(Vec3 p) const;

    // The centre of polygon `index` (0 <= index < poly_count()). For tools and tests.
    Vec3 poly_center(u32 index) const;
    // The bounds of polygon `index`'s vertices (empty when out of range). For tools and tests.
    Bounds poly_bounds(u32 index) const;
    // Polygon `index`'s corners in order around it. Returns how many (0 when out of range). For debug views.
    static constexpr u32 kMaxPolyCorners = 6;
    u32 poly_corners(u32 index, Vec3 (&out)[kMaxPolyCorners]) const;
    // Whether queries use polygon `index`: false for the polygons the bake cut off from the spawn points (roofs, the
    // tops of walls).
    bool poly_usable(u32 index) const;

private:
    gbsp::NavMeshHeader header_{};
    u8* data_ = nullptr;  // the tile, owned (Detour links into it)
    usize data_size_ = 0;
    dtNavMesh* mesh_ = nullptr;
    dtNavMeshQuery* query_ = nullptr;
};

// Checks a Detour tile without Detour (exposed for the fuzz target and tools): every section size against the byte
// count, every polygon vertex, neighbour, detail mesh and BV node index, finite vertices inside the tile bounds.
Status nav_check_tile(Span<const u8> tile, u32 expected_polys);

}  // namespace grim

// NavMesh: loading (with the tile check of nav_tile_check.cpp) and the Detour
// queries, converting between the engine's Z-up axes and Detour's Y-up axes.
#include "engine/nav/nav_mesh.h"

#include <DetourAlloc.h>
#include <DetourCommon.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshQuery.h>

#include <cmath>
#include <cstring>

#include "engine/core/memory.h"
#include "engine/core/profile.h"

namespace grim {

namespace {

// Detour allocates through dtAlloc: every byte goes to the Map tag.
void* nav_alloc(usize size, dtAllocHint) { return mem_alloc(size, 16, MemTag::Map); }
void nav_free(void* ptr) { mem_free(ptr); }

// Whether `filter` lets queries use `poly`: dtQueryFilter::passFilter (defined inside Detour's
// source), the polygon's flags.
bool passes(const dtQueryFilter& filter, const dtPoly& poly) {
    return (poly.flags & filter.getIncludeFlags()) != 0 && (poly.flags & filter.getExcludeFlags()) == 0;
}

void install_allocator() {
    static bool installed = false;
    if (installed) return;
    dtAllocSetCustom(nav_alloc, nav_free);
    installed = true;
}

// world (x, y, z) Z-up  <->  Detour (x, y, z) Y-up: (x, z, -y). A rotation, so
// triangle windings and normals keep their meaning.
void to_dt(Vec3 v, f32* out) {
    out[0] = v.x;
    out[1] = v.z;
    out[2] = -v.y;
}

Vec3 from_dt(const f32* v) { return {v[0], -v[2], v[1]}; }

// Detour turns a query box into int tile coordinates ((p - origin) / tile width, the tile at least one unit wide:
// nav_check_tile): far beyond any map that overflows. Queries outside this range find nothing.
constexpr f32 kMaxQueryCoord = 1.0e8f;

bool in_query_range(Vec3 v) {
    return std::fabs(v.x) <= kMaxQueryCoord && std::fabs(v.y) <= kMaxQueryCoord && std::fabs(v.z) <= kMaxQueryCoord;
}

void extents_to_dt(Vec3 e, f32* out) {
    out[0] = e.x;
    out[1] = e.z;
    out[2] = e.y;
}

}  // namespace

NavMesh::NavMesh() = default;

NavMesh::~NavMesh() { unload(); }

void NavMesh::unload() {
    if (query_) dtFreeNavMeshQuery(query_);
    if (mesh_) dtFreeNavMesh(mesh_);  // the tile data is ours (no DT_TILE_FREE_DATA)
    if (data_) mem_free(data_);
    query_ = nullptr;
    mesh_ = nullptr;
    data_ = nullptr;
    data_size_ = 0;
    header_ = gbsp::NavMeshHeader{};
}

Status NavMesh::load(Span<const u8> lump) {
    unload();
    if (lump.empty()) return {};
    gbsp::NavMeshHeader h;
    if (lump.size() < sizeof(h))
        return make_error(ErrorCode::Corrupt, "navmesh: lump too small (%zu bytes)", lump.size());
    std::memcpy(&h, lump.data(), sizeof(h));
    if (h.magic != gbsp::kNavMagic) return make_error(ErrorCode::Corrupt, "navmesh: bad magic 0x%08x", h.magic);
    if (h.version != gbsp::kNavVersion) {
        return make_error(ErrorCode::Unsupported, "navmesh: version %u (expected %u)", h.version, gbsp::kNavVersion);
    }
    if (h.data_size != lump.size() - sizeof(h)) {
        return make_error(ErrorCode::Corrupt, "navmesh: data size %u does not match the lump (%zu bytes)", h.data_size,
                          lump.size() - sizeof(h));
    }
    const Span<const u8> tile = lump.subspan(sizeof(h));
    GRIM_TRY(nav_check_tile(tile, h.poly_count));

    install_allocator();
    data_ = static_cast<u8*>(mem_alloc(tile.size(), 16, MemTag::Map));
    if (!data_) return make_error(ErrorCode::OutOfMemory, "navmesh: cannot allocate %zu bytes", tile.size());
    std::memcpy(data_, tile.data(), tile.size());
    data_size_ = tile.size();
    header_ = h;
    mesh_ = dtAllocNavMesh();
    query_ = dtAllocNavMeshQuery();
    if (!mesh_ || !query_) {
        unload();
        return make_error(ErrorCode::OutOfMemory, "navmesh: cannot allocate the Detour objects");
    }
    if (dtStatusFailed(mesh_->init(data_, static_cast<int>(data_size_), 0))) {
        unload();
        return make_error(ErrorCode::Corrupt, "navmesh: Detour refused the tile");
    }
    if (dtStatusFailed(query_->init(mesh_, static_cast<int>(kMaxSearchNodes)))) {
        unload();
        return make_error(ErrorCode::OutOfMemory, "navmesh: cannot allocate the query node pool");
    }
    return {};
}

u32 NavMesh::poly_count() const { return loaded() ? header_.poly_count : 0; }

bool NavMesh::find_nearest(Vec3 p, Vec3 extents, Vec3* out, NavPolyRef* ref) const {
    if (!loaded() || !in_query_range(p) || !in_query_range(extents)) return false;
    f32 center[3];
    f32 half[3];
    f32 nearest[3];
    to_dt(p, center);
    extents_to_dt(extents, half);
    const dtQueryFilter filter;
    dtPolyRef poly = 0;
    if (dtStatusFailed(query_->findNearestPoly(center, half, &filter, &poly, nearest)) || poly == 0) return false;
    if (out) *out = from_dt(nearest);
    if (ref) *ref = poly;
    return true;
}

NavPath NavMesh::find_path(Vec3 start, Vec3 goal, Span<Vec3> out) const {
    GRIM_PROFILE_SCOPE("find path");
    NavPath result;
    NavPolyRef start_ref = 0;
    NavPolyRef goal_ref = 0;
    Vec3 s;
    Vec3 g;
    if (out.empty() || !find_nearest(start, kDefaultSearchExtents, &s, &start_ref) ||
        !find_nearest(goal, kDefaultSearchExtents, &g, &goal_ref)) {
        return result;
    }
    f32 sp[3];
    f32 gp[3];
    to_dt(s, sp);
    to_dt(g, gp);
    const dtQueryFilter filter;
    dtPolyRef polys[kMaxPathPolys];
    int npolys = 0;
    const dtStatus st = query_->findPath(start_ref, goal_ref, sp, gp, &filter, polys, &npolys, kMaxPathPolys);
    if (dtStatusFailed(st) || npolys == 0) return result;
    // A partial corridor ends at the polygon closest to the goal: aim at the closest point of it.
    if (polys[npolys - 1] != goal_ref) {
        result.partial = true;
        f32 closest[3];
        if (dtStatusFailed(query_->closestPointOnPoly(polys[npolys - 1], gp, closest, nullptr))) return result;
        std::memcpy(gp, closest, sizeof(gp));
    }
    constexpr u32 kMaxCorners = 64;
    f32 corners[kMaxCorners * 3];
    int ncorners = 0;
    const int max_corners = static_cast<int>(out.size() < kMaxCorners ? out.size() : kMaxCorners);
    if (dtStatusFailed(
            query_->findStraightPath(sp, gp, polys, npolys, corners, nullptr, nullptr, &ncorners, max_corners, 0))) {
        return result;
    }
    result.count = static_cast<u32>(ncorners);
    for (u32 i = 0; i < result.count; ++i) {
        out[i] = from_dt(&corners[i * 3]);
        if (i > 0) result.length += distance(out[i - 1], out[i]);
    }
    return result;
}

f32 NavMesh::path_length(Vec3 start, Vec3 goal) const {
    // Long paths are measured in legs: each query continues from the last corner.
    Vec3 corners[64];
    Vec3 from = start;
    f32 total = 0.0f;
    for (u32 leg = 0; leg < 16; ++leg) {
        const NavPath p = find_path(from, goal, corners);
        if (p.count == 0 || p.partial) return -1.0f;
        total += p.length;
        if (p.count < 64) return total;
        from = corners[p.count - 1];
    }
    return -1.0f;
}

// dtNavMeshQuery::raycast's walk, bounded. A straight ray crosses each polygon of a sound mesh at most once, so this
// walk stops after poly_count() + 1 steps.
bool NavMesh::raycast(Vec3 start, Vec3 end, f32* fraction) const {
    if (fraction) *fraction = 0.0f;
    NavPolyRef ref = 0;
    Vec3 s;
    if (!find_nearest(start, kDefaultSearchExtents, &s, &ref)) return false;
    f32 sp[3];
    f32 ep[3];
    to_dt(s, sp);
    to_dt(end, ep);
    const dtQueryFilter filter;
    f32 reached = 0.0f;  // the farthest polygon exit along the ray
    for (u32 step = 0; ref != 0 && step <= poly_count(); ++step) {
        const dtMeshTile* tile = nullptr;
        const dtPoly* poly = nullptr;
        mesh_->getTileAndPolyByRefUnsafe(ref, &tile, &poly);
        f32 verts[DT_VERTS_PER_POLYGON * 3];
        for (u32 i = 0; i < poly->vertCount; ++i) dtVcopy(&verts[i * 3], &tile->verts[poly->verts[i] * 3]);
        f32 tmin = 0.0f;
        f32 tmax = 0.0f;
        int seg_min = -1;
        int seg_max = -1;
        if (!dtIntersectSegmentPoly2D(sp, ep, verts, poly->vertCount, tmin, tmax, seg_min, seg_max)) break;
        if (tmax > reached) reached = tmax;
        if (seg_max == -1) {  // the ray ends inside this polygon
            if (fraction) *fraction = 1.0f;
            return true;
        }
        dtPolyRef next = 0;  // the neighbour across the exit edge (0: a wall or the mesh edge)
        for (unsigned int l = poly->firstLink; l != DT_NULL_LINK; l = tile->links[l].next) {
            const dtLink& link = tile->links[l];
            if (static_cast<int>(link.edge) != seg_max) continue;
            const dtMeshTile* next_tile = nullptr;
            const dtPoly* next_poly = nullptr;
            mesh_->getTileAndPolyByRefUnsafe(link.ref, &next_tile, &next_poly);
            if (!passes(filter, *next_poly)) continue;
            next = link.ref;
            break;
        }
        ref = next;
    }
    if (fraction) *fraction = reached;
    return false;
}

u32 NavMesh::reachable_poly_count(Vec3 p) const {
    NavPolyRef ref = 0;
    if (!find_nearest(p, kDefaultSearchExtents, nullptr, &ref)) return 0;
    const dtMeshTile* tile = nullptr;
    const dtPoly* poly = nullptr;
    if (dtStatusFailed(mesh_->getTileAndPolyByRef(ref, &tile, &poly))) return 0;
    // Flood fill over the internal links of the one tile.
    const u32 n = static_cast<u32>(tile->header->polyCount);
    Array<u32> stack(MemTag::Temp);
    Array<u8> seen(MemTag::Temp);
    seen.resize(n, 0);
    const u32 first = static_cast<u32>(poly - tile->polys);
    stack.push_back(first);
    seen[first] = 1;
    u32 count = 0;
    while (!stack.empty()) {
        const u32 i = stack.back();
        stack.pop_back();
        ++count;
        for (unsigned int l = tile->polys[i].firstLink; l != DT_NULL_LINK; l = tile->links[l].next) {
            const dtPolyRef nref = tile->links[l].ref;
            const dtMeshTile* nt = nullptr;
            const dtPoly* np = nullptr;
            if (nref == 0 || dtStatusFailed(mesh_->getTileAndPolyByRef(nref, &nt, &np)) || nt != tile) continue;
            const u32 j = static_cast<u32>(np - tile->polys);
            if (seen[j]) continue;
            seen[j] = 1;
            stack.push_back(j);
        }
    }
    return count;
}

bool NavMesh::poly_usable(u32 index) const {
    if (!loaded() || index >= poly_count()) return false;
    const dtMeshTile* tile = static_cast<const dtNavMesh*>(mesh_)->getTile(0);
    return passes(dtQueryFilter(), tile->polys[index]);
}

Vec3 NavMesh::poly_center(u32 index) const {
    if (!loaded() || index >= poly_count()) return {};
    const dtMeshTile* tile = static_cast<const dtNavMesh*>(mesh_)->getTile(0);
    const dtPoly& poly = tile->polys[index];
    Vec3 sum;
    for (u32 i = 0; i < poly.vertCount; ++i) sum += from_dt(&tile->verts[poly.verts[i] * 3]);
    return poly.vertCount ? sum * (1.0f / static_cast<f32>(poly.vertCount)) : sum;
}

u32 NavMesh::poly_corners(u32 index, Vec3 (&out)[kMaxPolyCorners]) const {
    static_assert(kMaxPolyCorners == DT_VERTS_PER_POLYGON);
    if (!loaded() || index >= poly_count()) return 0;
    const dtMeshTile* tile = static_cast<const dtNavMesh*>(mesh_)->getTile(0);
    const dtPoly& poly = tile->polys[index];
    for (u32 i = 0; i < poly.vertCount; ++i) out[i] = from_dt(&tile->verts[poly.verts[i] * 3]);
    return poly.vertCount;
}

Bounds NavMesh::poly_bounds(u32 index) const {
    Vec3 corners[kMaxPolyCorners];
    const u32 n = poly_corners(index, corners);
    Bounds b;
    for (u32 i = 0; i < n; ++i) b.add_point(corners[i]);
    return b;
}

}  // namespace grim

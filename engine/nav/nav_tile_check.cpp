// nav_check_tile: validates a Detour tile before Detour reads it. Detour
// trusts its tile data (it computes section offsets from the header counts
// and follows every index), so a NavMesh lump from a file must pass this
// first (docs/design/nav.md 2).
#include <DetourNavMesh.h>

#include <cmath>
#include <cstring>

#include "engine/nav/nav_mesh.h"

namespace grim {

namespace {

constexpr u32 kMaxCount = 1u << 22;  // per section; Detour's 32-bit refs leave 22 bits for polygons in one tile

// The edge flags of a detail triangle (its fourth byte): two bits per edge.
constexpr u8 kAnyBoundaryEdge =
    DT_DETAIL_EDGE_BOUNDARY | (DT_DETAIL_EDGE_BOUNDARY << 2) | (DT_DETAIL_EDGE_BOUNDARY << 4);

usize align4(usize n) { return (n + 3u) & ~usize{3}; }

// Section offsets and sizes in Detour's order (dtNavMesh::addTile).
struct TileLayout {
    usize verts = 0;
    usize polys = 0;
    usize links = 0;
    usize detail_meshes = 0;
    usize detail_verts = 0;
    usize detail_tris = 0;
    usize bv_tree = 0;
    usize off_mesh = 0;
    usize end = 0;
};

TileLayout layout_of(const dtMeshHeader& h) {
    TileLayout l;
    usize at = align4(sizeof(dtMeshHeader));
    const auto take = [&at](usize bytes) {
        const usize start = at;
        at += align4(bytes);
        return start;
    };
    l.verts = take(sizeof(float) * 3 * static_cast<usize>(h.vertCount));
    l.polys = take(sizeof(dtPoly) * static_cast<usize>(h.polyCount));
    l.links = take(sizeof(dtLink) * static_cast<usize>(h.maxLinkCount));
    l.detail_meshes = take(sizeof(dtPolyDetail) * static_cast<usize>(h.detailMeshCount));
    l.detail_verts = take(sizeof(float) * 3 * static_cast<usize>(h.detailVertCount));
    l.detail_tris = take(4 * static_cast<usize>(h.detailTriCount));
    l.bv_tree = take(sizeof(dtBVNode) * static_cast<usize>(h.bvNodeCount));
    l.off_mesh = take(sizeof(dtOffMeshConnection) * static_cast<usize>(h.offMeshConCount));
    l.end = at;
    return l;
}

bool count_ok(int n) { return n >= 0 && static_cast<u32>(n) <= kMaxCount; }

Status check_header(const dtMeshHeader& h, usize size, u32 expected_polys) {
    if (h.magic != DT_NAVMESH_MAGIC) return make_error(ErrorCode::Corrupt, "navmesh: tile has a bad magic");
    if (h.version != DT_NAVMESH_VERSION) {
        return make_error(ErrorCode::Unsupported, "navmesh: tile version %d (expected %d)", h.version,
                          DT_NAVMESH_VERSION);
    }
    if (h.x != 0 || h.y != 0 || h.layer != 0) return make_error(ErrorCode::Corrupt, "navmesh: tile is not at 0,0,0");
    if (!count_ok(h.polyCount) || !count_ok(h.vertCount) || !count_ok(h.maxLinkCount) || !count_ok(h.detailMeshCount) ||
        !count_ok(h.detailVertCount) || !count_ok(h.detailTriCount) || !count_ok(h.bvNodeCount) ||
        !count_ok(h.offMeshConCount)) {
        return make_error(ErrorCode::Corrupt, "navmesh: tile counts out of range");
    }
    // addTile writes links[maxLinkCount - 1]: a tile needs at least one link slot.
    if (h.maxLinkCount < 1) return make_error(ErrorCode::Corrupt, "navmesh: tile has no link storage");
    if (h.polyCount == 0 || static_cast<u32>(h.polyCount) != expected_polys) {
        return make_error(ErrorCode::Corrupt, "navmesh: tile has %d polygons, the lump says %u", h.polyCount,
                          expected_polys);
    }
    // grimc bakes no off-mesh connections; every polygon is ground with a detail mesh.
    if (h.offMeshConCount != 0 || h.offMeshBase != h.polyCount || h.detailMeshCount != h.polyCount) {
        return make_error(ErrorCode::Corrupt, "navmesh: unsupported tile (off-mesh connections or missing details)");
    }
    if (layout_of(h).end != size) {
        return make_error(ErrorCode::Corrupt, "navmesh: tile sections need %zu bytes, the tile has %zu",
                          layout_of(h).end, size);
    }
    const float values[] = {h.walkableHeight, h.walkableRadius, h.walkableClimb, h.bvQuantFactor, h.bmin[0],
                            h.bmin[1],        h.bmin[2],        h.bmax[0],       h.bmax[1],       h.bmax[2]};
    for (const float v : values) {
        if (!std::isfinite(v) || std::fabs(v) > 1.0e6f)
            return make_error(ErrorCode::Corrupt, "navmesh: bad header value");
    }
    if (!(h.bmax[0] > h.bmin[0]) || !(h.bmax[1] >= h.bmin[1]) || !(h.bmax[2] > h.bmin[2]) || !(h.bvQuantFactor > 0)) {
        return make_error(ErrorCode::Corrupt, "navmesh: empty tile bounds");
    }
    // Detour divides query positions by the tile's width and depth (as an
    // int tile coordinate) and quantizes query boxes inside the tile to 16
    // bits for the BV tree: both overflow on a sliver tile or a huge factor.
    if (h.bmax[0] - h.bmin[0] < 1.0f || h.bmax[2] - h.bmin[2] < 1.0f) {
        return make_error(ErrorCode::Corrupt, "navmesh: tile narrower than one unit");
    }
    for (int axis = 0; axis < 3; ++axis) {
        if (h.bvQuantFactor * (h.bmax[axis] - h.bmin[axis]) + 1.0f > 65535.0f) {
            return make_error(ErrorCode::Corrupt, "navmesh: tile too large for its BV quantization");
        }
    }
    return {};
}

// Every vertex finite and within the tile bounds (plus a margin for the detail mesh heights).
Status check_points(const float* v, u32 count, const dtMeshHeader& h, const char* what) {
    constexpr float kMargin = 1024.0f;
    for (u32 i = 0; i < count * 3; ++i) {
        const u32 axis = i % 3;
        if (!std::isfinite(v[i]) || v[i] < h.bmin[axis] - kMargin || v[i] > h.bmax[axis] + kMargin) {
            return make_error(ErrorCode::Corrupt, "navmesh: %s %u is outside the tile", what, i / 3);
        }
    }
    return {};
}

Status check_polys(const dtPoly* polys, const dtPolyDetail* details, const u8* tris, const dtMeshHeader& h) {
    const u32 npolys = static_cast<u32>(h.polyCount);
    for (u32 p = 0; p < npolys; ++p) {
        const dtPoly& poly = polys[p];
        if (poly.vertCount < 3 || poly.vertCount > DT_VERTS_PER_POLYGON || poly.getType() != DT_POLYTYPE_GROUND) {
            return make_error(ErrorCode::Corrupt, "navmesh: polygon %u has a bad vertex count or type", p);
        }
        for (u32 i = 0; i < poly.vertCount; ++i) {
            if (poly.verts[i] >= static_cast<u32>(h.vertCount)) {
                return make_error(ErrorCode::Corrupt, "navmesh: polygon %u vertex out of range", p);
            }
            const u16 nei = poly.neis[i];
            if (nei != 0 && (nei & DT_EXT_LINK) == 0 && nei - 1u >= npolys) {
                return make_error(ErrorCode::Corrupt, "navmesh: polygon %u neighbour out of range", p);
            }
        }
        const dtPolyDetail& d = details[p];
        if (static_cast<u64>(d.vertBase) + d.vertCount > static_cast<u64>(h.detailVertCount) ||
            static_cast<u64>(d.triBase) + d.triCount > static_cast<u64>(h.detailTriCount) || d.triCount == 0) {
            return make_error(ErrorCode::Corrupt, "navmesh: polygon %u detail mesh out of range", p);
        }
        bool boundary = false;
        for (u32 t = 0; t < d.triCount; ++t) {
            const u8* tri = tris + (static_cast<usize>(d.triBase) + t) * 4;
            for (u32 k = 0; k < 3; ++k) {
                if (tri[k] >= poly.vertCount + d.vertCount) {
                    return make_error(ErrorCode::Corrupt, "navmesh: polygon %u detail triangle out of range", p);
                }
            }
            boundary = boundary || (tri[3] & kAnyBoundaryEdge) != 0;
        }
        // Detour's closest point on a polygon walks the boundary edges of its
        // detail mesh and reads through a null pointer when there is none.
        // Recast flags the polygon's outline in every detail mesh.
        if (!boundary) return make_error(ErrorCode::Corrupt, "navmesh: polygon %u detail mesh has no boundary edge", p);
    }
    return {};
}

Status check_bv_tree(const dtBVNode* nodes, const dtMeshHeader& h) {
    const i64 n = h.bvNodeCount;
    for (i64 i = 0; i < n; ++i) {
        const int v = nodes[i].i;
        if (v >= 0 && v >= h.polyCount)
            return make_error(ErrorCode::Corrupt, "navmesh: BV node %lld polygon out of range",
                              static_cast<long long>(i));
        // An escape index skips -v nodes; it must land inside the tree or right at its end.
        if (v < 0 && (static_cast<i64>(v) < -(n - i))) {
            return make_error(ErrorCode::Corrupt, "navmesh: BV node %lld escape out of range",
                              static_cast<long long>(i));
        }
    }
    return {};
}

}  // namespace

Status nav_check_tile(Span<const u8> tile, u32 expected_polys) {
    dtMeshHeader h;
    if (tile.size() < sizeof(h) || (reinterpret_cast<uintptr_t>(tile.data()) & 3u) != 0) {
        // The lump starts 16-byte aligned and its header is 64 bytes, so a real tile is aligned.
        return make_error(ErrorCode::Corrupt, "navmesh: tile too small or misaligned (%zu bytes)", tile.size());
    }
    std::memcpy(&h, tile.data(), sizeof(h));
    GRIM_TRY(check_header(h, tile.size(), expected_polys));
    const TileLayout l = layout_of(h);
    const u8* d = tile.data();
    GRIM_TRY(check_points(reinterpret_cast<const float*>(d + l.verts), static_cast<u32>(h.vertCount), h, "vertex"));
    GRIM_TRY(check_points(reinterpret_cast<const float*>(d + l.detail_verts), static_cast<u32>(h.detailVertCount), h,
                          "detail vertex"));
    GRIM_TRY(check_polys(reinterpret_cast<const dtPoly*>(d + l.polys),
                         reinterpret_cast<const dtPolyDetail*>(d + l.detail_meshes), d + l.detail_tris, h));
    return check_bv_tree(reinterpret_cast<const dtBVNode*>(d + l.bv_tree), h);
}

}  // namespace grim

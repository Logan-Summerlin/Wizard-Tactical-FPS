// Navmesh bake (see navmesh_bake.h): brush polygons -> Recast -> one Detour
// tile, with the polygons no spawn point reaches flagged off.
#include "tools/grimc/navmesh_bake.h"

#include <DetourAlloc.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <Recast.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include "engine/bsp/entity_list.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/nav/nav_mesh.h"

namespace grimc {

namespace gb = grim::gbsp;

namespace {

// Recast's Y-up axes: (x, y, z) world Z-up -> (x, z, -y), a rotation (nav_mesh.cpp does the same).
void push_rc(std::vector<float>& v, DVec3 p) {
    v.push_back(static_cast<float>(p.x));
    v.push_back(static_cast<float>(p.z));
    v.push_back(static_cast<float>(-p.y));
}

// ---- Brush polygons ----------------------------------------------------------

using Winding = std::vector<DVec3>;

// A large square on the plane, then clipped by the brush's other planes.
Winding base_winding(DVec3 n, double d) {
    const DVec3 up = std::fabs(n.z) < 0.9 ? DVec3(0, 0, 1) : DVec3(1, 0, 0);
    const DVec3 u = normalize(cross(up, n));
    const DVec3 v = cross(n, u);
    const DVec3 c = n * d;
    constexpr double kR = 131072.0;
    return {c - u * kR - v * kR, c + u * kR - v * kR, c + u * kR + v * kR, c - u * kR + v * kR};
}

// Keeps the part of `w` behind the plane (dot(n, p) <= d).
Winding clip_back(const Winding& w, DVec3 n, double d) {
    constexpr double kEps = 0.01;
    Winding out;
    for (size_t i = 0; i < w.size(); ++i) {
        const DVec3 a = w[i];
        const DVec3 b = w[(i + 1) % w.size()];
        const double da = dot(n, a) - d;
        const double db = dot(n, b) - d;
        if (da <= kEps) out.push_back(a);
        if ((da < -kEps && db > kEps) || (da > kEps && db < -kEps)) out.push_back(a + (b - a) * (da / (da - db)));
    }
    return out;
}

// A player-solid brush as a volume: its planes (n . p <= d inside) and its bounds.
struct BrushVolume {
    std::vector<DVec3> normals;
    std::vector<double> dists;
    DVec3 mins{1e30, 1e30, 1e30};
    DVec3 maxs{-1e30, -1e30, -1e30};
};

// Whether `p` lies strictly inside the brush (on a face is outside).
bool inside(const BrushVolume& v, DVec3 p) {
    constexpr double kEps = 0.01;
    for (size_t i = 0; i < v.normals.size(); ++i) {
        if (dot(v.normals[i], p) > v.dists[i] - kEps) return false;
    }
    return true;
}

// Triangles of every authored side of `brush` (bevels add no area), wound so
// that (b - a) x (c - a) points out of the brush, as Recast's slope test expects;
// and the brush as a volume (every plane, bevels too: each bounds it).
void brush_triangles(const grim::BspMap& map, const gb::Brush& brush, std::vector<float>* verts, size_t* tris,
                     BrushVolume* volume) {
    const auto sides = map.brush_sides().subspan(brush.first_side, brush.num_sides);
    const auto planes = map.planes();
    for (const gb::BrushSide& side : sides) {
        const gb::Plane& pl = planes[side.plane];
        volume->normals.emplace_back(pl.normal[0], pl.normal[1], pl.normal[2]);
        volume->dists.push_back(pl.dist);
    }
    for (const gb::BrushSide& side : sides) {
        if ((side.flags & gb::kSideBevel) != 0) continue;
        const gb::Plane& pl = planes[side.plane];
        const DVec3 n(pl.normal[0], pl.normal[1], pl.normal[2]);
        Winding w = base_winding(n, pl.dist);
        for (const gb::BrushSide& other : sides) {
            if (&other == &side || w.size() < 3) continue;
            const gb::Plane& op = planes[other.plane];
            w = clip_back(w, DVec3(op.normal[0], op.normal[1], op.normal[2]), op.dist);
        }
        if (w.size() < 3) continue;
        for (const DVec3& q : w) {
            volume->mins =
                DVec3(std::min(volume->mins.x, q.x), std::min(volume->mins.y, q.y), std::min(volume->mins.z, q.z));
            volume->maxs =
                DVec3(std::max(volume->maxs.x, q.x), std::max(volume->maxs.y, q.y), std::max(volume->maxs.z, q.z));
        }
        DVec3 newell;
        for (size_t i = 0; i < w.size(); ++i) newell = newell + cross(w[i], w[(i + 1) % w.size()]);
        if (dot(newell, n) < 0) std::reverse(w.begin(), w.end());
        for (size_t i = 1; i + 1 < w.size(); ++i) {
            push_rc(*verts, w[0]);
            push_rc(*verts, w[i]);
            push_rc(*verts, w[i + 1]);
            ++*tris;
        }
    }
}

bool listed(const std::vector<std::string>& names, std::string_view name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

// The world model and the brush entity models of the blocker classes.
std::vector<u32> solid_models(const grim::BspMap& map, const grim::EntityList& ents,
                              const std::vector<std::string>& blockers) {
    std::vector<u32> models{0};
    for (u32 e = 0; e < ents.count(); ++e) {
        const std::string_view model = ents.value(e, "model");
        if (model.size() < 2 || model[0] != '*' || !listed(blockers, ents.classname(e))) continue;
        int m = 0;
        if (parse_int(std::string(model.substr(1)), &m) && m > 0 && static_cast<u32>(m) < map.model_count()) {
            models.push_back(static_cast<u32>(m));
        }
    }
    return models;
}

// ---- Recast ------------------------------------------------------------------

struct RecastMeshes {
    rcContext ctx{false};
    rcHeightfield* hf = nullptr;
    rcCompactHeightfield* chf = nullptr;
    rcContourSet* cset = nullptr;
    rcPolyMesh* pmesh = nullptr;
    rcPolyMeshDetail* dmesh = nullptr;
    // Owns the Recast allocations: a copy would free them twice.
    RecastMeshes() = default;
    RecastMeshes(const RecastMeshes&) = delete;
    RecastMeshes& operator=(const RecastMeshes&) = delete;
    ~RecastMeshes() {
        rcFreeHeightField(hf);
        rcFreeCompactHeightfield(chf);
        rcFreeContourSet(cset);
        rcFreePolyMesh(pmesh);
        rcFreePolyMeshDetail(dmesh);
    }
};

rcConfig recast_config(const grim::ProjectNav& a, const std::vector<float>& verts) {
    rcConfig c{};
    c.cs = static_cast<float>(a.cell_size);
    c.ch = static_cast<float>(a.cell_height);
    c.walkableSlopeAngle = static_cast<float>(a.agent_max_slope);
    c.walkableHeight = static_cast<int>(std::ceil(static_cast<float>(a.agent_height) / c.ch));
    c.walkableClimb = static_cast<int>(std::floor(static_cast<float>(a.agent_climb) / c.ch));
    c.walkableRadius = static_cast<int>(std::ceil(static_cast<float>(a.agent_radius) / c.cs));
    c.maxEdgeLen = static_cast<int>(256.0f / c.cs);
    c.maxSimplificationError = 1.3f;
    c.minRegionArea = 16;  // cells^2: drops specks on ledges and props
    c.mergeRegionArea = 400;
    c.maxVertsPerPoly = DT_VERTS_PER_POLYGON;
    c.detailSampleDist = c.cs * 6.0f;
    c.detailSampleMaxError = c.ch;
    rcCalcBounds(verts.data(), static_cast<int>(verts.size() / 3), c.bmin, c.bmax);
    rcCalcGridSize(c.bmin, c.bmax, c.cs, &c.width, &c.height);
    return c;
}

// Recast rasterises surfaces, not volumes: under a brush standing on the floor (a pillar, a crate,
// a wall overlapping it) the floor stays a walkable span, roofed only by the brush's top, and its
// bottom face (unwalkable) merges into the floor span keeping the floor's walkable area. A span
// whose top surface lies inside a player-solid brush is no place to stand: it loses its area.
// The test point is the cell's centre just above the span's top (the top is never below the
// surface of the brush the span comes from, so a brush never clears its own walkable top).
void clear_spans_inside_brushes(const rcConfig& c, const std::vector<BrushVolume>& volumes, rcHeightfield* hf) {
    constexpr double kAbove = 1.0;  // world units above the span's top
    const auto cell = [&](double v, float origin) { return static_cast<int>(std::floor((v - origin) / c.cs)); };
    for (const BrushVolume& v : volumes) {
        // World x -> Recast x; world y -> Recast z = -y.
        const int x0 = std::max(0, cell(v.mins.x, c.bmin[0]));
        const int x1 = std::min(c.width - 1, cell(v.maxs.x, c.bmin[0]));
        const int z0 = std::max(0, cell(-v.maxs.y, c.bmin[2]));
        const int z1 = std::min(c.height - 1, cell(-v.mins.y, c.bmin[2]));
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                const double wx = c.bmin[0] + (x + 0.5) * c.cs;
                const double wy = -(c.bmin[2] + (z + 0.5) * c.cs);
                for (rcSpan* sp = hf->spans[x + z * c.width]; sp; sp = sp->next) {
                    if (sp->area == RC_NULL_AREA) continue;
                    const double top = c.bmin[1] + sp->smax * c.ch + kAbove;
                    if (top > v.mins.z && top < v.maxs.z && inside(v, DVec3(wx, wy, top))) sp->area = RC_NULL_AREA;
                }
            }
        }
    }
}

// The standard Recast pipeline (watershed regions), with the spans inside brushes cleared after
// rasterising. Throws on failure.
void run_recast(const rcConfig& c, const std::vector<float>& verts, size_t ntris,
                const std::vector<BrushVolume>& volumes, RecastMeshes* m) {
    std::vector<int> indices(ntris * 3);
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<int>(i);
    std::vector<unsigned char> areas(ntris, 0);
    const int nverts = static_cast<int>(verts.size() / 3);
    const int nt = static_cast<int>(ntris);
    rcMarkWalkableTriangles(&m->ctx, c.walkableSlopeAngle, verts.data(), nverts, indices.data(), nt, areas.data());
    m->hf = rcAllocHeightfield();
    m->chf = rcAllocCompactHeightfield();
    m->cset = rcAllocContourSet();
    m->pmesh = rcAllocPolyMesh();
    m->dmesh = rcAllocPolyMeshDetail();
    if (!m->hf || !m->chf || !m->cset || !m->pmesh || !m->dmesh) fail("navmesh: out of memory");
    if (!rcCreateHeightfield(&m->ctx, *m->hf, c.width, c.height, c.bmin, c.bmax, c.cs, c.ch) ||
        !rcRasterizeTriangles(&m->ctx, verts.data(), nverts, indices.data(), areas.data(), nt, *m->hf,
                              c.walkableClimb)) {
        fail("navmesh: rasterisation failed");
    }
    clear_spans_inside_brushes(c, volumes, m->hf);
    rcFilterLowHangingWalkableObstacles(&m->ctx, c.walkableClimb, *m->hf);
    rcFilterLedgeSpans(&m->ctx, c.walkableHeight, c.walkableClimb, *m->hf);
    rcFilterWalkableLowHeightSpans(&m->ctx, c.walkableHeight, *m->hf);
    if (!rcBuildCompactHeightfield(&m->ctx, c.walkableHeight, c.walkableClimb, *m->hf, *m->chf) ||
        !rcErodeWalkableArea(&m->ctx, c.walkableRadius, *m->chf) || !rcBuildDistanceField(&m->ctx, *m->chf) ||
        !rcBuildRegions(&m->ctx, *m->chf, 0, c.minRegionArea, c.mergeRegionArea) ||
        !rcBuildContours(&m->ctx, *m->chf, c.maxSimplificationError, c.maxEdgeLen, *m->cset) ||
        !rcBuildPolyMesh(&m->ctx, *m->cset, c.maxVertsPerPoly, *m->pmesh) ||
        !rcBuildPolyMeshDetail(&m->ctx, *m->pmesh, *m->chf, c.detailSampleDist, c.detailSampleMaxError, *m->dmesh)) {
        fail("navmesh: Recast could not build the mesh");
    }
}

// ---- Reachability from the spawn points ----------------------------------------

// Index of the polygon under `p` (world, feet height unknown): the polygon whose
// x/z footprint contains p and whose height is closest below p's top.
int poly_under(const rcPolyMesh& pm, const rcPolyMeshDetail& dm, DVec3 world) {
    const double px = world.x;
    const double pz = -world.y;
    int best = -1;
    double best_dy = 1e30;
    for (int i = 0; i < pm.npolys; ++i) {
        const unsigned short* poly = &pm.polys[i * 2 * pm.nvp];
        const unsigned int* dmesh = &dm.meshes[i * 4];
        // The detail triangles give the surface height at the point.
        for (unsigned int t = 0; t < dmesh[3]; ++t) {
            const unsigned char* tri = &dm.tris[(dmesh[2] + t) * 4];
            const float* v[3];
            for (int k = 0; k < 3; ++k) v[k] = &dm.verts[(dmesh[0] + tri[k]) * 3];
            const double d0 = (v[1][0] - v[0][0]) * (pz - v[0][2]) - (v[1][2] - v[0][2]) * (px - v[0][0]);
            const double d1 = (v[2][0] - v[1][0]) * (pz - v[1][2]) - (v[2][2] - v[1][2]) * (px - v[1][0]);
            const double d2 = (v[0][0] - v[2][0]) * (pz - v[2][2]) - (v[0][2] - v[2][2]) * (px - v[2][0]);
            const bool inside = (d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0);
            if (!inside) continue;
            const double h = (v[0][1] + v[1][1] + v[2][1]) / 3.0;
            const double dy = world.z - h;  // the spawn origin is above the floor
            if (dy > -24.0 && dy < best_dy) {
                best_dy = dy;
                best = i;
            }
        }
        (void)poly;
    }
    return best;
}

// Sets flag 1 on every polygon reachable from a spawn polygon, 0 elsewhere;
// returns the number reachable. Without spawns every polygon is reachable.
size_t flag_reachable(const rcPolyMesh& pm, const std::vector<int>& seeds, std::vector<unsigned short>* flags) {
    flags->assign(static_cast<size_t>(pm.npolys), seeds.empty() ? 1 : 0);
    if (seeds.empty()) return static_cast<size_t>(pm.npolys);
    std::vector<int> stack(seeds.begin(), seeds.end());
    for (int s : seeds) (*flags)[static_cast<size_t>(s)] = 1;
    size_t n = seeds.size();
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const unsigned short* nei = &pm.polys[i * 2 * pm.nvp + pm.nvp];
        for (int k = 0; k < pm.nvp; ++k) {
            if (nei[k] == RC_MESH_NULL_IDX || (nei[k] & 0x8000) != 0) continue;
            if ((*flags)[nei[k]] != 0) continue;
            (*flags)[nei[k]] = 1;
            ++n;
            stack.push_back(nei[k]);
        }
    }
    return n;
}

std::vector<int> spawn_polys(const grim::EntityList& ents, const NavBakeOptions& o, const RecastMeshes& m,
                             NavBakeResult* r) {
    std::vector<int> seeds;
    for (u32 e = 0; e < ents.count(); ++e) {
        if (!listed(o.spawn_classes, ents.classname(e))) continue;
        ++r->spawns;
        const grim::Vec3 p = ents.origin(e);
        const int poly = poly_under(*m.pmesh, *m.dmesh, DVec3(p.x, p.y, p.z));
        if (poly < 0) {
            ++r->spawns_off_mesh;
        } else if (std::find(seeds.begin(), seeds.end(), poly) == seeds.end()) {
            seeds.push_back(poly);
        }
    }
    return seeds;
}

// ---- Detour tile and lump ----------------------------------------------------------

std::vector<u8> make_lump(const rcConfig& c, const NavBakeOptions& o, const RecastMeshes& m,
                          const std::vector<unsigned short>& flags) {
    const rcPolyMesh& pm = *m.pmesh;
    const rcPolyMeshDetail& dm = *m.dmesh;
    std::vector<unsigned char> areas(pm.areas, pm.areas + pm.npolys);
    dtNavMeshCreateParams p{};
    p.verts = pm.verts;
    p.vertCount = pm.nverts;
    p.polys = pm.polys;
    p.polyAreas = areas.data();
    p.polyFlags = flags.data();
    p.polyCount = pm.npolys;
    p.nvp = pm.nvp;
    p.detailMeshes = dm.meshes;
    p.detailVerts = dm.verts;
    p.detailVertsCount = dm.nverts;
    p.detailTris = dm.tris;
    p.detailTriCount = dm.ntris;
    p.walkableHeight = static_cast<float>(o.agent.agent_height);
    p.walkableRadius = static_cast<float>(o.agent.agent_radius);
    p.walkableClimb = static_cast<float>(o.agent.agent_climb);
    std::memcpy(p.bmin, pm.bmin, sizeof(p.bmin));
    std::memcpy(p.bmax, pm.bmax, sizeof(p.bmax));
    p.cs = c.cs;
    p.ch = c.ch;
    p.buildBvTree = true;
    unsigned char* data = nullptr;
    int size = 0;
    if (!dtCreateNavMeshData(&p, &data, &size)) fail("navmesh: Detour could not build the tile");
    gb::NavMeshHeader h{};
    h.magic = gb::kNavMagic;
    h.version = gb::kNavVersion;
    h.data_size = static_cast<u32>(size);
    h.poly_count = static_cast<u32>(pm.npolys);
    h.agent_radius = p.walkableRadius;
    h.agent_height = p.walkableHeight;
    h.agent_climb = p.walkableClimb;
    h.agent_max_slope = c.walkableSlopeAngle;
    h.cell_size = c.cs;
    h.cell_height = c.ch;
    // Recast (x, y up, z = -world y) back to world axes.
    const float wmin[3] = {pm.bmin[0], -pm.bmax[2], pm.bmin[1]};
    const float wmax[3] = {pm.bmax[0], -pm.bmin[2], pm.bmax[1]};
    std::memcpy(h.bounds_min, wmin, sizeof(wmin));
    std::memcpy(h.bounds_max, wmax, sizeof(wmax));
    std::vector<u8> lump(sizeof(h) + static_cast<size_t>(size));
    std::memcpy(lump.data(), &h, sizeof(h));
    std::memcpy(lump.data() + sizeof(h), data, static_cast<size_t>(size));
    dtFree(data);
    return lump;
}

}  // namespace

NavBakeResult bake_navmesh(const grim::BspMap& map, const NavBakeOptions& options) {
    NavBakeResult r;
    grim::EntityList ents;
    if (const grim::Status s = ents.parse(map.entities_text(), grim::MemTag::Tools); !s) {
        fail("navmesh: %s", s.error().message);
    }
    std::vector<float> verts;
    std::vector<BrushVolume> volumes;
    for (u32 model : solid_models(map, ents, options.blocker_classes)) {
        for (const gb::Brush& b : map.model_brushes(model)) {
            if ((b.contents & gb::kMaskPlayerSolid) == 0) continue;
            volumes.emplace_back();
            brush_triangles(map, b, &verts, &r.triangles, &volumes.back());
        }
    }
    if (r.triangles == 0) return r;
    const rcConfig c = recast_config(options.agent, verts);
    RecastMeshes m;
    run_recast(c, verts, r.triangles, volumes, &m);
    if (m.pmesh->npolys == 0) return r;
    r.polys = static_cast<size_t>(m.pmesh->npolys);
    std::vector<unsigned short> flags;
    r.reachable_polys = flag_reachable(*m.pmesh, spawn_polys(ents, options, m, &r), &flags);
    r.lump = make_lump(c, options, m, flags);
    // Never write a navmesh the engine refuses.
    grim::NavMesh check;
    if (const grim::Status s = check.load(grim::Span<const u8>(r.lump.data(), r.lump.size())); !s) {
        fail("navmesh: the baked mesh fails the engine's validation: %s", s.error().message);
    }
    return r;
}

std::vector<u8> gbsp_with_lump(const std::vector<u8>& file, u32 lump, const std::vector<u8>& bytes) {
    grim::BspMap map;
    if (const grim::Status s = map.load(grim::Span<const u8>(file.data(), file.size()), grim::MemTag::Tools); !s) {
        fail("%s", s.error().message);
    }
    const gb::Header& h = map.header();
    grim::GbspWriter w;
    w.set_flags(h.flags);
    w.set_source(std::string_view(h.source_name, strnlen(h.source_name, sizeof(h.source_name))), h.source_checksum);
    for (u32 id = 0; id < gb::kLumpCount; ++id) {
        if (id == gb::kLumpEntities) continue;
        const grim::Span<const u8> src =
            id == lump ? grim::Span<const u8>(bytes.data(), bytes.size()) : map.lump_bytes(id);
        w.set_raw(static_cast<gb::LumpId>(id), src.data(), src.size());
    }
    w.set_entities(map.entities_text());
    grim::Array<u8> out(grim::MemTag::Tools);
    if (const grim::Status s = w.write(out); !s) fail("%s", s.error().message);
    return std::vector<u8>(out.begin(), out.end());
}

}  // namespace grimc

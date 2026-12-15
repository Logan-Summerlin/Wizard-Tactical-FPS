#include "tools/grimc/convert.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/bsp_vis.h"
#include "engine/bsp/entity_list.h"
#include "engine/bsp/gbsp_writer.h"
#include "tools/grimc/brush_trace.h"
#include "tools/grimc/light_grid.h"
#include "tools/grimc/lightmap_atlas.h"
#include "tools/grimc/map_brushes.h"

namespace grimc {

namespace gb = grim::gbsp;

namespace {

constexpr double kLuxelSize = 16.0;

// ---------------------------------------------------------------------------
// Shared plane table with deduplication
// ---------------------------------------------------------------------------
class PlaneTable {
public:
    u32 add(DPlane p) {
        p = snap_plane(p);
        const Key key{std::llround(p.normal.x * 1e5), std::llround(p.normal.y * 1e5), std::llround(p.normal.z * 1e5),
                      std::llround(p.dist * 100.0)};
        const auto it = map_.find(key);
        if (it != map_.end()) return it->second;
        gb::Plane out{};
        out.normal[0] = static_cast<float>(p.normal.x);
        out.normal[1] = static_cast<float>(p.normal.y);
        out.normal[2] = static_cast<float>(p.normal.z);
        out.dist = static_cast<float>(p.dist);
        out.type = 3;
        for (u32 k = 0; k < 3; ++k) {
            if (out.normal[k] == 1.0f) out.type = k;
        }
        const u32 index = static_cast<u32>(planes_.size());
        planes_.push_back(out);
        map_.emplace(key, index);
        return index;
    }
    const std::vector<gb::Plane>& planes() const { return planes_; }

private:
    struct Key {
        long long a, b, c, d;
        bool operator==(const Key& o) const { return a == o.a && b == o.b && c == o.c && d == o.d; }
    };
    struct KeyHash {
        size_t operator()(const Key& k) const {
            u64 h = 1469598103934665603ull;
            for (long long v : {k.a, k.b, k.c, k.d}) h = (h ^ static_cast<u64>(v)) * 1099511628211ull;
            return static_cast<size_t>(h);
        }
    };
    std::vector<gb::Plane> planes_;
    std::unordered_map<Key, u32, KeyHash> map_;
};

u32 map_leaf_contents(i32 q1) {
    switch (q1) {
        case q1::kContentsEmpty: return gb::kContentsEmpty;
        case q1::kContentsSolid: return gb::kContentsSolid;
        case q1::kContentsWater: return gb::kContentsWater;
        case q1::kContentsSlime: return gb::kContentsSlime;
        case q1::kContentsLava: return gb::kContentsLava;
        case q1::kContentsSky: return gb::kContentsSky | gb::kContentsSolid;
        default: return gb::kContentsSolid;
    }
}

DVec3 to_dvec(const float v[3]) { return DVec3(v[0], v[1], v[2]); }

double tex_coord(DVec3 p, const f32 vec[4]) { return p.x * vec[0] + p.y * vec[1] + p.z * vec[2] + vec[3]; }

// Per-face lightmap info used for conversion and bounce sampling.
struct FaceLight {
    bool lit = false;
    LightmapExtents ext;
    u32 layers = 0;
    i32 lightofs = -1;
    i32 static_layer = -1;  // layer holding style 0, -1 if none
};

void put_rgb(const Bsp2File& bsp, size_t sample, u8* out) {
    if (bsp.has_rgb) {
        std::memcpy(out, bsp.rgb_lighting.data() + sample * 3, 3);
    } else {
        out[0] = out[1] = out[2] = bsp.lighting[sample];
    }
}

}  // namespace

LightmapExtents compute_lightmap_extents(const std::vector<DVec3>& points, const f32 vecs[2][4]) {
    LightmapExtents e;
    for (int axis = 0; axis < 2; ++axis) {
        double lo = 1e300, hi = -1e300;
        for (const DVec3& p : points) {
            const double v = tex_coord(p, vecs[axis]);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        const double bmin = std::floor(lo / kLuxelSize);
        const double bmax = std::ceil(hi / kLuxelSize);
        e.tex_min[axis] = bmin * kLuxelSize;
        const double size = bmax - bmin + 1.0;
        const u32 luxels = size < 1.0 ? 1u : (size > 65535.0 ? 65535u : static_cast<u32>(size));
        (axis == 0 ? e.width : e.height) = luxels;
    }
    return e;
}

ConvertResult convert_bsp(const Bsp2File& bsp, const MapFile& source, const MaterialDb& material_db,
                          const ConvertOptions& options) {
    ConvertResult result;
    ConvertStats& st = result.stats;

    for (const std::string& lump : bsp.bspx_lumps) {
        if (lump == "LMSHIFT" || lump == "DECOUPLED_LM" || lump == "LMOFFSET" || lump == "LMSTYLE") {
            fail(
                "BSPX lump %s (custom lightmap scale/layout) is not supported by the bridge; remove _lightmap_scale / "
                "-lmscale options",
                lump.c_str());
        }
    }

    // ---- Collision brushes and the sub-model pairing --------------------------
    CollisionBuild col = build_collision(source, material_db);
    st.degenerate_brushes = static_cast<size_t>(col.degenerate);
    st.excluded_brushes = static_cast<size_t>(col.excluded);

    grim::EntityList bsp_ents;
    if (const grim::Status s = bsp_ents.parse(bsp.entities, grim::MemTag::Tools); !s) {
        fail("BSP entity lump: %s", s.error().message);
    }
    struct BspModelEntity {
        std::string classname;
        i32 model;
        u32 entity;
    };
    std::vector<BspModelEntity> bsp_models;
    for (u32 i = 0; i < bsp_ents.count(); ++i) {
        const i32 m = bsp_ents.model_index(i);
        if (m > 0) bsp_models.push_back({std::string(bsp_ents.classname(i)), m, i});
    }
    const size_t expected = col.models.size() - 1;
    if (bsp.models.size() != col.models.size() || bsp_models.size() != expected) {
        std::string list;
        for (size_t k = 1; k < col.models.size(); ++k) list += " " + col.models[k].classname;
        fail(
            "sub-model pairing: the BSP has %zu models (%zu entities with \"model\" \"*N\"), the map has %zu brush "
            "entities:%s",
            bsp.models.size() - 1, bsp_models.size(), expected, list.c_str());
    }
    for (size_t k = 1; k < col.models.size(); ++k) {
        const BspModelEntity& b = bsp_models[k - 1];
        if (b.model != static_cast<i32>(k) || b.classname != col.models[k].classname) {
            fail(
                "sub-model pairing mismatch at *%zu: the map's brush entity %zu is '%s' (line %d), the BSP has '%s' "
                "with model *%d",
                k, k, col.models[k].classname.c_str(), source.entities[static_cast<size_t>(col.models[k].entity)].line,
                b.classname.c_str(), b.model);
        }
    }

    // Origin offsets: qbsp moves origin-brush entities so their origin is at 0
    // and writes "origin" into the BSP entity; move them back to map space.
    std::vector<DVec3> offset(bsp.models.size());
    std::vector<bool> origin_added(bsp.models.size(), false);
    for (size_t k = 1; k < col.models.size(); ++k) {
        const MapEntity& src = source.entities[static_cast<size_t>(col.models[k].entity)];
        grim::Vec3 o;
        if (col.models[k].has_origin && bsp_ents.try_value_vec3(bsp_models[k - 1].entity, "origin", &o) &&
            !src.has("origin")) {
            offset[k] = DVec3(o.x, o.y, o.z);
            origin_added[k] = true;
        }
    }
    // Bounds sanity check of the pairing.
    for (size_t k = 1; k < col.models.size(); ++k) {
        const Bsp2Model& m = bsp.models[k];
        DBounds bb;
        bb.add(to_dvec(m.mins) + offset[k]);
        bb.add(to_dvec(m.maxs) + offset[k]);
        const DBounds& sb = col.models[k].source_bounds;
        if (sb.empty() || m.num_faces == 0) continue;
        if (!bb.intersects(sb, 4.0)) {
            fail("sub-model pairing: *%zu (%s) bounds in the BSP do not overlap the map brushes", k,
                 col.models[k].classname.c_str());
        }
        const double diff = std::max({std::fabs(bb.mins.x - sb.mins.x), std::fabs(bb.mins.y - sb.mins.y),
                                      std::fabs(bb.mins.z - sb.mins.z), std::fabs(bb.maxs.x - sb.maxs.x),
                                      std::fabs(bb.maxs.y - sb.maxs.y), std::fabs(bb.maxs.z - sb.maxs.z)});
        if (diff > 8.0) {
            warn("sub-model *%zu (%s): BSP bounds differ from the map brushes by %.1f units", k,
                 col.models[k].classname.c_str(), diff);
        }
    }

    // ---- Materials -------------------------------------------------------------
    std::vector<gb::Material> materials;
    std::vector<u32> material_flags;
    auto add_material = [&](const std::string& name, u32 w, u32 h) {
        gb::Material m{};
        const std::string n = name.substr(0, sizeof(m.name) - 1);
        std::memcpy(m.name, n.data(), n.size());
        if (w == 0 || h == 0) texture_size_or_default(options.textures_dir, name, &w, &h);
        m.width = static_cast<u16>(std::clamp<u32>(w, 1, 65535));
        m.height = static_cast<u16>(std::clamp<u32>(h, 1, 65535));
        m.flags = material_db.material_flags(name);
        materials.push_back(m);
        material_flags.push_back(m.flags);
        return static_cast<u32>(materials.size() - 1);
    };
    for (const Bsp2Miptex& mt : bsp.miptex) add_material(mt.name.empty() ? "unknown" : mt.name, mt.width, mt.height);
    u32 fallback_material = UINT32_MAX;
    auto material_of = [&](const Bsp2TexInfo& ti) -> u32 {
        if (ti.miptex >= 0 && static_cast<size_t>(ti.miptex) < bsp.miptex.size()) return static_cast<u32>(ti.miptex);
        if (fallback_material == UINT32_MAX) fallback_material = add_material("unknown", 64, 64);
        return fallback_material;
    };

    PlaneTable planes;

    // ---- Faces: geometry and lightmap extents --------------------------------------
    const size_t nfaces = bsp.faces.size();
    std::vector<u32> face_model(nfaces, 0);
    for (size_t m = 0; m < bsp.models.size(); ++m) {
        const size_t first = static_cast<size_t>(bsp.models[m].first_face);
        for (i32 f = 0; f < bsp.models[m].num_faces; ++f)
            face_model[first + static_cast<size_t>(f)] = static_cast<u32>(m);
    }
    std::vector<FaceLight> face_light(nfaces);
    std::vector<std::vector<DVec3>> polys(nfaces);  // BSP space
    std::vector<AtlasRequest> requests;
    std::vector<i32> request_face;
    const size_t light_samples = bsp.has_rgb ? bsp.rgb_lighting.size() / 3 : bsp.lighting.size();
    if (bsp.has_rgb && !bsp.lighting.empty() && bsp.rgb_lighting.size() != bsp.lighting.size() * 3) {
        warn("RGB lighting has %zu bytes, expected 3 x %zu", bsp.rgb_lighting.size(), bsp.lighting.size());
    }
    for (size_t fi = 0; fi < nfaces; ++fi) {
        const Bsp2Face& f = bsp.faces[fi];
        const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
        const u32 mat = material_of(ti);
        std::vector<DVec3>& poly = polys[fi];
        for (u32 v : bsp.face_vertices(f)) {
            const DVec3 p = bsp.vertices[v];
            if (poly.empty() || length(p - poly.back()) > 1e-4) poly.push_back(p);
        }
        while (poly.size() > 1 && length(poly.front() - poly.back()) <= 1e-4) poly.pop_back();
        FaceLight& fl = face_light[fi];
        const u32 mflags = material_flags[mat];
        const bool special = (static_cast<u32>(ti.flags) & q1::kTexSpecial) != 0;
        const bool no_light = (mflags & (gb::kMatSky | gb::kMatLiquid | gb::kMatNoDraw | gb::kMatFullbright)) != 0;
        u32 layers = 0;
        while (layers < 4 && f.styles[layers] != 255) ++layers;
        if (f.lightofs >= 0 && layers > 0 && !special && !no_light && poly.size() >= 3) {
            fl.ext = compute_lightmap_extents(poly, ti.vecs);
            const u64 need = static_cast<u64>(f.lightofs) + static_cast<u64>(layers) * fl.ext.width * fl.ext.height;
            if (need > light_samples) {
                warn("face %zu: lightmap data out of range (lightofs %d, %u layers of %ux%u); left unlit", fi,
                     f.lightofs, layers, fl.ext.width, fl.ext.height);
            } else {
                fl.lit = true;
                fl.layers = layers;
                fl.lightofs = f.lightofs;
                for (u32 l = 0; l < layers; ++l) {
                    if (f.styles[l] == 0) fl.static_layer = static_cast<i32>(l);
                }
                bool dynamic = false;
                for (u32 l = 0; l < layers; ++l) dynamic = dynamic || f.styles[l] != 0;
                requests.push_back(AtlasRequest{fl.ext.width, fl.ext.height, dynamic});
                request_face.push_back(static_cast<i32>(fi));
            }
        }
    }
    // Guard: lightmap ranges of different faces must not overlap; an overlap
    // means our extents disagree with the light tool's (e.g. a changed luxel
    // size), which would scramble every lightmap after it.
    {
        std::vector<std::pair<u64, u64>> ranges;
        for (size_t fi = 0; fi < nfaces; ++fi) {
            const FaceLight& fl = face_light[fi];
            if (!fl.lit) continue;
            const u64 start = static_cast<u64>(fl.lightofs);
            ranges.emplace_back(start, start + static_cast<u64>(fl.layers) * fl.ext.width * fl.ext.height);
        }
        std::sort(ranges.begin(), ranges.end());
        size_t overlaps = 0;
        for (size_t i = 1; i < ranges.size(); ++i) {
            // Faces may share identical data (same offset and size); partial overlaps may not.
            if (ranges[i].first < ranges[i - 1].second && ranges[i] != ranges[i - 1]) ++overlaps;
        }
        if (overlaps)
            fail("%zu face lightmaps overlap in the lighting lump: lightmap extents do not match the light tool",
                 overlaps);
    }
    std::vector<AtlasPage> pages;
    const std::vector<AtlasPlacement> placements = pack_lightmaps(requests, options.page_size, &pages);
    std::vector<i32> face_request(nfaces, -1);
    for (size_t r = 0; r < request_face.size(); ++r)
        face_request[static_cast<size_t>(request_face[r])] = static_cast<i32>(r);

    // ---- Emit faces, vertices, indices, lightmaps ---------------------------------------
    std::vector<gb::Face> faces(nfaces);
    std::vector<gb::Vertex> vertices;
    std::vector<u32> indices;
    std::vector<u8> lightmaps;
    vertices.reserve(nfaces * 6);
    indices.reserve(nfaces * 12);
    for (size_t fi = 0; fi < nfaces; ++fi) {
        const Bsp2Face& f = bsp.faces[fi];
        const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
        const u32 mat = material_of(ti);
        const u32 mflags = material_flags[mat];
        const gb::Material& material = materials[mat];
        const DVec3 off = offset[face_model[fi]];
        const Bsp2Plane& bp = bsp.planes[static_cast<size_t>(f.plane)];
        DPlane plane{to_dvec(bp.normal), bp.dist};
        if (f.side) plane = DPlane{-plane.normal, -plane.dist};
        plane.dist += dot(plane.normal, off);

        gb::Face& out = faces[fi];
        out.plane = planes.add(plane);
        out.material = mat;
        out.flags = 0;
        if (mflags & gb::kMatSky) out.flags |= gb::kFaceSky;
        if (mflags & gb::kMatLiquid) out.flags |= gb::kFaceLiquid;
        if (mflags & gb::kMatNoDraw) out.flags |= gb::kFaceNoDraw;
        if (mflags & gb::kMatAlphaTest) out.flags |= gb::kFaceAlphaTest;
        out.lm_page = -1;
        out.lm_offset = gb::kNone;
        std::memset(out.styles, gb::kStyleUnused, sizeof(out.styles));

        // World-space (map space) texture vectors.
        const double inv_w = 1.0 / material.width, inv_h = 1.0 / material.height;
        for (int r = 0; r < 2; ++r) {
            const double inv = r == 0 ? inv_w : inv_h;
            const DVec3 axis(ti.vecs[r][0], ti.vecs[r][1], ti.vecs[r][2]);
            for (int c = 0; c < 3; ++c) out.tex_vecs[r][c] = static_cast<float>(ti.vecs[r][c] * inv);
            out.tex_vecs[r][3] = static_cast<float>((ti.vecs[r][3] - dot(off, axis)) * inv);
        }

        DBounds fb;
        std::vector<DVec3>& poly = polys[fi];
        for (DVec3& p : poly) fb.add(p + off);
        for (int k = 0; k < 3; ++k) {
            out.mins[k] = static_cast<float>(fb.empty() ? 0.0 : fb.mins[k]);
            out.maxs[k] = static_cast<float>(fb.empty() ? 0.0 : fb.maxs[k]);
        }
        ++st.faces;
        out.first_index = static_cast<u32>(indices.size());
        out.first_vertex = static_cast<u32>(vertices.size());

        // Lightmap block.
        const FaceLight& fl = face_light[fi];
        const i32 req = face_request[fi];
        double lm_scale_u = 0, lm_scale_v = 0, lm_add_u = 0, lm_add_v = 0;
        if (fl.lit && req >= 0) {
            const AtlasPlacement& pl = placements[static_cast<size_t>(req)];
            const AtlasPage& page = pages[static_cast<size_t>(pl.page)];
            out.lm_page = pl.page;
            out.lm_x = static_cast<u16>(pl.x);
            out.lm_y = static_cast<u16>(pl.y);
            out.lm_w = static_cast<u16>(fl.ext.width);
            out.lm_h = static_cast<u16>(fl.ext.height);
            out.lm_offset = static_cast<u32>(lightmaps.size());
            for (u32 l = 0; l < fl.layers; ++l) out.styles[l] = f.styles[l];
            const size_t layer_samples = static_cast<size_t>(fl.ext.width) * fl.ext.height;
            const size_t base = lightmaps.size();
            lightmaps.resize(base + layer_samples * fl.layers * 3);
            for (size_t s = 0; s < layer_samples * fl.layers; ++s) {
                put_rgb(bsp, static_cast<size_t>(fl.lightofs) + s, lightmaps.data() + base + s * 3);
            }
            // u = ((s - texmin_s) / 16 + 0.5 + lm_x) / page_w: luxel centres on texel centres.
            lm_scale_u = 1.0 / (kLuxelSize * page.width);
            lm_scale_v = 1.0 / (kLuxelSize * page.height);
            lm_add_u = (-fl.ext.tex_min[0] + kLuxelSize * 0.5 + kLuxelSize * pl.x) * lm_scale_u;
            lm_add_v = (-fl.ext.tex_min[1] + kLuxelSize * 0.5 + kLuxelSize * pl.y) * lm_scale_v;
            for (int r = 0; r < 2; ++r) {
                const double sc = r == 0 ? lm_scale_u : lm_scale_v;
                const double ad = r == 0 ? lm_add_u : lm_add_v;
                const DVec3 axis(ti.vecs[r][0], ti.vecs[r][1], ti.vecs[r][2]);
                for (int c = 0; c < 3; ++c) out.lm_vecs[r][c] = static_cast<float>(ti.vecs[r][c] * sc);
                out.lm_vecs[r][3] = static_cast<float>((ti.vecs[r][3] - dot(off, axis)) * sc + ad);
            }
            ++st.lit_faces;
            if (page.dynamic) ++st.dynamic_faces;
        } else {
            out.flags |= gb::kFaceNoLight;
        }

        if ((mflags & gb::kMatNoDraw) || poly.size() < 3) {
            // Recorded for completeness (plane, material, bounds) but never drawn.
            ++st.nodraw_faces;
            out.num_indices = 0;
            out.num_vertices = 0;
            continue;
        }
        ++st.drawn_faces;

        // Winding: counter-clockwise seen from the front of the face.
        DVec3 newell;
        for (size_t i = 0; i < poly.size(); ++i) newell = newell + cross(poly[i], poly[(i + 1) % poly.size()]);
        if (dot(newell, plane.normal) < 0) std::reverse(poly.begin(), poly.end());
        bool collinear = false;
        for (size_t i = 0; i < poly.size() && !collinear; ++i) {
            const DVec3& a = poly[(i + poly.size() - 1) % poly.size()];
            const DVec3& v = poly[i];
            const DVec3& b = poly[(i + 1) % poly.size()];
            collinear = length(cross(v - a, b - v)) <= 1e-4 * length(v - a) * length(b - v);
        }

        auto emit_vertex = [&](DVec3 p_bsp) {
            gb::Vertex vx{};
            const DVec3 p = p_bsp + off;
            vx.pos[0] = static_cast<float>(p.x);
            vx.pos[1] = static_cast<float>(p.y);
            vx.pos[2] = static_cast<float>(p.z);
            const double s = tex_coord(p_bsp, ti.vecs[0]);
            const double t = tex_coord(p_bsp, ti.vecs[1]);
            vx.uv[0] = static_cast<float>(s * inv_w);
            vx.uv[1] = static_cast<float>(t * inv_h);
            if (out.lm_page >= 0) {
                vx.lm_uv[0] = static_cast<float>(s * lm_scale_u + lm_add_u);
                vx.lm_uv[1] = static_cast<float>(t * lm_scale_v + lm_add_v);
            }
            vx.normal[0] = static_cast<float>(plane.normal.x);
            vx.normal[1] = static_cast<float>(plane.normal.y);
            vx.normal[2] = static_cast<float>(plane.normal.z);
            vertices.push_back(vx);
        };
        const u32 base = static_cast<u32>(vertices.size());
        for (const DVec3& p : poly) emit_vertex(p);
        const u32 n = static_cast<u32>(poly.size());
        if (!collinear) {
            for (u32 i = 1; i + 1 < n; ++i) {
                indices.push_back(base);
                indices.push_back(base + i);
                indices.push_back(base + i + 1);
            }
        } else {
            DVec3 c;
            for (const DVec3& p : poly) c = c + p;
            emit_vertex(c * (1.0 / n));
            ++st.centroid_fans;
            const u32 centre = base + n;
            for (u32 i = 0; i < n; ++i) {
                const DVec3& a = poly[i];
                const DVec3& b = poly[(i + 1) % n];
                if (length(cross(a - c * (1.0 / n), b - c * (1.0 / n))) < 1e-6) continue;
                indices.push_back(centre);
                indices.push_back(base + i);
                indices.push_back(base + (i + 1) % n);
            }
        }
        out.num_vertices = static_cast<u32>(vertices.size()) - out.first_vertex;
        out.num_indices = static_cast<u32>(indices.size()) - out.first_index;
    }
    st.vertices = vertices.size();
    st.triangles = indices.size() / 3;
    st.lightmap_bytes = lightmaps.size();
    std::vector<gb::LightmapPage> out_pages;
    for (const AtlasPage& p : pages) {
        out_pages.push_back(gb::LightmapPage{static_cast<u16>(p.width), static_cast<u16>(p.height),
                                             p.dynamic ? static_cast<u32>(gb::kPageDynamic) : 0u});
        (p.dynamic ? st.dynamic_pages : st.static_pages)++;
    }

    // ---- World tree ------------------------------------------------------------------
    const i32 head = bsp.models[0].headnode[0];
    if (head < 0) fail("the world model has no BSP nodes");
    std::vector<i32> node_order;
    std::vector<i32> node_map(bsp.nodes.size(), -1);
    {
        std::vector<i32> stack{head};
        while (!stack.empty()) {
            const i32 n = stack.back();
            stack.pop_back();
            if (node_map[static_cast<size_t>(n)] >= 0) fail("BSP node %d is reached twice", n);
            node_map[static_cast<size_t>(n)] = static_cast<i32>(node_order.size());
            node_order.push_back(n);
            if (node_order.size() > bsp.nodes.size()) fail("BSP tree is cyclic");
            for (int c = 1; c >= 0; --c) {
                const i32 child = bsp.nodes[static_cast<size_t>(n)].children[c];
                if (child >= 0) stack.push_back(child);
            }
        }
    }
    const i32 visleafs = bsp.models[0].visleafs;
    i32 max_leaf = visleafs;
    for (i32 n : node_order) {
        for (const i32 child : bsp.nodes[static_cast<size_t>(n)].children) {
            if (child < 0) max_leaf = std::max(max_leaf, -(child + 1));
        }
    }
    const size_t world_leafs = std::min(static_cast<size_t>(max_leaf) + 1, bsp.leafs.size());
    std::vector<gb::Node> nodes;
    nodes.reserve(node_order.size());
    for (i32 n : node_order) {
        const Bsp2Node& bn = bsp.nodes[static_cast<size_t>(n)];
        gb::Node out{};
        const Bsp2Plane& bp = bsp.planes[static_cast<size_t>(bn.plane)];
        out.plane = planes.add(DPlane{to_dvec(bp.normal), bp.dist});
        for (int c = 0; c < 2; ++c) {
            const i32 child = bn.children[c];
            out.children[c] = child >= 0 ? node_map[static_cast<size_t>(child)] : child;
        }
        std::memcpy(out.mins, bn.mins, sizeof(out.mins));
        std::memcpy(out.maxs, bn.maxs, sizeof(out.maxs));
        nodes.push_back(out);
    }
    const bool has_vis = !bsp.visibility.empty();
    std::vector<gb::Leaf> leafs(world_leafs);
    for (size_t i = 0; i < world_leafs; ++i) {
        const Bsp2Leaf& bl = bsp.leafs[i];
        gb::Leaf& l = leafs[i];
        l.contents = i == 0 ? gb::kContentsSolid : map_leaf_contents(bl.contents);
        l.cluster = (i >= 1 && i <= static_cast<size_t>(visleafs) && bl.contents != q1::kContentsSolid)
                        ? static_cast<i32>(i - 1)
                        : -1;
        std::memcpy(l.mins, bl.mins, sizeof(l.mins));
        std::memcpy(l.maxs, bl.maxs, sizeof(l.maxs));
        l.first_leaf_face = bl.first_mark;
        l.num_leaf_faces = bl.num_marks;
    }
    st.nodes = nodes.size();
    st.leafs = leafs.size();

    // ---- PVS -------------------------------------------------------------------------
    const u32 num_clusters = static_cast<u32>(std::max(visleafs, 0));
    const u32 row_bytes = (num_clusters + 7) / 8;
    std::vector<u8> rows(static_cast<size_t>(num_clusters) * row_bytes, 0);
    if (has_vis) {
        u64 visible_total = 0;
        u32 counted = 0;
        for (u32 c = 0; c < num_clusters; ++c) {
            u8* row = rows.data() + static_cast<size_t>(c) * row_bytes;
            const size_t leaf = c + 1;
            bool ok = false;
            if (leaf < bsp.leafs.size() && bsp.leafs[leaf].visofs >= 0) {
                ok = q1_decompress_vis(bsp.visibility, static_cast<size_t>(bsp.leafs[leaf].visofs), row, row_bytes);
                if (!ok) warn("PVS row of leaf %zu does not decode; treating it as all-visible", leaf);
            }
            if (!ok) std::memset(row, 0xFF, row_bytes);
            row[c >> 3] |= static_cast<u8>(1u << (c & 7));
            if (num_clusters & 7u) row[row_bytes - 1] &= static_cast<u8>((1u << (num_clusters & 7u)) - 1u);
            if (leaf < world_leafs && leafs[leaf].cluster >= 0) {
                visible_total += grim::vis_count_bits(row, num_clusters);
                ++counted;
            }
        }
        st.avg_visible_clusters = counted ? static_cast<double>(visible_total) / counted : 0.0;
    } else {
        st.avg_visible_clusters = num_clusters;
    }
    st.clusters = num_clusters;
    st.has_vis = has_vis;

    // ---- Models and brushes -------------------------------------------------------------
    std::vector<gb::Model> models;
    std::vector<gb::Brush> brushes;
    std::vector<gb::BrushSide> sides;
    for (size_t k = 0; k < bsp.models.size(); ++k) {
        const Bsp2Model& bm = bsp.models[k];
        const CollisionModel& cm = col.models[k];
        gb::Model m{};
        DBounds b;
        if (bm.num_faces > 0) {
            b.add(to_dvec(bm.mins) + offset[k]);
            b.add(to_dvec(bm.maxs) + offset[k]);
        }
        for (const CollisionBrush& cb : cm.brushes) b.add(cb.bounds);
        if (b.empty()) b.add(cm.source_bounds);
        if (b.empty()) b.add(DVec3());
        for (int c = 0; c < 3; ++c) {
            m.mins[c] = static_cast<float>(b.mins[c]);
            m.maxs[c] = static_cast<float>(b.maxs[c]);
            m.origin[c] = static_cast<float>(cm.has_origin ? cm.origin[c] : 0.0);
        }
        m.first_face = static_cast<u32>(bm.first_face);
        m.num_faces = static_cast<u32>(bm.num_faces);
        m.first_brush = static_cast<u32>(brushes.size());
        for (const CollisionBrush& cb : cm.brushes) {
            gb::Brush out{};
            out.first_side = static_cast<u32>(sides.size());
            out.num_sides = static_cast<u32>(cb.sides.size());
            out.contents = cb.contents;
            for (int c = 0; c < 3; ++c) {
                out.mins[c] = static_cast<float>(cb.bounds.mins[c]);
                out.maxs[c] = static_cast<float>(cb.bounds.maxs[c]);
            }
            for (const CollisionSide& s : cb.sides) {
                sides.push_back(gb::BrushSide{planes.add(s.plane), s.bevel ? static_cast<u32>(gb::kSideBevel) : 0u});
                if (s.bevel) ++st.bevels;
            }
            brushes.push_back(out);
        }
        m.num_brushes = static_cast<u32>(brushes.size()) - m.first_brush;
        m.head_node = k == 0 ? 0 : -1;
        models.push_back(m);
    }
    st.models = models.size();
    st.brushes = brushes.size();
    st.brush_sides = sides.size();

    // ---- Entity text from the source map ------------------------------------------------------
    std::string ent_text;
    {
        std::vector<int> model_of_entity(source.entities.size(), -1);
        for (size_t k = 1; k < col.models.size(); ++k)
            model_of_entity[static_cast<size_t>(col.models[k].entity)] = static_cast<int>(k);
        for (size_t ei = 0; ei < source.entities.size(); ++ei) {
            const MapEntity& e = source.entities[ei];
            const int k = model_of_entity[ei];
            ent_text += "{\n";
            for (const auto& kv : e.keys) {
                if (k > 0 && kv.first == "model") continue;
                ent_text += "\"" + kv.first + "\" \"" + kv.second + "\"\n";
            }
            if (k > 0) {
                ent_text += "\"model\" \"*" + std::to_string(k) + "\"\n";
                if (origin_added[static_cast<size_t>(k)]) {
                    const DVec3& o = offset[static_cast<size_t>(k)];
                    ent_text += "\"origin\" \"" + fmt_num(o.x) + " " + fmt_num(o.y) + " " + fmt_num(o.z) + "\"\n";
                }
            }
            ent_text += "}\n";
        }
    }

    // ---- Light grid -------------------------------------------------------------------------------
    gb::LightGridHeader grid_header{};
    std::vector<gb::LightGridCell> grid_cells;
    if (options.light_grid) {
        std::vector<TraceBrush> trace_brushes;
        for (const CollisionBrush& cb : col.models[0].brushes) {
            if (!(cb.contents & (gb::kContentsSolid | gb::kContentsSky))) continue;
            TraceBrush tb;
            for (const CollisionSide& s : cb.sides) tb.planes.push_back(s.plane);
            tb.bounds = cb.bounds;
            tb.contents = cb.contents;
            trace_brushes.push_back(std::move(tb));
        }
        BrushTracer tracer;
        tracer.build(std::move(trace_brushes));

        auto bsp_leaf_contents = [&](DVec3 p) -> i32 {
            i32 n = head;
            for (int guard = 0; n >= 0 && guard < 4096; ++guard) {
                const Bsp2Node& node = bsp.nodes[static_cast<size_t>(n)];
                const Bsp2Plane& pl = bsp.planes[static_cast<size_t>(node.plane)];
                const double d = p.x * pl.normal[0] + p.y * pl.normal[1] + p.z * pl.normal[2] - pl.dist;
                n = node.children[d >= 0 ? 0 : 1];
            }
            if (n >= 0) return q1::kContentsSolid;
            return bsp.leafs[static_cast<size_t>(-(n + 1))].contents;
        };
        const DBounds world = [&] {
            DBounds b;
            b.add(to_dvec(bsp.models[0].mins));
            b.add(to_dvec(bsp.models[0].maxs));
            return b;
        }();
        const double reach = length(world.maxs - world.mins) + 512.0;

        // Quake-style light point: first lit face crossed by a->b in the world tree.
        std::function<bool(i32, DVec3, DVec3, DVec3*, int)> light_point = [&](i32 node, DVec3 a, DVec3 b, DVec3* rgb,
                                                                              int depth) -> bool {
            if (node < 0 || depth > 1024) return false;
            const Bsp2Node& n = bsp.nodes[static_cast<size_t>(node)];
            const Bsp2Plane& pl = bsp.planes[static_cast<size_t>(n.plane)];
            const DVec3 pn = to_dvec(pl.normal);
            const double fa = dot(pn, a) - pl.dist, fb = dot(pn, b) - pl.dist;
            const int side = fa < 0 ? 1 : 0;
            if ((fb < 0) == (fa < 0)) return light_point(n.children[side], a, b, rgb, depth + 1);
            const double frac = fa / (fa - fb);
            const DVec3 mid = a + (b - a) * frac;
            if (light_point(n.children[side], a, mid, rgb, depth + 1)) return true;
            // A solid leaf on the near side ends the ray at this plane.
            for (u32 k = 0; k < n.num_faces; ++k) {
                const size_t fi = n.first_face + k;
                const FaceLight& fl = face_light[fi];
                if (!fl.lit || fl.static_layer < 0) continue;
                const Bsp2Face& f = bsp.faces[fi];
                const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
                const double s = tex_coord(mid, ti.vecs[0]) - fl.ext.tex_min[0];
                const double t = tex_coord(mid, ti.vecs[1]) - fl.ext.tex_min[1];
                if (s < 0 || t < 0 || s > (fl.ext.width - 1) * kLuxelSize || t > (fl.ext.height - 1) * kLuxelSize)
                    continue;
                const u32 si = std::min(fl.ext.width - 1, static_cast<u32>(std::lround(s / kLuxelSize)));
                const u32 tj = std::min(fl.ext.height - 1, static_cast<u32>(std::lround(t / kLuxelSize)));
                const size_t sample = static_cast<size_t>(fl.lightofs) +
                                      static_cast<size_t>(fl.static_layer) * fl.ext.width * fl.ext.height +
                                      static_cast<size_t>(tj) * fl.ext.width + si;
                u8 c[3];
                put_rgb(bsp, sample, c);
                *rgb = DVec3(c[0], c[1], c[2]);
                return true;
            }
            return light_point(n.children[side ^ 1], mid, b, rgb, depth + 1);
        };

        LightGridParams params;
        params.world_bounds = world;
        params.threads = options.threads;
        int skipped = 0;
        collect_grid_lights(source, &params, &skipped);
        LightGridCallbacks cb;
        cb.point_solid = [&](DVec3 p) {
            const i32 c = bsp_leaf_contents(p);
            if (c == q1::kContentsSolid || c == q1::kContentsSky) return true;
            return tracer.point_inside(p, gb::kContentsSolid);
        };
        cb.blocked = [&](DVec3 a, DVec3 b) { return tracer.blocked(a, b, gb::kContentsSolid); };
        cb.sees_sky = [&](DVec3 p, DVec3 dir) {
            const TraceResult r = tracer.trace(p, p + dir * reach, gb::kContentsSolid | gb::kContentsSky);
            return !r.hit || (r.contents & gb::kContentsSky) != 0;
        };
        cb.surface_light = [&](DVec3 a, DVec3 b, DVec3* rgb) { return light_point(head, a, b, rgb, 0); };
        LightGridResult grid = build_light_grid(params, cb);
        grid_header = grid.header;
        grid_cells = std::move(grid.cells);
        for (int k = 0; k < 3; ++k) st.grid_dims[k] = grid_header.dims[k];
        st.grid_solid_cells = grid.solid_cells;
    }

    // ---- Write ------------------------------------------------------------------------------------
    st.planes = planes.planes().size();
    st.materials = materials.size();
    st.has_rgb = bsp.has_rgb;
    grim::GbspWriter w;
    u32 flags = gb::kHeaderFromBridge;
    if (has_vis) flags |= gb::kHeaderHasVis;
    if (bsp.has_rgb) flags |= gb::kHeaderHasColorLight;
    w.set_flags(flags);
    w.set_source(options.name, bsp.checksum);
    w.set_entities(ent_text);
    w.set_planes(planes.planes());
    w.set_materials(materials);
    w.set_vertices(vertices);
    w.set_indices(indices);
    w.set_faces(faces);
    w.set_nodes(nodes);
    w.set_leafs(leafs);
    w.set_leaf_faces(bsp.marksurfaces);
    if (has_vis) w.set_visibility_rows(num_clusters, rows);
    w.set_models(models);
    w.set_brushes(brushes);
    w.set_brush_sides(sides);
    w.set_lightmap_pages(out_pages);
    w.set_lightmaps(lightmaps);
    if (options.light_grid && !grid_cells.empty()) w.set_light_grid(grid_header, grid_cells);
    grim::Array<u8> file(grim::MemTag::Tools);
    if (const grim::Status s = w.write(file); !s) fail("%s", s.error().message);
    // Never write a .gbsp the engine rejects: values that are valid floats in
    // the BSP2 can still overflow once offset or scaled (found by fuzzing:
    // texture coordinates of a vertex at 4.7e30 became inf).
    {
        grim::BspMap check;
        const grim::Status loaded = check.load(grim::Span<const u8>(file.data(), file.size()), grim::MemTag::Tools);
        if (!loaded) {
            fail("%s: converted map fails the engine's validation: %s", options.name.c_str(), loaded.error().message);
        }
    }
    result.file.assign(file.begin(), file.end());
    return result;
}

}  // namespace grimc

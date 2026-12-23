// Converts a BSP2 and its .map source into a .gbsp, one named step per part
// of the output (see convert.h).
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

namespace {

// The bridge reads lightmaps in the standard layout only: refuses a BSP with a lump that changes it.
void reject_custom_lightmap_lumps(const Bsp2File& bsp) {
    for (const std::string& lump : bsp.bspx_lumps) {
        if (lump == "LMSHIFT" || lump == "DECOUPLED_LM" || lump == "LMOFFSET" || lump == "LMSTYLE") {
            fail(
                "BSPX lump %s (custom lightmap scale/layout) is not supported by the bridge; remove _lightmap_scale / "
                "-lmscale options",
                lump.c_str());
        }
    }
}

// ---------------------------------------------------------------------------
// Collision brushes and the sub-model pairing
// ---------------------------------------------------------------------------

// An entity of the BSP's entity lump that owns a sub-model ("model" "*N").
struct BspModelEntity {
    std::string classname;
    i32 model;
    u32 entity;
};

// The map's brush entities paired with the BSP's models: model k of the BSP is col.models[k].
struct SubModels {
    CollisionBuild col;              // collision brushes rebuilt from the map
    std::vector<DVec3> offset;       // per model: added to a BSP position to get map space
    std::vector<bool> origin_added;  // per model: the BSP entity has an "origin" that the map entity lacks
};

// Fails unless the BSP has one "*N" model, in the same order and of the same class, for every
// brush entity of the map.
void check_sub_model_pairing(const Bsp2File& bsp, const MapFile& source, const CollisionBuild& col,
                             const std::vector<BspModelEntity>& bsp_models) {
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
}

// Bounds sanity check of the pairing.
void check_sub_model_bounds(const Bsp2File& bsp, const CollisionBuild& col, const std::vector<DVec3>& offset) {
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
}

// Rebuilds the collision brushes from the map and pairs the map's brush entities with the BSP's
// "*N" models. Fails if the two do not match one to one.
SubModels pair_sub_models(const Bsp2File& bsp, const MapFile& source, const MaterialDb& material_db, ConvertStats* st) {
    SubModels sub;
    CollisionBuild& col = sub.col;
    col = build_collision(source, material_db);
    st->degenerate_brushes = static_cast<size_t>(col.degenerate);
    st->excluded_brushes = static_cast<size_t>(col.excluded);

    grim::EntityList bsp_ents;
    if (const grim::Status s = bsp_ents.parse(bsp.entities, grim::MemTag::Tools); !s) {
        fail("BSP entity lump: %s", s.error().message);
    }
    std::vector<BspModelEntity> bsp_models;
    for (u32 i = 0; i < bsp_ents.count(); ++i) {
        const i32 m = bsp_ents.model_index(i);
        if (m > 0) bsp_models.push_back({std::string(bsp_ents.classname(i)), m, i});
    }
    check_sub_model_pairing(bsp, source, col, bsp_models);

    // Origin offsets: qbsp moves origin-brush entities so their origin is at 0
    // and writes "origin" into the BSP entity; move them back to map space.
    sub.offset.assign(bsp.models.size(), DVec3());
    sub.origin_added.assign(bsp.models.size(), false);
    for (size_t k = 1; k < col.models.size(); ++k) {
        const MapEntity& src = source.entities[static_cast<size_t>(col.models[k].entity)];
        grim::Vec3 o;
        if (col.models[k].has_origin && bsp_ents.try_value_vec3(bsp_models[k - 1].entity, "origin", &o) &&
            !src.has("origin")) {
            sub.offset[k] = DVec3(o.x, o.y, o.z);
            sub.origin_added[k] = true;
        }
    }
    check_sub_model_bounds(bsp, col, sub.offset);
    return sub;
}

// ---------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------

// The materials of the output map: one per miptex of the BSP, in the same order, then at most
// one "unknown" material for the texinfos that have no valid miptex.
class MaterialTable {
public:
    MaterialTable(const Bsp2File& bsp, const MaterialDb& material_db, const ConvertOptions& options)
        : bsp_(bsp), material_db_(material_db), options_(options) {
        for (const Bsp2Miptex& mt : bsp.miptex)
            add_material(mt.name.empty() ? "unknown" : mt.name, mt.width, mt.height);
    }

    // The material of a texinfo. The "unknown" material is added the first time it is needed.
    u32 material_of(const Bsp2TexInfo& ti) {
        if (ti.miptex >= 0 && static_cast<size_t>(ti.miptex) < bsp_.miptex.size()) return static_cast<u32>(ti.miptex);
        if (fallback_material_ == UINT32_MAX) fallback_material_ = add_material("unknown", 64, 64);
        return fallback_material_;
    }
    const std::vector<gb::Material>& materials() const { return materials_; }
    const std::vector<u32>& material_flags() const { return material_flags_; }

private:
    u32 add_material(const std::string& name, u32 w, u32 h) {
        gb::Material m{};
        const std::string n = name.substr(0, sizeof(m.name) - 1);
        std::memcpy(m.name, n.data(), n.size());
        if (w == 0 || h == 0) texture_size_or_default(options_.textures_dir, name, &w, &h);
        m.width = static_cast<u16>(std::clamp<u32>(w, 1, 65535));
        m.height = static_cast<u16>(std::clamp<u32>(h, 1, 65535));
        m.flags = material_db_.material_flags(name);
        materials_.push_back(m);
        material_flags_.push_back(m.flags);
        return static_cast<u32>(materials_.size() - 1);
    }

    const Bsp2File& bsp_;
    const MaterialDb& material_db_;
    const ConvertOptions& options_;
    std::vector<gb::Material> materials_;
    std::vector<u32> material_flags_;
    u32 fallback_material_ = UINT32_MAX;
};

// ---------------------------------------------------------------------------
// Faces: geometry and lightmap extents
// ---------------------------------------------------------------------------

// What is worked out for every BSP face before any face is written.
struct FacePlan {
    std::vector<u32> face_model;             // per face: the model it belongs to
    std::vector<std::vector<DVec3>> polys;   // per face: its polygon, BSP space (emit_faces fixes its winding)
    std::vector<FaceLight> face_light;       // per face
    std::vector<i32> face_request;           // per face: its entry in `placements`, -1 without a lightmap
    std::vector<AtlasPlacement> placements;  // where each lightmap block is in the atlas
    std::vector<AtlasPage> pages;
};

// The model that every face belongs to.
std::vector<u32> find_face_models(const Bsp2File& bsp) {
    std::vector<u32> face_model(bsp.faces.size(), 0);
    for (size_t m = 0; m < bsp.models.size(); ++m) {
        const size_t first = static_cast<size_t>(bsp.models[m].first_face);
        for (i32 f = 0; f < bsp.models[m].num_faces; ++f)
            face_model[first + static_cast<size_t>(f)] = static_cast<u32>(m);
    }
    return face_model;
}

// The polygon of a face in BSP space, without repeated points.
std::vector<DVec3> face_polygon(const Bsp2File& bsp, const Bsp2Face& f) {
    std::vector<DVec3> poly;
    for (u32 v : bsp.face_vertices(f)) {
        const DVec3 p = bsp.vertices[v];
        if (poly.empty() || length(p - poly.back()) > 1e-4) poly.push_back(p);
    }
    while (poly.size() > 1 && length(poly.front() - poly.back()) <= 1e-4) poly.pop_back();
    return poly;
}

// Describes the lightmap of face `fi`: lit if the BSP has light data for it and its material
// (flags `mflags`) takes a lightmap. A face whose data lies outside the lighting lump (of
// `light_samples` luxels) is left unlit, with a warning.
FaceLight find_face_light(const Bsp2File& bsp, size_t fi, u32 mflags, const std::vector<DVec3>& poly,
                          size_t light_samples) {
    const Bsp2Face& f = bsp.faces[fi];
    const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
    FaceLight fl;
    const bool special = (static_cast<u32>(ti.flags) & q1::kTexSpecial) != 0;
    const bool no_light = (mflags & (gb::kMatSky | gb::kMatLiquid | gb::kMatNoDraw | gb::kMatFullbright)) != 0;
    u32 layers = 0;
    while (layers < 4 && f.styles[layers] != 255) ++layers;
    if (f.lightofs >= 0 && layers > 0 && !special && !no_light && poly.size() >= 3) {
        fl.ext = compute_lightmap_extents(poly, ti.vecs);
        const u64 need = static_cast<u64>(f.lightofs) + static_cast<u64>(layers) * fl.ext.width * fl.ext.height;
        if (need > light_samples) {
            warn("face %zu: lightmap data out of range (lightofs %d, %u layers of %ux%u); left unlit", fi, f.lightofs,
                 layers, fl.ext.width, fl.ext.height);
        } else {
            fl.lit = true;
            fl.layers = layers;
            fl.lightofs = f.lightofs;
            for (u32 l = 0; l < layers; ++l) {
                if (f.styles[l] == 0) fl.static_layer = static_cast<i32>(l);
            }
        }
    }
    return fl;
}

// Guard: lightmap ranges of different faces must not overlap; an overlap
// means our extents disagree with the light tool's (e.g. a changed luxel
// size), which would scramble every lightmap after it.
void check_lightmap_ranges(const Bsp2File& bsp, const FacePlan& plan) {
    struct Range {
        u64 start, end;
        size_t face;
        bool same_data(const Range& o) const { return start == o.start && end == o.end; }
    };
    std::vector<Range> ranges;
    for (size_t f = 0; f < plan.face_light.size(); ++f) {
        const FaceLight& fl = plan.face_light[f];
        if (!fl.lit) continue;
        const u64 start = static_cast<u64>(fl.lightofs);
        ranges.push_back({start, start + static_cast<u64>(fl.layers) * fl.ext.width * fl.ext.height, f});
    }
    std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) {
        return a.start != b.start ? a.start < b.start : (a.end != b.end ? a.end < b.end : a.face < b.face);
    });
    constexpr size_t kNamed = 5;
    size_t overlaps = 0;
    std::string faces;
    for (size_t i = 1; i < ranges.size(); ++i) {
        // Faces may share identical data (same offset and size); partial overlaps may not.
        const Range& before = ranges[i - 1];  // the one we take for larger than light does
        if (ranges[i].start >= before.end || ranges[i].same_data(before)) continue;
        if (++overlaps > kNamed) continue;
        DBounds box;
        for (const DVec3& p : plan.polys[before.face]) box.add(p);
        const DVec3 at = box.center();
        const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(bsp.faces[before.face].texinfo)];
        faces += format("%s%s at (%.0f %.0f %.0f)", faces.empty() ? "" : ", ",
                        bsp.miptex[static_cast<size_t>(ti.miptex)].name.c_str(), at.x, at.y, at.z);
    }
    if (overlaps == 0) return;
    fail(
        "%zu face lightmaps overlap in the lighting lump: the light tool sees another lightmap size on %s%s. A "
        "scaled texture ends there within a rounding error of a lightmap texel (16 texture pixels): change its "
        "scale or offset a little",
        overlaps, faces.c_str(), overlaps > kNamed ? ", ..." : "");
}

// Builds every face's polygon, finds the faces that have a lightmap and packs their lightmap
// blocks into atlas pages of page_size x page_size luxels.
FacePlan plan_faces(const Bsp2File& bsp, u32 page_size, MaterialTable* materials) {
    const size_t nfaces = bsp.faces.size();
    FacePlan plan;
    plan.face_model = find_face_models(bsp);
    plan.face_light.resize(nfaces);
    plan.polys.resize(nfaces);
    std::vector<AtlasRequest> requests;
    std::vector<i32> request_face;
    const size_t light_samples = bsp.has_rgb ? bsp.rgb_lighting.size() / 3 : bsp.lighting.size();
    if (bsp.has_rgb && !bsp.lighting.empty() && bsp.rgb_lighting.size() != bsp.lighting.size() * 3) {
        warn("RGB lighting has %zu bytes, expected 3 x %zu", bsp.rgb_lighting.size(), bsp.lighting.size());
    }
    for (size_t fi = 0; fi < nfaces; ++fi) {
        const Bsp2Face& f = bsp.faces[fi];
        const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
        const u32 mat = materials->material_of(ti);
        std::vector<DVec3>& poly = plan.polys[fi];
        poly = face_polygon(bsp, f);
        FaceLight& fl = plan.face_light[fi];
        fl = find_face_light(bsp, fi, materials->material_flags()[mat], poly, light_samples);
        if (!fl.lit) continue;
        bool dynamic = false;
        for (u32 l = 0; l < fl.layers; ++l) dynamic = dynamic || f.styles[l] != 0;
        requests.push_back(AtlasRequest{fl.ext.width, fl.ext.height, dynamic});
        request_face.push_back(static_cast<i32>(fi));
    }
    check_lightmap_ranges(bsp, plan);
    plan.placements = pack_lightmaps(requests, page_size, &plan.pages);
    plan.face_request.assign(nfaces, -1);
    for (size_t r = 0; r < request_face.size(); ++r)
        plan.face_request[static_cast<size_t>(request_face[r])] = static_cast<i32>(r);
    return plan;
}

// ---------------------------------------------------------------------------
// Emit faces, vertices, indices, lightmaps
// ---------------------------------------------------------------------------

// The lumps of the output file in the engine's format, filled step by step.
struct GbspLumps {
    PlaneTable planes;            // shared: the faces add their planes first, then the nodes, then the brush sides
    std::vector<gb::Face> faces;  // one per BSP face, same index
    std::vector<gb::Vertex> vertices;
    std::vector<u32> indices;
    std::vector<u8> lightmaps;  // RGB luxels of every lit face, all its layers
    std::vector<gb::LightmapPage> out_pages;
    std::vector<gb::Node> nodes;
    std::vector<gb::Leaf> leafs;
    bool has_vis = false;
    u32 num_clusters = 0;
    std::vector<u8> rows;  // PVS: one row of num_clusters bits per cluster
    std::vector<gb::Model> models;
    std::vector<gb::Brush> brushes;
    std::vector<gb::BrushSide> sides;
    std::string ent_text;
    gb::LightGridHeader grid_header{};
    std::vector<gb::LightGridCell> grid_cells;
};

// How one face turns a position into a vertex.
struct FaceMapping {
    const Bsp2TexInfo& ti;
    DVec3 off;            // offset of the face's model: BSP space -> map space
    DPlane plane;         // in map space, facing the front of the face
    double inv_w, inv_h;  // 1 / size of the texture
    // Lightmap coordinates from the texture-space s, t: u = s * lm_scale_u + lm_add_u. Set for lit faces.
    double lm_scale_u = 0, lm_scale_v = 0, lm_add_u = 0, lm_add_v = 0;
};

// The plane of a face in map space, facing the front of the face.
DPlane face_plane(const Bsp2File& bsp, const Bsp2Face& f, DVec3 off) {
    const Bsp2Plane& bp = bsp.planes[static_cast<size_t>(f.plane)];
    DPlane plane{to_dvec(bp.normal), bp.dist};
    if (f.side) plane = DPlane{-plane.normal, -plane.dist};
    plane.dist += dot(plane.normal, off);
    return plane;
}

// World-space (map space) texture vectors.
void set_tex_vecs(const FaceMapping& mapping, gb::Face* out) {
    const Bsp2TexInfo& ti = mapping.ti;
    for (int r = 0; r < 2; ++r) {
        const double inv = r == 0 ? mapping.inv_w : mapping.inv_h;
        const DVec3 axis(ti.vecs[r][0], ti.vecs[r][1], ti.vecs[r][2]);
        for (int c = 0; c < 3; ++c) out->tex_vecs[r][c] = static_cast<float>(ti.vecs[r][c] * inv);
        out->tex_vecs[r][3] = static_cast<float>((ti.vecs[r][3] - dot(mapping.off, axis)) * inv);
    }
}

// Appends the luxels of a lit face, all its layers, to the lightmap lump as RGB.
void copy_face_luxels(const Bsp2File& bsp, const FaceLight& fl, std::vector<u8>* lightmaps) {
    const size_t layer_samples = static_cast<size_t>(fl.ext.width) * fl.ext.height;
    const size_t base = lightmaps->size();
    lightmaps->resize(base + layer_samples * fl.layers * 3);
    for (size_t s = 0; s < layer_samples * fl.layers; ++s) {
        put_rgb(bsp, static_cast<size_t>(fl.lightofs) + s, lightmaps->data() + base + s * 3);
    }
}

// Works out how a lit face's positions map to lightmap coordinates, given the place `pl` of its
// block on the atlas page: leaves it in *mapping and the face's lightmap vectors in *out.
void set_lightmap_mapping(const FaceLight& fl, const AtlasPlacement& pl, const AtlasPage& page, FaceMapping* mapping,
                          gb::Face* out) {
    const Bsp2TexInfo& ti = mapping->ti;
    // u = ((s - texmin_s) / 16 + 0.5 + lm_x) / page_w: luxel centres on texel centres.
    mapping->lm_scale_u = 1.0 / (kLuxelSize * page.width);
    mapping->lm_scale_v = 1.0 / (kLuxelSize * page.height);
    mapping->lm_add_u = (-fl.ext.tex_min[0] + kLuxelSize * 0.5 + kLuxelSize * pl.x) * mapping->lm_scale_u;
    mapping->lm_add_v = (-fl.ext.tex_min[1] + kLuxelSize * 0.5 + kLuxelSize * pl.y) * mapping->lm_scale_v;
    for (int r = 0; r < 2; ++r) {
        const double sc = r == 0 ? mapping->lm_scale_u : mapping->lm_scale_v;
        const double ad = r == 0 ? mapping->lm_add_u : mapping->lm_add_v;
        const DVec3 axis(ti.vecs[r][0], ti.vecs[r][1], ti.vecs[r][2]);
        for (int c = 0; c < 3; ++c) out->lm_vecs[r][c] = static_cast<float>(ti.vecs[r][c] * sc);
        out->lm_vecs[r][3] = static_cast<float>((ti.vecs[r][3] - dot(mapping->off, axis)) * sc + ad);
    }
}

// Appends the vertex of face `out` at the BSP-space position p_bsp.
void emit_vertex(const FaceMapping& mapping, const gb::Face& out, DVec3 p_bsp, std::vector<gb::Vertex>* vertices) {
    gb::Vertex vx{};
    const DVec3 p = p_bsp + mapping.off;
    vx.pos[0] = static_cast<float>(p.x);
    vx.pos[1] = static_cast<float>(p.y);
    vx.pos[2] = static_cast<float>(p.z);
    const double s = tex_coord(p_bsp, mapping.ti.vecs[0]);
    const double t = tex_coord(p_bsp, mapping.ti.vecs[1]);
    vx.uv[0] = static_cast<float>(s * mapping.inv_w);
    vx.uv[1] = static_cast<float>(t * mapping.inv_h);
    if (out.lm_page >= 0) {
        vx.lm_uv[0] = static_cast<float>(s * mapping.lm_scale_u + mapping.lm_add_u);
        vx.lm_uv[1] = static_cast<float>(t * mapping.lm_scale_v + mapping.lm_add_v);
    }
    vx.normal[0] = static_cast<float>(mapping.plane.normal.x);
    vx.normal[1] = static_cast<float>(mapping.plane.normal.y);
    vx.normal[2] = static_cast<float>(mapping.plane.normal.z);
    vertices->push_back(vx);
}

// True if three consecutive points of the polygon lie on one line (a T-junction vertex).
bool has_collinear_vertex(const std::vector<DVec3>& poly) {
    bool collinear = false;
    for (size_t i = 0; i < poly.size() && !collinear; ++i) {
        const DVec3& a = poly[(i + poly.size() - 1) % poly.size()];
        const DVec3& v = poly[i];
        const DVec3& b = poly[(i + 1) % poly.size()];
        collinear = length(cross(v - a, b - v)) <= 1e-4 * length(v - a) * length(b - v);
    }
    return collinear;
}

// Appends the vertices and triangles of a drawn face: a fan from its first vertex or, when the
// polygon has collinear vertices, a fan around its centroid, so that no triangle is degenerate.
// Turns *face_poly counter-clockwise first.
void emit_face_triangles(const FaceMapping& mapping, std::vector<DVec3>* face_poly, gb::Face* out, GbspLumps* lumps,
                         ConvertStats* st) {
    std::vector<DVec3>& poly = *face_poly;
    std::vector<u32>& indices = lumps->indices;
    // Winding: counter-clockwise seen from the front of the face.
    DVec3 newell;
    for (size_t i = 0; i < poly.size(); ++i) newell = newell + cross(poly[i], poly[(i + 1) % poly.size()]);
    if (dot(newell, mapping.plane.normal) < 0) std::reverse(poly.begin(), poly.end());
    const bool collinear = has_collinear_vertex(poly);

    const u32 base = static_cast<u32>(lumps->vertices.size());
    for (const DVec3& p : poly) emit_vertex(mapping, *out, p, &lumps->vertices);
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
        emit_vertex(mapping, *out, c * (1.0 / n), &lumps->vertices);
        ++st->centroid_fans;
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
    out->num_vertices = static_cast<u32>(lumps->vertices.size()) - out->first_vertex;
    out->num_indices = static_cast<u32>(indices.size()) - out->first_index;
}

// Writes face `fi`: its record (plane, material, flags, texture vectors, bounds), its lightmap
// and, unless the face is never drawn, its vertices and triangles.
void emit_face(const Bsp2File& bsp, const SubModels& sub, size_t fi, MaterialTable* materials, FacePlan* plan,
               GbspLumps* lumps, ConvertStats* st) {
    const Bsp2Face& f = bsp.faces[fi];
    const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
    const u32 mat = materials->material_of(ti);
    const u32 mflags = materials->material_flags()[mat];
    const gb::Material& material = materials->materials()[mat];
    const DVec3 off = sub.offset[plan->face_model[fi]];
    FaceMapping mapping{ti, off, face_plane(bsp, f, off), 1.0 / material.width, 1.0 / material.height};

    gb::Face& out = lumps->faces[fi];
    out.plane = lumps->planes.add(mapping.plane);
    out.material = mat;
    out.flags = 0;
    if (mflags & gb::kMatSky) out.flags |= gb::kFaceSky;
    if (mflags & gb::kMatLiquid) out.flags |= gb::kFaceLiquid;
    if (mflags & gb::kMatNoDraw) out.flags |= gb::kFaceNoDraw;
    if (mflags & gb::kMatAlphaTest) out.flags |= gb::kFaceAlphaTest;
    out.lm_page = -1;
    out.lm_offset = gb::kNone;
    std::memset(out.styles, gb::kStyleUnused, sizeof(out.styles));
    set_tex_vecs(mapping, &out);

    DBounds fb;
    std::vector<DVec3>& poly = plan->polys[fi];
    for (DVec3& p : poly) fb.add(p + off);
    for (int k = 0; k < 3; ++k) {
        out.mins[k] = static_cast<float>(fb.empty() ? 0.0 : fb.mins[k]);
        out.maxs[k] = static_cast<float>(fb.empty() ? 0.0 : fb.maxs[k]);
    }
    ++st->faces;
    out.first_index = static_cast<u32>(lumps->indices.size());
    out.first_vertex = static_cast<u32>(lumps->vertices.size());

    // Lightmap block.
    const FaceLight& fl = plan->face_light[fi];
    const i32 req = plan->face_request[fi];
    if (fl.lit && req >= 0) {
        const AtlasPlacement& pl = plan->placements[static_cast<size_t>(req)];
        const AtlasPage& page = plan->pages[static_cast<size_t>(pl.page)];
        out.lm_page = pl.page;
        out.lm_x = static_cast<u16>(pl.x);
        out.lm_y = static_cast<u16>(pl.y);
        out.lm_w = static_cast<u16>(fl.ext.width);
        out.lm_h = static_cast<u16>(fl.ext.height);
        out.lm_offset = static_cast<u32>(lumps->lightmaps.size());
        for (u32 l = 0; l < fl.layers; ++l) out.styles[l] = f.styles[l];
        copy_face_luxels(bsp, fl, &lumps->lightmaps);
        set_lightmap_mapping(fl, pl, page, &mapping, &out);
        ++st->lit_faces;
        if (page.dynamic) ++st->dynamic_faces;
    } else {
        out.flags |= gb::kFaceNoLight;
    }

    if ((mflags & gb::kMatNoDraw) || poly.size() < 3) {
        // Recorded for completeness (plane, material, bounds) but never drawn.
        ++st->nodraw_faces;
        out.num_indices = 0;
        out.num_vertices = 0;
        return;
    }
    ++st->drawn_faces;
    emit_face_triangles(mapping, &poly, &out, lumps, st);
}

// Writes every face with its vertices, triangles and lightmap, and the list of lightmap pages.
void emit_faces(const Bsp2File& bsp, const SubModels& sub, MaterialTable* materials, FacePlan* plan, GbspLumps* lumps,
                ConvertStats* st) {
    const size_t nfaces = bsp.faces.size();
    lumps->faces.resize(nfaces);
    lumps->vertices.reserve(nfaces * 6);
    lumps->indices.reserve(nfaces * 12);
    for (size_t fi = 0; fi < nfaces; ++fi) emit_face(bsp, sub, fi, materials, plan, lumps, st);
    st->vertices = lumps->vertices.size();
    st->triangles = lumps->indices.size() / 3;
    st->lightmap_bytes = lumps->lightmaps.size();
    for (const AtlasPage& p : plan->pages) {
        lumps->out_pages.push_back(gb::LightmapPage{static_cast<u16>(p.width), static_cast<u16>(p.height),
                                                    p.dynamic ? static_cast<u32>(gb::kPageDynamic) : 0u});
        (p.dynamic ? st->dynamic_pages : st->static_pages)++;
    }
}

// ---------------------------------------------------------------------------
// World tree
// ---------------------------------------------------------------------------

// What the later steps need to know about the world tree.
struct WorldTree {
    i32 head = 0;            // BSP node index of the root
    i32 visleafs = 0;        // leafs 1..visleafs have a PVS row
    size_t world_leafs = 0;  // number of leafs written
    // The cluster of leaf i + 1, for every leaf with a PVS row. Leafs that share one row of the
    // BSP's visibility share a cluster.
    std::vector<u32> clusters;
    u32 num_clusters = 0;
};

// The BSP nodes of the world tree in the order they are written, and the new index of every BSP
// node (-1 for a node that the world tree does not reach).
struct NodeOrder {
    std::vector<i32> node_order;
    std::vector<i32> node_map;
};

// Walks the world tree from its head node, front child first. Fails if a node is reached twice.
NodeOrder order_world_nodes(const Bsp2File& bsp, i32 head) {
    NodeOrder order;
    std::vector<i32>& node_order = order.node_order;
    std::vector<i32>& node_map = order.node_map;
    node_map.assign(bsp.nodes.size(), -1);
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
    return order;
}

// The number of leafs the world model uses: those with a PVS row and any other the tree refers to.
size_t count_world_leafs(const Bsp2File& bsp, const std::vector<i32>& node_order, i32 visleafs) {
    i32 max_leaf = visleafs;
    for (i32 n : node_order) {
        for (const i32 child : bsp.nodes[static_cast<size_t>(n)].children) {
            if (child < 0) max_leaf = std::max(max_leaf, -(child + 1));
        }
    }
    return std::min(static_cast<size_t>(max_leaf) + 1, bsp.leafs.size());
}

// Writes the nodes in walk order. A child that is a node gets its new index; a child that is a
// leaf (negative) keeps its value.
void emit_nodes(const Bsp2File& bsp, const NodeOrder& order, GbspLumps* lumps) {
    std::vector<gb::Node>& nodes = lumps->nodes;
    nodes.reserve(order.node_order.size());
    for (i32 n : order.node_order) {
        const Bsp2Node& bn = bsp.nodes[static_cast<size_t>(n)];
        gb::Node out{};
        const Bsp2Plane& bp = bsp.planes[static_cast<size_t>(bn.plane)];
        out.plane = lumps->planes.add(DPlane{to_dvec(bp.normal), bp.dist});
        for (int c = 0; c < 2; ++c) {
            const i32 child = bn.children[c];
            out.children[c] = child >= 0 ? order.node_map[static_cast<size_t>(child)] : child;
        }
        std::memcpy(out.mins, bn.mins, sizeof(out.mins));
        std::memcpy(out.maxs, bn.maxs, sizeof(out.maxs));
        nodes.push_back(out);
    }
}

// Numbers the clusters in leaf order. The vis tool works on the portals of the structural walls:
// the many leafs that detail brushes cut out of one open space get the same row, by its offset. A
// cluster per leaf would repeat that row thousands of times (39 MB in memory for a 17,000-leaf map).
void number_clusters(const Bsp2File& bsp, WorldTree* tree) {
    std::unordered_map<i32, u32> cluster_of_row;
    tree->clusters.reserve(static_cast<size_t>(std::max(tree->visleafs, 0)));
    for (size_t leaf = 1; leaf <= static_cast<size_t>(std::max(tree->visleafs, 0)); ++leaf) {
        const i32 row = leaf < bsp.leafs.size() ? bsp.leafs[leaf].visofs : -1;
        const auto [it, added] = cluster_of_row.try_emplace(row, tree->num_clusters);
        if (added) ++tree->num_clusters;
        tree->clusters.push_back(it->second);
    }
}

// Writes the world's leafs. Leaf 0 is the solid leaf; a leaf with a PVS row that is not solid
// gets its cluster.
void emit_leafs(const Bsp2File& bsp, const WorldTree& tree, GbspLumps* lumps) {
    const size_t world_leafs = tree.world_leafs;
    std::vector<gb::Leaf>& leafs = lumps->leafs;
    leafs.resize(world_leafs);
    for (size_t i = 0; i < world_leafs; ++i) {
        const Bsp2Leaf& bl = bsp.leafs[i];
        gb::Leaf& l = leafs[i];
        l.contents = i == 0 ? gb::kContentsSolid : map_leaf_contents(bl.contents);
        l.cluster = (i >= 1 && i <= tree.clusters.size() && bl.contents != q1::kContentsSolid)
                        ? static_cast<i32>(tree.clusters[i - 1])
                        : -1;
        std::memcpy(l.mins, bl.mins, sizeof(l.mins));
        std::memcpy(l.maxs, bl.maxs, sizeof(l.maxs));
        l.first_leaf_face = bl.first_mark;
        l.num_leaf_faces = bl.num_marks;
    }
}

// Writes the nodes and leafs of the world model (the .gbsp has no tree for sub-models).
WorldTree build_world_tree(const Bsp2File& bsp, GbspLumps* lumps, ConvertStats* st) {
    WorldTree tree;
    tree.head = bsp.models[0].headnode[0];
    if (tree.head < 0) fail("the world model has no BSP nodes");
    const NodeOrder order = order_world_nodes(bsp, tree.head);
    tree.visleafs = bsp.models[0].visleafs;
    tree.world_leafs = count_world_leafs(bsp, order.node_order, tree.visleafs);
    number_clusters(bsp, &tree);
    emit_nodes(bsp, order, lumps);
    emit_leafs(bsp, tree, lumps);
    st->nodes = lumps->nodes.size();
    st->leafs = lumps->leafs.size();
    return tree;
}

// ---------------------------------------------------------------------------
// PVS
// ---------------------------------------------------------------------------

// Decompresses the BSP's visibility (one bit per leaf) into one bit row per cluster: a cluster sees
// another when it sees any of its leafs. A row that is missing or does not decode becomes
// all-visible. Without visibility data nothing is written: has_vis is false.
void build_pvs(const Bsp2File& bsp, const WorldTree& tree, GbspLumps* lumps, ConvertStats* st) {
    const u32 num_clusters = tree.num_clusters;
    st->clusters = num_clusters;
    st->avg_visible_clusters = num_clusters;
    st->has_vis = lumps->has_vis = !bsp.visibility.empty();
    lumps->num_clusters = num_clusters;
    if (!lumps->has_vis) return;

    const u32 row_bytes = (num_clusters + 7) / 8;
    lumps->rows.assign(static_cast<size_t>(num_clusters) * row_bytes, 0);
    const u32 leaf_row_bytes = static_cast<u32>((tree.clusters.size() + 7) / 8);
    std::vector<u8> leaf_row(leaf_row_bytes);
    std::vector<bool> done(num_clusters, false);
    u64 visible_total = 0;
    for (size_t i = 0; i < tree.clusters.size(); ++i) {
        const u32 c = tree.clusters[i];
        if (done[c]) continue;
        done[c] = true;
        const i32 visofs = i + 1 < bsp.leafs.size() ? bsp.leafs[i + 1].visofs : -1;
        const bool ok = visofs >= 0 &&
                        q1_decompress_vis(bsp.visibility, static_cast<size_t>(visofs), leaf_row.data(), leaf_row_bytes);
        if (visofs >= 0 && !ok) warn("PVS row of leaf %zu does not decode; treating it as all-visible", i + 1);
        u8* row = lumps->rows.data() + static_cast<size_t>(c) * row_bytes;
        row[c >> 3] |= static_cast<u8>(1u << (c & 7));
        for (size_t other = 0; other < tree.clusters.size(); ++other) {
            if (ok && !(leaf_row[other >> 3] & (1u << (other & 7)))) continue;
            const u32 oc = tree.clusters[other];
            row[oc >> 3] |= static_cast<u8>(1u << (oc & 7));
        }
        visible_total += grim::vis_count_bits(row, num_clusters);
    }
    st->avg_visible_clusters = num_clusters ? static_cast<double>(visible_total) / num_clusters : 0.0;
}

// ---------------------------------------------------------------------------
// Models and brushes
// ---------------------------------------------------------------------------

// Writes every model with its face range and its collision brushes (from the map).
void build_models(const Bsp2File& bsp, const SubModels& sub, GbspLumps* lumps, ConvertStats* st) {
    std::vector<gb::Model>& models = lumps->models;
    std::vector<gb::Brush>& brushes = lumps->brushes;
    std::vector<gb::BrushSide>& sides = lumps->sides;
    for (size_t k = 0; k < bsp.models.size(); ++k) {
        const Bsp2Model& bm = bsp.models[k];
        const CollisionModel& cm = sub.col.models[k];
        gb::Model m{};
        DBounds b;
        if (bm.num_faces > 0) {
            b.add(to_dvec(bm.mins) + sub.offset[k]);
            b.add(to_dvec(bm.maxs) + sub.offset[k]);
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
                sides.push_back(
                    gb::BrushSide{lumps->planes.add(s.plane), s.bevel ? static_cast<u32>(gb::kSideBevel) : 0u});
                if (s.bevel) ++st->bevels;
            }
            brushes.push_back(out);
        }
        m.num_brushes = static_cast<u32>(brushes.size()) - m.first_brush;
        m.head_node = k == 0 ? 0 : -1;
        models.push_back(m);
    }
    st->models = models.size();
    st->brushes = brushes.size();
    st->brush_sides = sides.size();
}

// ---------------------------------------------------------------------------
// Entity text from the source map
// ---------------------------------------------------------------------------

// The entity lump: the map's entities with their keys as authored, except that a brush entity
// gets its "model" "*N" (and the "origin" that qbsp gave an origin-brush entity).
std::string entity_text(const MapFile& source, const SubModels& sub) {
    const CollisionBuild& col = sub.col;
    std::string ent_text;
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
            if (sub.origin_added[static_cast<size_t>(k)]) {
                const DVec3& o = sub.offset[static_cast<size_t>(k)];
                ent_text += "\"origin\" \"" + fmt_num(o.x) + " " + fmt_num(o.y) + " " + fmt_num(o.z) + "\"\n";
            }
        }
        ent_text += "}\n";
    }
    return ent_text;
}

// ---------------------------------------------------------------------------
// Light grid
// ---------------------------------------------------------------------------

// What a light-grid ray reads in the BSP: the world tree and the lightmaps of its faces.
struct LitWorld {
    const Bsp2File& bsp;
    const std::vector<FaceLight>& face_light;
    i32 head;  // root node of the world tree
};

// The world's solid and sky brushes, for the grid's visibility rays.
BrushTracer build_tracer(const CollisionBuild& col) {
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
    return tracer;
}

// The contents (q1::kContents*) of the BSP leaf that holds p.
i32 bsp_leaf_contents(const LitWorld& lit, DVec3 p) {
    const Bsp2File& bsp = lit.bsp;
    i32 n = lit.head;
    for (int guard = 0; n >= 0 && guard < 4096; ++guard) {
        const Bsp2Node& node = bsp.nodes[static_cast<size_t>(n)];
        const Bsp2Plane& pl = bsp.planes[static_cast<size_t>(node.plane)];
        const double d = p.x * pl.normal[0] + p.y * pl.normal[1] + p.z * pl.normal[2] - pl.dist;
        n = node.children[d >= 0 ? 0 : 1];
    }
    if (n >= 0) return q1::kContentsSolid;
    return bsp.leafs[static_cast<size_t>(-(n + 1))].contents;
}

// Quake-style light point: first lit face crossed by a->b in the world tree.
bool light_point(const LitWorld& lit, i32 node, DVec3 a, DVec3 b, DVec3* rgb, int depth) {
    const Bsp2File& bsp = lit.bsp;
    const std::vector<FaceLight>& face_light = lit.face_light;
    if (node < 0 || depth > 1024) return false;
    const Bsp2Node& n = bsp.nodes[static_cast<size_t>(node)];
    const Bsp2Plane& pl = bsp.planes[static_cast<size_t>(n.plane)];
    const DVec3 pn = to_dvec(pl.normal);
    const double fa = dot(pn, a) - pl.dist, fb = dot(pn, b) - pl.dist;
    const int side = fa < 0 ? 1 : 0;
    if ((fb < 0) == (fa < 0)) return light_point(lit, n.children[side], a, b, rgb, depth + 1);
    const double frac = fa / (fa - fb);
    const DVec3 mid = a + (b - a) * frac;
    if (light_point(lit, n.children[side], a, mid, rgb, depth + 1)) return true;
    // A solid leaf on the near side ends the ray at this plane.
    for (u32 k = 0; k < n.num_faces; ++k) {
        const size_t fi = n.first_face + k;
        const FaceLight& fl = face_light[fi];
        if (!fl.lit || fl.static_layer < 0) continue;
        const Bsp2Face& f = bsp.faces[fi];
        const Bsp2TexInfo& ti = bsp.texinfo[static_cast<size_t>(f.texinfo)];
        const double s = tex_coord(mid, ti.vecs[0]) - fl.ext.tex_min[0];
        const double t = tex_coord(mid, ti.vecs[1]) - fl.ext.tex_min[1];
        if (s < 0 || t < 0 || s > (fl.ext.width - 1) * kLuxelSize || t > (fl.ext.height - 1) * kLuxelSize) continue;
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
    return light_point(lit, n.children[side ^ 1], mid, b, rgb, depth + 1);
}

// Computes the light grid from the map's lights, the world's collision brushes (what blocks a
// ray, where the sky is) and the lightmaps (the bounce light).
void add_light_grid(const LitWorld& lit, const MapFile& source, const CollisionBuild& col, int threads,
                    GbspLumps* lumps, ConvertStats* st) {
    const Bsp2File& bsp = lit.bsp;
    const BrushTracer tracer = build_tracer(col);
    const DBounds world = [&] {
        DBounds b;
        b.add(to_dvec(bsp.models[0].mins));
        b.add(to_dvec(bsp.models[0].maxs));
        return b;
    }();
    const double reach = length(world.maxs - world.mins) + 512.0;

    LightGridParams params;
    params.world_bounds = world;
    params.threads = threads;
    int skipped = 0;
    collect_grid_lights(source, &params, &skipped);
    LightGridCallbacks cb;
    cb.point_solid = [&](DVec3 p) {
        const i32 c = bsp_leaf_contents(lit, p);
        if (c == q1::kContentsSolid || c == q1::kContentsSky) return true;
        return tracer.point_inside(p, gb::kContentsSolid);
    };
    cb.blocked = [&](DVec3 a, DVec3 b) { return tracer.blocked(a, b, gb::kContentsSolid); };
    cb.sees_sky = [&](DVec3 p, DVec3 dir) {
        const TraceResult r = tracer.trace(p, p + dir * reach, gb::kContentsSolid | gb::kContentsSky);
        return !r.hit || (r.contents & gb::kContentsSky) != 0;
    };
    cb.surface_light = [&](DVec3 a, DVec3 b, DVec3* rgb) { return light_point(lit, lit.head, a, b, rgb, 0); };
    LightGridResult grid = build_light_grid(params, cb);
    lumps->grid_header = grid.header;
    lumps->grid_cells = std::move(grid.cells);
    for (int k = 0; k < 3; ++k) st->grid_dims[k] = lumps->grid_header.dims[k];
    st->grid_solid_cells = grid.solid_cells;
}

// ---------------------------------------------------------------------------
// Write
// ---------------------------------------------------------------------------

// Puts the lumps together as a .gbsp file image and checks that the engine loads it.
std::vector<u8> write_gbsp(const Bsp2File& bsp, const ConvertOptions& options, const MaterialTable& materials,
                           const GbspLumps& lumps, ConvertStats* st) {
    st->planes = lumps.planes.planes().size();
    st->materials = materials.materials().size();
    st->has_rgb = bsp.has_rgb;
    grim::GbspWriter w;
    u32 flags = gb::kHeaderFromBridge;
    if (lumps.has_vis) flags |= gb::kHeaderHasVis;
    if (bsp.has_rgb) flags |= gb::kHeaderHasColorLight;
    w.set_flags(flags);
    w.set_source(options.name, bsp.checksum);
    w.set_entities(lumps.ent_text);
    w.set_planes(lumps.planes.planes());
    w.set_materials(materials.materials());
    w.set_vertices(lumps.vertices);
    w.set_indices(lumps.indices);
    w.set_faces(lumps.faces);
    w.set_nodes(lumps.nodes);
    w.set_leafs(lumps.leafs);
    w.set_leaf_faces(bsp.marksurfaces);
    if (lumps.has_vis) w.set_visibility_rows(lumps.num_clusters, lumps.rows);
    w.set_models(lumps.models);
    w.set_brushes(lumps.brushes);
    w.set_brush_sides(lumps.sides);
    w.set_lightmap_pages(lumps.out_pages);
    w.set_lightmaps(lumps.lightmaps);
    if (options.light_grid && !lumps.grid_cells.empty()) w.set_light_grid(lumps.grid_header, lumps.grid_cells);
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
    return std::vector<u8>(file.begin(), file.end());
}

// Bakes the NavMesh lump from the written map's collision and puts it into the file.
void add_navmesh(const NavBakeOptions& nav, ConvertResult* result) {
    grim::BspMap map;
    const grim::Status loaded =
        map.load(grim::Span<const u8>(result->file.data(), result->file.size()), grim::MemTag::Tools);
    if (!loaded) fail("%s", loaded.error().message);
    const NavBakeResult r = bake_navmesh(map, nav);
    result->stats.nav_polys = r.polys;
    result->stats.nav_reachable_polys = r.reachable_polys;
    result->stats.nav_spawns_off_mesh = r.spawns_off_mesh;
    if (r.lump.empty()) {
        warn("navmesh: nothing walkable; the map has no navmesh");
        return;
    }
    if (r.spawns_off_mesh > 0) warn("navmesh: %zu spawn point(s) have no walkable floor below them", r.spawns_off_mesh);
    result->file = gbsp_with_lump(result->file, gb::kLumpNavMesh, r.lump);
}

}  // namespace

ConvertResult convert_bsp(const Bsp2File& bsp, const MapFile& source, const MaterialDb& material_db,
                          const ConvertOptions& options) {
    ConvertResult result;
    ConvertStats* st = &result.stats;
    reject_custom_lightmap_lumps(bsp);

    // What the map and the BSP say, before anything is written.
    const SubModels sub = pair_sub_models(bsp, source, material_db, st);
    MaterialTable materials(bsp, material_db, options);
    FacePlan plan = plan_faces(bsp, options.page_size, &materials);

    // The output, lump by lump. The order is part of the result: the steps share one plane table,
    // and a plane's index is the order in which it was first added.
    GbspLumps lumps;
    emit_faces(bsp, sub, &materials, &plan, &lumps, st);
    const WorldTree tree = build_world_tree(bsp, &lumps, st);
    build_pvs(bsp, tree, &lumps, st);
    build_models(bsp, sub, &lumps, st);
    lumps.ent_text = entity_text(source, sub);
    if (options.light_grid) {
        const LitWorld lit{bsp, plan.face_light, tree.head};
        add_light_grid(lit, source, sub.col, options.threads, &lumps, st);
    }
    result.file = write_gbsp(bsp, options, materials, lumps, st);
    if (options.nav) add_navmesh(*options.nav, &result);
    return result;
}

}  // namespace grimc

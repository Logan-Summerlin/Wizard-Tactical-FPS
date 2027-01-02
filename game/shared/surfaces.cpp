// Brush surface mapping.
#include "game/shared/surfaces.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/shared/builtin_defs.h"

namespace game {

grim::Status SurfaceTable::parse(std::string_view text, const char* source_name) {
    count_ = 0;
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& node : doc.root().children()) {
        if (node.key != "surface") continue;
        const std::string_view name = node.value(0);
        if (name.empty() || name.size() >= 32 || find(name) != 0) continue;
        if (count_ >= kMaxSurfaceTypes) {
            grim::log_warn("%s: more than %u surface types, the rest are ignored", source_name, kMaxSurfaceTypes);
            break;
        }
        names_[count_++].assign(name);
        // The keys other modules read: footsteps (cl_footsteps.cpp), penetration (PenetrationTable).
        for (const grim::GdfNode& c : node.children()) {
            static constexpr std::string_view kKeys[] = {"footsteps", "footstep_pitch", "footstep_volume", "land_sound",
                                                         "penetration"};
            if (std::find(std::begin(kKeys), std::end(kKeys), c.key) == std::end(kKeys))
                grim::gdf_warn_unknown_key(source_name, c, "surface");
        }
    }
    return {};
}

void SurfaceTable::load_builtin() {
    const grim::Status st = parse(builtin_surfaces_gdf(), "surfaces.gdf (built-in)");
    GRIM_ASSERT(st.ok());
}

u8 SurfaceTable::find(std::string_view name) const {
    for (u32 i = 0; i < count_; ++i) {
        if (names_[i].view() == name) return static_cast<u8>(i + 1);
    }
    return 0;
}

namespace {

// A face lies on a brush side when their planes are this close.
constexpr f32 kSamePlaneDist = 0.05f;

bool same_plane(const grim::gbsp::Plane& a, const grim::gbsp::Plane& b) {
    return std::fabs(a.normal[0] - b.normal[0]) < 1e-3f && std::fabs(a.normal[1] - b.normal[1]) < 1e-3f &&
           std::fabs(a.normal[2] - b.normal[2]) < 1e-3f && std::fabs(a.dist - b.dist) < kSamePlaneDist;
}

bool overlaps(const grim::gbsp::Face& f, const grim::gbsp::Brush& b) {
    constexpr f32 kSlack = 0.5f;  // units of tolerance around the brush bounds
    for (int i = 0; i < 3; ++i) {
        if (f.maxs[i] < b.mins[i] - kSlack || f.mins[i] > b.maxs[i] + kSlack) return false;
    }
    return true;
}

u8 material_surface(const grim::GdfDocument* materials, const SurfaceTable& surfaces, std::string_view material) {
    if (!materials) return 0;
    for (const grim::GdfNode& node : materials->root().children()) {
        if (node.key != "material") continue;
        if (!grim::str_iequal(node.value(0), material)) continue;
        return surfaces.find(node.get_str("surface"));
    }
    return 0;
}

}  // namespace

void compute_brush_surfaces(const grim::BspMap& map, const grim::GdfDocument* materials, const SurfaceTable& surfaces,
                            grim::Array<u8>& out) {
    const auto brushes = map.brushes();
    const auto sides = map.brush_sides();
    const auto planes = map.planes();
    const auto faces = map.faces();
    const auto mats = map.materials();
    const auto models = map.models();
    out.clear();
    out.resize(brushes.size(), 0);

    // Surface per material (resolved once).
    grim::Array<u8> mat_surface(grim::MemTag::Temp);
    mat_surface.resize(mats.size(), 0);
    for (usize i = 0; i < mats.size(); ++i) {
        char name[65] = {};
        usize len = 0;
        while (len < 64 && mats[i].name[len]) ++len;
        grim::str_copy(name, sizeof(name), std::string_view(mats[i].name, len));
        std::string_view n(name);
        if (!n.empty() && n[0] == '*') n.remove_prefix(1);  // liquids: "*water1" -> material "water1"
        u8 s = material_surface(materials, surfaces, name);
        if (s == 0) s = material_surface(materials, surfaces, n);
        mat_surface[i] = s;
    }

    // The faces of a model by plane distance: a side looks only at the faces within same_plane's tolerance.
    struct FaceRef {
        f32 dist;
        u32 face;
    };
    grim::Array<FaceRef> refs(grim::MemTag::Temp);
    for (const grim::gbsp::Model& model : models) {
        refs.clear();
        for (u32 fi = model.first_face; fi < model.first_face + model.num_faces && fi < faces.size(); ++fi) {
            const grim::gbsp::Face& face = faces[fi];
            if (face.plane >= planes.size() || face.material >= mats.size() || !mat_surface[face.material]) continue;
            refs.push_back({planes[face.plane].dist, fi});
        }
        std::sort(refs.begin(), refs.end(), [](const FaceRef& a, const FaceRef& b) { return a.dist < b.dist; });
        for (u32 bi = model.first_brush; bi < model.first_brush + model.num_brushes && bi < brushes.size(); ++bi) {
            const grim::gbsp::Brush& brush = brushes[bi];
            u8 best = 0;
            bool best_is_top = false;
            for (u32 si = brush.first_side; si < brush.first_side + brush.num_sides && si < sides.size(); ++si) {
                const grim::gbsp::BrushSide& side = sides[si];
                if ((side.flags & grim::gbsp::kSideBevel) || side.plane >= planes.size()) continue;
                const grim::gbsp::Plane& plane = planes[side.plane];
                const bool top = plane.normal[2] >= 0.7f;
                if (best != 0 && (best_is_top || !top)) continue;
                const FaceRef* it = std::lower_bound(refs.begin(), refs.end(), plane.dist - kSamePlaneDist,
                                                     [](const FaceRef& a, f32 d) { return a.dist < d; });
                u32 found = 0xFFFFFFFFu;
                for (; it != refs.end() && it->dist <= plane.dist + kSamePlaneDist; ++it) {
                    if (it->face >= found) continue;
                    const grim::gbsp::Face& face = faces[it->face];
                    if (same_plane(planes[face.plane], plane) && overlaps(face, brush)) found = it->face;
                }
                if (found == 0xFFFFFFFFu) continue;
                best = mat_surface[faces[found].material];
                best_is_top = top;
            }
            out[bi] = best;
        }
    }
}

void compute_alpha_tested_brushes(const grim::BspMap& map, grim::Array<u8>& out) {
    const auto brushes = map.brushes();
    const auto sides = map.brush_sides();
    const auto planes = map.planes();
    out.clear();
    out.resize(brushes.size(), 0);
    const auto on_brush = [&](const grim::gbsp::Face& face, const grim::gbsp::Brush& brush) {
        if (!overlaps(face, brush)) return false;
        return std::ranges::any_of(sides.subspan(brush.first_side, brush.num_sides), [&](const auto& side) {
            return !(side.flags & grim::gbsp::kSideBevel) && same_plane(planes[side.plane], planes[face.plane]);
        });
    };
    for (const grim::gbsp::Model& model : map.models()) {
        for (const grim::gbsp::Face& face : map.faces().subspan(model.first_face, model.num_faces)) {
            const bool alpha = (face.flags & grim::gbsp::kFaceAlphaTest) ||
                               (map.materials()[face.material].flags & grim::gbsp::kMatAlphaTest);
            if (!alpha) continue;
            for (u32 bi = model.first_brush; bi < model.first_brush + model.num_brushes; ++bi) {
                if (!out[bi] && on_brush(face, brushes[bi])) out[bi] = 1;
            }
        }
    }
}

}  // namespace game

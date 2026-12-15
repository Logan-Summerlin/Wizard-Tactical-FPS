// Collision brushes rebuilt from the .map source: polytopes, bevel planes and contents (see map_brushes.h).
#include "tools/grimc/map_brushes.h"

#include <set>

#include "engine/formats/gbsp.h"

namespace grimc {

namespace {

using namespace grim::gbsp;

enum class FaceKind { Solid, Sky, Liquid, Clip, MonsterClip, Skip, Hint, Origin };

FaceKind face_kind(const std::string& texture, const MaterialDb& db) {
    if (const MaterialDef* def = db.find(texture)) {
        const std::string& c = def->contents;
        if (c == "playerclip" || c == "clip") return FaceKind::Clip;
        if (c == "monsterclip") return FaceKind::MonsterClip;
        if (c == "skip") return FaceKind::Skip;
        if (c == "hint") return FaceKind::Hint;
        if (c == "origin") return FaceKind::Origin;
        if (c == "sky") return FaceKind::Sky;
        if (c == "water" || c == "slime" || c == "lava" || c == "liquid") return FaceKind::Liquid;
        if (c == "solid" || c == "trigger") return FaceKind::Solid;
    }
    const std::string n = to_lower(texture);
    if (is_sky_texture(n)) return FaceKind::Sky;
    if (is_liquid_texture(n)) return FaceKind::Liquid;
    if (n == "clip") return FaceKind::Clip;
    if (n == "skip") return FaceKind::Skip;
    if (n == "hint") return FaceKind::Hint;
    if (n == "origin") return FaceKind::Origin;
    return FaceKind::Solid;  // includes nodraw and trigger on world brushes
}

std::vector<DVec3> base_winding(const DPlane& p) {
    constexpr double kSize = 262144.0;
    const DVec3 n = p.normal;
    DVec3 up = (std::fabs(n.z) > std::fabs(n.x) && std::fabs(n.z) > std::fabs(n.y)) ? DVec3(1, 0, 0) : DVec3(0, 0, 1);
    up = normalize(up - n * dot(up, n));
    const DVec3 right = cross(up, n);
    const DVec3 org = n * p.dist;
    return {org - right * kSize + up * kSize, org + right * kSize + up * kSize, org + right * kSize - up * kSize,
            org - right * kSize - up * kSize};
}

// Keeps the part of the winding behind the plane (distance <= eps).
std::vector<DVec3> clip_back(const std::vector<DVec3>& w, const DPlane& p, double eps = 1e-5) {
    std::vector<DVec3> out;
    const size_t n = w.size();
    if (n == 0) return out;
    std::vector<double> d(n);
    bool any_front = false, any_back = false;
    for (size_t i = 0; i < n; ++i) {
        d[i] = p.distance(w[i]);
        if (d[i] > eps) any_front = true;
        if (d[i] < -eps) any_back = true;
    }
    if (!any_front) return w;
    if (!any_back) return out;
    for (size_t i = 0; i < n; ++i) {
        const DVec3& a = w[i];
        const DVec3& b = w[(i + 1) % n];
        const double da = d[i], db = d[(i + 1) % n];
        if (da <= eps) out.push_back(a);
        if ((da > eps && db < -eps) || (da < -eps && db > eps)) {
            const double t = da / (da - db);
            out.push_back(a + (b - a) * t);
        }
    }
    return out;
}

double snap_coord(double v) {
    const double r = std::round(v);
    return std::fabs(v - r) < 1e-3 ? r : v;
}

bool same_plane(const DPlane& a, const DPlane& b) {
    return std::fabs(a.normal.x - b.normal.x) < 1e-6 && std::fabs(a.normal.y - b.normal.y) < 1e-6 &&
           std::fabs(a.normal.z - b.normal.z) < 1e-6 && std::fabs(a.dist - b.dist) < 1e-3;
}

}  // namespace

EntityRole entity_role(const MapEntity& e, size_t index) {
    if (index == 0) return EntityRole::World;
    if (e.brushes.empty()) return EntityRole::Point;
    const std::string c = e.classname();
    if (c == "func_group" || c == "func_detail" || starts_with(c, "func_detail_")) return EntityRole::MergedIntoWorld;
    return EntityRole::SubModel;
}

bool build_brush_polytope(const std::vector<DPlane>& planes, std::vector<DPlane>* faces, DBounds* bounds) {
    faces->clear();
    *bounds = DBounds();
    std::vector<DVec3> points;
    for (size_t i = 0; i < planes.size(); ++i) {
        std::vector<DVec3> w = base_winding(planes[i]);
        for (size_t j = 0; j < planes.size() && w.size() >= 3; ++j) {
            if (j != i) w = clip_back(w, planes[j]);
        }
        if (w.size() < 3) continue;
        // Discard slivers: a face needs some area.
        double area2 = 0.0;
        for (size_t k = 1; k + 1 < w.size(); ++k) area2 += length(cross(w[k] - w[0], w[k + 1] - w[0]));
        if (area2 < 1e-3) continue;
        faces->push_back(planes[i]);
        for (const DVec3& p : w) points.push_back(p);
    }
    if (faces->size() < 4) return false;
    for (const DVec3& p : points) bounds->add(DVec3(snap_coord(p.x), snap_coord(p.y), snap_coord(p.z)));
    // Thickness along every face normal.
    for (const DPlane& f : *faces) {
        double deepest = 0.0;
        for (const DVec3& p : points) deepest = std::min(deepest, f.distance(p));
        if (deepest > -0.01) return false;
    }
    for (int k = 0; k < 3; ++k) {
        if (bounds->maxs[k] - bounds->mins[k] < 0.01) return false;
    }
    return true;
}

int add_axial_bevels(CollisionBrush& brush) {
    int added = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (int sign = -1; sign <= 1; sign += 2) {
            bool present = false;
            for (const CollisionSide& s : brush.sides) {
                if (s.plane.normal[axis] == static_cast<double>(sign)) {
                    present = true;
                    break;
                }
            }
            if (present) continue;
            CollisionSide bevel;
            bevel.plane.normal = DVec3();
            bevel.plane.normal[axis] = sign;
            bevel.plane.dist = sign > 0 ? brush.bounds.maxs[axis] : -brush.bounds.mins[axis];
            if (bevel.plane.dist == 0.0) bevel.plane.dist = 0.0;
            bevel.bevel = true;
            brush.sides.push_back(bevel);
            ++added;
        }
    }
    return added;
}

u32 brush_texture_contents(const MapBrush& brush, const MaterialDb& materials, bool* is_origin) {
    *is_origin = false;
    int counted = 0, origin = 0, liquid = 0, clip = 0, monster = 0;
    bool sky = false;
    std::string first_liquid;
    for (const MapFace& f : brush.faces) {
        const FaceKind k = face_kind(f.texture, materials);
        if (k == FaceKind::Skip || k == FaceKind::Hint) continue;
        ++counted;
        switch (k) {
            case FaceKind::Origin: ++origin; break;
            case FaceKind::Sky: sky = true; break;
            case FaceKind::Liquid:
                if (first_liquid.empty()) first_liquid = f.texture;
                ++liquid;
                break;
            case FaceKind::Clip: ++clip; break;
            case FaceKind::MonsterClip: ++monster; break;
            default: break;
        }
    }
    if (counted == 0) return 0;  // hint / skip only
    if (origin == counted) {
        *is_origin = true;
        return 0;
    }
    if (sky) return kContentsSolid | kContentsSky;
    if (liquid == counted) return liquid_contents(first_liquid);
    if (clip == counted) return kContentsPlayerClip;
    if (monster == counted) return kContentsMonsterClip;
    if (clip + monster == counted) return kContentsPlayerClip | kContentsMonsterClip;
    return kContentsSolid;
}

CollisionBuild build_collision(const MapFile& map, const MaterialDb& materials) {
    CollisionBuild out;
    out.models.emplace_back();
    out.models[0].entity = 0;
    out.models[0].classname = map.entities.empty() ? "worldspawn" : map.entities[0].classname();
    std::set<std::string> unknown_warned;

    for (size_t ei = 0; ei < map.entities.size(); ++ei) {
        const MapEntity& e = map.entities[ei];
        const EntityRole role = entity_role(e, ei);
        if (role == EntityRole::Point) continue;
        const std::string cls = e.classname();
        CollisionModel* model = out.models.data();
        if (role == EntityRole::SubModel) {
            out.models.emplace_back();
            model = &out.models.back();
            model->entity = static_cast<int>(ei);
            model->classname = cls;
        }

        // Entity-level contents override (0 = use the texture rule).
        u32 entity_contents = 0;
        bool no_collision = false;
        bool detail = false;
        if (cls == "func_detail_illusionary" || cls == "func_illusionary" || cls == "env_fog_volume") {
            no_collision = true;
        } else if (cls == "func_detail" || starts_with(cls, "func_detail_")) {
            detail = true;
        } else if (cls == "func_ladder" || cls == "func_ivy") {
            entity_contents = kContentsLadder;
        } else if (cls == "func_water") {
            entity_contents = kContentsWater;
        } else if (starts_with(cls, "trigger_")) {
            entity_contents = kContentsTrigger;
        } else if (cls == "func_nexus") {
            entity_contents = kContentsNexus;
        } else if (cls == "func_buyzone") {
            entity_contents = kContentsBuyZone;
        } else if (role == EntityRole::SubModel && cls != "func_door" && cls != "func_plat" && cls != "func_wall" &&
                   cls != "func_breakable" && cls != "func_portcullis" && cls != "func_train" && cls != "func_button" &&
                   cls != "func_rotating") {
            if (unknown_warned.insert(cls).second) {
                warn("brush entity class '%s' has no collision rule; brushes collide by texture", cls.c_str());
            }
        }

        for (size_t bi = 0; bi < e.brushes.size(); ++bi) {
            const MapBrush& mb = e.brushes[bi];
            ++out.source_brushes;
            std::vector<DPlane> planes;
            bool bad = false;
            for (const MapFace& f : mb.faces) {
                DPlane p = f.plane();
                if (length(p.normal) < 0.5) {
                    bad = true;
                    break;
                }
                p = snap_plane(p);
                bool dup = false;
                for (const DPlane& q : planes) dup = dup || same_plane(p, q);
                if (!dup) planes.push_back(p);
            }
            CollisionBrush cb;
            cb.entity = static_cast<int>(ei);
            cb.brush = static_cast<int>(bi);
            cb.line = mb.line;
            std::vector<DPlane> faces;
            if (bad || !build_brush_polytope(planes, &faces, &cb.bounds)) {
                ++out.degenerate;
                warn("%s:%d: entity %zu (%s) brush %zu is degenerate; skipped", map.source_name.c_str(), mb.line, ei,
                     cls.c_str(), bi);
                continue;
            }
            model->source_bounds.add(cb.bounds);
            bool is_origin = false;
            const u32 tex_contents = brush_texture_contents(mb, materials, &is_origin);
            if (is_origin) {
                model->has_origin = true;
                model->origin = cb.bounds.center();
                ++out.excluded;
                continue;
            }
            u32 contents = 0;
            if (no_collision || tex_contents == 0) {
                contents = 0;
            } else if (entity_contents == kContentsWater) {
                contents =
                    (tex_contents & (kContentsWater | kContentsSlime | kContentsLava)) ? tex_contents : kContentsWater;
            } else if (entity_contents != 0) {
                contents = entity_contents;
            } else {
                contents = tex_contents;
                if (detail && (contents & (kContentsSolid | kContentsPlayerClip | kContentsMonsterClip))) {
                    contents |= kContentsDetail;
                }
            }
            if (contents == 0) {
                ++out.excluded;
                continue;
            }
            cb.contents = contents;
            for (const DPlane& p : faces) cb.sides.push_back(CollisionSide{p, false});
            out.bevels += add_axial_bevels(cb);
            model->brushes.push_back(std::move(cb));
        }
    }
    return out;
}

}  // namespace grimc

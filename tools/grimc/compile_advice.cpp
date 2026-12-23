// The usual compile failures, explained (see compile_advice.h).
#include "tools/grimc/compile_advice.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "engine/formats/gbsp.h"

namespace grimc {

namespace {

namespace gb = grim::gbsp;

constexpr double kLightNudge = 2.0;     // the light tool moves a light at most this far out of a brush
constexpr double kFaceReach = 4.0;      // u from a reported lightmap point to its brush
constexpr double kPortalReach = 16.0;   // u from a reported portal to the brushes that meet there
constexpr double kStyleReach = 1500.0;  // u within which a light can matter on a face

std::string point_text(DVec3 p) { return format("(%.0f %.0f %.0f)", p.x, p.y, p.z); }

// The three numbers after `lead` in `text`.
bool point_after(const std::string& text, const char* lead, DVec3* out) {
    const size_t at = text.find(lead);
    if (at == std::string::npos) return false;
    return std::sscanf(text.c_str() + at + std::string(lead).size(), " (%lf %lf %lf", &out->x, &out->y, &out->z) == 3 ||
           std::sscanf(text.c_str() + at + std::string(lead).size(), " %lf %lf %lf", &out->x, &out->y, &out->z) == 3;
}

// How far p is outside the brush (negative: inside, by the distance to the nearest side).
double distance_outside(const CollisionBrush& b, DVec3 p) {
    double far = -1e300;
    for (const CollisionSide& s : b.sides) far = std::max(far, s.plane.distance(p));
    return far;
}

bool is_solid(const CollisionBrush& b) { return (b.contents & gb::kContentsSolid) != 0; }

bool origin_of(const MapEntity& e, DVec3* out) {
    double v[3] = {};
    if (!parse_doubles(e.get("origin"), v, 3)) return false;
    *out = DVec3(v[0], v[1], v[2]);
    return true;
}

}  // namespace

CompileAdvice::CompileAdvice(const MapFile& map, const MaterialDb& materials)
    : map_(map), collision_(build_collision(map, materials)) {}

std::string CompileAdvice::brush_at(DVec3 p, double reach) const {
    const CollisionBrush* best = nullptr;
    double nearest = reach;
    for (const CollisionModel& model : collision_.models) {
        for (const CollisionBrush& b : model.brushes) {
            if (!is_solid(b)) continue;
            const double d = distance_outside(b, p);
            if (d > nearest || (best && d == nearest)) continue;
            best = &b;
            nearest = d;
        }
    }
    if (!best) return {};
    const MapEntity& e = map_.entities[static_cast<size_t>(best->entity)];
    const MapBrush& source = e.brushes[static_cast<size_t>(best->brush)];
    return "brush " + point_text(best->bounds.mins) + "-" + point_text(best->bounds.maxs) + " " +
           source.faces.front().texture + " of " + e.classname() + ", line " + std::to_string(source.line);
}

std::vector<std::string> CompileAdvice::lights_in_solid() const {
    const auto inside = [this](DVec3 p) {
        const std::vector<CollisionBrush>& world = collision_.models[0].brushes;
        return std::any_of(world.begin(), world.end(),
                           [p](const CollisionBrush& b) { return is_solid(b) && distance_outside(b, p) < 0; });
    };
    std::vector<std::string> out;
    for (const MapEntity& e : map_.entities) {
        DVec3 p;
        const std::string classname = e.classname();
        if ((classname != "light" && classname != "light_spot") || !origin_of(e, &p) || !inside(p)) continue;
        bool free = false;  // the light tool tries a step along each axis
        for (int axis = 0; axis < 3 && !free; ++axis) {
            DVec3 step;
            step[axis] = kLightNudge;
            free = !inside(p + step) || !inside(p - step);
        }
        if (free) continue;
        out.push_back(classname + " at " + point_text(p) + " (line " + std::to_string(e.line) + ") is inside " +
                      brush_at(p, 0) + ": move it into the open");
    }
    return out;
}

std::string CompileAdvice::light_styles_near(DVec3 p) const {
    std::map<int, double> nearest;  // style -> distance of its nearest light
    for (const MapEntity& e : map_.entities) {
        DVec3 at;
        if (!starts_with(e.classname(), "light") || !origin_of(e, &at)) continue;
        const double d = length(at - p);
        if (d > kStyleReach) continue;
        int style = 0;
        parse_int(e.get("style", "0"), &style);
        const auto [it, added] = nearest.try_emplace(style, d);
        if (!added) it->second = std::min(it->second, d);
    }
    std::string out;
    for (const auto& [style, d] : nearest) {
        out += format("%s%d (%.0f u)", out.empty() ? "" : ", ", style, d);
    }
    return out;
}

std::string CompileAdvice::explain_one(const std::string& warning) const {
    DVec3 p;
    if (point_after(warning, "lightmap point near", &p)) {
        const std::string brush = brush_at(p, kFaceReach);
        return "too many light styles on " + (brush.empty() ? "a face near " + point_text(p) : brush) +
               ": a face holds the steady light (style 0) and three others; the nearest light of each style here: " +
               light_styles_near(p) + ". Give lights that shine into one room the same style, or cut the face";
    }
    if (point_after(warning, "couldn't nudge light in solid at", &p)) {
        const std::string brush = brush_at(p, kFaceReach);
        return "a light is inside " + (brush.empty() ? std::string("something solid") : brush) + ", at " +
               point_text(p) + ": move it into the open";
    }
    if (point_after(warning, "CutNodePortals_r near", &p)) {
        const std::string brush = brush_at(p, kPortalReach);
        return "a sliver at " + point_text(p) + (brush.empty() ? std::string() : " beside " + brush) +
               ": two brush sides nearly meet there. Put their corners on the grid, or make a sloped or round "
               "brush func_detail";
    }
    return warning;
}

std::vector<std::string> CompileAdvice::explain(const std::vector<std::string>& warnings) const {
    std::vector<std::string> out;
    std::set<std::string> told;  // up to the ':' of the reason: one line per brush
    for (const std::string& w : warnings) {
        const std::string text = explain_one(w);
        if (text != w && !told.insert(text.substr(0, text.find(": "))).second) continue;
        out.push_back(text);
    }
    return out;
}

std::string CompileAdvice::explain_leak(const std::string& qbsp_output, const std::string& pointfile) const {
    DBounds bounds;
    for (const CollisionBrush& b : collision_.models[0].brushes) {
        if (is_solid(b) && !(b.contents & gb::kContentsDetail)) bounds.add(b.bounds);
    }
    std::string out;
    DVec3 p;
    if (point_after(qbsp_output, "Reached occupant at", &p)) {
        out = "the void reaches the entity at " + point_text(p);
        for (const MapEntity& e : map_.entities) {
            DVec3 at;
            if (!origin_of(e, &at) || length(at - p) > 1.0) continue;
            out = "the void reaches the " + e.classname() + " at " + point_text(p) + ", line " + std::to_string(e.line);
            break;
        }
        if (!bounds.contains(p)) return out + ", which stands outside the walls";
    }
    // The way leads from the entity into the void: the hole is near where it leaves the bounds.
    for (size_t start = 0; start < pointfile.size();) {
        const size_t end = std::min(pointfile.find('\n', start), pointfile.size());
        double v[3] = {};
        if (parse_doubles(trim_view(std::string_view(pointfile).substr(start, end - start)), v, 3)) {
            const DVec3 q(v[0], v[1], v[2]);
            if (!bounds.contains(q)) return out + "; the way out leaves the map near " + point_text(q);
        }
        start = end + 1;
    }
    return out;
}

}  // namespace grimc

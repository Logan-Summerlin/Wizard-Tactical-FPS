// route.gdf parser (docs/design/game.md 11).
#include "game/shared/route.h"

#include "engine/core/gdf.h"
#include "engine/core/string_util.h"

namespace game {

grim::Status RouteSet::parse(std::string_view text, const char* source_name) {
    count_ = 0;
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& node : doc.root().children()) {
        if (node.key != "route") continue;
        const std::string_view name = node.value(0);
        if (name.empty() || name.size() >= 32) {
            return grim::make_error(grim::ErrorCode::Corrupt, "%s:%u: route name missing or too long", source_name,
                                    node.line);
        }
        if (find(name)) {
            return grim::make_error(grim::ErrorCode::Corrupt, "%s:%u: duplicate route '%.*s'", source_name, node.line,
                                    static_cast<int>(name.size()), name.data());
        }
        if (count_ >= kMaxRoutes) {
            return grim::make_error(grim::ErrorCode::LimitExceeded, "%s:%u: more than %u routes", source_name, node.line,
                                    kMaxRoutes);
        }
        Route& r = routes_[count_];
        r = Route{};
        r.name.assign(name);
        r.description.assign(node.get_str("description"));
        r.item.assign(node.get_str("item"));
        r.loop = node.get_bool("loop", false);
        for (const grim::GdfNode& pt : node.children()) {
            if (pt.key != "point") continue;
            if (r.count >= kMaxRoutePoints) {
                return grim::make_error(grim::ErrorCode::LimitExceeded, "%s:%u: more than %u points", source_name,
                                        pt.line, kMaxRoutePoints);
            }
            RoutePoint& p = r.points[r.count];
            p = RoutePoint{};
            f32 xyz[3];
            for (int i = 0; i < 3; ++i) {
                if (!grim::parse_f32(pt.value(static_cast<usize>(i)), &xyz[i]) || !(xyz[i] > -1e6f && xyz[i] < 1e6f)) {
                    return grim::make_error(grim::ErrorCode::Corrupt, "%s:%u: point needs x y z", source_name, pt.line);
                }
            }
            p.pos = Vec3(xyz[0], xyz[1], xyz[2]);
            usize next = 3;
            f32 radius = 0.0f;
            if (pt.value_count() > 3 && grim::parse_f32(pt.value(3), &radius)) {
                if (!(radius >= 4.0f && radius <= 4096.0f)) {
                    return grim::make_error(grim::ErrorCode::Corrupt, "%s:%u: radius %g out of range [4, 4096]",
                                            source_name, pt.line, static_cast<double>(radius));
                }
                p.radius = radius;
                next = 4;
            }
            for (usize i = next; i < pt.value_count(); ++i) {
                const std::string_view f = pt.value(i);
                if (f == "run") {
                    p.flags |= kRouteRun;
                } else if (f == "jump") {
                    p.flags |= kRouteJump;
                } else if (f == "crouch") {
                    p.flags |= kRouteCrouch;
                } else if (f == "walk") {
                    p.flags |= kRouteWalk;
                } else if (f == "precise") {
                    p.flags |= kRoutePrecise;
                } else {
                    return grim::make_error(grim::ErrorCode::Corrupt, "%s:%u: unknown point flag '%.*s'", source_name,
                                            pt.line, static_cast<int>(f.size()), f.data());
                }
            }
            ++r.count;
        }
        if (r.count < 2) {
            return grim::make_error(grim::ErrorCode::Corrupt, "%s:%u: route '%s' needs at least 2 points", source_name,
                                    node.line, r.name.c_str());
        }
        ++count_;
    }
    return {};
}

const Route* RouteSet::find(std::string_view name) const {
    for (u32 i = 0; i < count_; ++i) {
        if (grim::str_iequal(routes_[i].name.view(), name)) return &routes_[i];
    }
    return nullptr;
}

}  // namespace game

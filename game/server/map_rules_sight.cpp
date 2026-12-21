// The map rules that trace sight or measure the play space (map_rules.h): MapSight (what a
// player sees through), the longest sightline and the long lanes, the playable envelope, and
// spawn sight (between the buy zones; from a spawn to where the enemy is in the first seconds).
#include <cmath>

#include "engine/collision/collision.h"
#include "engine/core/string_util.h"
#include "game/server/map_rules.h"
#include "game/server/map_rules_sight.h"

namespace game {

namespace {

namespace gb = grim::gbsp;

constexpr f32 kSpawnAboveFloor = 40.0f;   // SpawnPoint::origin is the hull centre, this far above the floor
constexpr u32 kMaxSeeThroughLayers = 32;  // see-through brushes one sight line may cross
constexpr f32 kSeeThroughStep = 1.0f;     // a sight line resumes this far inside a see-through brush
constexpr u32 kMaxSightPoints = 1200;     // polygon centres the sightline rule samples
constexpr u32 kMaxLanes = 16;             // long lanes counted (the limit is far lower)
constexpr u32 kMaxTeamEyes = 256;         // spawn points plus buy-zone samples per team
constexpr u32 kMaxZoneEyes = 128;         // samples of one buy zone (the grid widens past it)
constexpr u32 kMaxEarlyPoints = 1024;     // places one team reaches in the first seconds

// ---- What a player sees through --------------------------------------------------------------

bool face_on_brush(const grim::BspMap& bsp, const gb::Face& f, const gb::Brush& b) {
    constexpr f32 kSlack = 0.5f;
    for (int i = 0; i < 3; ++i) {
        if (f.maxs[i] < b.mins[i] - kSlack || f.mins[i] > b.maxs[i] + kSlack) return false;
    }
    const gb::Plane& fp = bsp.planes()[f.plane];
    for (u32 s = b.first_side; s < b.first_side + b.num_sides && s < bsp.brush_sides().size(); ++s) {
        const gb::BrushSide& side = bsp.brush_sides()[s];
        if ((side.flags & gb::kSideBevel) || side.plane >= bsp.planes().size()) continue;
        const gb::Plane& p = bsp.planes()[side.plane];
        if (std::fabs(p.normal[0] - fp.normal[0]) < 1e-3f && std::fabs(p.normal[1] - fp.normal[1]) < 1e-3f &&
            std::fabs(p.normal[2] - fp.normal[2]) < 1e-3f && std::fabs(p.dist - fp.dist) < 0.05f) {
            return true;
        }
    }
    return false;
}

// Brushes with an alpha-tested face ('{' textures): gratings, fences, leaded windows.
void mark_alpha_tested(const grim::BspMap& bsp, grim::Array<u8>& open) {
    for (const gb::Model& m : bsp.models()) {
        for (u32 fi = m.first_face; fi < m.first_face + m.num_faces && fi < bsp.faces().size(); ++fi) {
            const gb::Face& f = bsp.faces()[fi];
            const bool alpha =
                (f.flags & gb::kFaceAlphaTest) ||
                (f.material < bsp.materials().size() && (bsp.materials()[f.material].flags & gb::kMatAlphaTest));
            if (!alpha || f.plane >= bsp.planes().size()) continue;
            for (u32 bi = m.first_brush; bi < m.first_brush + m.num_brushes && bi < open.size(); ++bi) {
                if (!open[bi] && face_on_brush(bsp, f, bsp.brushes()[bi])) open[bi] = 1;
            }
        }
    }
}

// Brush entities a player sees through or can open at the start of a round (MapSight).
bool entity_see_through(const grim::EntityList& ents, u32 i) {
    const std::string_view cls = ents.classname(i);
    if (cls == "func_wall" || cls == "func_portcullis") return true;
    if (cls == "func_breakable") return ents.value_i32(i, "material", 0) == 1;  // Glass
    if (cls.substr(0, 9) != "func_door") return false;
    const bool starts_open = (ents.value_i32(i, "spawnflags", 0) & 1) != 0;
    const bool opens_when_hit = ents.value_i32(i, "health", 0) > 0;
    return starts_open || opens_when_hit || ents.value(i, "targetname").empty();
}

void mark_see_through_entities(const GameWorld& w, grim::Array<u8>& open) {
    const grim::EntityList& ents = w.map_entities();
    const auto models = w.bsp().models();
    for (u32 i = 0; i < ents.count(); ++i) {
        const i32 m = ents.model_index(i);
        if (m <= 0 || static_cast<usize>(m) >= models.size() || !entity_see_through(ents, i)) continue;
        const gb::Model& model = models[static_cast<usize>(m)];
        for (u32 bi = model.first_brush; bi < model.first_brush + model.num_brushes && bi < open.size(); ++bi) {
            open[bi] = 1;
        }
    }
}

// ---- Sample points ---------------------------------------------------------------------------

void append_xyz(grim::FixedString<160>& s, Vec3 p) {
    s.append_format("(%.0f %.0f %.0f)", static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z));
}

// Standing eyes over the playable polygons (those queries use: reachable from a spawn point),
// sampled with a stride on a mesh of more than `cap` polygons.
u32 playable_eyes(const grim::NavMesh& nav, f32 eye_height, Vec3* out, u32 cap) {
    const u32 n = nav.poly_count();
    const u32 stride = n > cap ? (n + cap - 1) / cap : 1;
    u32 count = 0;
    for (u32 i = 0; i < n && count < cap; i += stride) {
        if (nav.poly_usable(i)) out[count++] = nav.poly_center(i) + Vec3(0.0f, 0.0f, eye_height);
    }
    return count;
}

// A spawn point's standing eye: on the navmesh below it, else from its authored height.
Vec3 spawn_eye(const GameWorld& w, const SpawnPoint& sp, f32 eye_height) {
    Vec3 floor;
    if (!w.nav().find_nearest(sp.origin, Vec3(32.0f, 32.0f, 96.0f), &floor)) {
        floor = sp.origin - Vec3(0.0f, 0.0f, kSpawnAboveFloor);
    }
    return floor + Vec3(0.0f, 0.0f, eye_height);
}

struct TeamEyes {
    Vec3 eye[kMaxTeamEyes];
    u32 count = 0;
    u32 spawns = 0;  // the first `spawns` entries are spawn points
};

// Standing eyes on a grid inside one buy zone: at least `grid` apart, at most kMaxZoneEyes.
void add_zone_eyes(const GameWorld& w, const grim::Bounds& zone, const MapRuleLimits& lim, TeamEyes& out) {
    const Vec3 size = zone.size();
    if (size.x <= 0.0f || size.y <= 0.0f) return;
    const f32 step = std::fmax(lim.buy_zone_grid, std::sqrt(size.x * size.y / static_cast<f32>(kMaxZoneEyes)));
    // Cells of at least `step` spread evenly over the zone, a sample at each centre.
    const u32 nx = size.x > step ? static_cast<u32>(size.x / step) : 1u;
    const u32 ny = size.y > step ? static_cast<u32>(size.y / step) : 1u;
    for (u32 ix = 0; ix < nx; ++ix) {
        for (u32 iy = 0; iy < ny && out.count < kMaxTeamEyes; ++iy) {
            const f32 x = zone.mins.x + (static_cast<f32>(ix) + 0.5f) * size.x / static_cast<f32>(nx);
            const f32 y = zone.mins.y + (static_cast<f32>(iy) + 0.5f) * size.y / static_cast<f32>(ny);
            Vec3 floor;
            const Vec3 probe(x, y, zone.mins.z + kSpawnAboveFloor);
            if (!w.nav().find_nearest(probe, Vec3(step * 0.5f, step * 0.5f, 64.0f), &floor)) continue;
            if (floor.x < zone.mins.x || floor.x > zone.maxs.x || floor.y < zone.mins.y || floor.y > zone.maxs.y) {
                continue;
            }
            out.eye[out.count++] = floor + Vec3(0.0f, 0.0f, lim.eye_height);
        }
    }
}

// A team's spawn points, then samples of its buy zones.
void team_eyes(const GameWorld& w, u8 team, const MapRuleLimits& lim, TeamEyes& out) {
    for (u32 i = 0; i < w.spawn_point_count() && out.count < kMaxTeamEyes; ++i) {
        if (w.spawn_point(i).team == team) out.eye[out.count++] = spawn_eye(w, w.spawn_point(i), lim.eye_height);
    }
    out.spawns = out.count;
    const grim::EntityList& ents = w.map_entities();
    for (u32 i = 0; i < ents.count(); ++i) {
        if (ents.classname(i) != "func_buyzone" || ents.value_i32(i, "team", 0) != team) continue;
        const i32 m = ents.model_index(i);
        if (m > 0) add_zone_eyes(w, w.collision().model_world_bounds(static_cast<u32>(m)), lim, out);
    }
}

// Places `team` reaches within lim.early_reach_seconds of the freeze ending (direct navmesh
// paths at run speed from each of its spawn points, gates waiting), as standing eyes.
struct EarlyReach {
    Vec3 eye[kMaxEarlyPoints];
    f32 seconds[kMaxEarlyPoints];
    u32 count = 0;
};

void early_reach(const MapRouteContext& rc, u8 team, const MapRuleLimits& lim, EarlyReach& out) {
    const GameWorld& w = *rc.w;
    const grim::NavMesh& nav = w.nav();
    const f32 reach = lim.early_reach_seconds * lim.run_speed;
    for (u32 i = 0; i < nav.poly_count() && out.count < kMaxEarlyPoints; ++i) {
        if (!nav.poly_usable(i)) continue;
        const Vec3 c = nav.poly_center(i);
        f32 best = -1.0f;
        for (u32 s = 0; s < w.spawn_point_count(); ++s) {
            const SpawnPoint& sp = w.spawn_point(s);
            if (sp.team != team || grim::length(c - sp.origin) > reach + kSpawnAboveFloor) continue;
            const f32 t = map_direct_seconds(rc, sp.origin, c, lim.run_speed);
            if (t >= 0.0f && (best < 0.0f || t < best)) best = t;
        }
        if (best < 0.0f || best > lim.early_reach_seconds) continue;
        out.eye[out.count] = c + Vec3(0.0f, 0.0f, lim.eye_height);
        out.seconds[out.count++] = best;
    }
}

// ---- Sightlines --------------------------------------------------------------------------------

struct Lane {
    Vec3 a, b;
    f32 length = 0.0f;
};

struct SightlineScan {
    f32 longest = 0.0f;
    Vec3 from, to;
    Lane lanes[kMaxLanes];
    u32 lane_count = 0;
};

bool same_lane(const SightlineScan& s, Vec3 p, Vec3 q, f32 radius) {
    for (u32 i = 0; i < s.lane_count; ++i) {
        const Lane& l = s.lanes[i];
        const bool along = grim::length(p - l.a) <= radius && grim::length(q - l.b) <= radius;
        const bool across = grim::length(p - l.b) <= radius && grim::length(q - l.a) <= radius;
        if (along || across) return true;
    }
    return false;
}

// Every pair of eyes farther apart than lim.sightline_from: the longest clear one, and the
// distinct clear lanes longer than lim.lane_from (sight as spells fly: kMaskShot).
SightlineScan scan_sightlines(const GameWorld& w, const MapRuleLimits& lim, const Vec3* eyes, u32 count) {
    SightlineScan s;
    for (u32 i = 0; i < count; ++i) {
        for (u32 j = i + 1; j < count; ++j) {
            const f32 d = grim::length(eyes[j] - eyes[i]);
            if (d <= lim.sightline_from) continue;
            const bool lane = lim.lanes_rule && d > lim.lane_from && !same_lane(s, eyes[i], eyes[j], lim.lane_radius);
            if (d <= s.longest && !lane) continue;
            if (w.collision().trace(eyes[i], eyes[j], Vec3(), Vec3(), gb::kMaskShot).hit()) continue;
            if (d > s.longest) {
                s.longest = d;
                s.from = eyes[i];
                s.to = eyes[j];
            }
            if (lane && s.lane_count < kMaxLanes) s.lanes[s.lane_count++] = Lane{eyes[i], eyes[j], d};
        }
    }
    return s;
}

}  // namespace

// ---- MapSight ------------------------------------------------------------------------------------

MapSight::MapSight(const GameWorld& w) : w_(&w), open_(grim::MemTag::Temp) {
    open_.resize(w.bsp().brushes().size(), 0);
    mark_alpha_tested(w.bsp(), open_);
    mark_see_through_entities(w, open_);
}

bool MapSight::see_through(i32 brush) const {
    return brush >= 0 && static_cast<usize>(brush) < open_.size() && open_[static_cast<usize>(brush)] != 0;
}

bool MapSight::clear(Vec3 a, Vec3 b) const {
    const Vec3 d = b - a;
    const f32 len = grim::length(d);
    if (len <= 0.0f) return true;
    const Vec3 dir = d * (1.0f / len);
    Vec3 from = a;
    for (u32 layer = 0; layer < kMaxSeeThroughLayers; ++layer) {
        const grim::TraceResult tr = w_->collision().trace(from, b, Vec3(), Vec3(), gb::kMaskShot);
        if (!tr.hit()) return true;
        if (!see_through(tr.brush)) return false;
        from = tr.end_pos + dir * kSeeThroughStep;  // inside the brush: a trace starting there leaves it freely
        if (grim::dot(b - from, dir) <= 0.0f) return true;
    }
    return false;
}

// ---- The rule groups ----------------------------------------------------------------------------

void add_sightline_checks(MapRulesReport& r, const GameWorld& w, const MapRuleLimits& lim) {
    Vec3 eyes[kMaxSightPoints];
    const u32 count = playable_eyes(w.nav(), lim.eye_height, eyes, kMaxSightPoints);
    const SightlineScan s = scan_sightlines(w, lim, eyes, count);
    if (MapRuleCheck* c = r.add("longest_sightline_u", s.longest, 0.0f, lim.max_sightline); c && s.longest > 0.0f) {
        c->detail.assign("from ");
        append_xyz(c->detail, s.from);
        c->detail.append_format(" to ");
        append_xyz(c->detail, s.to);
    }
    if (!lim.lanes_rule) return;
    MapRuleCheck* c =
        r.add("long_sightline_lanes", static_cast<f32>(s.lane_count), 0.0f, static_cast<f32>(lim.max_lanes));
    for (u32 i = 0; c && i < s.lane_count; ++i) {
        const Lane& l = s.lanes[i];
        c->detail.append_format("%s(%.0f %.0f)-(%.0f %.0f) %.0f u", i ? "; " : "", static_cast<double>(l.a.x),
                                static_cast<double>(l.a.y), static_cast<double>(l.b.x), static_cast<double>(l.b.y),
                                static_cast<double>(l.length));
    }
}

void add_envelope_checks(MapRulesReport& r, const GameWorld& w, const MapRuleLimits& lim) {
    const grim::NavMesh& nav = w.nav();
    grim::Bounds b;
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        if (nav.poly_usable(i)) b.add_bounds(nav.poly_bounds(i));
    }
    const Vec3 size = b.empty() ? Vec3() : b.size();
    MapRuleCheck* c = r.add("envelope_long_u", std::fmax(size.x, size.y), lim.envelope_long);
    r.add("envelope_short_u", std::fmin(size.x, size.y), lim.envelope_short);
    if (c && !b.empty()) {
        c->detail.format("x %.0f..%.0f y %.0f..%.0f", static_cast<double>(b.mins.x), static_cast<double>(b.maxs.x),
                         static_cast<double>(b.mins.y), static_cast<double>(b.maxs.y));
    }
}

namespace {

// (a) Clear lines between the two teams' spawn points and buy zones.
void add_buy_zone_check(MapRulesReport& r, const GameWorld& w, const MapSight& sight, const MapRuleLimits& lim) {
    TeamEyes cov;
    TeamEyes war;
    team_eyes(w, kTeamCovenant, lim, cov);
    team_eyes(w, kTeamWardens, lim, war);
    u32 seen = 0;
    grim::FixedString<160> first;
    for (u32 i = 0; i < cov.count; ++i) {
        for (u32 j = 0; j < war.count; ++j) {
            if (!sight.clear(cov.eye[i], war.eye[j])) continue;
            if (seen++ > 0) continue;
            first.assign("covenant ");
            append_xyz(first, cov.eye[i]);
            first.append_format(" sees wardens ");
            append_xyz(first, war.eye[j]);
        }
    }
    if (MapRuleCheck* c = r.add("spawn_sight_buy_zones", static_cast<f32>(seen), 0.0f, 0.0f)) c->detail = first;
}

// (b) Clear lines from a team's spawn points to what the other team reaches in the first seconds.
void add_early_reach_check(MapRulesReport& r, const MapRouteContext& rc, const MapSight& sight,
                           const MapRuleLimits& lim) {
    const GameWorld& w = *rc.w;
    u32 seen = 0;
    grim::FixedString<160> first;
    for (const u8 viewer : {kTeamCovenant, kTeamWardens}) {
        const u8 enemy = team_opponent(viewer);
        EarlyReach reach;
        early_reach(rc, enemy, lim, reach);
        for (u32 s = 0; s < w.spawn_point_count(); ++s) {
            if (w.spawn_point(s).team != viewer) continue;
            const Vec3 eye = spawn_eye(w, w.spawn_point(s), lim.eye_height);
            for (u32 k = 0; k < reach.count; ++k) {
                if (!sight.clear(eye, reach.eye[k])) continue;
                if (seen++ > 0) continue;
                first.format("%s spawn ", team_name(viewer));
                append_xyz(first, eye);
                first.append_format(" sees ");
                append_xyz(first, reach.eye[k]);
                first.append_format(", %s reach it in %.1f s", team_name(enemy), static_cast<double>(reach.seconds[k]));
            }
        }
    }
    if (MapRuleCheck* c = r.add("spawn_sight_early_reach", static_cast<f32>(seen), 0.0f, 0.0f)) c->detail = first;
}

}  // namespace

void add_spawn_sight_checks(MapRulesReport& r, const MapRouteContext& rc, const MapRuleLimits& lim) {
    const MapSight sight(*rc.w);
    add_buy_zone_check(r, *rc.w, sight, lim);
    add_early_reach_check(r, rc, sight, lim);
}

}  // namespace game

// Bot annotations: sites, plant spots, holds and chokes from the map's
// Nexus volumes, spawns, info_nav_hint points and navmesh (see bot_annotations.h).
#include "game/server/bot_annotations.h"

#include "engine/core/log.h"
#include "game/server/map_rules.h"
#include "game/shared/pmove.h"

namespace game {

namespace {

constexpr Vec3 kSnapExtents{96.0f, 96.0f, 128.0f};
constexpr f32 kHoldMin = 384.0f;  // derived holds: this far from the site centre ...
constexpr f32 kHoldMax = 768.0f;  // ... at most this far
constexpr u32 kHoldDirections = 16;
constexpr u32 kMaxRouteCorners = 64;  // corners of a spawn-to-stage route

bool snap(const grim::NavMesh& nav, Vec3 p, Vec3* out) { return nav.find_nearest(p, kSnapExtents, out); }

// A clear line between two points at standing eye height above the floor points.
bool sees(const GameWorld& w, Vec3 from_feet, Vec3 to_feet) {
    const Vec3 lift(0.0f, 0.0f, 60.0f);
    const grim::TraceResult tr =
        w.collision().trace(from_feet + lift, to_feet + lift, Vec3(), Vec3(), grim::gbsp::kMaskShot);
    return !tr.hit();
}

void push_point(BotPoint* list, u32* count, u32 capacity, const BotPoint& p) {
    if (*count < capacity) list[(*count)++] = p;
}

// The point of the path from `from` to `site` that is `back` short of the site.
Vec3 point_short_of(const grim::NavMesh& nav, Vec3 from, Vec3 site, f32 back) {
    Vec3 corners[64];
    const grim::NavPath path = nav.find_path(from, site, corners);
    if (path.count < 2) return from;
    f32 left = path.length - back;
    if (left <= 0.0f) return corners[0];
    for (u32 i = 1; i < path.count; ++i) {
        const f32 seg = grim::length(corners[i] - corners[i - 1]);
        if (left <= seg) return corners[i - 1] + (corners[i] - corners[i - 1]) * (left / seg);
        left -= seg;
    }
    return corners[path.count - 1];
}

// Seconds from `start` (the Covenant spawn centre) to `goal` (a stage point) at a run after the
// freeze time, waiting at the timed gates on the way (the map rules' route timing); 0 without a path.
f32 stage_seconds(const GameWorld& w, Vec3 start, Vec3 goal) {
    Vec3 corners[kMaxRouteCorners];
    const grim::NavPath path = w.nav().find_path(start, goal, grim::Span<Vec3>(corners, kMaxRouteCorners));
    if (path.count < 2) return 0.0f;
    const MapRuleLimits lim;
    MapGate gates[kMaxMapGates];
    const u32 gate_count = map_rule_gates(w, lim, gates, kMaxMapGates);
    return map_route_seconds(corners, path.count, gates, gate_count, lim.run_speed);
}

}  // namespace

Vec3 bot_feet(const PlayerComponent& p) { return Vec3(p.pm.origin.x, p.pm.origin.y, pmove_feet_z(p.pm)); }

Vec3 bot_eye(const PlayerComponent& p) { return p.pm.origin + Vec3(0.0f, 0.0f, pmove_hull_eye_offset(p.pm)); }

const BotSite* BotAnnotations::site(char letter) const {
    for (u32 i = 0; i < site_count_; ++i) {
        if (sites_[i].letter == letter) return &sites_[i];
    }
    return nullptr;
}

const BotSite& BotAnnotations::nearest_site(Vec3 p) const {
    if (site_count_ < 2) return sites_[0];
    return grim::length(sites_[0].center - p) <= grim::length(sites_[1].center - p) ? sites_[0] : sites_[1];
}

void BotAnnotations::build(const GameWorld& world) {
    clear();
    if (!world.nav().loaded()) return;
    read_sites(world);
    read_spawns(world);
    read_hints(world);
    derive(world);
}

// The two func_nexus volumes, their centres snapped onto the mesh.
void BotAnnotations::read_sites(const GameWorld& w) {
    for (u32 i = 0; i < w.entities().high_water() && site_count_ < 2; ++i) {
        const TriggerComponent* t = w.triggers().get(i);
        if (!t || t->kind != TriggerKind::Nexus || site(t->site)) continue;
        const EntityCore& e = w.entities().at(i);
        BotSite& s = sites_[site_count_];
        s.letter = t->site;
        s.box = e.abs_bounds();
        const Vec3 c = s.box.center();
        if (!snap(w.nav(), Vec3(c.x, c.y, s.box.mins.z), &s.center)) {
            grim::log_warn("bots: Nexus %c is not on the navmesh", t->site);
            continue;
        }
        ++site_count_;
    }
}

void BotAnnotations::read_spawns(const GameWorld& w) {
    Vec3 sum[kTeamCount];
    u32 n[kTeamCount] = {};
    for (u32 i = 0; i < w.spawn_point_count(); ++i) {
        const SpawnPoint& sp = w.spawn_point(i);
        const u8 team = sp.team < kTeamCount ? sp.team : static_cast<u8>(kTeamNone);
        sum[team] += sp.origin;
        ++n[team];
    }
    for (u32 t = 0; t < kTeamCount; ++t) {
        if (n[t] == 0) continue;
        const Vec3 c = sum[t] * (1.0f / static_cast<f32>(n[t]));
        if (!snap(w.nav(), c, &spawn_[t])) spawn_[t] = c;
    }
}

void BotAnnotations::add_hint(BotSite& s, NavHintKind kind, const BotPoint& p) {
    switch (kind) {
        case NavHintKind::PlantSpot: push_point(s.plant, &s.plant_count, kMaxSitePoints, p); break;
        case NavHintKind::Cover:
            if (p.team == kTeamCovenant) {
                push_point(s.guard, &s.guard_count, kMaxSitePoints, p);
            } else {
                push_point(s.hold, &s.hold_count, kMaxSitePoints, p);
            }
            break;
        case NavHintKind::RetakePath: push_point(s.retake, &s.retake_count, kMaxSitePoints, p); break;
        default: break;
    }
}

// info_nav_hint points: plant spots, covers and retake paths belong to the
// nearest site; chokes and sniper spots are map-wide. Links and "avoid" are
// read by nothing yet (no off-mesh links in the navmesh).
void BotAnnotations::read_hints(const GameWorld& w) {
    const grim::EntityList& ents = w.map_entities();
    for (u32 i = 0; i < ents.count(); ++i) {
        if (ents.classname(i) != "info_nav_hint") continue;
        ++hints_;
        BotPoint p;
        const i32 team = ents.value_i32(i, "team", 0);
        p.team = team == 1 ? kTeamCovenant : (team == 2 ? kTeamWardens : kTeamNone);
        p.radius = static_cast<f32>(ents.value_i32(i, "radius", 64));
        if (!snap(w.nav(), ents.origin(i), &p.pos)) {
            ++dropped_;
            continue;
        }
        const auto kind = static_cast<NavHintKind>(ents.value_i32(i, "hint", 0));
        if (kind == NavHintKind::Choke) push_point(chokes_, &choke_count_, kMaxMapPoints, p);
        if (kind == NavHintKind::Sniper) push_point(snipers_, &sniper_count_, kMaxMapPoints, p);
        if (site_count_ > 0) add_hint(sites_[&nearest_site(p.pos) - sites_], kind, p);
    }
    if (dropped_) grim::log_warn("bots: %u info_nav_hint point(s) are off the navmesh", dropped_);
}

// What the hints left out: a plant spot at the Nexus centre, holds on the
// mesh around each site with a view of it, the map's middle, path lengths.
void BotAnnotations::derive(const GameWorld& w) {
    const grim::NavMesh& nav = w.nav();
    for (u32 si = 0; si < site_count_; ++si) {
        BotSite& s = sites_[si];
        if (s.plant_count == 0) push_point(s.plant, &s.plant_count, kMaxSitePoints, BotPoint{s.center});
        for (u32 d = 0; d < kHoldDirections && s.hold_count < 4; ++d) {
            const f32 a = grim::kTwoPi * static_cast<f32>(d) / static_cast<f32>(kHoldDirections);
            const f32 r = d % 2 == 0 ? kHoldMin : kHoldMax;
            Vec3 at;
            if (!snap(nav, s.center + Vec3(grim::det_cos(a) * r, grim::det_sin(a) * r, 0.0f), &at)) continue;
            if (grim::length2d(at - s.center) < kHoldMin * 0.75f || !sees(w, at, s.center)) continue;
            if (nav.path_length(s.center, at) < 0.0f) continue;
            push_point(s.hold, &s.hold_count, kMaxSitePoints, BotPoint{at, kTeamWardens});
        }
        if (s.retake_count == 0) push_point(s.retake, &s.retake_count, kMaxSitePoints, BotPoint{s.center});
        s.stage = point_short_of(nav, spawn_[kTeamCovenant], s.center, kStageBack);
        s.warden_entry = point_short_of(nav, spawn_[kTeamWardens], s.center, kEntryBack);
        for (u32 t = kTeamCovenant; t < kTeamCount; ++t) s.path_from_spawn[t] = nav.path_length(spawn_[t], s.center);
        s.stage_seconds = stage_seconds(w, spawn_[kTeamCovenant], s.stage);
    }
    if (site_count_ == 2) {
        const Vec3 m = (sites_[0].center + sites_[1].center) * 0.5f;
        if (!snap(nav, m, &mid_)) mid_ = sites_[0].center;
    }
}

}  // namespace game

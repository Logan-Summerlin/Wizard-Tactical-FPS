// SPELLSTRIKE's map rules measured on a compiled map (see map_rules.h).
#include "game/server/map_rules.h"

#include "engine/collision/collision.h"
#include "engine/core/string_util.h"

namespace game {

namespace {

constexpr u32 kMaxCorners = 128;
constexpr u32 kMaxHintSites = 2;
constexpr Vec3 kSpawnHalf{16.0f, 16.0f, 36.0f};

// The fastest route between two points: the direct path and the paths through each choke hint,
// each timed with the gates' waits. A negative result: no path.
f32 fastest_seconds(const GameWorld& w, const BotAnnotations& a, Vec3 from, Vec3 to, const MapGate* gates,
                    u32 gate_count, f32 speed) {
    const grim::NavMesh& nav = w.nav();
    Vec3 corners[kMaxCorners * 2];
    f32 best = -1.0f;
    auto consider = [&](u32 count) {
        const f32 t = map_route_seconds(corners, count, gates, gate_count, speed);
        if (best < 0.0f || t < best) best = t;
    };
    const grim::NavPath direct = nav.find_path(from, to, grim::Span<Vec3>(corners, kMaxCorners));
    if (direct.count >= 2 && !direct.partial && direct.count < kMaxCorners) consider(direct.count);
    for (u32 c = 0; c < a.choke_count(); ++c) {
        const Vec3 via = a.choke(c).pos;
        const grim::NavPath p1 = nav.find_path(from, via, grim::Span<Vec3>(corners, kMaxCorners));
        if (p1.count < 2 || p1.partial || p1.count >= kMaxCorners) continue;
        const grim::NavPath p2 = nav.find_path(via, to, grim::Span<Vec3>(corners + p1.count - 1, kMaxCorners));
        if (p2.count < 2 || p2.partial || p2.count >= kMaxCorners) continue;
        consider(p1.count + p2.count - 1);
    }
    return best;
}

// The longest clear line between standing eyes over two playable navmesh polygons (reachable
// from `spawn`: the mesh also covers roofs outside the play space) farther apart than
// lim.sightline_from. Polygon centres; a mesh of many polygons is sampled with a stride.
constexpr u32 kMaxSightPoints = 1200;

f32 longest_sightline(const GameWorld& w, const MapRuleLimits& lim, Vec3 spawn, Vec3* from, Vec3* to) {
    const grim::NavMesh& nav = w.nav();
    const u32 n = nav.poly_count();
    const u32 stride = n > kMaxSightPoints ? (n + kMaxSightPoints - 1) / kMaxSightPoints : 1;
    const Vec3 lift(0.0f, 0.0f, lim.eye_height);
    Vec3 eyes[kMaxSightPoints];
    u32 count = 0;
    for (u32 i = 0; i < n && count < kMaxSightPoints; i += stride) {
        const Vec3 c = nav.poly_center(i);
        if (nav.poly_usable(i) && nav.path_length(spawn, c) >= 0.0f) eyes[count++] = c + lift;
    }
    f32 best = 0.0f;
    for (u32 i = 0; i < count; ++i) {
        for (u32 j = i + 1; j < count; ++j) {
            const f32 d = grim::length(eyes[j] - eyes[i]);
            if (d <= lim.sightline_from || d <= best) continue;
            if (w.collision().trace(eyes[i], eyes[j], Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) continue;
            best = d;
            *from = eyes[i];
            *to = eyes[j];
        }
    }
    return best;
}

// Mapper's hints per site and map-wide, for the coverage rules (MVP_PLAN 4.4).
struct HintCoverage {
    u32 plant[kMaxHintSites] = {};
    u32 plant_outside[kMaxHintSites] = {};  // plant spots outside their Nexus volume
    u32 warden_hold[kMaxHintSites] = {};
    u32 covenant_hold[kMaxHintSites] = {};
    u32 retake[kMaxHintSites] = {};
    u32 chokes = 0;
    u32 snipers = 0;
    u32 unreachable = 0;  // no complete path from one of the spawns
};

HintCoverage hint_coverage(const GameWorld& w, const BotAnnotations& a) {
    HintCoverage c;
    const grim::EntityList& ents = w.map_entities();
    const grim::NavMesh& nav = w.nav();
    for (u32 i = 0; i < ents.count(); ++i) {
        if (ents.classname(i) != "info_nav_hint") continue;
        Vec3 p;
        if (!nav.find_nearest(ents.origin(i), Vec3(96.0f, 96.0f, 128.0f), &p)) continue;  // dropped_count()
        if (nav.path_length(a.spawn_center(kTeamCovenant), p) < 0.0f ||
            nav.path_length(a.spawn_center(kTeamWardens), p) < 0.0f) {
            ++c.unreachable;
        }
        const auto kind = static_cast<NavHintKind>(ents.value_i32(i, "hint", 0));
        const i32 team = ents.value_i32(i, "team", 0);
        const BotSite& site = a.nearest_site(p);
        const u32 s = &site == &a.site_at(0) ? 0u : 1u;
        switch (kind) {
            case NavHintKind::PlantSpot:
                ++c.plant[s];
                if (p.x < site.box.mins.x || p.x > site.box.maxs.x || p.y < site.box.mins.y || p.y > site.box.maxs.y) {
                    ++c.plant_outside[s];
                }
                break;
            case NavHintKind::Cover: ++(team == 1 ? c.covenant_hold[s] : c.warden_hold[s]); break;
            case NavHintKind::RetakePath: ++c.retake[s]; break;
            case NavHintKind::Choke: ++c.chokes; break;
            case NavHintKind::Sniper: ++c.snipers; break;
            default: break;
        }
    }
    return c;
}

// Spawn points of a playing team outside a buy zone of that team.
u32 spawns_outside_buy_zone(const GameWorld& w) {
    u32 n = 0;
    for (u32 i = 0; i < w.spawn_point_count(); ++i) {
        const SpawnPoint& sp = w.spawn_point(i);
        if (sp.team != kTeamCovenant && sp.team != kTeamWardens) continue;
        if (!w.in_buy_zone(grim::Bounds(sp.origin - kSpawnHalf, sp.origin + kSpawnHalf), sp.team)) ++n;
    }
    return n;
}

// The contested mid choke: the choke hint nearest to the middle between the two spawns (the
// annotations' mid point when the map has no choke hints).
Vec3 contested_choke(const BotAnnotations& a) {
    const Vec3 between = (a.spawn_center(kTeamCovenant) + a.spawn_center(kTeamWardens)) * 0.5f;
    Vec3 best = a.mid();
    f32 best_d = -1.0f;
    for (u32 c = 0; c < a.choke_count(); ++c) {
        const f32 d = grim::length(a.choke(c).pos - between);
        if (best_d < 0.0f || d < best_d) {
            best_d = d;
            best = a.choke(c).pos;
        }
    }
    return best;
}

void add_site_checks(MapRulesReport& r, const GameWorld& w, const BotAnnotations& a, const MapGate* gates, u32 ng,
                     const MapRuleLimits& lim) {
    char name[48];
    for (u32 i = 0; i < a.site_count(); ++i) {
        const BotSite& s = a.site_at(i);
        grim::str_format(name, sizeof(name), "covenant -> %c (s)", s.letter);
        r.add(name, fastest_seconds(w, a, a.spawn_center(kTeamCovenant), s.center, gates, ng, lim.run_speed),
              lim.covenant_min, lim.covenant_max);
        grim::str_format(name, sizeof(name), "wardens -> %c (s)", s.letter);
        r.add(name, fastest_seconds(w, a, a.spawn_center(kTeamWardens), s.center, gates, ng, lim.run_speed),
              lim.warden_min, lim.warden_max);
    }
    if (a.site_count() == 2) {
        r.add("rotation A <-> B (s)",
              fastest_seconds(w, a, a.site_at(0).center, a.site_at(1).center, gates, ng, lim.run_speed),
              lim.rotation_min, lim.rotation_max);
        const Vec3 mid = contested_choke(a);
        const f32 cov = fastest_seconds(w, a, a.spawn_center(kTeamCovenant), mid, gates, ng, lim.run_speed);
        const f32 war = fastest_seconds(w, a, a.spawn_center(kTeamWardens), mid, gates, ng, lim.run_speed);
        r.add("wardens' lead at the mid choke (s)", cov >= 0.0f && war >= 0.0f ? cov - war : -1.0f, lim.mid_lead_min,
              lim.mid_lead_max);
    }
}

void add_hint_checks(MapRulesReport& r, const GameWorld& w, const BotAnnotations& a) {
    const HintCoverage c = hint_coverage(w, a);
    constexpr f32 kMany = 1e9f;
    char name[48];
    for (u32 i = 0; i < a.site_count() && i < kMaxHintSites; ++i) {
        const char l = a.site_at(i).letter;
        grim::str_format(name, sizeof(name), "%c plant spot hints", l);
        r.add(name, static_cast<f32>(c.plant[i]), 1.0f, kMany);
        grim::str_format(name, sizeof(name), "%c plant spots outside the Nexus", l);
        r.add(name, static_cast<f32>(c.plant_outside[i]), 0.0f, 0.0f);
        grim::str_format(name, sizeof(name), "%c Warden hold hints", l);
        r.add(name, static_cast<f32>(c.warden_hold[i]), 2.0f, kMany);
        grim::str_format(name, sizeof(name), "%c Covenant post-plant hints", l);
        r.add(name, static_cast<f32>(c.covenant_hold[i]), 1.0f, kMany);
        grim::str_format(name, sizeof(name), "%c retake path hints", l);
        r.add(name, static_cast<f32>(c.retake[i]), 1.0f, kMany);
    }
    r.add("choke hints", static_cast<f32>(c.chokes), 1.0f, kMany);
    r.add("sniper spot hints", static_cast<f32>(c.snipers), 1.0f, kMany);
    r.add("hints off the navmesh", static_cast<f32>(a.dropped_count()), 0.0f, 0.0f);
    r.add("hints unreachable from a spawn", static_cast<f32>(c.unreachable), 0.0f, 0.0f);
}

}  // namespace

void MapRulesReport::add(const char* name, f32 value, f32 lo, f32 hi) {
    if (count >= kMaxMapRuleChecks) return;
    MapRuleCheck& c = checks[count++];
    c.name.assign(name);
    c.value = value;
    c.lo = lo;
    c.hi = hi;
    c.ok = value >= lo && value <= hi;
    if (!c.ok) ++failures;
}

const MapRuleCheck* MapRulesReport::find(std::string_view name) const {
    for (u32 i = 0; i < count; ++i) {
        if (checks[i].name.view() == name) return &checks[i];
    }
    return nullptr;
}

u32 map_rule_gates(const GameWorld& w, const MapRuleLimits& lim, MapGate* out, u32 capacity) {
    u32 n = 0;
    for (u32 i = 0; i < w.entities().high_water() && n < capacity; ++i) {
        const MoverComponent* m = w.movers().get(i);
        if (!m || m->kind != MoverKind::Portcullis || (m->spawnflags & 1u)) continue;
        const EntityCore& e = w.entities().at(i);
        const Vec3 grow(lim.gate_margin, lim.gate_margin, 0.0f);
        // Closed: the model at its closed offset (pos1), whatever the gate does now.
        const Vec3 at = e.origin - m->offset + m->pos1;
        out[n].box = grim::Bounds(at + e.mins - grow, at + e.maxs + grow);
        out[n].open_seconds = m->open_delay + lim.pass_height / (m->speed > 0.0f ? m->speed : 1.0f);
        ++n;
    }
    return n;
}

f32 map_route_seconds(const Vec3* corners, u32 count, const MapGate* gates, u32 gate_count, f32 run_speed) {
    f32 t = 0.0f;
    for (u32 i = 1; i < count; ++i) {
        const Vec3 d = corners[i] - corners[i - 1];
        const f32 len = grim::length(d);
        if (len <= 0.0f) continue;
        const Vec3 dir = d * (1.0f / len);
        // Gates along the segment, nearest first (at most a few: an insertion pass is enough).
        f32 entry[kMaxMapGates];
        f32 open[kMaxMapGates];
        u32 hits = 0;
        for (u32 g = 0; g < gate_count && hits < kMaxMapGates; ++g) {
            f32 at = 0.0f;
            if (!grim::ray_vs_aabb(corners[i - 1], dir, len, gates[g].box.mins, gates[g].box.maxs, &at, nullptr)) {
                continue;
            }
            u32 k = hits++;
            for (; k > 0 && entry[k - 1] > at; --k) {
                entry[k] = entry[k - 1];
                open[k] = open[k - 1];
            }
            entry[k] = at;
            open[k] = gates[g].open_seconds;
        }
        f32 walked = 0.0f;
        for (u32 k = 0; k < hits; ++k) {
            t += (entry[k] - walked) / run_speed;
            walked = entry[k];
            if (t < open[k]) t = open[k];
        }
        t += (len - walked) / run_speed;
    }
    return t;
}

MapRulesReport map_rules_check(const GameWorld& w, const MapRuleLimits& lim) {
    MapRulesReport r;
    BotAnnotations a;
    a.build(w);
    r.add("navmesh", w.nav().loaded() ? 1.0f : 0.0f, 1.0f, 1.0f);
    r.add("sites on the navmesh", static_cast<f32>(a.site_count()), 2.0f, 2.0f);
    if (!a.ready()) return r;
    const grim::NavMesh& nav = w.nav();
    const u32 from_cov = nav.reachable_poly_count(a.spawn_center(kTeamCovenant));
    const u32 from_war = nav.reachable_poly_count(a.spawn_center(kTeamWardens));
    r.add("spawns on one connected mesh", from_cov == from_war && from_cov > 0 ? 1.0f : 0.0f, 1.0f, 1.0f);
    r.add("spawns outside their buy zone", static_cast<f32>(spawns_outside_buy_zone(w)), 0.0f, 0.0f);
    MapGate gates[kMaxMapGates];
    const u32 ng = map_rule_gates(w, lim, gates, kMaxMapGates);
    add_site_checks(r, w, a, gates, ng, lim);
    add_hint_checks(r, w, a);
    r.add("longest sightline (u)",
          longest_sightline(w, lim, a.spawn_center(kTeamCovenant), &r.sightline_from, &r.sightline_to), 0.0f,
          lim.max_sightline);
    return r;
}

}  // namespace game

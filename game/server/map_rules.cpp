// SPELLSTRIKE's map rules measured on a compiled map (see map_rules.h): the limit sets, the
// report and its lines, the route timings and the hint coverage. The sight rules (sightlines,
// lanes, spawn sight) and the envelope are in map_rules_sight.cpp, the rush (first contact,
// engagement areas) in map_rules_contact.cpp.
#include "game/server/map_rules.h"

#include "engine/collision/collision.h"
#include "engine/core/string_util.h"
#include "game/server/map_rules_sight.h"

namespace game {

namespace {

constexpr u32 kMaxHintSites = 2;
constexpr Vec3 kSpawnHalf{16.0f, 16.0f, 36.0f};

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

// A site's letter in a rule key: 'A' -> 'a'.
char key_letter(char site) { return site >= 'A' && site <= 'Z' ? static_cast<char>(site - 'A' + 'a') : site; }

// The Wardens' lead at the contested mid choke when both sides move at `speed` (-1: no path).
f32 mid_lead(const MapRouteContext& rc, const BotAnnotations& a, f32 speed) {
    const Vec3 mid = map_contested_choke(a);
    const f32 cov = map_fastest_seconds(rc, a.spawn_center(kTeamCovenant), mid, speed);
    const f32 war = map_fastest_seconds(rc, a.spawn_center(kTeamWardens), mid, speed);
    return cov >= 0.0f && war >= 0.0f ? cov - war : -1.0f;
}

void add_site_checks(MapRulesReport& r, const MapRouteContext& rc, const BotAnnotations& a, const MapRuleLimits& lim) {
    char key[40];
    for (u32 i = 0; i < a.site_count(); ++i) {
        const BotSite& s = a.site_at(i);
        const char letter = key_letter(s.letter);
        grim::str_format(key, sizeof(key), "covenant_to_%c_s", letter);
        r.add(key, map_fastest_seconds(rc, a.spawn_center(kTeamCovenant), s.center, lim.run_speed), lim.covenant);
        grim::str_format(key, sizeof(key), "wardens_to_%c_s", letter);
        r.add(key, map_fastest_seconds(rc, a.spawn_center(kTeamWardens), s.center, lim.run_speed), lim.warden);
    }
    if (a.site_count() != 2) return;
    r.add("rotation_s", map_fastest_seconds(rc, a.site_at(0).center, a.site_at(1).center, lim.run_speed), lim.rotation);
    r.add("mid_lead_s", mid_lead(rc, a, lim.run_speed), lim.mid_lead);
    if (lim.bhop_rule)
        r.add("mid_lead_bhop_s", mid_lead(rc, a, lim.run_speed * lim.bhop_cap), lim.bhop_lead_min, kMapRuleNoLimit);
}

void add_hint_checks(MapRulesReport& r, const GameWorld& w, const BotAnnotations& a) {
    const HintCoverage c = hint_coverage(w, a);
    char key[40];
    const auto add_count = [&](const char* what, char letter, u32 value, f32 lo, f32 hi) {
        grim::str_format(key, sizeof(key), "%c_%s", letter, what);
        r.add(key, static_cast<f32>(value), lo, hi);
    };
    for (u32 i = 0; i < a.site_count() && i < kMaxHintSites; ++i) {
        const char l = key_letter(a.site_at(i).letter);
        add_count("plant_spot_hints", l, c.plant[i], 1.0f, kMapRuleNoLimit);
        add_count("plant_spots_outside_nexus", l, c.plant_outside[i], 0.0f, 0.0f);
        add_count("warden_hold_hints", l, c.warden_hold[i], 2.0f, kMapRuleNoLimit);
        add_count("covenant_post_plant_hints", l, c.covenant_hold[i], 1.0f, kMapRuleNoLimit);
        add_count("retake_path_hints", l, c.retake[i], 1.0f, kMapRuleNoLimit);
    }
    r.add("choke_hints", static_cast<f32>(c.chokes), 1.0f, kMapRuleNoLimit);
    r.add("sniper_spot_hints", static_cast<f32>(c.snipers), 1.0f, kMapRuleNoLimit);
    r.add("hints_off_navmesh", static_cast<f32>(a.dropped_count()), 0.0f, 0.0f);
    r.add("hints_unreachable", static_cast<f32>(c.unreachable), 0.0f, 0.0f);
}

// A value or a bound as the report prints it: "inf" for no limit, else the shortest form that
// reads back (%g with 6 significant digits).
void format_number(char* out, usize size, f32 v) {
    if (v >= kMapRuleNoLimit) {
        grim::str_format(out, size, "inf");
        return;
    }
    grim::str_format(out, size, "%g", static_cast<double>(v));
}

}  // namespace

MapRuleLimits map_rule_limits(MapRuleSet set) {
    MapRuleLimits lim;
    if (set == MapRuleSet::Mvp) {
        // PROJECT_PLAN 14.1, the MVP map's bands; the rules the pre-alpha added are off.
        lim.covenant = {18.0f, 24.0f};
        lim.warden = {7.0f, 12.0f};
        lim.rotation = {12.0f, 18.0f};
        lim.mid_lead = {2.0f, 4.0f};
        lim.max_sightline = 4000.0f;
        lim.sightline_from = 2400.0f;
        lim.contact_rule = false;
        lim.bhop_rule = false;
        lim.lanes_rule = false;
        lim.envelope_rule = false;
        lim.spawn_sight_rule = false;
    }
    return lim;
}

const char* map_rule_set_name(MapRuleSet set) { return set == MapRuleSet::Mvp ? "mvp" : "prealpha"; }

bool map_rule_set_parse(std::string_view name, MapRuleSet* out) {
    for (const MapRuleSet s : {MapRuleSet::Prealpha, MapRuleSet::Mvp}) {
        if (name == map_rule_set_name(s)) {
            *out = s;
            return true;
        }
    }
    if (!name.empty()) return false;
    *out = MapRuleSet::Prealpha;
    return true;
}

MapRuleCheck* MapRulesReport::add(const char* key, f32 value, f32 lo, f32 hi) {
    if (count >= kMaxMapRuleChecks) return nullptr;
    MapRuleCheck& c = checks[count++];
    c.key.assign(key);
    c.value = value;
    c.lo = lo;
    c.hi = hi;
    c.ok = value >= lo && value <= hi;
    if (!c.ok) ++failures;
    return &c;
}

const MapRuleCheck* MapRulesReport::find(std::string_view key) const {
    for (u32 i = 0; i < count; ++i) {
        if (checks[i].key.view() == key) return &checks[i];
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

f32 map_direct_seconds(const MapRouteContext& rc, Vec3 from, Vec3 to, f32 speed) {
    Vec3 corners[kMaxRouteCorners];
    const grim::NavPath p = rc.w->nav().find_path(from, to, grim::Span<Vec3>(corners, kMaxRouteCorners));
    if (p.count < 2 || p.partial || p.count >= kMaxRouteCorners) return -1.0f;
    return map_route_seconds(corners, p.count, rc.gates, rc.gate_count, speed);
}

f32 map_fastest_seconds(const MapRouteContext& rc, Vec3 from, Vec3 to, f32 speed) {
    const grim::NavMesh& nav = rc.w->nav();
    Vec3 corners[kMaxRouteCorners * 2];
    f32 best = map_direct_seconds(rc, from, to, speed);
    for (u32 c = 0; c < rc.a->choke_count(); ++c) {
        const Vec3 via = rc.a->choke(c).pos;
        const grim::NavPath p1 = nav.find_path(from, via, grim::Span<Vec3>(corners, kMaxRouteCorners));
        if (p1.count < 2 || p1.partial || p1.count >= kMaxRouteCorners) continue;
        const grim::NavPath p2 = nav.find_path(via, to, grim::Span<Vec3>(corners + p1.count - 1, kMaxRouteCorners));
        if (p2.count < 2 || p2.partial || p2.count >= kMaxRouteCorners) continue;
        const f32 t = map_route_seconds(corners, p1.count + p2.count - 1, rc.gates, rc.gate_count, speed);
        if (best < 0.0f || t < best) best = t;
    }
    return best;
}

Vec3 map_contested_choke(const BotAnnotations& a) {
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

MapRulesReport map_rules_check(const GameWorld& w, const MapRuleLimits& lim) {
    MapRulesReport r;
    BotAnnotations a;
    a.build(w);
    r.add("navmesh", w.nav().loaded() ? 1.0f : 0.0f, 1.0f, 1.0f);
    r.add("sites_on_navmesh", static_cast<f32>(a.site_count()), 2.0f, 2.0f);
    if (!a.ready()) return r;
    const grim::NavMesh& nav = w.nav();
    const u32 from_cov = nav.reachable_poly_count(a.spawn_center(kTeamCovenant));
    const u32 from_war = nav.reachable_poly_count(a.spawn_center(kTeamWardens));
    r.add("spawns_connected", from_cov == from_war && from_cov > 0 ? 1.0f : 0.0f, 1.0f, 1.0f);
    r.add("spawns_outside_buy_zone", static_cast<f32>(spawns_outside_buy_zone(w)), 0.0f, 0.0f);
    MapRouteContext rc;
    rc.w = &w;
    rc.a = &a;
    rc.gate_count = map_rule_gates(w, lim, rc.gates, kMaxMapGates);
    add_site_checks(r, rc, a, lim);
    add_hint_checks(r, w, a);
    if (lim.contact_rule) add_contact_checks(r, rc, lim);
    add_sightline_checks(r, w, lim);
    if (lim.envelope_rule) add_envelope_checks(r, w, lim);
    if (lim.spawn_sight_rule) add_spawn_sight_checks(r, rc, lim);
    return r;
}

void map_rules_write(const MapRulesReport& r, std::string_view map, const char* set_name, MapRulesLineFn emit,
                     void* user) {
    char line[512];
    grim::str_format(line, sizeof(line), "map_rules: map %.*s limits %s", static_cast<int>(map.size()), map.data(),
                     set_name);
    emit(line, user);
    for (u32 i = 0; i < r.count; ++i) {
        const MapRuleCheck& c = r.checks[i];
        char value[32];
        char lo[32];
        char hi[32];
        format_number(value, sizeof(value), c.value);
        format_number(lo, sizeof(lo), c.lo);
        format_number(hi, sizeof(hi), c.hi);
        grim::str_format(line, sizeof(line), "map_rules: %s = %s [%s..%s] %s", c.key.c_str(), value, lo, hi,
                         c.ok ? "PASS" : "FAIL");
        emit(line, user);
        if (c.detail.empty()) continue;
        grim::str_format(line, sizeof(line), "map_rules: %s detail: %s", c.key.c_str(), c.detail.c_str());
        emit(line, user);
    }
    if (r.failures == 0) {
        emit("map_rules: PASS", user);
        return;
    }
    grim::str_format(line, sizeof(line), "map_rules: FAIL (%u rule(s))", r.failures);
    emit(line, user);
}

}  // namespace game

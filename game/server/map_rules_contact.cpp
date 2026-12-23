// The map rules about where and when the teams meet when both rush at the end of the freeze time
// (map_rules.h; docs/design/map-rules.md 2, "Engagement areas"): the first moment a Covenant and
// a Warden player can see each other, the separate areas in which the rushes collide, and how
// little a way through the contested middle costs on the way to either site.
//
// Every playable place is sampled with the time each team needs to run there. The front is the set of
// places both teams reach at about the same time; each connected piece of it is one engagement
// area, because every route between the spawns crosses the front exactly where two rushes meet.
// map_pace_write prints the same samples for a picture of the map's pace (tools/ci/map_report.py).
#include <algorithm>
#include <cmath>

#include "engine/core/string_util.h"
#include "game/server/map_rules.h"
#include "game/server/map_rules_sight.h"

namespace game {

namespace {

constexpr u32 kMaxContactSamples = 2048;
constexpr u32 kMaxFrontSamples = 512;
constexpr u32 kMaxAreas = 16;             // counted (the limit is far lower)
constexpr f32 kSampleStep = 128.0f;       // u between samples inside a large polygon
constexpr f32 kFrontSlackSeconds = 0.6f;  // the two arrival times differ by at most this on the front
constexpr f32 kFrontJoin = 448.0f;        // u of walking between two front samples of one area
constexpr f32 kAreaReach = 1500.0f;       // u of walking from an area's meeting place to the samples it owns
constexpr f32 kSampledSeconds = 20.0f;    // places later than this are of no interest

struct ContactSample {
    Vec3 eye;
    Vec3 floor;
    f32 covenant = 0.0f;  // s from the Covenant spawn centre
    f32 warden = 0.0f;
    i32 area = -1;
};

struct ContactArea {
    Vec3 at;             // the place of the earliest meeting
    f32 meet = 0.0f;     // s: both teams can stand there
    f32 contact = 0.0f;  // s: a player of each team near it see each other,
    Vec3 covenant;       // standing here
    Vec3 warden;         // and here
};

struct ContactMap {
    grim::Array<ContactSample> samples{grim::MemTag::Temp};
    ContactArea areas[kMaxAreas];
    u32 area_count = 0;
};

void add_sample(const MapRouteContext& rc, const MapRuleLimits& lim, Vec3 floor, ContactMap& m) {
    if (m.samples.size() >= kMaxContactSamples) return;
    ContactSample s;
    s.floor = floor;
    s.eye = floor + Vec3(0.0f, 0.0f, lim.eye_height);
    s.covenant = map_direct_seconds(rc, rc.a->spawn_center(kTeamCovenant), floor, lim.run_speed);
    s.warden = map_direct_seconds(rc, rc.a->spawn_center(kTeamWardens), floor, lim.run_speed);
    if (s.covenant < 0.0f || s.warden < 0.0f || std::fmin(s.covenant, s.warden) > kSampledSeconds) return;
    m.samples.push_back(s);
}

// The centre of every playable polygon, and a grid of kSampleStep inside the large ones.
void sample_playable(const MapRouteContext& rc, const MapRuleLimits& lim, ContactMap& m) {
    const grim::NavMesh& nav = rc.w->nav();
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        if (!nav.poly_usable(i)) continue;
        const grim::Bounds b = nav.poly_bounds(i);
        const Vec3 size = b.size();
        const Vec3 center = nav.poly_center(i);
        const u32 nx = static_cast<u32>(std::ceil(size.x / kSampleStep));
        const u32 ny = static_cast<u32>(std::ceil(size.y / kSampleStep));
        if (nx <= 1 && ny <= 1) {
            add_sample(rc, lim, center, m);
            continue;
        }
        for (u32 k = 0; k < nx * ny; ++k) {
            const u32 row = k / nx;
            const Vec3 p(b.mins.x + (static_cast<f32>(k % nx) + 0.5f) * size.x / static_cast<f32>(nx),
                         b.mins.y + (static_cast<f32>(row) + 0.5f) * size.y / static_cast<f32>(ny), center.z);
            Vec3 floor;
            if (nav.find_nearest(p, Vec3(8.0f, 8.0f, size.z * 0.5f + 16.0f), &floor)) add_sample(rc, lim, floor, m);
        }
    }
}

f32 meet_seconds(const ContactSample& s) { return std::fmax(s.covenant, s.warden); }

// Splits the front into its connected pieces: one area each, in the order of the meeting time.
void find_areas(const MapRouteContext& rc, const MapRuleLimits& lim, ContactMap& m) {
    const grim::NavMesh& nav = rc.w->nav();
    u32 front[kMaxFrontSamples] = {};
    u32 count = 0;
    for (u32 i = 0; i < m.samples.size() && count < kMaxFrontSamples; ++i) {
        const ContactSample& s = m.samples[i];
        if (std::fabs(s.covenant - s.warden) > kFrontSlackSeconds) continue;
        if (meet_seconds(s) <= lim.contact_window_seconds + kFrontSlackSeconds) front[count++] = i;
    }
    std::sort(front, front + count,
              [&m](u32 a, u32 b) { return meet_seconds(m.samples[a]) < meet_seconds(m.samples[b]); });
    // Flood fill from the earliest unassigned front sample.
    u32 stack[kMaxFrontSamples] = {};
    for (u32 f = 0; f < count && m.area_count < kMaxAreas; ++f) {
        ContactSample& seed = m.samples[front[f]];
        if (seed.area >= 0) continue;
        const i32 id = static_cast<i32>(m.area_count);
        m.areas[m.area_count++] =
            ContactArea{seed.floor, meet_seconds(seed), meet_seconds(seed), seed.floor, seed.floor};
        seed.area = id;
        u32 top = 0;
        stack[top++] = front[f];
        while (top > 0) {
            const Vec3 from = m.samples[stack[--top]].floor;
            for (u32 k = 0; k < count; ++k) {
                ContactSample& s = m.samples[front[k]];
                if (s.area >= 0 || grim::length(s.floor - from) > kFrontJoin) continue;
                const f32 walk = nav.path_length(from, s.floor);
                if (walk < 0.0f || walk > kFrontJoin) continue;
                s.area = id;
                stack[top++] = front[k];
            }
        }
    }
}

// Gives every other sample to the area nearest to walk to.
void assign_samples(const MapRouteContext& rc, ContactMap& m) {
    for (ContactSample& s : m.samples) {
        if (s.area >= 0) continue;
        f32 best = kAreaReach;
        for (u32 a = 0; a < m.area_count; ++a) {
            if (grim::length(s.floor - m.areas[a].at) > best) continue;
            const f32 walk = rc.w->nav().path_length(s.floor, m.areas[a].at);
            if (walk < 0.0f || walk > best) continue;
            best = walk;
            s.area = static_cast<i32>(a);
        }
    }
}

struct FirstContact {
    f32 seconds = 0.0f;
    Vec3 covenant, warden;
};

// The earliest moment a Covenant and a Warden player see each other, among the samples of `area`
// (-1: all of them), no later than `until`.
FirstContact first_contact(const ContactMap& m, const MapSight& sight, i32 area, f32 until) {
    FirstContact best;
    best.seconds = until;
    for (const ContactSample& c : m.samples) {
        if (c.covenant >= best.seconds || (area >= 0 && c.area != area)) continue;
        for (const ContactSample& w : m.samples) {
            const f32 t = std::fmax(c.covenant, w.warden);
            if (t >= best.seconds || (area >= 0 && w.area != area) || !sight.clear(c.eye, w.eye)) continue;
            best = FirstContact{t, c.floor, w.floor};
        }
    }
    return best;
}

void add_first_contact_check(MapRulesReport& r, const ContactMap& m, const MapSight& sight, const MapRuleLimits& lim) {
    const FirstContact f = first_contact(m, sight, -1, kSampledSeconds);
    MapRuleCheck* c = r.add("first_contact_s", f.seconds, lim.contact);
    if (!c || f.seconds >= kSampledSeconds) return;
    c->detail.format("covenant (%.0f %.0f %.0f) and wardens (%.0f %.0f %.0f)", static_cast<double>(f.covenant.x),
                     static_cast<double>(f.covenant.y), static_cast<double>(f.covenant.z),
                     static_cast<double>(f.warden.x), static_cast<double>(f.warden.y), static_cast<double>(f.warden.z));
}

// Finds the areas of the map and when the teams see each other in each.
void measure(const MapRouteContext& rc, const MapRuleLimits& lim, const MapSight& sight, ContactMap& m) {
    m.samples.reserve(kMaxContactSamples);
    sample_playable(rc, lim, m);
    find_areas(rc, lim, m);
    assign_samples(rc, m);
    for (u32 a = 0; a < m.area_count; ++a) {
        ContactArea& area = m.areas[a];
        const FirstContact f = first_contact(m, sight, static_cast<i32>(a), area.meet);
        if (f.seconds >= area.meet) continue;
        area.contact = f.seconds;
        area.covenant = f.covenant;
        area.warden = f.warden;
    }
}

void add_area_checks(MapRulesReport& r, const ContactMap& m, const MapRuleLimits& lim) {
    u32 early = 0;
    u32 in_window = 0;
    MapRuleDetail places;
    for (u32 a = 0; a < m.area_count; ++a) {
        const ContactArea& area = m.areas[a];
        if (area.contact > lim.contact_window_seconds) continue;
        if (area.contact >= lim.contact.lo && area.contact <= lim.contact.hi) ++early;
        ++in_window;
        places.append_format("%s(%.0f %.0f) %.1f s from (%.0f %.0f) to (%.0f %.0f)", in_window > 1 ? "; " : "",
                             static_cast<double>(area.at.x), static_cast<double>(area.at.y),
                             static_cast<double>(area.contact), static_cast<double>(area.covenant.x),
                             static_cast<double>(area.covenant.y), static_cast<double>(area.warden.x),
                             static_cast<double>(area.warden.y));
    }
    r.add("early_engagement_areas", static_cast<f32>(early), static_cast<f32>(lim.min_early_areas), kMapRuleNoLimit);
    if (MapRuleCheck* c = r.add("engagement_areas", static_cast<f32>(in_window), lim.engagement_areas)) {
        c->detail = places;
    }
}

// How much longer the Covenant's way to each site is through the contested mid choke than its fastest way.
void add_overlap_checks(MapRulesReport& r, const MapRouteContext& rc, const MapRuleLimits& lim) {
    const Vec3 spawn = rc.a->spawn_center(kTeamCovenant);
    const Vec3 mid = map_contested_choke(*rc.a);
    const f32 to_mid = map_direct_seconds(rc, spawn, mid, lim.run_speed);
    for (u32 i = 0; i < rc.a->site_count(); ++i) {
        const BotSite& s = rc.a->site_at(i);
        const f32 from_mid = map_direct_seconds(rc, mid, s.center, lim.run_speed);
        const f32 fastest = map_fastest_seconds(rc, spawn, s.center, lim.run_speed);
        const bool paths = to_mid >= 0.0f && from_mid >= 0.0f && fastest >= 0.0f;
        char key[40];
        grim::str_format(key, sizeof(key), "mid_detour_%c_s", s.letter == 'A' ? 'a' : 'b');
        r.add(key, paths ? to_mid + from_mid - fastest : kSampledSeconds, 0.0f, lim.max_mid_detour);
    }
}

// "x y z" with whole units.
grim::FixedString<48> place(Vec3 p) {
    grim::FixedString<48> out;
    out.format("%.0f %.0f %.0f", static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z));
    return out;
}

}  // namespace

void add_contact_checks(MapRulesReport& r, const MapRouteContext& rc, const MapRuleLimits& lim) {
    ContactMap m;
    const MapSight sight(*rc.w);
    measure(rc, lim, sight, m);
    add_first_contact_check(r, m, sight, lim);
    add_area_checks(r, m, lim);
    add_overlap_checks(r, rc, lim);
}

void map_pace_write(const GameWorld& w, const MapRuleLimits& lim, MapRulesLineFn emit, void* user) {
    BotAnnotations a;
    a.build(w);
    if (!a.ready()) return;
    MapRouteContext rc;
    rc.w = &w;
    rc.a = &a;
    rc.gate_count = map_rule_gates(w, lim, rc.gates, kMaxMapGates);
    ContactMap m;
    const MapSight sight(w);
    measure(rc, lim, sight, m);
    char line[256];
    for (const ContactSample& s : m.samples) {
        grim::str_format(line, sizeof(line), "map_pace: place %s covenant %.2f wardens %.2f", place(s.floor).c_str(),
                         static_cast<double>(s.covenant), static_cast<double>(s.warden));
        emit(line, user);
    }
    for (u32 i = 0; i < m.area_count; ++i) {
        const ContactArea& area = m.areas[i];
        grim::str_format(line, sizeof(line), "map_pace: area %s contact %.2f from %s to %s", place(area.at).c_str(),
                         static_cast<double>(area.contact), place(area.covenant).c_str(), place(area.warden).c_str());
        emit(line, user);
    }
}

}  // namespace game

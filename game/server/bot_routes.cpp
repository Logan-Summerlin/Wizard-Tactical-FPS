// The Covenant's routes to a site and a bot's detour around a character, found on the navmesh (see bot_routes.h). A
// route is the shortest way from the spawn through one "via" point to the site. Every navmesh polygon's centre is a
// candidate via; the candidates are tried from the shortest route to the longest and one is kept when its route
#include "game/server/bot_routes.h"

#include <algorithm>
#include <cmath>

#include "game/server/map_rules.h"

namespace game {

namespace {

constexpr u32 kLegCorners = 64;  // NavMesh::find_path writes at most this many corners
constexpr u32 kRouteCorners = kLegCorners * 2;
constexpr u32 kMaxCandidates = 1024;   // via candidates tried (a mesh with more polygons: every n-th)
constexpr f32 kRouteStretch = 1.5f;    // a route is at most this many times the shortest
constexpr f32 kViaSpan = 400.0f;       // the via lies this far from both ends; the stretch its test looks at
constexpr f32 kViaDirect = 0.9f;       // ... is at least this share of the direct way between its ends
constexpr f32 kSiteClear = 300.0f;     // the way to the via stays this far from the site centre
constexpr f32 kLaneWidth = 192.0f;     // a point this close to another route is on that route ...
constexpr f32 kFloorHeight = 64.0f;    // ... and so is one a straight walk on the same floor leads from
constexpr f32 kLaneLength = 600.0f;    // another lane: this much of a route lies on no other route
constexpr f32 kSampleStep = 64.0f;     // ... measured at points this far apart
constexpr f32 kDetourRange = 1024.0f;  // a detour's via point lies this close to the bot (2D)
constexpr u32 kMaxDetourPolys = 2048;  // ... of the first so many polygons in range (the shipped maps have about 600)
constexpr f32 kDetourClear = 48.0f;    // a detour keeps this far from the blocker (2D): two hull halves and a margin

// A walk on the mesh: corners in order and its length.
struct Polyline {
    Vec3 corners[kRouteCorners];
    u32 count = 0;
    f32 length = 0.0f;
};

// Appends the path from `from` to `to`. False when there is no complete path that fits.
bool append_leg(const grim::NavMesh& nav, Vec3 from, Vec3 to, Polyline* line) {
    Vec3 corners[kLegCorners];
    const grim::NavPath path = nav.find_path(from, to, grim::Span<Vec3>(corners, kLegCorners));
    if (path.count < 2 || path.partial || path.count == kLegCorners) return false;
    const u32 first = line->count > 0 ? 1 : 0;  // the leg starts where the line ends
    if (line->count + path.count - first > kRouteCorners) return false;
    for (u32 i = first; i < path.count; ++i) line->corners[line->count++] = corners[i];
    line->length += path.length;
    return true;
}

// The point `along` units from the start (clamped to the ends).
Vec3 point_at(const Polyline& line, f32 along) {
    if (line.count == 0) return Vec3();
    for (u32 i = 1; i < line.count; ++i) {
        const f32 seg = grim::distance(line.corners[i], line.corners[i - 1]);
        if (along <= seg && seg > 0.0f) {
            return line.corners[i - 1] + (line.corners[i] - line.corners[i - 1]) * (grim::max(along, 0.0f) / seg);
        }
        along -= seg;
    }
    return line.corners[line.count - 1];
}

Vec3 nearest_on_segment(Vec3 p, Vec3 a, Vec3 b) {
    const Vec3 ab = b - a;
    const f32 len_sq = grim::dot(ab, ab);
    const f32 t = len_sq > 0.0f ? grim::clamp(grim::dot(p - a, ab) / len_sq, 0.0f, 1.0f) : 0.0f;
    return a + ab * t;
}

// The point of `line` nearest to `p`.
Vec3 nearest_on(const Polyline& line, Vec3 p) {
    Vec3 best = line.corners[0];
    for (u32 i = 1; i < line.count; ++i) {
        const Vec3 q = nearest_on_segment(p, line.corners[i - 1], line.corners[i]);
        if (grim::distance(p, q) < grim::distance(p, best)) best = q;
    }
    return best;
}

// Whether `p`, a point of one route, is on the route `other` too: near it, or in the same open
// space (a straight walk on its floor leads to it).
bool on_route(const grim::NavMesh& nav, const Polyline& other, Vec3 p) {
    const Vec3 q = nearest_on(other, p);
    if (grim::distance(p, q) < kLaneWidth) return true;
    return std::fabs(p.z - q.z) < kFloorHeight && nav.raycast(p, q);
}

// The length of `line` that does not lie on `other`.
f32 length_apart(const grim::NavMesh& nav, const Polyline& line, const Polyline& other) {
    const u32 samples = static_cast<u32>(line.length / kSampleStep) + 1;
    u32 apart = 0;
    for (u32 i = 0; i < samples; ++i) {
        if (!on_route(nav, other, point_at(line, static_cast<f32>(i) * kSampleStep))) ++apart;
    }
    return static_cast<f32>(apart) * kSampleStep;
}

// Whether the route really goes through its via, `via_along` units from its start.
bool goes_through(const grim::NavMesh& nav, const Polyline& line, f32 via_along) {
    if (via_along < kViaSpan || line.length - via_along < kViaSpan) return false;
    const f32 direct = nav.path_length(point_at(line, via_along - kViaSpan), point_at(line, via_along + kViaSpan));
    return direct >= 2.0f * kViaSpan * kViaDirect;
}

// The route from `spawn` through `via` to the site. False when there is none worth walking;
// `via_along`: how far along the route the via lies.
bool route_through(const grim::NavMesh& nav, Vec3 spawn, Vec3 via, const BotSite& site, f32 longest, Polyline* line,
                   f32* via_along) {
    *line = Polyline{};
    if (!append_leg(nav, spawn, via, line)) return false;
    if (grim::distance(nearest_on(*line, site.center), site.center) < kSiteClear) return false;
    *via_along = line->length;
    return append_leg(nav, via, site.center, line) && line->length <= longest;
}

// The length of the route through `via`, a negative value when there is none worth walking.
f32 route_cost(const grim::NavMesh& nav, Vec3 spawn, Vec3 via, const BotSite& site, f32 longest) {
    Polyline line;
    f32 via_along = 0.0f;
    return route_through(nav, spawn, via, site, longest, &line, &via_along) ? line.length : -1.0f;
}

struct Gates {
    MapGate gate[kMaxMapGates];
    u32 count = 0;
    f32 run_speed = 0.0f;
};

// Seconds from the start of `line` to the point `along` it, at a run after the freeze time,
// waiting at the timed gates on the way (the map rules' route timing).
f32 seconds_to(const Polyline& line, f32 along, const Gates& gates) {
    Vec3 head[kRouteCorners + 1];  // the corners before that point, then the point
    u32 count = 0;
    f32 walked = 0.0f;
    for (u32 i = 0; i < line.count; ++i) {
        if (i > 0) walked += grim::distance(line.corners[i], line.corners[i - 1]);
        if (walked >= along) break;
        head[count++] = line.corners[i];
    }
    head[count++] = point_at(line, along);
    return map_route_seconds(head, count, gates.gate, gates.count, gates.run_speed);
}

BotRoute make_route(const grim::NavMesh& nav, const Polyline& line, f32 via_along, const Gates& gates) {
    BotRoute r;
    const f32 stage_along = grim::max(line.length - kStageBack, 0.0f);
    r.via = point_at(line, via_along);
    // Between two corners the line runs straight, over or under the stairs on the way: a bot reaches the point on the
    // floor. Without one the route starts passed, which is the shortest way.
    if (!nav.find_nearest(r.via, &r.via)) r.via = line.corners[0];
    r.stage = point_at(line, stage_along);
    r.stage_past_via = stage_along > via_along;
    r.length = line.length;
    r.stage_seconds = seconds_to(line, stage_along, gates);
    return r;
}

// The candidate vias' route lengths (negative: none), in polygon order.
struct Candidates {
    f32 cost[kMaxCandidates];
    u32 count = 0;
    u32 step = 1;  // every step-th polygon is a candidate
};

void rate_candidates(const grim::NavMesh& nav, Vec3 spawn, const BotSite& site, f32 longest, Candidates* c) {
    c->step = nav.poly_count() / kMaxCandidates + 1;
    c->count = grim::min(nav.poly_count() / c->step, kMaxCandidates);
    for (u32 i = 0; i < c->count; ++i) {
        // A roof's centre snaps to the floor below it: no via of its own.
        const u32 poly = i * c->step;
        c->cost[i] = nav.poly_usable(poly) ? route_cost(nav, spawn, nav.poly_center(poly), site, longest) : -1.0f;
    }
}

// The untried candidate with the shortest route (marked tried), -1 when none is left.
i32 take_shortest(Candidates* c) {
    i32 best = -1;
    for (u32 i = 0; i < c->count; ++i) {
        if (c->cost[i] >= 0.0f && (best < 0 || c->cost[i] < c->cost[best])) best = static_cast<i32>(i);
    }
    if (best >= 0) c->cost[best] = -1.0f;
    return best;
}

// The length of the path from `from` to `to` when it is complete and stays `clear` units (2D)
// from `point`; a negative value otherwise.
f32 clear_leg(const grim::NavMesh& nav, Vec3 from, Vec3 to, Vec3 point, f32 clear) {
    Vec3 corners[kLegCorners];
    const grim::NavPath path = nav.find_path(from, to, grim::Span<Vec3>(corners, kLegCorners));
    if (path.count == 0 || path.partial || path.count == kLegCorners) return -1.0f;
    const auto flat = [](Vec3 v) { return Vec3(v.x, v.y, 0.0f); };
    for (u32 i = 1; i < path.count; ++i) {
        const Vec3 q = nearest_on_segment(flat(point), flat(corners[i - 1]), flat(corners[i]));
        if (grim::distance(flat(point), q) < clear) return -1.0f;
    }
    return path.length;
}

}  // namespace

void bot_derive_routes(const GameWorld& w, Vec3 spawn, BotSite* site) {
    const grim::NavMesh& nav = w.nav();
    const MapRuleLimits lim;
    Gates gates;
    gates.count = map_rule_gates(w, lim, gates.gate, kMaxMapGates);
    gates.run_speed = lim.run_speed;
    site->route_count = 1;
    Polyline kept[kMaxSiteRoutes];
    if (!append_leg(nav, spawn, site->center, &kept[0])) {
        site->route[0] = BotRoute{spawn, spawn};
        return;
    }
    site->route[0] = make_route(nav, kept[0], kept[0].length * 0.5f, gates);
    Candidates candidates;
    rate_candidates(nav, spawn, *site, kept[0].length * kRouteStretch, &candidates);
    for (i32 c = take_shortest(&candidates); c >= 0 && site->route_count < kMaxSiteRoutes;
         c = take_shortest(&candidates)) {
        Polyline& line = kept[site->route_count];
        const Vec3 via = nav.poly_center(static_cast<u32>(c) * candidates.step);
        f32 via_along = 0.0f;
        if (!route_through(nav, spawn, via, *site, kept[0].length * kRouteStretch, &line, &via_along)) continue;
        bool another_lane = goes_through(nav, line, via_along);
        for (u32 k = 0; k < site->route_count && another_lane; ++k) {
            another_lane = length_apart(nav, line, kept[k]) >= kLaneLength;
        }
        if (another_lane) site->route[site->route_count++] = make_route(nav, line, via_along, gates);
    }
}

bool bot_find_detour(const grim::NavMesh& nav, Vec3 from, Vec3 goal, Vec3 blocker, Vec3* via) {
    f32 length = 0.0f;
    return bot_find_detour_clear(nav, from, goal, blocker, kDetourClear, via, &length);
}

bool bot_find_detour_clear(const grim::NavMesh& nav, Vec3 from, Vec3 goal, Vec3 blocker, f32 clear, Vec3* via,
                           f32* length) {
    // The bot touches the blocker: its way out starts that close, but comes no closer.
    const f32 start_clear = grim::min(clear, grim::length2d(blocker - from) - 1.0f);
    struct Candidate {
        f32 least;  // no walk through its centre is shorter: the two straight lines
        u32 poly;
        // For a heap with the shortest on top; of equal ones, the lowest number.
        bool operator<(const Candidate& o) const { return least != o.least ? least > o.least : poly > o.poly; }
    };
    Candidate heap[kMaxDetourPolys];
    u32 count = 0;
    for (u32 i = 0; i < nav.poly_count() && count < kMaxDetourPolys; ++i) {
        if (!nav.poly_usable(i)) continue;  // a roof: its centre snaps to the floor below
        const Vec3 c = nav.poly_center(i);
        if (grim::length2d(c - from) <= kDetourRange) {
            heap[count++] = {grim::distance(from, c) + grim::distance(c, goal), i};
        }
    }
    std::make_heap(heap, heap + count);
    // The path searches are what costs time: the first candidate that cannot win ends them. The shortest walk wins, of
    // equal ones the polygon with the lowest number.
    f32 best = -1.0f;
    u32 best_poly = 0;
    while (count > 0 && (best < 0.0f || heap[0].least <= best)) {
        const u32 poly = heap[0].poly;
        std::pop_heap(heap, heap + count--);
        const Vec3 c = nav.poly_center(poly);
        const f32 there = clear_leg(nav, from, c, blocker, start_clear);
        if (there < 0.0f) continue;
        const f32 on = clear_leg(nav, c, goal, blocker, clear);
        if (on < 0.0f) continue;
        const f32 total = there + on;
        if (best >= 0.0f && (total > best || (total == best && poly > best_poly))) continue;
        best = total;
        best_poly = poly;
        *via = c;
    }
    *length = best;
    return best >= 0.0f;
}

}  // namespace game

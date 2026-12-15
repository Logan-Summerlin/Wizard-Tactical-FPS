// Property tests of compiled maps (.gbsp) against independent references.
//
//   * PVS conservativeness: two points in open leafs joined by an
//     unobstructed segment (a 4-unit box swept through the map's own
//     collision brushes, i.e. a line with 2 units of clearance) see each
//     other: each cluster is in the other's decompressed PVS row. The
//     collision brushes come from the .map source (grimc), the tree and the
//     PVS from ericw-tools qbsp/vis, so the two are independent.
//   * Visible faces survive the renderer's culling chain
//     (engine/render/world_vis.h: camera cluster -> PVS -> leaf bounds vs.
//     frustum -> leaf faces): for a point q of a face seen from an eye point,
//     the open leaf just in front of q lists the face, its cluster is in the
//     eye cluster's PVS row and its bounds contain q.
//   * Point -> leaf lookup equals a double-precision reference walk; leaf and
//     node bounds contain every point classified into them.
//   * Leaf contents agree with the collision brushes: a point well inside a
//     structural solid brush is in a solid leaf.
//   * leafs_in_bounds() is conservative: the leaf of every point of the box
//     is reported (also for degenerate boxes on node planes), and
//     bounds_visible_from() agrees with cluster_visible() for those leafs.
//
// Maps: the committed fixture tests/data/maps/test_room.* converted in
// memory (as in fixture_test.cpp), plus every .gbsp listed in the
// environment variable GRIM_TEST_GBSP (separated by ';'), for example the
// compiled content maps:
//
//   GRIM_TEST_GBSP="build/dev/base/maps/ashford_gb.gbsp;build/dev/base/maps/gb_box.gbsp"
//   build/dev/bin/grim_tests_grimc -tc="map property*"      (with that variable exported)
//
// Every random stream is seeded from the map name; failures print the map,
// the seed and the points involved.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/collision/collision.h"
#include "engine/core/hash.h"
#include "engine/core/rng.h"
#include "test_support.h"
#include "tools/grimc/convert.h"

using namespace grimc;
namespace gb = grim::gbsp;
using grim::usize;
using grim::Vec3;

namespace {

// Line-of-sight blockers: everything that is opaque to vis (solid, sky) plus
// liquids, so a segment never has to be judged through water.
constexpr u32 kSightMask = gb::kContentsSolid | gb::kContentsSky | gb::kMaskLiquid;
// Half-size of the box swept for line-of-sight: the segment keeps this much
// clearance from every blocker, far more than vis's plane epsilons.
constexpr f32 kClearance = 2.0f;
// Leaf/node bounds are stored as floats by qbsp; allow this much slack.
constexpr f32 kBoundsSlack = 1.0f;

struct MapUnderTest {
    std::string name;
    grim::BspMap map;
    grim::CollisionWorld world;
    u64 seed = 0;
};

Vec3 v3(const float* f) { return Vec3(f[0], f[1], f[2]); }

bool load_into(MapUnderTest& m, const std::vector<u8>& bytes) {
    const grim::Status st = m.map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Tools);
    if (!st.ok()) {
        MESSAGE("cannot load ", m.name, ": ", st.error().message);
        return false;
    }
    grim::CollisionData data;
    data.planes = m.map.planes();
    data.brushes = m.map.brushes();
    data.sides = m.map.brush_sides();
    data.models = m.map.models();
    const grim::Status cs = m.world.build(data, grim::MemTag::Tools);
    if (!cs.ok()) {
        MESSAGE("cannot build collision for ", m.name, ": ", cs.error().message);
        return false;
    }
    m.seed = grim::hash_bytes(m.name.data(), m.name.size());
    return true;
}

std::vector<std::string> split_list(const char* text) {
    std::vector<std::string> out;
    if (!text) return out;
    std::string cur;
    for (const char* p = text;; ++p) {
        if (*p == ';' || *p == '\0') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
            if (*p == '\0') break;
        } else {
            cur += *p;
        }
    }
    return out;
}

// The committed fixture plus GRIM_TEST_GBSP maps, loaded once.
std::vector<std::unique_ptr<MapUnderTest>>& maps_under_test() {
    static std::vector<std::unique_ptr<MapUnderTest>> maps = [] {
        std::vector<std::unique_ptr<MapUnderTest>> out;
        {
            const Bsp2File bsp = load_bsp2(grim_test::data_path("maps/test_room.bsp"));
            const MapFile src = load_map(grim_test::data_path("maps/test_room.map"));
            MaterialDb materials;
            materials.load(fs::path(GRIM_SOURCE_DIR) / "content/defs/materials.gdf");
            ConvertOptions o;
            o.name = "test_room";
            o.textures_dir = fs::path(GRIM_SOURCE_DIR) / "content/textures";
            o.threads = 2;
            const ConvertResult r = convert_bsp(bsp, src, materials, o);
            auto m = std::make_unique<MapUnderTest>();
            m->name = "test_room (fixture)";
            if (load_into(*m, r.file)) out.push_back(std::move(m));
        }
        const char* extra = std::getenv("GRIM_TEST_GBSP");
        if (!extra || !*extra) {
            MESSAGE("GRIM_TEST_GBSP not set: map properties are checked on the committed fixture only");
        }
        for (const std::string& path : split_list(extra)) {
            auto m = std::make_unique<MapUnderTest>();
            m->name = path;
            std::vector<u8> bytes;
            try {
                bytes = read_file(path);
            } catch (const Error& e) {
                FAIL_CHECK("GRIM_TEST_GBSP lists an unreadable map: ", path, ": ", e.what());
                continue;
            }
            if (load_into(*m, bytes)) {
                out.push_back(std::move(m));
            } else {
                FAIL_CHECK("GRIM_TEST_GBSP lists a map that does not load: ", path);
            }
        }
        return out;
    }();
    return maps;
}

grim::TraceResult sight_trace(const MapUnderTest& m, Vec3 a, Vec3 b) {
    const Vec3 h(kClearance, kClearance, kClearance);
    return m.world.trace_model(0, a, b, -h, h, kSightMask);
}

// A point in an open (contents 0) leaf with a cluster and kClearance of free
// space around it.
bool open_point(const MapUnderTest& m, Vec3 p) {
    const i32 leaf = m.map.leaf_for_point(p);
    if (leaf <= 0) return false;
    const gb::Leaf& l = m.map.leafs()[static_cast<usize>(leaf)];
    if (l.contents != 0 || l.cluster < 0) return false;
    return !sight_trace(m, p, p).start_solid;
}

Vec3 random_in(grim::Rng& rng, const grim::Bounds& b) {
    const f32 x = rng.range_f32(b.mins.x, b.maxs.x);
    const f32 y = rng.range_f32(b.mins.y, b.maxs.y);
    const f32 z = rng.range_f32(b.mins.z, b.maxs.z);
    return Vec3(x, y, z);
}

std::vector<Vec3> open_points(const MapUnderTest& m, grim::Rng& rng, usize want) {
    std::vector<Vec3> pts;
    const grim::Bounds wb = m.map.world_bounds();
    for (usize attempt = 0; attempt < want * 400 && pts.size() < want; ++attempt) {
        const Vec3 p = random_in(rng, wb);
        if (open_point(m, p)) pts.push_back(p);
    }
    return pts;
}

bool in_bounds(Vec3 p, const float* mins, const float* maxs, f32 slack) {
    for (usize k = 0; k < 3; ++k) {
        if (p[k] < mins[k] - slack || p[k] > maxs[k] + slack) return false;
    }
    return true;
}

bool leaf_lists_face(const grim::BspMap& map, i32 leaf, u32 face) {
    const gb::Leaf& l = map.leafs()[static_cast<usize>(leaf)];
    for (u32 i = 0; i < l.num_leaf_faces; ++i) {
        if (map.leaf_faces()[l.first_leaf_face + i] == face) return true;
    }
    return false;
}

// Reports a failure with context for the first few occurrences only; the
// caller checks the total afterwards.
struct FailureLog {
    int count = 0;
    template <typename... Args>
    void add(const Args&... args) {
        if (++count > 5) return;
        std::ostringstream os;
        (os << ... << args);
        FAIL_CHECK(os.str());
    }
};

std::string fmt_vec(Vec3 v) { return format("(%.3f %.3f %.3f)", v.x, v.y, v.z); }

}  // namespace

TEST_CASE("map property: unobstructed segments are in the PVS (conservative vis)") {
    for (auto& mp : maps_under_test()) {
        MapUnderTest& m = *mp;
        CAPTURE(m.name);
        CAPTURE(m.seed);
        if (!m.map.has_vis()) {
            MESSAGE(m.name, " has no vis data: PVS conservativeness skipped");
            continue;
        }
        grim::Rng rng(m.seed, 1);
        const std::vector<Vec3> pts = open_points(m, rng, 240);
        REQUIRE(pts.size() >= 40);
        FailureLog fails;
        usize checked = 0, cross_cluster = 0;
        std::set<std::pair<i32, i32>> cluster_pairs;
        auto check_pair = [&](Vec3 a, Vec3 b) {
            const grim::TraceResult tr = sight_trace(m, a, b);
            if (tr.start_solid || tr.hit()) return;
            ++checked;
            const i32 ca = m.map.cluster_for_point(a);
            const i32 cb = m.map.cluster_for_point(b);
            if (ca != cb) ++cross_cluster;
            cluster_pairs.insert({std::min(ca, cb), std::max(ca, cb)});
            if (!m.map.cluster_visible(ca, cb) || !m.map.cluster_visible(cb, ca)) {
                fails.add(m.name, ": clusters ", ca, " and ", cb, " see each other along ", fmt_vec(a), " -> ",
                          fmt_vec(b), " but the PVS says ", m.map.cluster_visible(ca, cb) ? "" : "!", "vis(a,b) ",
                          m.map.cluster_visible(cb, ca) ? "" : "!", "vis(b,a)");
            }
        };
        for (usize i = 0; i < pts.size(); ++i) {
            for (usize j = i + 1; j < pts.size(); ++j) check_pair(pts[i], pts[j]);
        }
        // Short hops between nearby points cross many small leafs.
        for (int i = 0; i < 20000; ++i) {
            const Vec3 a = pts[rng.next_below(static_cast<u32>(pts.size()))];
            const f32 dx = rng.range_f32(-192.0f, 192.0f);
            const f32 dy = rng.range_f32(-192.0f, 192.0f);
            const f32 dz = rng.range_f32(-96.0f, 96.0f);
            const Vec3 b = a + Vec3(dx, dy, dz);
            if (open_point(m, b)) check_pair(a, b);
        }
        // Culling efficiency (informational): mean share of clusters in a row.
        f64 visible_share = 0.0;
        for (u32 c = 0; c < m.map.num_clusters(); ++c) {
            visible_share += static_cast<f64>(m.map.visible_cluster_count(static_cast<i32>(c))) / m.map.num_clusters();
        }
        visible_share /= std::max(1u, m.map.num_clusters());
        MESSAGE(m.name, ": ", checked, " unobstructed segments, ", cross_cluster, " between different clusters, ",
                cluster_pairs.size(), " distinct cluster pairs, ", m.map.num_clusters(), " clusters, mean PVS row ",
                format("%.1f%%", visible_share * 100.0), " of the clusters");
        CHECK(fails.count == 0);
        CHECK(checked >= 500);
        CHECK(cross_cluster >= 100);
    }
}

TEST_CASE("map property: faces seen from an eye point survive PVS, leaf bounds and leaf faces") {
    for (auto& mp : maps_under_test()) {
        MapUnderTest& m = *mp;
        CAPTURE(m.name);
        CAPTURE(m.seed);
        grim::Rng rng(m.seed, 2);
        const std::vector<Vec3> eyes = open_points(m, rng, 96);
        REQUIRE(eyes.size() >= 20);
        const gb::Model& world = m.map.models()[0];
        const auto verts = m.map.vertices();
        const auto idx = m.map.indices();
        FailureLog not_listed, not_in_pvs, outside_leaf;
        usize face_points = 0, covered = 0, seen = 0;
        for (u32 fi = world.first_face; fi < world.first_face + world.num_faces; ++fi) {
            const gb::Face& f = m.map.faces()[fi];
            if (f.num_indices == 0) continue;
            const gb::Plane& pl = m.map.planes()[f.plane];
            const Vec3 n = v3(pl.normal);
            for (int s = 0; s < 4; ++s) {
                // A point well inside a random triangle of the face.
                const u32 tri = rng.next_below(f.num_indices / 3) * 3;
                const Vec3 a = v3(verts[idx[f.first_index + tri]].pos);
                const Vec3 b = v3(verts[idx[f.first_index + tri + 1]].pos);
                const Vec3 c = v3(verts[idx[f.first_index + tri + 2]].pos);
                f32 wa = rng.range_f32(0.1f, 1.0f), wb = rng.range_f32(0.1f, 1.0f), wc = rng.range_f32(0.1f, 1.0f);
                const f32 sum = wa + wb + wc;
                wa /= sum;
                wb /= sum;
                wc /= sum;
                const Vec3 q = a * wa + b * wb + c * wc;
                const Vec3 front = q + n * 0.25f;
                const i32 leaf = m.map.leaf_for_point(front);
                if (leaf <= 0 || (m.map.leafs()[static_cast<usize>(leaf)].contents & gb::kContentsSolid)) {
                    ++covered;  // another brush touches the face here (e.g. func_detail)
                    continue;
                }
                ++face_points;
                const gb::Leaf& lf = m.map.leafs()[static_cast<usize>(leaf)];
                if (!leaf_lists_face(m.map, leaf, fi)) {
                    not_listed.add(m.name, ": face ", fi, " point ", fmt_vec(q), " is in front of leaf ", leaf,
                                   " which does not list the face");
                }
                if (!in_bounds(q, lf.mins, lf.maxs, kBoundsSlack)) {
                    outside_leaf.add(m.name, ": face ", fi, " point ", fmt_vec(q), " lies outside the bounds of leaf ",
                                     leaf, " ", fmt_vec(v3(lf.mins)), " .. ", fmt_vec(v3(lf.maxs)));
                }
                // The eye sees q: sweep the clearance box to q + n * 2.25; the
                // final box contains `front`, so the segment eye -> front is
                // unobstructed too.
                const Vec3 target = q + n * (kClearance + 0.25f);
                for (int e = 0; e < 6; ++e) {
                    const Vec3 eye = eyes[rng.next_below(static_cast<u32>(eyes.size()))];
                    if (grim::dot(n, eye) - pl.dist < 4.0f) continue;  // back side: culled by design
                    const grim::TraceResult tr = sight_trace(m, eye, target);
                    if (tr.start_solid || tr.hit()) continue;
                    ++seen;
                    const i32 ce = m.map.cluster_for_point(eye);
                    if (!m.map.cluster_visible(ce, lf.cluster)) {
                        not_in_pvs.add(m.name, ": face ", fi, " point ", fmt_vec(q), " is visible from ", fmt_vec(eye),
                                       " (cluster ", ce, ") but its leaf ", leaf, " (cluster ", lf.cluster,
                                       ") is not in the PVS");
                    }
                }
            }
        }
        MESSAGE(m.name, ": ", face_points, " face points (", covered, " covered by solid), ", seen,
                " eye->face sightlines");
        CHECK(not_listed.count == 0);
        CHECK(outside_leaf.count == 0);
        CHECK(not_in_pvs.count == 0);
        CHECK(face_points >= 100);
        CHECK(seen >= 100);
    }
}

TEST_CASE("map property: point lookup equals a reference walk and stays inside leaf and node bounds") {
    for (auto& mp : maps_under_test()) {
        MapUnderTest& m = *mp;
        CAPTURE(m.name);
        CAPTURE(m.seed);
        grim::Rng rng(m.seed, 3);
        const grim::Bounds wb = m.map.world_bounds().expanded(64.0f);
        const i32 head = m.map.models()[0].head_node;
        REQUIRE(head >= 0);
        FailureLog mismatch, outside;
        usize walked = 0, open = 0;
        for (int i = 0; i < 20000; ++i) {
            const Vec3 p = random_in(rng, wb);
            // Reference walk in double precision; points within 1e-3 of a
            // node plane are skipped (their side depends on rounding).
            i32 node = head;
            bool ambiguous = false;
            std::vector<i32> path;
            while (node >= 0) {
                const gb::Node& n = m.map.nodes()[static_cast<usize>(node)];
                const gb::Plane& pl = m.map.planes()[n.plane];
                const double d = static_cast<double>(pl.normal[0]) * p.x + static_cast<double>(pl.normal[1]) * p.y +
                                 static_cast<double>(pl.normal[2]) * p.z - static_cast<double>(pl.dist);
                if (std::fabs(d) < 1e-3) ambiguous = true;
                path.push_back(node);
                node = n.children[d >= 0.0 ? 0 : 1];
            }
            if (ambiguous) continue;
            ++walked;
            const i32 ref_leaf = -(node + 1);
            const i32 leaf = m.map.leaf_for_point(p);
            if (leaf != ref_leaf) mismatch.add(m.name, ": ", fmt_vec(p), " leaf ", leaf, ", reference ", ref_leaf);
            if (ref_leaf <= 0) continue;  // leaf 0: shared solid leaf without meaningful bounds
            const gb::Leaf& l = m.map.leafs()[static_cast<usize>(ref_leaf)];
            if (l.contents & gb::kContentsSolid) continue;
            ++open;
            if (!in_bounds(p, l.mins, l.maxs, kBoundsSlack)) {
                outside.add(m.name, ": ", fmt_vec(p), " is in leaf ", ref_leaf, " but outside its bounds ",
                            fmt_vec(v3(l.mins)), " .. ", fmt_vec(v3(l.maxs)));
            }
            for (i32 nd : path) {
                const gb::Node& n = m.map.nodes()[static_cast<usize>(nd)];
                if (!in_bounds(p, n.mins, n.maxs, kBoundsSlack)) {
                    outside.add(m.name, ": ", fmt_vec(p), " is below node ", nd, " but outside its bounds ",
                                fmt_vec(v3(n.mins)), " .. ", fmt_vec(v3(n.maxs)));
                }
            }
        }
        MESSAGE(m.name, ": ", walked, " points walked, ", open, " in open leafs");
        CHECK(mismatch.count == 0);
        CHECK(outside.count == 0);
        CHECK(open >= 1000);
    }
}

TEST_CASE("map property: leaf contents agree with the collision brushes") {
    for (auto& mp : maps_under_test()) {
        MapUnderTest& m = *mp;
        CAPTURE(m.name);
        CAPTURE(m.seed);
        grim::Rng rng(m.seed, 4);
        const gb::Model& world = m.map.models()[0];
        // Signed distance of p to a brush (max over its planes): < -margin
        // means well inside.
        auto brush_depth = [&](const gb::Brush& b, Vec3 p) {
            double worst = -1e30;
            for (u32 s = 0; s < b.num_sides; ++s) {
                const gb::Plane& pl = m.map.planes()[m.map.brush_sides()[b.first_side + s].plane];
                const double d = static_cast<double>(pl.normal[0]) * p.x + static_cast<double>(pl.normal[1]) * p.y +
                                 static_cast<double>(pl.normal[2]) * p.z - static_cast<double>(pl.dist);
                worst = std::max(worst, d);
            }
            return worst;
        };
        FailureLog solid_fail, liquid_fail;
        usize in_structural = 0, in_detail = 0, detail_in_solid_leaf = 0, in_liquid = 0;
        for (int i = 0; i < 20000; ++i) {
            // Half the points inside a random world brush, half anywhere.
            Vec3 p;
            if ((i & 1) && world.num_brushes > 0) {
                const gb::Brush& b = m.map.brushes()[world.first_brush + rng.next_below(world.num_brushes)];
                p = random_in(rng, grim::Bounds(v3(b.mins), v3(b.maxs)));
            } else {
                p = random_in(rng, m.map.world_bounds());
            }
            bool structural = false, detail = false;
            u32 liquid = 0;
            for (u32 bi = world.first_brush; bi < world.first_brush + world.num_brushes; ++bi) {
                const gb::Brush& b = m.map.brushes()[bi];
                if (brush_depth(b, p) >= -0.25) continue;
                if (b.contents & (gb::kContentsSolid | gb::kContentsSky)) {
                    if (b.contents & gb::kContentsDetail) {
                        detail = true;
                    } else {
                        structural = true;
                    }
                }
                liquid |= b.contents & gb::kMaskLiquid;
            }
            const u32 leaf_contents = m.map.leaf_contents_for_point(p);
            if (structural) {
                ++in_structural;
                if (!(leaf_contents & gb::kContentsSolid)) {
                    solid_fail.add(m.name, ": ", fmt_vec(p), " is inside a structural solid brush but its leaf ",
                                   m.map.leaf_for_point(p), " has contents ", leaf_contents);
                }
            } else if (detail) {
                ++in_detail;
                if (leaf_contents & gb::kContentsSolid) ++detail_in_solid_leaf;
            } else if (liquid) {
                ++in_liquid;
                if ((leaf_contents & liquid) == 0) {
                    liquid_fail.add(m.name, ": ", fmt_vec(p), " is inside a liquid brush (", liquid,
                                    ") but its leaf has contents ", leaf_contents);
                }
            }
        }
        MESSAGE(m.name, ": ", in_structural, " points in structural solid, ", in_detail, " in detail brushes (",
                detail_in_solid_leaf, " of them in solid leafs), ", in_liquid, " in liquids");
        CHECK(solid_fail.count == 0);
        CHECK(liquid_fail.count == 0);
        CHECK(in_structural >= 1000);
    }
}

TEST_CASE("map property: leafs_in_bounds is conservative and bounds_visible_from agrees") {
    for (auto& mp : maps_under_test()) {
        MapUnderTest& m = *mp;
        CAPTURE(m.name);
        CAPTURE(m.seed);
        grim::Rng rng(m.seed, 5);
        const grim::Bounds wb = m.map.world_bounds();
        std::vector<i32> found(4096);
        FailureLog missing, vis_mismatch;
        usize boxes = 0, plane_points = 0;
        auto reported = [&](const grim::Bounds& b, usize* count) {
            const u32 total = m.map.leafs_in_bounds(b, grim::Span<i32>(found.data(), found.size()));
            REQUIRE(total <= found.size());
            *count = total;
        };
        for (int i = 0; i < 3000; ++i) {
            const Vec3 c = random_in(rng, wb);
            const f32 hx = (i % 5 == 0) ? 0.0f : rng.range_f32(0.0f, 128.0f);
            const f32 hy = (i % 5 == 0) ? 0.0f : rng.range_f32(0.0f, 128.0f);
            const f32 hz = (i % 5 == 0) ? 0.0f : rng.range_f32(0.0f, 64.0f);
            const grim::Bounds b(c - Vec3(hx, hy, hz), c + Vec3(hx, hy, hz));
            usize count = 0;
            reported(b, &count);
            ++boxes;
            bool any_visible = false;
            const i32 from = static_cast<i32>(rng.next_below(std::max(1u, m.map.num_clusters())));
            for (int s = 0; s < 24; ++s) {
                Vec3 p;
                if (s < 8) {
                    p = Vec3((s & 1) ? b.maxs.x : b.mins.x, (s & 2) ? b.maxs.y : b.mins.y,
                             (s & 4) ? b.maxs.z : b.mins.z);
                } else {
                    p = random_in(rng, b);
                }
                const i32 leaf = m.map.leaf_for_point(p);
                if (std::find(found.begin(), found.begin() + static_cast<std::ptrdiff_t>(count), leaf) ==
                    found.begin() + static_cast<std::ptrdiff_t>(count)) {
                    missing.add(m.name, ": leaf ", leaf, " of ", fmt_vec(p), " is not reported for the box ",
                                fmt_vec(b.mins), " .. ", fmt_vec(b.maxs));
                }
                const i32 cl = m.map.leafs()[static_cast<usize>(leaf)].cluster;
                if (cl >= 0 && m.map.cluster_visible(from, cl)) any_visible = true;
            }
            if (any_visible && !m.map.bounds_visible_from(from, b)) {
                vis_mismatch.add(m.name, ": a sampled leaf of the box ", fmt_vec(b.mins), " .. ", fmt_vec(b.maxs),
                                 " is visible from cluster ", from, " but bounds_visible_from says no");
            }
        }
        // Degenerate boxes exactly on (rounded onto) node planes, where the
        // side test of leaf_for_point and leafs_in_bounds must agree.
        for (int i = 0; i < 3000; ++i) {
            const gb::Node& n = m.map.nodes()[rng.next_below(static_cast<u32>(m.map.nodes().size()))];
            const gb::Plane& pl = m.map.planes()[n.plane];
            const Vec3 nrm = v3(pl.normal);
            Vec3 p = random_in(rng, grim::Bounds(v3(n.mins), v3(n.maxs)));
            p = p - nrm * (grim::dot(nrm, p) - pl.dist);
            usize count = 0;
            reported(grim::Bounds(p, p), &count);
            ++plane_points;
            const i32 leaf = m.map.leaf_for_point(p);
            if (std::find(found.begin(), found.begin() + static_cast<std::ptrdiff_t>(count), leaf) ==
                found.begin() + static_cast<std::ptrdiff_t>(count)) {
                missing.add(m.name, ": leaf ", leaf, " of the on-plane point ", fmt_vec(p),
                            " is not reported for its own point box");
            }
        }
        MESSAGE(m.name, ": ", boxes, " boxes, ", plane_points, " on-plane point boxes");
        CHECK(missing.count == 0);
        CHECK(vis_mismatch.count == 0);
    }
}

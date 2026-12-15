// WorldVis (engine/render/world_vis.h) against a brute-force reference over
// long random camera sequences on the three-room map of world_test_map.h.
//
// The reference recomputes the documented rules from scratch every frame
// (camera leaf -> cluster -> PVS row, leaf bounds vs. frustum, world faces
// only, back faces culled unless two-sided, face bounds vs. frustum) with no
// caching, so the PVS leaf cache, the per-face frame stamps, r_novis and
// r_lockpvs are exercised across cluster changes. Every frame also checks
// the index output: the batch / sky / liquid / brush-entity ranges tile
// [0, count) without gaps or overlaps, and the world ranges hold exactly the
// triangles of the visible faces, once each.
#include <doctest.h>

#include <algorithm>
#include <array>
#include <ostream>
#include <set>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/core/rng.h"
#include "engine/render/world_vis.h"
#include "world_test_map.h"

using namespace grim;

namespace grim {
// Readable CAPTURE output (internal linkage: test-only printer).
// NOLINTNEXTLINE(misc-use-anonymous-namespace): argument-dependent lookup must find it in namespace grim itself
static std::ostream& operator<<(std::ostream& os, const Vec3& v) {
    return os << '(' << v.x << ' ' << v.y << ' ' << v.z << ')';
}
}  // namespace grim

namespace {

constexpr f32 kBackfaceEpsilon = 0.01f;  // world_vis.cpp: faces this close behind their plane stay

Vec3 v3(const float* f) { return Vec3(f[0], f[1], f[2]); }

std::set<u32> reference_faces(const BspMap& map, const WorldVis& vis, const WorldVisInput& in) {
    const auto leafs = map.leafs();
    const i32 leaf = map.leaf_for_point(in.eye);
    const i32 cluster = leaf >= 0 ? leafs[static_cast<usize>(leaf)].cluster : -1;
    const u32 contents = leaf >= 0 ? leafs[static_cast<usize>(leaf)].contents : gbsp::kContentsSolid;
    const bool draw_all = in.novis || leaf <= 0 || cluster < 0 || (contents & gbsp::kContentsSolid) != 0;
    std::set<u32> out;
    for (const gbsp::Leaf& lf : leafs) {
        if (!draw_all && (lf.cluster < 0 || !map.cluster_visible(cluster, lf.cluster))) continue;
        if (!in.frustum.test_bounds(Bounds(v3(lf.mins), v3(lf.maxs)))) continue;
        for (u32 k = 0; k < lf.num_leaf_faces; ++k) {
            const u32 fi = map.leaf_faces()[lf.first_leaf_face + k];
            if (vis.face_model(fi) != 0 || vis.face_kind(fi) == WorldFaceKind::Skip) continue;
            const gbsp::Face& f = map.faces()[fi];
            if (!vis.face_two_sided(fi)) {
                const gbsp::Plane& p = map.planes()[f.plane];
                if (dot(v3(p.normal), in.eye) - p.dist < -kBackfaceEpsilon) continue;
            }
            if (!in.frustum.test_bounds(Bounds(v3(f.mins), v3(f.maxs)).expanded(1.0f))) continue;
            out.insert(fi);
        }
    }
    return out;
}

using Tri = std::array<u32, 3>;

}  // namespace

TEST_CASE("world vis reference: random camera sequences match a brute-force reference") {
    world_test::MapData data;
    const world_test::Rooms rooms = world_test::build_rooms(data);
    GRIM_UNUSED(rooms);
    BspMap map;
    REQUIRE(world_test::load(data, map));
    std::vector<u32> flags;
    for (const gbsp::Material& m : map.materials()) flags.push_back(m.flags);
    WorldVis vis;
    REQUIRE(static_cast<bool>(vis.init(map, Span<const u32>(flags.data(), flags.size()), MemTag::Temp)));
    std::vector<u32> indices(vis.max_indices() + 64, 0xDEADBEEFu);

    Rng rng(20261214);
    std::set<u32> locked_set;
    bool have_locked = false;
    int frames_checked = 0, cluster_changes = 0, nonempty = 0;
    i32 last_cluster = -2;
    for (int frame = 0; frame < 3000; ++frame) {
        CAPTURE(frame);
        // Mostly inside the rooms (x -1024..512), sometimes outside the tree region.
        // Braced initialisers: the draws happen left to right on every compiler.
        const Vec3 eye{rng.range_f32(-1100.0f, 600.0f), rng.range_f32(-300.0f, 300.0f), rng.range_f32(-20.0f, 280.0f)};
        const Angles ang{rng.range_f32(-89.0f, 89.0f), rng.range_f32(-180.0f, 180.0f), 0.0f};
        const f32 hfov = deg_to_rad(rng.range_f32(60.0f, 150.0f));
        WorldVisInput in;
        in.eye = eye;
        const f32 aspect = rng.range_f32(1.0f, 2.0f);
        in.frustum = Frustum::from_camera(eye, ang, hfov, aspect, 4.0f, 8192.0f);
        in.novis = rng.next_below(10) == 0;
        in.lock = rng.next_below(8) == 0;
        CAPTURE(eye);
        CAPTURE(in.novis);
        CAPTURE(in.lock);

        const u32 n = vis.update(in, indices.data(), vis.max_indices());
        REQUIRE(n <= vis.max_indices());
        CHECK(vis.stats().overflow == 0u);

        // Visible face set: reference, or the locked set while r_lockpvs holds.
        const auto got = vis.visible_faces();
        const std::set<u32> got_set(got.begin(), got.end());
        CHECK(got_set.size() == got.size());  // each face once
        if (in.lock && have_locked) {
            CHECK(got_set == locked_set);
        } else {
            const std::set<u32> ref = reference_faces(map, vis, in);
            CHECK(got_set == ref);
            locked_set = got_set;
            have_locked = true;
            ++frames_checked;
            if (vis.stats().camera_cluster != last_cluster) ++cluster_changes;
            last_cluster = vis.stats().camera_cluster;
        }
        nonempty += got.empty() ? 0 : 1;

        // Index ranges tile [0, n).
        struct Range {
            u32 first, count;
            bool world;
        };
        std::vector<Range> ranges;
        for (const WorldBatch& b : vis.opaque_batches()) ranges.push_back({b.first_index, b.index_count, true});
        for (const WorldBatch& b : vis.alpha_batches()) ranges.push_back({b.first_index, b.index_count, true});
        if (vis.sky_index_count()) ranges.push_back({vis.sky_first_index(), vis.sky_index_count(), true});
        for (const WorldLiquidDraw& l : vis.liquids()) ranges.push_back({l.first_index, l.index_count, true});
        for (const WorldBatch& b : vis.model_batches()) ranges.push_back({b.first_index, b.index_count, false});
        std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) { return a.first < b.first; });
        u32 cursor = 0;
        for (const Range& r : ranges) {
            CHECK(r.first == cursor);
            cursor = r.first + r.count;
        }
        CHECK(cursor == n);

        // World ranges hold exactly the visible faces' triangles.
        std::vector<Tri> emitted, expected;
        for (const Range& r : ranges) {
            if (!r.world) continue;
            REQUIRE(r.count % 3 == 0);
            for (u32 k = 0; k < r.count; k += 3) {
                emitted.push_back({indices[r.first + k], indices[r.first + k + 1], indices[r.first + k + 2]});
            }
        }
        for (u32 fi : got) {
            const gbsp::Face& f = map.faces()[fi];
            for (u32 k = 0; k < f.num_indices; k += 3) {
                const auto idx = map.indices();
                expected.push_back({idx[f.first_index + k], idx[f.first_index + k + 1], idx[f.first_index + k + 2]});
            }
        }
        std::sort(emitted.begin(), emitted.end());
        std::sort(expected.begin(), expected.end());
        CHECK(emitted == expected);
        // Nothing written past the returned count.
        for (usize k = vis.max_indices(); k < indices.size(); ++k) REQUIRE(indices[k] == 0xDEADBEEFu);
    }
    MESSAGE(frames_checked, " frames against the reference, ", cluster_changes, " camera cluster changes, ", nonempty,
            " frames with visible faces");
    CHECK(frames_checked > 2000);
    CHECK(cluster_changes > 500);
    CHECK(nonempty > 1000);
}

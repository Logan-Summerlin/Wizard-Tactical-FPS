// Property and reference tests for engine/bsp on generated inputs:
//   * random BSP trees with axial and arbitrary planes: leaf_for_point()
//     equals a double-precision reference walk; leafs_in_bounds() is
//     conservative (the leaf of every point of the box is reported, also for
//     point boxes exactly on node planes), reports open leafs once, and its
//     Span overload agrees with the callback; bounds_visible_from() is the
//     OR of cluster_visible() over the reported leafs;
//   * PVS rows read back exactly as written (matrix and on-demand cache
//     modes, including the documented pointer lifetime of cached rows);
//   * the run-length coder round-trips random rows within its size bound,
//     rejects every truncation, and vis_count_bits() matches a naive count.
// Every random stream is seeded; CAPTURE prints the seed on failure.
#include <doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <ostream>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/bsp_vis.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/rng.h"

using namespace grim;

namespace grim {
// Readable CAPTURE output (internal linkage: test-only printer).
// NOLINTNEXTLINE(misc-use-anonymous-namespace): argument-dependent lookup must find it in namespace grim itself
static std::ostream& operator<<(std::ostream& os, const Vec3& v) {
    return os << '(' << v.x << ' ' << v.y << ' ' << v.z << ')';
}
}  // namespace grim

namespace {

void set3(float* dst, float a, float b, float c) {
    dst[0] = a;
    dst[1] = b;
    dst[2] = c;
}

// A random tree: leaf 0 is the shared solid leaf (cluster -1), every other
// leaf is open and is its own cluster.
struct RandomTree {
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs;
    std::vector<u8> rows;  // decompressed PVS, num_clusters rows
    u32 num_clusters = 0;
    u32 row_bytes = 0;

    gbsp::Plane random_plane(Rng& rng) {
        gbsp::Plane p{};
        const u32 kind = rng.next_below(4);
        if (kind < 3) {
            // Axial: positive axes keep their type, negative ones are type 3.
            const bool negative = rng.next_bool();
            p.normal[kind] = negative ? -1.0f : 1.0f;
            p.type = negative ? 3u : kind;
        } else {
            f32 x, y, z, len;
            do {
                x = rng.range_f32(-1.0f, 1.0f);
                y = rng.range_f32(-1.0f, 1.0f);
                z = rng.range_f32(-1.0f, 1.0f);
                len = std::sqrt(x * x + y * y + z * z);
            } while (len < 0.2f || len > 1.0f);
            set3(p.normal, x / len, y / len, z / len);
            p.type = 3;
        }
        // Integer and fractional distances.
        p.dist = rng.next_bool() ? static_cast<f32>(rng.range_i32(-512, 512)) : rng.range_f32(-512.0f, 512.0f);
        return p;
    }

    i32 make(Rng& rng, u32 depth, u32 max_depth) {
        if (depth >= max_depth || (depth >= 2 && rng.next_below(8) == 0)) {
            if (rng.next_below(4) == 0) return -1;  // shared solid leaf 0
            gbsp::Leaf l{};
            l.contents = gbsp::kContentsEmpty;
            l.cluster = static_cast<i32>(leafs.size() - 1);
            set3(l.mins, -4096, -4096, -4096);
            set3(l.maxs, 4096, 4096, 4096);
            leafs.push_back(l);
            return -static_cast<i32>(leafs.size());  // -(index + 1)
        }
        const i32 index = static_cast<i32>(nodes.size());
        nodes.emplace_back();
        planes.push_back(random_plane(rng));
        gbsp::Node n{};
        n.plane = static_cast<u32>(planes.size() - 1);
        set3(n.mins, -4096, -4096, -4096);
        set3(n.maxs, 4096, 4096, 4096);
        n.children[0] = make(rng, depth + 1, max_depth);
        n.children[1] = make(rng, depth + 1, max_depth);
        nodes[static_cast<usize>(index)] = n;
        return index;
    }

    void build(Rng& rng, u32 max_depth) {
        gbsp::Leaf solid{};
        solid.contents = gbsp::kContentsSolid;
        solid.cluster = -1;
        set3(solid.mins, -4096, -4096, -4096);
        set3(solid.maxs, 4096, 4096, 4096);
        leafs.push_back(solid);
        make(rng, 0, max_depth);
        num_clusters = static_cast<u32>(leafs.size() - 1);
        row_bytes = (num_clusters + 7) / 8;
        rows.assign(static_cast<usize>(num_clusters) * row_bytes, 0);
        for (u32 c = 0; c < num_clusters; ++c) {
            u8* row = rows.data() + static_cast<usize>(c) * row_bytes;
            const u32 density = rng.next_below(4);  // 0: sparse .. 3: dense
            for (u32 o = 0; o < num_clusters; ++o) {
                if (o == c || rng.next_below(4) < density) row[o >> 3] |= static_cast<u8>(1u << (o & 7));
            }
        }
    }

    bool write(Array<u8>& out) const {
        GbspWriter w;
        w.set_flags(gbsp::kHeaderHasVis);
        w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
        w.set_planes(planes);
        w.set_nodes(nodes);
        w.set_leafs(leafs);
        gbsp::Model world{};
        set3(world.mins, -1024, -1024, -1024);
        set3(world.maxs, 1024, 1024, 1024);
        world.head_node = nodes.empty() ? -1 : 0;
        w.set_models(Span<const gbsp::Model>(&world, 1));
        w.set_visibility_rows(num_clusters, rows);
        return w.write(out).ok();
    }

    bool row_bit(u32 from, u32 to) const {
        return ((static_cast<u32>(rows[static_cast<usize>(from) * row_bytes + (to >> 3)]) >> (to & 7u)) & 1u) != 0;
    }
};

Vec3 random_point(Rng& rng, f32 extent) {
    const f32 x = rng.range_f32(-extent, extent);
    const f32 y = rng.range_f32(-extent, extent);
    const f32 z = rng.range_f32(-extent, extent);
    return Vec3(x, y, z);
}

// Reference point classification in double precision. Returns false when
// the point lies within `eps` of a plane on its path (side ambiguous).
bool reference_leaf(const RandomTree& t, Vec3 p, f64 eps, i32* leaf) {
    i32 node = 0;
    while (node >= 0) {
        const gbsp::Node& n = t.nodes[static_cast<usize>(node)];
        const gbsp::Plane& pl = t.planes[n.plane];
        const f64 d = static_cast<f64>(pl.normal[0]) * p.x + static_cast<f64>(pl.normal[1]) * p.y +
                      static_cast<f64>(pl.normal[2]) * p.z - static_cast<f64>(pl.dist);
        if (std::fabs(d) < eps) return false;
        node = n.children[d >= 0.0 ? 0 : 1];
    }
    *leaf = -(node + 1);
    return true;
}

std::vector<i32> leafs_of(const BspMap& map, const Bounds& b) {
    std::vector<i32> out;
    map.for_each_leaf_in_bounds(b, [&](i32 leaf) { out.push_back(leaf); });
    return out;
}

bool contains(const std::vector<i32>& v, i32 x) { return std::find(v.begin(), v.end(), x) != v.end(); }

}  // namespace

TEST_CASE("bsp property: random trees, point lookup and leafs_in_bounds against references") {
    for (u64 seed = 1; seed <= 12; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 77);
        RandomTree tree;
        tree.build(rng, 4 + static_cast<u32>(seed % 7));
        Array<u8> file(MemTag::Tools);
        REQUIRE(tree.write(file));
        BspMap map;
        const Status st = map.load(file.span());
        REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
        REQUIRE(map.num_clusters() == tree.num_clusters);

        // Point lookup equals the reference walk away from planes.
        int compared = 0;
        for (int i = 0; i < 2000; ++i) {
            const Vec3 p = random_point(rng, 700.0f);
            i32 ref = 0;
            if (!reference_leaf(tree, p, 1e-3, &ref)) continue;
            ++compared;
            CAPTURE(p);
            REQUIRE(map.leaf_for_point(p) == ref);
            CHECK(map.cluster_for_point(p) == tree.leafs[static_cast<usize>(ref)].cluster);
            CHECK(map.leaf_contents_for_point(p) == tree.leafs[static_cast<usize>(ref)].contents);
        }
        CHECK(compared > 1500);

        // Boxes: the leaf of every corner and of random interior points is
        // reported; open leafs at most once; the Span overload agrees.
        std::vector<i32> span_out(tree.leafs.size() * 2 + 8);
        for (int i = 0; i < 400; ++i) {
            const Vec3 c = random_point(rng, 600.0f);
            const f32 hx = rng.range_f32(0.0f, 200.0f);
            const f32 hy = rng.range_f32(0.0f, 200.0f);
            const f32 hz = rng.range_f32(0.0f, 200.0f);
            const Bounds b(c - Vec3(hx, hy, hz), c + Vec3(hx, hy, hz));
            const std::vector<i32> found = leafs_of(map, b);
            CAPTURE(b.mins);
            CAPTURE(b.maxs);
            for (int s = 0; s < 32; ++s) {
                const Vec3 p = s < 8 ? Vec3((s & 1) ? b.maxs.x : b.mins.x, (s & 2) ? b.maxs.y : b.mins.y,
                                            (s & 4) ? b.maxs.z : b.mins.z)
                                     : Vec3{rng.range_f32(b.mins.x, b.maxs.x), rng.range_f32(b.mins.y, b.maxs.y),
                                            rng.range_f32(b.mins.z, b.maxs.z)};
                CAPTURE(p);
                CHECK(contains(found, map.leaf_for_point(p)));
            }
            for (i32 leaf : found) {
                if (leaf != 0) CHECK(std::count(found.begin(), found.end(), leaf) == 1);
            }
            const u32 total = map.leafs_in_bounds(b, Span<i32>(span_out.data(), span_out.size()));
            CHECK(total == found.size());
            CHECK(std::equal(found.begin(), found.end(), span_out.begin()));
            // A short output span is filled up to its size; the total is still exact.
            if (found.size() > 1) {
                std::vector<i32> small(found.size() - 1, -7);
                CHECK(map.leafs_in_bounds(b, Span<i32>(small.data(), small.size())) == found.size());
                CHECK(std::equal(small.begin(), small.end(), found.begin()));
            }
            // bounds_visible_from is exactly the OR over the reported leafs.
            const i32 from = static_cast<i32>(rng.next_below(tree.num_clusters));
            bool expect = false;
            for (i32 leaf : found) {
                const i32 cl = tree.leafs[static_cast<usize>(leaf)].cluster;
                expect = expect || (cl >= 0 && tree.row_bit(static_cast<u32>(from), static_cast<u32>(cl)));
            }
            CHECK(map.bounds_visible_from(from, b) == expect);
            CHECK(map.bounds_visible_from(-1, b));  // invalid cluster: conservative
        }

        // Point boxes exactly on (rounded onto) node planes classify like the
        // point (regression: leafs_in_bounds summed the plane distance in a
        // different order than leaf_for_point, so float rounding could send
        // an on-plane point box to the other child).
        int on_plane = 0;
        for (int i = 0; i < 3000 && !tree.nodes.empty(); ++i) {
            const gbsp::Plane& pl = tree.planes[tree.nodes[rng.next_below(static_cast<u32>(tree.nodes.size()))].plane];
            const Vec3 n(pl.normal[0], pl.normal[1], pl.normal[2]);
            Vec3 p = random_point(rng, 600.0f);
            p = p - n * (dot(n, p) - pl.dist);
            const i32 leaf = map.leaf_for_point(p);
            CAPTURE(p);
            CHECK(contains(leafs_of(map, Bounds(p, p)), leaf));
            // Tiny boxes around the point too.
            const f32 e = rng.range_f32(0.0f, 1e-3f);
            CHECK(contains(leafs_of(map, Bounds(p - Vec3(e, e, e), p + Vec3(e, e, e))), leaf));
            ++on_plane;
        }
        CHECK(on_plane > 0);

        // PVS rows read back as written.
        for (u32 c = 0; c < tree.num_clusters; ++c) {
            const u8* row = map.pvs_row(static_cast<i32>(c));
            REQUIRE(row != nullptr);
            CHECK(std::memcmp(row, tree.rows.data() + static_cast<usize>(c) * tree.row_bytes, tree.row_bytes) == 0);
            CHECK(map.visible_cluster_count(static_cast<i32>(c)) == vis_count_bits(row, tree.num_clusters));
            for (u32 o = 0; o < tree.num_clusters; ++o) {
                CHECK(map.cluster_visible(static_cast<i32>(c), static_cast<i32>(o)) == tree.row_bit(c, o));
            }
        }
        // Invalid clusters get the all-visible row with clear tail bits.
        const u8* all = map.pvs_row(-1);
        CHECK(vis_count_bits(all, tree.row_bytes * 8) == tree.num_clusters);
        CHECK(map.pvs_row(static_cast<i32>(tree.num_clusters)) == all);
        CHECK(map.cluster_visible(-1, 0));
        CHECK(map.cluster_visible(0, static_cast<i32>(tree.num_clusters)));
    }
}

TEST_CASE("bsp property: on-demand PVS cache returns the written rows under eviction") {
    // 12000 clusters: the decompressed matrix (18 MB) exceeds
    // kPvsMatrixMaxBytes, so rows are decoded into the 64-row cache.
    const u32 clusters = 12000;
    const u32 row_bytes = (clusters + 7) / 8;
    Rng rng(4242);
    std::vector<u8> rows(static_cast<usize>(clusters) * row_bytes, 0);
    auto bit = [&](u32 c, u32 o) {
        return (static_cast<u32>(rows[static_cast<usize>(c) * row_bytes + (o >> 3)]) >> (o & 7u)) & 1u;
    };
    for (u32 c = 0; c < clusters; ++c) {
        u8* r = rows.data() + static_cast<usize>(c) * row_bytes;
        r[c >> 3] |= static_cast<u8>(1u << (c & 7));
        const u32 extra = rng.next_below(24);
        for (u32 k = 0; k < extra; ++k) {
            const u32 o = rng.next_below(clusters);
            r[o >> 3] |= static_cast<u8>(1u << (o & 7));
        }
        if (c % 500 == 0) std::memset(r + row_bytes / 4, 0xFF, row_bytes / 8);  // a few dense runs
    }
    std::vector<gbsp::Plane> planes(1);
    planes[0].normal[0] = 1.0f;
    gbsp::Node node{};
    node.children[0] = -2;  // leaf 1
    node.children[1] = -1;  // leaf 0
    set3(node.mins, -64, -64, -64);
    set3(node.maxs, 64, 64, 64);
    std::vector<gbsp::Leaf> leafs(2);
    leafs[0].contents = gbsp::kContentsSolid;
    leafs[0].cluster = -1;
    leafs[1].cluster = static_cast<i32>(clusters - 1);
    gbsp::Model world{};
    world.head_node = 0;
    GbspWriter w;
    w.set_flags(gbsp::kHeaderHasVis);
    w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
    w.set_planes(planes);
    w.set_nodes(Span<const gbsp::Node>(&node, 1));
    w.set_leafs(leafs);
    w.set_models(Span<const gbsp::Model>(&world, 1));
    w.set_visibility_rows(clusters, rows);
    Array<u8> file(MemTag::Tools);
    REQUIRE(w.write(file).ok());
    BspMap map;
    const Status st = map.load(file.span());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
    REQUIRE_FALSE(map.pvs_is_matrix());

    // Random queries with a working set larger than the cache.
    for (int i = 0; i < 20000; ++i) {
        const u32 c = (i % 3 == 0) ? rng.next_below(80) : rng.next_below(clusters);
        const u32 o = rng.next_below(clusters);
        CAPTURE(c);
        CAPTURE(o);
        REQUIRE(map.cluster_visible(static_cast<i32>(c), static_cast<i32>(o)) == (bit(c, o) != 0));
    }
    // A row pointer stays valid for kPvsCacheRows - 1 further misses.
    for (int round = 0; round < 20; ++round) {
        const u32 c = rng.next_below(clusters);
        const u8* row = map.pvs_row(static_cast<i32>(c));
        std::vector<u32> others;
        while (others.size() < BspMap::kPvsCacheRows - 1) {
            const u32 o = rng.next_below(clusters);
            if (o != c && std::find(others.begin(), others.end(), o) == others.end()) others.push_back(o);
        }
        for (u32 o : others) (void)map.pvs_row(static_cast<i32>(o));
        CAPTURE(c);
        CHECK(std::memcmp(row, rows.data() + static_cast<usize>(c) * row_bytes, row_bytes) == 0);
    }
}

TEST_CASE("bsp property: PVS run-length coding round-trips random rows within its bound") {
    Rng rng(31337);
    for (int i = 0; i < 3000; ++i) {
        const u32 row_bytes = 1 + rng.next_below(i % 10 == 0 ? 2000 : 64);
        std::vector<u8> row(row_bytes);
        const u32 mode = rng.next_below(5);
        for (u8& b : row) {
            switch (mode) {
                case 0: b = 0; break;                                                                      // all zero
                case 1: b = static_cast<u8>(rng.next_below(256)); break;                                   // dense
                case 2: b = rng.next_below(8) == 0 ? static_cast<u8>(1 + rng.next_below(255)) : 0; break;  // sparse
                case 3: b = (&b - row.data()) % 2 ? static_cast<u8>(1 + rng.next_below(255)) : 0; break;   // worst case
                default: b = rng.next_below(300) == 0 ? 0xFF : 0; break;  // long zero runs
            }
        }
        CAPTURE(i);
        CAPTURE(row_bytes);
        CAPTURE(mode);
        // Two rows back to back, decoded sequentially (as the loader does).
        Array<u8> packed(MemTag::Temp);
        vis_compress_row(row.data(), row_bytes, packed);
        const usize first_size = packed.size();
        CHECK(first_size <= vis_compressed_row_bound(row_bytes));
        vis_compress_row(row.data(), row_bytes, packed);
        std::vector<u8> out(row_bytes, 0xCD);
        usize used = 0;
        REQUIRE(vis_decompress_row(packed.span(), 0, out.data(), row_bytes, &used));
        CHECK(used == first_size);
        CHECK(out == row);
        std::fill(out.begin(), out.end(), 0xCD);
        REQUIRE(vis_decompress_row(packed.span(), first_size, out.data(), row_bytes, &used));
        CHECK(used == first_size);
        CHECK(out == row);
        // Every truncation of one row fails and never writes past the row.
        if (i % 7 == 0) {
            for (usize cut = 0; cut < first_size; ++cut) {
                std::vector<u8> guarded(row_bytes + 16, 0xAB);
                CHECK_FALSE(vis_decompress_row(Span<const u8>(packed.data(), cut), 0, guarded.data(), row_bytes));
                for (usize g = row_bytes; g < guarded.size(); ++g) REQUIRE(guarded[g] == 0xAB);
            }
        }
        // vis_count_bits against a naive count of the first k bits.
        const u32 bits = rng.next_below(row_bytes * 8 + 1);
        u32 naive = 0;
        for (u32 b = 0; b < bits; ++b) naive += (static_cast<u32>(row[b >> 3]) >> (b & 7u)) & 1u;
        CHECK(vis_count_bits(row.data(), bits) == naive);
    }
}

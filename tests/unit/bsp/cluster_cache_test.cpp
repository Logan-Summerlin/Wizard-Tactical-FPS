// ClusterCache: the same answers as the walk of the BSP tree for boxes that move, boxes over many clusters, maps
// without visibility data and another map.
#include <doctest.h>

#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/cluster_cache.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

constexpr u32 kSlabs = 40;  // clusters in a row along x, 64 units wide; the first and the last leaf are solid
constexpr f32 kSlab = 64.0f;

// Slabs along x, each its own cluster (every fifth is solid: no cluster) with random visibility rows.
void load_slab_map(BspMap& map, u64 seed, bool vis) {
    Rng rng(seed, 1);
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs(1);
    leafs[0].contents = gbsp::kContentsSolid;
    leafs[0].cluster = -1;
    i32 clusters = 0;
    for (u32 i = 0; i < kSlabs; ++i) {
        gbsp::Leaf leaf{};
        leaf.cluster = i % 5 == 4 ? -1 : clusters++;
        if (leaf.cluster < 0) leaf.contents = gbsp::kContentsSolid;
        leafs.push_back(leaf);
        if (i + 1 == kSlabs) break;
        gbsp::Plane plane{};
        plane.normal[0] = 1.0f;
        plane.dist = kSlab * static_cast<f32>(i + 1);
        planes.push_back(plane);
        gbsp::Node node{};
        node.plane = i;
        node.children[1] = -static_cast<i32>(i + 1) - 1;                                              // behind: slab i
        node.children[0] = i + 2 == kSlabs ? -static_cast<i32>(i + 2) - 1 : static_cast<i32>(i + 1);  // in front
        nodes.push_back(node);
    }
    const u32 row_bytes = (static_cast<u32>(clusters) + 7) / 8;
    std::vector<u8> rows;
    for (i32 a = 0; a < clusters; ++a) {
        std::vector<u8> row(row_bytes, 0);
        for (i32 b = 0; b < clusters; ++b) {
            if (a == b || rng.next_below(4) == 0) {
                row[static_cast<usize>(b) >> 3] = static_cast<u8>(row[static_cast<usize>(b) >> 3] | (1u << (b & 7)));
            }
        }
        rows.insert(rows.end(), row.begin(), row.end());
    }
    gbsp::Model model{};
    for (u32 axis = 0; axis < 3; ++axis) {
        model.mins[axis] = -4096.0f;
        model.maxs[axis] = 4096.0f;
        for (gbsp::Node& n : nodes) {
            n.mins[axis] = -4096.0f;
            n.maxs[axis] = 4096.0f;
        }
        for (gbsp::Leaf& l : leafs) {
            l.mins[axis] = -4096.0f;
            l.maxs[axis] = 4096.0f;
        }
    }
    GbspWriter w;
    if (vis) w.set_flags(gbsp::kHeaderHasVis);
    w.set_source("slabs", seed);
    w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
    w.set_planes(planes);
    w.set_nodes(nodes);
    w.set_leafs(leafs);
    if (vis) w.set_visibility_rows(static_cast<u32>(clusters), rows);
    w.set_models(Span<const gbsp::Model>(&model, 1));
    Array<u8> out(MemTag::Tools);
    REQUIRE(w.write(out).ok());
    REQUIRE(map.load(out.span(), MemTag::Map, "slabs").ok());
    REQUIRE(map.has_vis() == vis);
}

// Compares the cache with the tree for random boxes; returns how often the box was visible.
u32 compare(const BspMap& map, ClusterCache& cache, Rng& rng, u32 boxes) {
    u32 seen = 0;
    for (u32 i = 0; i < boxes; ++i) {
        const f32 x = rng.range_f32(-100.0f, kSlab * kSlabs + 100.0f);
        const f32 width = rng.next_below(8) == 0 ? rng.range_f32(1000.0f, 2500.0f) : rng.range_f32(0.0f, 90.0f);
        const Bounds box(Vec3(x, -16, 0), Vec3(x + width, 16, 72));
        for (u32 k = 0; k < 8; ++k) {  // several clients ask about the same box
            i32 from[3];
            const u32 count = 1 + rng.next_below(3);
            bool expected = false;
            for (u32 c = 0; c < count; ++c) {
                from[c] = static_cast<i32>(rng.next_below(map.num_clusters()));
                expected = expected || map.bounds_visible_from(from[c], box);
            }
            REQUIRE(cache.visible_from(map, from, count, box) == expected);
            seen += expected ? 1u : 0u;
        }
    }
    return seen;
}

}  // namespace

TEST_CASE("cluster cache: agrees with the walk of the tree, on every map") {
    Rng rng(7, 1);
    BspMap map;
    load_slab_map(map, 1, true);
    ClusterCache cache;
    constexpr u32 kBoxes = 4000;
    const u32 seen = compare(map, cache, rng, kBoxes);
    CHECK(seen > kBoxes);  // both answers are common
    CHECK(seen < kBoxes * 7);

    // The whole map is more clusters than the cache holds.
    const Bounds all(Vec3(0, 0, 0), Vec3(kSlab * kSlabs, 1, 1));
    const i32 eye = 3;
    CHECK(cache.visible_from(map, &eye, 1, all));

    // The same box on another map: the old answer must not survive.
    const Bounds box(Vec3(kSlab * 10.5f, 0, 0), Vec3(kSlab * 10.6f, 1, 1));
    cache.visible_from(map, &eye, 1, box);
    load_slab_map(map, 2, true);
    cache.clear();
    compare(map, cache, rng, 200);

    load_slab_map(map, 3, false);
    cache.clear();
    const Bounds solid(Vec3(kSlab * 4.2f, 0, 0), Vec3(kSlab * 4.8f, 1, 1));
    CHECK(cache.visible_from(map, &eye, 1, solid));  // no visibility data: everything is visible
}

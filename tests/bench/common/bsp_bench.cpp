// engine/bsp micro-benchmarks: point -> leaf / cluster, PVS row decompression
// and cluster / bounds visibility tests.
//
// Map: a synthetic .gbsp built like the engine/bsp unit-test fixture
// (tests/unit/bsp/test_map_builder.h, GbspWriter) but sized like a real
// competitive map: an 8192 x 8192 x 1024 world split by a balanced tree of
// axial planes (alternating X / Y, depth 11) into 2048 leaves, one cluster
// each, and a PVS in which a cluster sees its 25 x 17 neighbourhood of
// cells plus ~5% scattered long sight lines (about 26% of the map per row;
// ashford_gb measures 22%, lab_movement 26%: c2-props report). Content maps
// are not used so the benchmark needs no compiled content and is identical
// everywhere.
#include <cstring>
#include <vector>

#include "bench.h"
#include "engine/bsp/bsp_map.h"
#include "engine/bsp/bsp_vis.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/array.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

constexpr u32 kDepth = 11;                 // 2048 leaves
constexpr u32 kCellsX = 64, kCellsY = 32;  // 6 X splits, 5 Y splits
constexpr u32 kClusters = kCellsX * kCellsY;
constexpr f32 kHalf = 4096.0f;
constexpr u32 kQueries = 4096;

void set3(float* dst, float a, float b, float c) {
    dst[0] = a;
    dst[1] = b;
    dst[2] = c;
}

struct MapFixture {
    BspMap map;
    bool ok = false;
    // PVS rows compressed exactly like the Visibility lump (vis_compress_row).
    Array<u8> compressed{MemTag::Map};
    std::vector<usize> row_offsets;
    u32 row_bytes = 0;
    std::vector<Vec3> points;
    std::vector<i32> clusters_a, clusters_b;
};

struct Builder {
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs;

    // Returns the child reference of the subtree covering [lo, hi].
    i32 build(u32 depth, Vec3 lo, Vec3 hi, u32 cx0, u32 cy0, u32 cw, u32 ch) {
        if (depth == kDepth) {
            gbsp::Leaf l{};
            l.contents = gbsp::kContentsEmpty;
            l.cluster = static_cast<i32>(cy0 * kCellsX + cx0);
            set3(l.mins, lo.x, lo.y, lo.z);
            set3(l.maxs, hi.x, hi.y, hi.z);
            leafs.push_back(l);
            return -static_cast<i32>(leafs.size());  // -(leaf + 1)
        }
        // Split the longer cell extent (X first on ties): 6 X and 5 Y splits.
        const bool split_x = cw >= ch * 2 || ch == 1;
        gbsp::Plane p{};
        const f32 mid = split_x ? (lo.x + hi.x) * 0.5f : (lo.y + hi.y) * 0.5f;
        p.normal[split_x ? 0 : 1] = 1.0f;
        p.dist = mid;
        p.type = split_x ? 0u : 1u;
        planes.push_back(p);
        const u32 plane = static_cast<u32>(planes.size() - 1);
        const usize index = nodes.size();
        nodes.push_back(gbsp::Node{});
        Vec3 front_lo = lo, back_hi = hi;
        i32 front = 0, back = 0;
        if (split_x) {
            front_lo.x = mid;
            back_hi.x = mid;
            front = build(depth + 1, front_lo, hi, cx0 + cw / 2, cy0, cw / 2, ch);
            back = build(depth + 1, lo, back_hi, cx0, cy0, cw / 2, ch);
        } else {
            front_lo.y = mid;
            back_hi.y = mid;
            front = build(depth + 1, front_lo, hi, cx0, cy0 + ch / 2, cw, ch / 2);
            back = build(depth + 1, lo, back_hi, cx0, cy0, cw, ch / 2);
        }
        gbsp::Node& n = nodes[index];
        n.plane = plane;
        n.children[0] = front;
        n.children[1] = back;
        set3(n.mins, lo.x, lo.y, lo.z);
        set3(n.maxs, hi.x, hi.y, hi.z);
        return static_cast<i32>(index);
    }
};

const MapFixture& fixture() {
    static MapFixture f;
    static const bool built = [] {
        Builder b;
        b.build(0, Vec3(-kHalf, -kHalf, 0.0f), Vec3(kHalf, kHalf, 1024.0f), 0, 0, kCellsX, kCellsY);

        const u32 row_bytes = (kClusters + 7) / 8;
        std::vector<u8> rows(static_cast<usize>(kClusters) * row_bytes, 0);
        Rng rng(0xB5Bu);
        for (u32 c = 0; c < kClusters; ++c) {
            const i32 cx = static_cast<i32>(c % kCellsX), cy = static_cast<i32>(c / kCellsX);
            u8* row = &rows[static_cast<usize>(c) * row_bytes];
            for (u32 o = 0; o < kClusters; ++o) {
                const i32 ox = static_cast<i32>(o % kCellsX), oy = static_cast<i32>(o / kCellsX);
                const i32 dx = ox > cx ? ox - cx : cx - ox, dy = oy > cy ? oy - cy : cy - oy;
                const bool near = dx <= 12 && dy <= 8;
                const bool far = rng.next_below(20) == 0;
                if (near || far || o == c) row[o >> 3] = static_cast<u8>(row[o >> 3] | (1u << (o & 7)));
            }
            f.row_offsets.push_back(f.compressed.size());
            vis_compress_row(row, row_bytes, f.compressed);
        }
        f.row_bytes = row_bytes;

        gbsp::Model world{};
        set3(world.mins, -kHalf, -kHalf, 0.0f);
        set3(world.maxs, kHalf, kHalf, 1024.0f);
        world.head_node = 0;
        std::vector<gbsp::Model> models{world};

        GbspWriter w;
        w.set_flags(gbsp::kHeaderHasVis);
        w.set_source("bench_kdtree", 0xBE4C);
        w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
        w.set_planes(b.planes);
        w.set_nodes(b.nodes);
        w.set_leafs(b.leafs);
        w.set_models(models);
        w.set_visibility_rows(kClusters, rows);
        Array<u8> file(MemTag::Tools);
        if (!w.write(file).ok()) return false;
        if (!f.map.load(Span<const u8>(file.data(), file.size())).ok()) return false;

        for (u32 i = 0; i < kQueries; ++i) {
            const f32 x = rng.range_f32(-kHalf + 1.0f, kHalf - 1.0f);
            const f32 y = rng.range_f32(-kHalf + 1.0f, kHalf - 1.0f);
            const f32 z = rng.range_f32(1.0f, 1000.0f);
            f.points.push_back(Vec3(x, y, z));
            f.clusters_a.push_back(static_cast<i32>(rng.next_below(kClusters)));
            f.clusters_b.push_back(static_cast<i32>(rng.next_below(kClusters)));
        }
        f.ok = f.map.num_clusters() == kClusters && f.map.has_vis();
        return f.ok;
    }();
    (void)built;
    return f;
}

bool check(grim_bench::State& state, const MapFixture& f) {
    if (!f.ok) state.error("synthetic .gbsp failed to build or load");
    return f.ok;
}

}  // namespace

GRIM_BENCHMARK(bm_leaf_for_point, "bsp/leaf_for_point",
               "BSP descent to the leaf of a point (depth 11): camera / entity cluster lookup") {
    const MapFixture& f = fixture();
    if (!check(state, f)) return;
    u32 i = 0;
    i64 acc = 0;
    for (auto _ : state) {
        acc += f.map.leaf_for_point(f.points[i]);
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_cluster_for_point, "bsp/cluster_for_point",
               "point -> cluster (descent + leaf lookup): once per entity per snapshot for PVS culling") {
    const MapFixture& f = fixture();
    if (!check(state, f)) return;
    u32 i = 0;
    i64 acc = 0;
    for (auto _ : state) {
        acc += f.map.cluster_for_point(f.points[i]);
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_pvs_decompress, "bsp/pvs_decompress_row",
               "run-length decode one 2048-cluster PVS row (256 bytes): camera cluster change / on-demand cache") {
    const MapFixture& f = fixture();
    if (!check(state, f)) return;
    u8 row[kClusters / 8];
    const Span<const u8> src(f.compressed.data(), f.compressed.size());
    u32 i = 0;
    bool ok = true;
    for (auto _ : state) {
        ok &= vis_decompress_row(src, f.row_offsets[static_cast<usize>(f.clusters_a[i])], row, f.row_bytes);
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(row);
    }
    if (!ok) state.error("vis_decompress_row failed");
    state.set_bytes_per_op(static_cast<double>(f.row_bytes));
}

GRIM_BENCHMARK(bm_cluster_visible, "bsp/cluster_visible",
               "cluster_visible(from, to) on the decompressed PVS matrix: per entity per client per snapshot") {
    const MapFixture& f = fixture();
    if (!check(state, f)) return;
    u32 i = 0, acc = 0;
    for (auto _ : state) {
        acc += f.map.cluster_visible(f.clusters_a[i], f.clusters_b[i]) ? 1u : 0u;
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

GRIM_BENCHMARK(bm_bounds_visible, "bsp/bounds_visible_from",
               "bounds_visible_from(cluster, 64 u box): leafs touching an entity's bounds vs one PVS row") {
    const MapFixture& f = fixture();
    if (!check(state, f)) return;
    u32 i = 0, acc = 0;
    for (auto _ : state) {
        const Vec3 p = f.points[i];
        const Bounds b{p - Vec3(32.0f, 32.0f, 32.0f), p + Vec3(32.0f, 32.0f, 32.0f)};
        acc += f.map.bounds_visible_from(f.clusters_a[i], b) ? 1u : 0u;
        i = (i + 1) & (kQueries - 1);
        grim_bench::do_not_optimize(acc);
    }
}

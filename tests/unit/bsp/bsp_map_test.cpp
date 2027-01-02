// engine/bsp: GbspWriter -> BspMap round trip and queries, by example on a small map and against reference models on
// random trees.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/bsp_vis.h"
#include "engine/bsp/entity_list.h"
#include "engine/core/rng.h"
#include "test_map_builder.h"

using namespace grim;
using bsp_test::set3;

namespace {

void load(const Array<u8>& file, BspMap& map) {
    const Status st = map.load(file.span());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
}

void load_test_map(BspMap& map) {
    Array<u8> file(MemTag::Tools);
    bsp_test::write_test_map(bsp_test::make_test_map_data(), file);
    load(file, map);
}

// The geometry-free lumps of a map with one model.
struct TreeData {
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Node> nodes;
    std::vector<gbsp::Leaf> leafs;
    std::vector<u8> rows;  // decompressed PVS
    u32 clusters = 0;      // with rows

    u32 row_bytes() const { return (clusters + 7) / 8; }
    const u8* row(u32 c) const { return rows.data() + static_cast<usize>(c) * row_bytes(); }
    bool visible(u32 from, u32 to) const { return ((row(from)[to >> 3] >> (to & 7u)) & 1) != 0; }
    void set_visible(u32 from, u32 to) {
        rows[static_cast<usize>(from) * row_bytes() + (to >> 3)] |= static_cast<u8>(1u << (to & 7));
    }

    void load_into(BspMap& map) const {
        GbspWriter w;
        w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
        w.set_planes(planes);
        w.set_nodes(nodes);
        w.set_leafs(leafs);
        gbsp::Model world{};
        set3(world.mins, -1024, -1024, -1024);
        set3(world.maxs, 1024, 1024, 1024);
        w.set_models(Span<const gbsp::Model>(&world, 1));
        if (!rows.empty()) {
            w.set_flags(gbsp::kHeaderHasVis);
            w.set_visibility_rows(clusters, rows);
        }
        Array<u8> file(MemTag::Tools);
        REQUIRE(w.write(file).ok());
        load(file, map);
    }
};

Vec3 random_point(Rng& rng, f32 extent) {
    const f32 x = rng.range_f32(-extent, extent);
    const f32 y = rng.range_f32(-extent, extent);
    const f32 z = rng.range_f32(-extent, extent);
    return Vec3(x, y, z);
}

// Adds a random subtree and returns its node index or -(leaf + 1). Leaf 0 is the shared solid leaf, every other leaf is
// open and its own cluster.
i32 grow(TreeData& t, Rng& rng, u32 depth) {
    if (depth == 0 || (depth < 5 && rng.next_below(8) == 0)) {
        if (rng.next_below(4) == 0) return -1;
        t.leafs.push_back(gbsp::Leaf{});
        t.leafs.back().cluster = static_cast<i32>(t.leafs.size()) - 2;
        return -static_cast<i32>(t.leafs.size());
    }
    const u32 axis = rng.next_below(4);
    const f32 dist = rng.next_bool() ? static_cast<f32>(rng.range_i32(-512, 512)) : rng.range_f32(-512.0f, 512.0f);
    Vec3 n = axis < 3 ? Vec3(axis == 0, axis == 1, axis == 2) : normalize(random_point(rng, 1.0f));
    if (rng.next_bool()) n = -n;
    const usize index = t.nodes.size();
    t.planes.push_back(bsp_test::make_plane(n.x, n.y, n.z, dist));
    t.nodes.push_back(gbsp::Node{});
    const u32 plane = static_cast<u32>(t.planes.size() - 1);
    const i32 front = grow(t, rng, depth - 1);
    const i32 back = grow(t, rng, depth - 1);
    t.nodes[index].plane = plane;
    t.nodes[index].children[0] = front;
    t.nodes[index].children[1] = back;
    return static_cast<i32>(index);
}

TreeData random_tree(Rng& rng, u32 depth) {
    TreeData t;
    t.leafs.push_back(gbsp::Leaf{});
    t.leafs[0].contents = gbsp::kContentsSolid;
    t.leafs[0].cluster = -1;
    grow(t, rng, depth);
    t.clusters = static_cast<u32>(t.leafs.size() - 1);
    t.rows.assign(static_cast<usize>(t.clusters) * t.row_bytes(), 0);
    for (u32 c = 0; c < t.clusters; ++c) {
        const u32 density = rng.next_below(4);
        for (u32 o = 0; o < t.clusters; ++o) {
            if (o == c || rng.next_below(4) < density) t.set_visible(c, o);
        }
    }
    return t;
}

// The leaf of p by a double-precision walk, or -1 when p is so near a plane that its side is ambiguous.
i32 reference_leaf(const TreeData& t, Vec3 p) {
    i32 node = 0;
    while (node >= 0) {
        const gbsp::Plane& pl = t.planes[t.nodes[static_cast<usize>(node)].plane];
        const f64 d = static_cast<f64>(pl.normal[0]) * p.x + static_cast<f64>(pl.normal[1]) * p.y +
                      static_cast<f64>(pl.normal[2]) * p.z - static_cast<f64>(pl.dist);
        if (std::fabs(d) < 1e-3) return -1;
        node = t.nodes[static_cast<usize>(node)].children[d >= 0.0 ? 0 : 1];
    }
    return -(node + 1);
}

std::vector<i32> leafs_of(const BspMap& map, const Bounds& b) {
    std::vector<i32> out(map.leafs().size() * 2);  // the shared solid leaf may be reported several times
    out.resize(map.leafs_in_bounds(b, Span<i32>(out.data(), out.size())));
    return out;
}

bool contains(const std::vector<i32>& v, i32 x) { return std::find(v.begin(), v.end(), x) != v.end(); }

}  // namespace

TEST_CASE("bsp: round trip through GbspWriter and BspMap") {
    const auto data = bsp_test::make_test_map_data();
    BspMap map;
    load_test_map(map);
    CHECK(map.name() == "unit_test");
    CHECK(map.planes().size() == data.planes.size());
    CHECK(map.materials().size() == 1);
    CHECK(map.vertices().size() == 8);
    CHECK(map.indices().size() == 12);
    CHECK(map.leaf_faces().size() == 2);
    CHECK(map.brush_sides().size() == 12);
    CHECK(map.lightmap_pages().size() == 2);
    CHECK(map.lightmap_data().size() == data.lightmaps.size());
    CHECK(map.light_grid_cells().size() == 12);
    CHECK(map.entities_text() == data.entities);
    REQUIRE(map.faces().size() == 2);
    CHECK(std::memcmp(map.faces().data(), data.faces.data(), data.faces.size() * sizeof(gbsp::Face)) == 0);

    CHECK(BspMap::face_layer_count(map.faces()[1]) == 2);
    CHECK(map.face_lightmap_layer(0, 0)[0] == 40);
    CHECK(map.face_lightmap_layer(1, 1).size() == 9 * 9 * 3);
    CHECK(map.face_lightmap_layer(1, 2).empty());
    CHECK(map.face_lightmap_layer(7, 0).empty());

    CHECK(map.leaf_for_point(Vec3(10, 10, -10)) == 0);
    CHECK(map.leaf_for_point(Vec3(0, 0, 0)) == 1);  // on both planes: the front side
    CHECK(map.cluster_for_point(Vec3(10, 10, -10)) == -1);
    CHECK(map.leaf_contents_for_point(Vec3(10, 10, -10)) == gbsp::kContentsSolid);

    CHECK(map.model_count() == 2);
    CHECK(map.world_bounds().mins == Vec3(-128, 0, 0));
    CHECK(map.model_bounds(1).maxs == Vec3(164, 164, 164));
    CHECK(map.model_bounds(9).empty());
    CHECK(map.model_brushes(1).size() == 1);
    CHECK(map.model_brushes(5).empty());
}

TEST_CASE("bsp: move and unload") {
    BspMap a;
    load_test_map(a);
    BspMap b(std::move(a));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK_FALSE(a.loaded());
    CHECK(b.cluster_for_point(Vec3(-10, 10, 10)) == 1);
    BspMap c;
    c = std::move(b);
    CHECK(c.pvs_row(0)[0] == 0x03);
    c.unload();
    CHECK_FALSE(c.loaded());
    CHECK(c.leaf_for_point(Vec3()) == -1);
    CHECK(c.pvs_row(0) != nullptr);
}

TEST_CASE("bsp: without render data a map keeps what a simulation asks of it") {
    const auto data = bsp_test::make_test_map_data();
    BspMap whole, map;
    load_test_map(whole);
    load_test_map(map);
    map.drop_render_data();
    REQUIRE(map.loaded());
    CHECK(map.vertices().empty());
    CHECK(map.indices().empty());
    CHECK(map.faces().empty());
    CHECK(map.leaf_faces().empty());
    CHECK(map.lightmap_pages().empty());
    CHECK(map.lightmap_data().empty());
    CHECK_FALSE(map.has_light_grid());
    CHECK(map.light_grid_cells().empty());
    CHECK(map.lump_bytes(gbsp::kLumpNavMesh).empty());
    CHECK(map.sample_light_grid(Vec3(1, 2, 3)).ambient == kNeutralLightSample.ambient);
    CHECK(map.face_lightmap_layer(0, 0).empty());
    CHECK(map.memory_bytes() < whole.memory_bytes());

    CHECK(map.name() == "unit_test");
    CHECK(map.simulation_hash() == whole.simulation_hash());
    CHECK(map.entities_text() == data.entities);
    CHECK(map.materials().size() == 1);
    CHECK(map.planes().size() == data.planes.size());
    CHECK(std::memcmp(map.planes().data(), data.planes.data(), map.planes().size_bytes()) == 0);
    CHECK(map.brush_sides().size() == 12);
    CHECK(map.model_bounds(1).maxs == Vec3(164, 164, 164));
    CHECK(map.model_brushes(1).size() == 1);
    CHECK(map.cluster_for_point(Vec3(10, 10, -10)) == -1);
    CHECK(map.cluster_for_point(Vec3(-10, 10, 10)) == 1);

    // Once more, moved, without a map.
    map.drop_render_data();
    const BspMap moved(std::move(map));
    CHECK(moved.entities_text() == data.entities);
    CHECK(moved.pvs_row(0)[0] == 0x03);
    BspMap none;
    none.drop_render_data();
    CHECK_FALSE(none.loaded());
}

TEST_CASE("bsp property: point, box and visibility queries on random trees match references") {
    for (u64 seed = 1; seed <= 12; ++seed) {
        CAPTURE(seed);
        Rng rng(seed, 77);
        const TreeData tree = random_tree(rng, 4 + static_cast<u32>(seed % 7));
        BspMap map;
        tree.load_into(map);
        REQUIRE(map.num_clusters() == tree.clusters);

        for (int i = 0; i < 2000; ++i) {
            const Vec3 p = random_point(rng, 700.0f);
            const i32 ref = reference_leaf(tree, p);
            if (ref < 0) continue;
            REQUIRE(map.leaf_for_point(p) == ref);
            CHECK(map.cluster_for_point(p) == tree.leafs[static_cast<usize>(ref)].cluster);
        }

        // Boxes report the leaf of every point in them, open leafs at most once.
        for (int i = 0; i < 400; ++i) {
            const Vec3 c = random_point(rng, 600.0f);
            const Vec3 h = abs(random_point(rng, 200.0f));
            const Bounds b(c - h, c + h);
            const std::vector<i32> found = leafs_of(map, b);
            for (int s = 0; s < 16; ++s) {
                const Vec3 t = random_point(rng, 1.0f);
                CHECK(contains(found, map.leaf_for_point(c + Vec3(h.x * t.x, h.y * t.y, h.z * t.z))));
            }
            for (const i32 leaf : found) CHECK((leaf == 0 || std::count(found.begin(), found.end(), leaf) == 1));
            i32 first = -7;  // a short output span: filled up to its size, the total is still exact
            CHECK(map.leafs_in_bounds(b, Span<i32>(&first, 1)) == found.size());
            CHECK(first == found[0]);

            const u32 from = rng.next_below(tree.clusters);
            const bool expected = std::any_of(found.begin(), found.end(), [&](i32 leaf) {
                return leaf != 0 && tree.visible(from, static_cast<u32>(leaf - 1));
            });
            CHECK(map.bounds_visible_from(static_cast<i32>(from), b) == expected);
            CHECK(map.bounds_visible_from(-1, b));  // invalid cluster: conservative
        }

        // Regression: a box around a point on a node plane went to another child than the point itself.
        for (int i = 0; i < 3000; ++i) {
            const gbsp::Plane& pl = tree.planes[rng.next_below(static_cast<u32>(tree.planes.size()))];
            const Vec3 n(pl.normal[0], pl.normal[1], pl.normal[2]);
            Vec3 p = random_point(rng, 600.0f);
            p = p - n * (dot(n, p) - pl.dist);
            const Vec3 e(rng.next_bool() ? 0.0f : rng.range_f32(0.0f, 1e-3f));
            CHECK(contains(leafs_of(map, Bounds(p - e, p + e)), map.leaf_for_point(p)));
        }

        for (u32 c = 0; c < tree.clusters; ++c) {
            const i32 from = static_cast<i32>(c);
            CHECK(std::memcmp(map.pvs_row(from), tree.row(c), tree.row_bytes()) == 0);
            CHECK(map.visible_cluster_count(from) == vis_count_bits(tree.row(c), tree.clusters));
            const u32 o = rng.next_below(tree.clusters);
            CHECK(map.cluster_visible(from, static_cast<i32>(o)) == tree.visible(c, o));
        }
        // Invalid clusters see everything; the tail bits of the row stay clear.
        CHECK(vis_count_bits(map.pvs_row(-1), tree.row_bytes() * 8) == tree.clusters);
        CHECK(map.pvs_row(static_cast<i32>(tree.clusters)) == map.pvs_row(-1));
        CHECK(map.cluster_visible(-1, 0));
        CHECK(map.cluster_visible(0, static_cast<i32>(tree.clusters)));
    }
}

TEST_CASE("bsp: maps without vis see everything") {
    Rng rng(3);
    TreeData tree = random_tree(rng, 4);
    tree.rows.clear();
    BspMap map;
    tree.load_into(map);
    CHECK_FALSE(map.has_vis());
    CHECK(map.num_clusters() == tree.clusters);
    CHECK(map.cluster_visible(0, static_cast<i32>(tree.clusters) - 1));
    CHECK(vis_count_bits(map.pvs_row(0), tree.row_bytes() * 8) == tree.clusters);
    CHECK_FALSE(map.has_light_grid());
    CHECK(map.sample_light_grid(Vec3(1, 2, 3)).ambient == kNeutralLightSample.ambient);
}

TEST_CASE("bsp property: the on-demand PVS cache returns the written rows under eviction") {
    // 12000 clusters: the decompressed matrix (18 MB) exceeds kPvsMatrixMaxBytes, so rows are decoded on demand.
    Rng rng(4242);
    TreeData tree = random_tree(rng, 1);
    tree.clusters = 12000;
    tree.leafs.back().cluster = 11999;
    tree.rows.assign(static_cast<usize>(tree.clusters) * tree.row_bytes(), 0);
    for (u32 c = 0; c < tree.clusters; ++c) {
        tree.set_visible(c, c);
        for (u32 k = rng.next_below(24); k > 0; --k) tree.set_visible(c, rng.next_below(tree.clusters));
    }
    BspMap map;
    tree.load_into(map);
    // Random queries with a working set larger than the cache.
    for (int i = 0; i < 20000; ++i) {
        const u32 c = rng.next_below(i % 3 == 0 ? 80 : tree.clusters);
        const u32 o = rng.next_below(tree.clusters);
        REQUIRE(map.cluster_visible(static_cast<i32>(c), static_cast<i32>(o)) == tree.visible(c, o));
    }
    // A row pointer stays valid for kPvsCacheRows - 1 further misses.
    const u8* row = map.pvs_row(200);
    for (i32 o = 0; o < static_cast<i32>(BspMap::kPvsCacheRows) - 1; ++o) (void)map.pvs_row(300 + o);
    CHECK(std::memcmp(row, tree.row(200), tree.row_bytes()) == 0);
    // The rows are decoded from the file, so this part of it stays when the render data goes.
    map.drop_render_data();
    for (i32 c = 0; c < 300; ++c) {
        REQUIRE(std::memcmp(map.pvs_row(c), tree.row(static_cast<u32>(c)), tree.row_bytes()) == 0);
    }
}

TEST_CASE("bsp property: PVS run-length coding round-trips and rejects truncated rows") {
    Rng rng(31337);
    for (int i = 0; i < 1000; ++i) {
        CAPTURE(i);
        const u32 row_bytes = 1 + rng.next_below(i % 10 == 0 ? 2000 : 64);
        const u32 one_in[] = {1, 2, 8, 300};  // dense, worst case, sparse, zero runs above 255
        const u32 rarity = one_in[rng.next_below(4)];
        std::vector<u8> row(row_bytes);
        for (u8& b : row) b = rng.next_below(rarity) == 0 ? static_cast<u8>(rng.next_u32()) : 0;
        // Two rows back to back, as in the lump.
        Array<u8> packed(MemTag::Temp);
        vis_compress_row(row.data(), row_bytes, packed);
        const usize size = packed.size();
        vis_compress_row(row.data(), row_bytes, packed);
        for (const usize offset : {usize{0}, size}) {
            std::vector<u8> out(row_bytes, 0xCD);
            usize used = 0;
            REQUIRE(vis_decompress_row(packed.span(), offset, out.data(), row_bytes, &used));
            CHECK(used == size);
            CHECK(out == row);
        }
        for (usize cut = 0; cut < size && size < 64; ++cut) {
            std::vector<u8> guarded(row_bytes + 16, 0xAB);
            CHECK_FALSE(vis_decompress_row(Span<const u8>(packed.data(), cut), 0, guarded.data(), row_bytes));
            CHECK(std::count(guarded.begin() + row_bytes, guarded.end(), 0xAB) == 16);
        }
        const u32 bits = rng.next_below(row_bytes * 8 + 1);
        u32 naive = 0;
        for (u32 b = 0; b < bits; ++b) naive += (static_cast<u32>(row[b >> 3]) >> (b & 7u)) & 1u;
        CHECK(vis_count_bits(row.data(), bits) == naive);
    }
    u8 out[40];
    const u8 overrun[] = {0, 50};
    CHECK_FALSE(vis_decompress_row(Span<const u8>(overrun, 2), 0, out, 40));
    CHECK_FALSE(vis_decompress_row(Span<const u8>(overrun, 2), 5, out, 40));  // offset past the end
}

TEST_CASE("bsp: light grid sampling") {
    BspMap map;
    load_test_map(map);
    const auto cell = [](u32 x, u32 y, u32 z) {
        return doctest::Approx((32.0f + 8.0f * static_cast<f32>(x + 3 * (y + 2 * z))) / 128.0f);
    };
    const LightSample s = map.sample_light_grid(Vec3(-64, 0, 64));  // a cell centre
    CHECK(s.ambient.x == cell(0, 0, 0));
    CHECK(s.directed.x == doctest::Approx(0.5f));
    CHECK(s.direction.z == doctest::Approx(1.0f).epsilon(1e-3));
    CHECK(map.sample_light_grid(Vec3(-32, 0, 64)).ambient.y == doctest::Approx(36.0f / 128.0f));  // between two cells
    CHECK(map.sample_light_grid(Vec3(-1000, -1000, -1000)).ambient.z == cell(0, 0, 0));           // clamped
    // The solid cell (2,1,1) is skipped, not averaged in as black.
    CHECK(map.sample_light_grid(Vec3(64, 64, 192)).ambient == kNeutralLightSample.ambient);
    CHECK(map.sample_light_grid(Vec3(32, 64, 192)).ambient.x == cell(1, 1, 1));
    CHECK(std::isfinite(map.sample_light_grid(Vec3(std::nanf(""), 0, 64)).ambient.x));

    for (const Vec3& d : {Vec3(0, 0, 1), Vec3(0, 0, -1), Vec3(1, 0, 0), Vec3(0, -1, 0), normalize(Vec3(1, 1, 1))}) {
        // The encoding documented in gbsp.h.
        const u8 lat = static_cast<u8>(std::lround(std::acos(d.z) / kPi * 255.0f));
        const u8 lon = static_cast<u8>(std::lround((std::atan2(d.y, d.x) + kPi) / kTwoPi * 255.0f) & 255);
        CHECK(dot(BspMap::decode_grid_direction(lat, lon), d) > 0.999f);
    }
}

TEST_CASE("simulation_hash: ignores render and network data, not simulation data") {
    using Data = bsp_test::TestMapData;
    const auto hash_with = [](void (*edit)(Data&)) {
        Data d = bsp_test::make_test_map_data();
        edit(d);
        Array<u8> bytes(MemTag::Temp);
        bsp_test::write_test_map(d, bytes);
        BspMap map;
        REQUIRE(map.load(Span<const u8>(bytes.data(), bytes.size()), MemTag::Temp, "t").ok());
        return map.simulation_hash();
    };
    const u64 base = hash_with([](Data&) {});
    // Two compiles of one map can differ in the PVS (the vis tool is not deterministic) and in the light.
    CHECK(hash_with([](Data& d) { d.pvs_rows[2] ^= 0x01; }) == base);
    CHECK(hash_with([](Data& d) {
              for (grim::gbsp::Vertex& v : d.vertices) {
                  v.lm_uv[0] = 1.0f - v.lm_uv[0];
                  v.uv[1] += 0.25f;
              }
              for (grim::gbsp::Face& f : d.faces) {
                  f.lm_vecs[0][3] += 0.5f;
                  f.tex_vecs[1][3] += 0.5f;
              }
              for (u8& b : d.lightmaps) b = static_cast<u8>(b ^ 0x10);
          }) == base);
    CHECK(hash_with([](Data& d) { d.faces[0].maxs[2] += 1.0f; }) != base);
    CHECK(hash_with([](Data& d) {
              d.materials.push_back(d.materials[0]);
              std::snprintf(d.materials.back().name, sizeof(d.materials.back().name), "other");
              d.faces[0].material = static_cast<u32>(d.materials.size() - 1);
          }) != base);
    CHECK(hash_with([](Data& d) { d.brush_sides[0].flags ^= 1u; }) != base);
    CHECK(hash_with([](Data& d) { d.entities += "{\n\"classname\" \"info_null\"\n}\n"; }) != base);
}

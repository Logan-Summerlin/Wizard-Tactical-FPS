// engine/bsp: GbspWriter -> BspMap round trip and queries.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/bsp_vis.h"
#include "engine/bsp/entity_list.h"
#include "test_map_builder.h"

using namespace grim;

TEST_CASE("bsp: GbspWriter output layout") {
    const auto data = bsp_test::make_test_map_data();
    Array<u8> file(MemTag::Tools);
    bsp_test::write_test_map(data, file);
    REQUIRE(file.size() > sizeof(gbsp::Header));
    gbsp::Header h;
    std::memcpy(&h, file.data(), sizeof(h));
    CHECK(h.magic == gbsp::kMagic);
    CHECK(h.version == gbsp::kVersion);
    CHECK(h.lump_count == gbsp::kLumpCount);
    CHECK(std::strcmp(h.source_name, "unit_test") == 0);
    CHECK(h.source_checksum == 0x1234);
    for (u32 i = 0; i < gbsp::kLumpCount; ++i) {
        CHECK(h.lumps[i].offset % 16 == 0);
        CHECK(h.lumps[i].offset + h.lumps[i].size <= file.size());
    }
    CHECK(h.lumps[gbsp::kLumpPlanes].size == data.planes.size() * sizeof(gbsp::Plane));
    CHECK(h.lumps[gbsp::kLumpEntities].size == data.entities.size() + 1);
}

TEST_CASE("bsp: round trip through BspMap") {
    const auto data = bsp_test::make_test_map_data();
    Array<u8> file(MemTag::Tools);
    bsp_test::write_test_map(data, file);

    BspMap map;
    const Status st = map.load(file.span());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
    CHECK(map.loaded());
    CHECK(map.name() == "unit_test");
    CHECK(map.planes().size() == data.planes.size());
    CHECK(map.materials().size() == 1);
    CHECK(map.vertices().size() == 8);
    CHECK(map.indices().size() == 12);
    CHECK(map.faces().size() == 2);
    CHECK(map.nodes().size() == 2);
    CHECK(map.leafs().size() == 4);
    CHECK(map.leaf_faces().size() == 2);
    CHECK(map.models().size() == 2);
    CHECK(map.brushes().size() == 2);
    CHECK(map.brush_sides().size() == 12);
    CHECK(map.lightmap_pages().size() == 2);
    CHECK(map.lightmap_data().size() == data.lightmaps.size());
    REQUIRE(map.light_grid_header() != nullptr);
    CHECK(map.light_grid_cells().size() == 12);
    CHECK(map.entities_text() == data.entities);
    CHECK(std::memcmp(map.faces().data(), data.faces.data(), data.faces.size() * sizeof(gbsp::Face)) == 0);
    CHECK(map.memory_bytes() >= file.size());

    // Faces and lightmap layers.
    CHECK(BspMap::face_layer_count(map.faces()[0]) == 1);
    CHECK(BspMap::face_layer_count(map.faces()[1]) == 2);
    CHECK(map.face_lightmap_layer(1, 1).size() == 9 * 9 * 3);
    CHECK(map.face_lightmap_layer(1, 2).empty());
    CHECK(map.face_lightmap_layer(0, 0)[0] == 40);
    CHECK(map.face_lightmap_layer(7, 0).empty());

    // Leaf lookup.
    CHECK(map.leaf_for_point(Vec3(10, 10, 10)) == 1);
    CHECK(map.leaf_for_point(Vec3(-10, 10, 10)) == 2);
    CHECK(map.leaf_for_point(Vec3(10, 10, -10)) == 0);
    CHECK(map.leaf_for_point(Vec3(0, 0, 0)) == 1);  // on both planes: front side
    CHECK(map.cluster_for_point(Vec3(10, 10, 10)) == 0);
    CHECK(map.cluster_for_point(Vec3(-10, 10, 10)) == 1);
    CHECK(map.cluster_for_point(Vec3(10, 10, -10)) == -1);
    CHECK(map.leaf_contents_for_point(Vec3(10, 10, -10)) == gbsp::kContentsSolid);
    CHECK(map.leaf_contents_for_point(Vec3(10, 10, 10)) == gbsp::kContentsEmpty);

    // PVS.
    CHECK(map.has_vis());
    CHECK(map.num_clusters() == 3);
    CHECK(map.pvs_row_bytes() == 1);
    CHECK(map.pvs_is_matrix());
    CHECK(map.pvs_row(0)[0] == 0x03);
    CHECK(map.pvs_row(1)[0] == 0x07);
    CHECK(map.pvs_row(2)[0] == 0x04);
    CHECK(map.pvs_row(-1)[0] == 0x07);  // invalid: all visible (3 bits)
    CHECK(map.pvs_row(99)[0] == 0x07);
    CHECK(map.cluster_visible(0, 1));
    CHECK_FALSE(map.cluster_visible(0, 2));
    CHECK(map.cluster_visible(1, 2));
    CHECK_FALSE(map.cluster_visible(2, 0));
    CHECK(map.cluster_visible(-1, 2));
    CHECK(map.visible_cluster_count(1) == 3);
    CHECK(map.visible_cluster_count(2) == 1);

    // Leafs in bounds.
    i32 found[8];
    u32 n = map.leafs_in_bounds(Bounds(Vec3(-10, -10, 5), Vec3(10, 10, 20)), Span<i32>(found, 8));
    CHECK(n == 2);
    n = map.leafs_in_bounds(Bounds(Vec3(-10, -10, -5), Vec3(10, 10, 20)), Span<i32>(found, 8));
    CHECK(n == 3);
    n = map.leafs_in_bounds(Bounds(Vec3(5, 5, 5), Vec3(10, 10, 20)), Span<i32>(found, 8));
    REQUIRE(n == 1);
    CHECK(found[0] == 1);
    u32 visited = 0;
    map.for_each_leaf_in_bounds(Bounds(Vec3(-10, -10, -5), Vec3(10, 10, 20)), [&](i32) { ++visited; });
    CHECK(visited == 3);
    // Capacity smaller than the result: total is still reported.
    CHECK(map.leafs_in_bounds(Bounds(Vec3(-10, -10, -5), Vec3(10, 10, 20)), Span<i32>(found, 1)) == 3);

    // Bounds visibility: from cluster 0 the x<0 leaf (cluster 1) is visible.
    CHECK(map.bounds_visible_from(0, Bounds(Vec3(-20, 0, 10), Vec3(-10, 10, 20))));
    CHECK(map.bounds_visible_from(2, Bounds(Vec3(-20, 0, 10), Vec3(-10, 10, 20))) == false);
    CHECK(map.bounds_visible_from(-1, Bounds(Vec3(-20, 0, 10), Vec3(-10, 10, 20))));

    // Models.
    CHECK(map.model_count() == 2);
    CHECK(map.world_bounds().mins == Vec3(-128, 0, 0));
    CHECK(map.model_bounds(1).maxs == Vec3(164, 164, 164));
    CHECK(map.model_bounds(9).empty());
    CHECK(map.model_brushes(1).size() == 1);
    CHECK(map.model_brushes(5).empty());

    // Entities.
    EntityList ents;
    REQUIRE(ents.parse(map.entities_text()).ok());
    CHECK(ents.count() == 3);
    CHECK(ents.model_index(2) == 1);
}

TEST_CASE("bsp: move and unload") {
    const auto data = bsp_test::make_test_map_data();
    Array<u8> file(MemTag::Tools);
    bsp_test::write_test_map(data, file);
    BspMap a;
    REQUIRE(a.load(file.span()).ok());
    BspMap b(std::move(a));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK_FALSE(a.loaded());
    CHECK(b.loaded());
    CHECK(b.cluster_for_point(Vec3(-10, 10, 10)) == 1);
    BspMap c;
    c = std::move(b);
    CHECK(c.pvs_row(0)[0] == 0x03);
    c.unload();
    CHECK_FALSE(c.loaded());
    CHECK(c.leaf_for_point(Vec3()) == -1);
    CHECK(c.pvs_row(0) != nullptr);
}

TEST_CASE("bsp: maps without vis see everything") {
    const auto data = bsp_test::make_test_map_data();
    Array<u8> file(MemTag::Tools);
    GbspWriter w;
    w.set_entities(data.entities);
    w.set_planes(data.planes);
    w.set_materials(data.materials);
    w.set_nodes(data.nodes);
    w.set_leafs(data.leafs);
    w.set_leaf_faces({});
    std::vector<gbsp::Leaf> leafs = data.leafs;
    for (auto& l : leafs) l.first_leaf_face = l.num_leaf_faces = 0;
    w.set_leafs(leafs);
    std::vector<gbsp::Model> models = {data.models[0]};
    models[0].num_faces = 0;
    models[0].num_brushes = 0;
    w.set_models(models);
    REQUIRE(w.write(file).ok());
    BspMap map;
    const Status st = map.load(file.span());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
    CHECK_FALSE(map.has_vis());
    CHECK(map.num_clusters() == 3);
    CHECK(map.cluster_visible(0, 2));
    CHECK(map.pvs_row(0)[0] == 0x07);
    CHECK_FALSE(map.has_light_grid());
    const LightSample s = map.sample_light_grid(Vec3(1, 2, 3));
    CHECK(s.ambient == kNeutralLightSample.ambient);
}

TEST_CASE("bsp: light grid sampling") {
    const auto data = bsp_test::make_test_map_data();
    Array<u8> file(MemTag::Tools);
    bsp_test::write_test_map(data, file);
    BspMap map;
    REQUIRE(map.load(file.span()).ok());

    auto cell_value = [](u32 x, u32 y, u32 z) {
        return (32.0f + 8.0f * static_cast<f32>(x + 3 * (y + 2 * z))) / 128.0f;
    };
    // Exactly at a cell centre.
    LightSample s = map.sample_light_grid(Vec3(-64, 0, 64));
    CHECK(s.ambient.x == doctest::Approx(cell_value(0, 0, 0)));
    CHECK(s.directed.x == doctest::Approx(0.5f));
    CHECK(s.direction.z == doctest::Approx(1.0f).epsilon(1e-3));
    // Midway between x=0 and x=1 (y=0, z=0).
    s = map.sample_light_grid(Vec3(-32, 0, 64));
    CHECK(s.ambient.y == doctest::Approx(0.5f * (cell_value(0, 0, 0) + cell_value(1, 0, 0))));
    // Clamped outside the grid.
    s = map.sample_light_grid(Vec3(-1000, -1000, -1000));
    CHECK(s.ambient.z == doctest::Approx(cell_value(0, 0, 0)));
    // Next to the solid cell (2,1,1): it is skipped, not averaged in as black.
    s = map.sample_light_grid(Vec3(64, 64, 192));  // exactly cell (2,1,1): all neighbours weight 0
    CHECK(s.ambient == kNeutralLightSample.ambient);
    s = map.sample_light_grid(Vec3(32, 64, 192));  // between (1,1,1) and the solid (2,1,1)
    CHECK(s.ambient.x == doctest::Approx(cell_value(1, 1, 1)));
    // NaN input does not crash and clamps to the first cell.
    s = map.sample_light_grid(Vec3(std::nanf(""), 0, 64));
    CHECK(std::isfinite(s.ambient.x));
}

TEST_CASE("bsp: grid direction encoding") {
    // Round trip of a few directions through the gbsp.h encoding.
    const Vec3 dirs[] = {Vec3(0, 0, 1), Vec3(0, 0, -1), Vec3(1, 0, 0), Vec3(0, -1, 0), normalize(Vec3(1, 1, 1))};
    for (const Vec3& d : dirs) {
        const f32 pi = 3.14159265f;
        const u8 lat = static_cast<u8>(std::lround(std::acos(d.z) / pi * 255.0f));
        const u8 lon = static_cast<u8>(std::lround((std::atan2(d.y, d.x) + pi) / (2 * pi) * 255.0f) & 255);
        const Vec3 back = BspMap::decode_grid_direction(lat, lon);
        CHECK(dot(back, d) > 0.999f);
    }
}

TEST_CASE("bsp: PVS run-length coding") {
    u8 row[40];
    for (int i = 0; i < 40; ++i) row[i] = (i % 7 == 0) ? static_cast<u8>(i + 1) : 0;
    Array<u8> packed(MemTag::Temp);
    vis_compress_row(row, 40, packed);
    CHECK(packed.size() < 40);
    u8 out[40];
    usize used = 0;
    REQUIRE(vis_decompress_row(packed.span(), 0, out, 40, &used));
    CHECK(used == packed.size());
    CHECK(std::memcmp(row, out, 40) == 0);
    // Long zero runs (> 255) split into several runs.
    u8 zeros[600] = {};
    zeros[599] = 0x80;
    packed.clear();
    vis_compress_row(zeros, 600, packed);
    u8 out2[600];
    REQUIRE(vis_decompress_row(packed.span(), 0, out2, 600));
    CHECK(std::memcmp(zeros, out2, 600) == 0);
    CHECK(vis_count_bits(out2, 4800) == 1);
    CHECK(vis_count_bits(row, 3) == 1);  // row[0] = 1: bit 0 only
    // Overrun and truncation fail.
    const u8 overrun[] = {0, 50};
    CHECK_FALSE(vis_decompress_row(Span<const u8>(overrun, 2), 0, out, 40));
    const u8 trunc[] = {1, 2, 0};
    CHECK_FALSE(vis_decompress_row(Span<const u8>(trunc, 3), 0, out, 40));
    CHECK_FALSE(vis_decompress_row(Span<const u8>(trunc, 3), 5, out, 40));
}

TEST_CASE("bsp: large PVS uses the on-demand cache") {
    // 12000 clusters: 12000 * 1500 bytes = 18 MB > kPvsMatrixMaxBytes.
    const u32 clusters = 12000;
    const u32 row_bytes = (clusters + 7) / 8;
    std::vector<u8> rows(static_cast<size_t>(clusters) * row_bytes, 0);
    for (u32 c = 0; c < clusters; ++c) {
        u8* r = rows.data() + static_cast<size_t>(c) * row_bytes;
        r[c >> 3] |= static_cast<u8>(1u << (c & 7));                                      // itself
        r[((c + 1) % clusters) >> 3] |= static_cast<u8>(1u << ((c + 1) % clusters & 7));  // next
    }
    auto data = bsp_test::make_test_map_data();
    data.leafs[3].cluster = static_cast<i32>(clusters - 1);
    GbspWriter w;
    w.set_flags(gbsp::kHeaderHasVis);
    w.set_entities(data.entities);
    w.set_planes(data.planes);
    w.set_materials(data.materials);
    w.set_nodes(data.nodes);
    for (auto& l : data.leafs) l.first_leaf_face = l.num_leaf_faces = 0;
    w.set_leafs(data.leafs);
    std::vector<gbsp::Model> models = {data.models[0]};
    models[0].num_faces = 0;
    models[0].num_brushes = 0;
    w.set_models(models);
    w.set_visibility_rows(clusters, rows);
    Array<u8> file(MemTag::Tools);
    REQUIRE(w.write(file).ok());
    BspMap map;
    const Status st = map.load(file.span());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? std::string() : std::string(st.error().message)));
    CHECK_FALSE(map.pvs_is_matrix());
    CHECK(map.num_clusters() == clusters);
    for (u32 c = 0; c < clusters; c += 97) {
        CHECK(map.cluster_visible(static_cast<i32>(c), static_cast<i32>(c)));
        CHECK(map.cluster_visible(static_cast<i32>(c), static_cast<i32>((c + 1) % clusters)));
        CHECK_FALSE(map.cluster_visible(static_cast<i32>(c), static_cast<i32>((c + 2) % clusters)));
    }
    CHECK(map.visible_cluster_count(5) == 2);
}

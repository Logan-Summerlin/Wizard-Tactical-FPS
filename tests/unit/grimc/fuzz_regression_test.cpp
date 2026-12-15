// Regression tests for tools/grimc defects found by the fuzz targets in
// tests/fuzz (minimised inputs in tests/fuzz/regressions/grimc_*).
#include <doctest.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "test_support.h"
#include "tools/grimc/bsp2.h"
#include "tools/grimc/convert.h"
#include "tools/grimc/light_grid.h"

using namespace grimc;

namespace {

// Byte offset of element `index` of BSP2 lump `lump` (header: "BSP2", 15 x {offset, length}).
size_t lump_element(const std::vector<u8>& bsp, int lump, size_t index, size_t element_size) {
    i32 offset = 0;
    std::memcpy(&offset, bsp.data() + 4 + static_cast<size_t>(lump) * 8, 4);
    return static_cast<size_t>(offset) + index * element_size;
}

void put_f32(std::vector<u8>& bytes, size_t at, f32 v) { std::memcpy(bytes.data() + at, &v, 4); }

}  // namespace

// grim_fuzz_grimc_bsp2: read_bsp2 accepted non-finite node bounds; convert_bsp
// copied them into the .gbsp, which the engine's BspMap loader then rejected
// ("gbsp: node 10 bounds"). Node, leaf and model bounds (and model origins)
// must be finite in the BSP2 already.
TEST_CASE("fuzz regression: read_bsp2 rejects non-finite bounds and origins") {
    const std::vector<u8> good = read_file(grim_test::data_path("maps/test_room.bsp"));
    REQUIRE_NOTHROW((void)read_bsp2(good, "good"));
    const f32 nan = std::numeric_limits<f32>::quiet_NaN();
    const f32 inf = std::numeric_limits<f32>::infinity();

    std::vector<u8> bad = good;
    put_f32(bad, lump_element(bad, 5, 0, sizeof(Bsp2Node)) + offsetof(Bsp2Node, mins), nan);  // node 0 mins.x
    CHECK_THROWS_AS((void)read_bsp2(bad, "node"), Error);

    bad = good;
    put_f32(bad, lump_element(bad, 10, 1, sizeof(Bsp2Leaf)) + offsetof(Bsp2Leaf, maxs) + 8, -inf);  // leaf 1 maxs.z
    CHECK_THROWS_AS((void)read_bsp2(bad, "leaf"), Error);

    bad = good;
    put_f32(bad, lump_element(bad, 14, 0, sizeof(Bsp2Model)) + offsetof(Bsp2Model, origin) + 4,
            nan);  // model 0 origin.y
    CHECK_THROWS_AS((void)read_bsp2(bad, "model"), Error);
}

// grim_fuzz_grimc_bsp2: read_bsp2 accepted plane normals of any length; the
// converter copied them and the engine's loader rejected the result ("gbsp:
// plane 12 normal is not unit length"). The reader now applies the loader's
// tolerance (squared length within [0.98, 1.02]).
TEST_CASE("fuzz regression: read_bsp2 rejects non-unit plane normals") {
    const std::vector<u8> good = read_file(grim_test::data_path("maps/test_room.bsp"));
    const size_t normal = lump_element(good, 1, 0, sizeof(Bsp2Plane)) + offsetof(Bsp2Plane, normal);
    f32 n[3] = {};
    std::memcpy(n, good.data() + normal, sizeof(n));

    std::vector<u8> bad = good;
    for (int k = 0; k < 3; ++k) put_f32(bad, normal + static_cast<size_t>(k) * 4, n[k] * 2.0f);  // length 2
    CHECK_THROWS_AS((void)read_bsp2(bad, "long"), Error);

    bad = good;
    for (int k = 0; k < 3; ++k) put_f32(bad, normal + static_cast<size_t>(k) * 4, 0.0f);  // zero vector
    CHECK_THROWS_AS((void)read_bsp2(bad, "zero"), Error);

    bad = good;
    for (int k = 0; k < 3; ++k) put_f32(bad, normal + static_cast<size_t>(k) * 4, n[k] * 1.005f);  // within tolerance
    CHECK_NOTHROW((void)read_bsp2(bad, "close"));
}

// grim_fuzz_grimc_bsp2: a BSP2 whose world model spans almost the whole float
// range made build_light_grid convert ~2.3e19 cells per axis to u32 (UBSan:
// "outside the range of representable values of type 'unsigned int'"); the
// 64-step cell growth could also stop before the grid fitted max_cells.
TEST_CASE("fuzz regression: light grid sizing over float-range world bounds") {
    LightGridParams params;
    params.world_bounds.add(DVec3(-3.0e38, -1.0e38, -64.0));
    params.world_bounds.add(DVec3(3.0e38, 2.0e38, 64.0));
    params.threads = 1;
    LightGridCallbacks cb;
    cb.point_solid = [](DVec3) { return true; };  // all solid: no lighting work
    cb.blocked = [](DVec3, DVec3) { return true; };
    cb.sees_sky = [](DVec3, DVec3) { return false; };
    cb.surface_light = [](DVec3, DVec3, DVec3*) { return false; };
    const LightGridResult g = build_light_grid(params, cb);
    const auto& h = g.header;
    CHECK(h.dims[0] >= 1u);
    CHECK(h.dims[1] >= 1u);
    CHECK(h.dims[2] >= 1u);
    CHECK(g.cells.size() == static_cast<size_t>(h.dims[0]) * h.dims[1] * h.dims[2]);
    CHECK(g.cells.size() <= params.max_cells);
    for (int k = 0; k < 3; ++k) {
        CHECK(std::isfinite(h.cell_size[k]));
        CHECK(std::isfinite(h.origin[k]));
        // The grid covers the bounds on every axis.
        CHECK(static_cast<double>(h.cell_size[k]) * h.dims[k] >=
              (params.world_bounds.maxs[k] - params.world_bounds.mins[k]) * (1.0 - 1e-6));
    }
}

// grim_fuzz_grimc_bsp2: texture vectors that are valid floats in the BSP2 gave
// a vertex texture coordinate beyond the float range (inf); convert_bsp wrote
// it and the engine's loader rejected the .gbsp ("gbsp: vertex 46 is not
// finite"). convert_bsp now loads its own output with BspMap and fails with
// the engine's reason instead of writing an unloadable map.
TEST_CASE("fuzz regression: convert_bsp never returns a .gbsp the engine rejects") {
    const Bsp2File good = load_bsp2(grim_test::data_path("maps/test_room.bsp"));
    const MapFile map = load_map(grim_test::data_path("maps/test_room.map"));
    MaterialDb materials;
    materials.load(fs::path(GRIM_SOURCE_DIR) / "content/defs/materials.gdf");
    ConvertOptions o;
    o.name = "test_room";
    o.textures_dir = fs::path(GRIM_SOURCE_DIR) / "content/textures";
    o.threads = 2;
    o.light_grid = false;

    Bsp2File bad = good;
    REQUIRE(!bad.faces.empty());
    Bsp2TexInfo& ti = bad.texinfo[static_cast<size_t>(bad.faces[0].texinfo)];
    for (int c = 0; c < 3; ++c) ti.vecs[1][c] = 3.0e38f;  // finite, but t * (1 / height) overflows float
    std::string message;
    try {
        (void)convert_bsp(bad, map, materials, o);
    } catch (const Error& e) {
        message = e.what();
    }
    CHECK(message.find("fails the engine's validation") != std::string::npos);
    CHECK(message.find("not finite") != std::string::npos);
}

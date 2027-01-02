// The surface type of a brush comes from the material of the face on it (game/shared/surfaces.h).
#include "game/shared/surfaces.h"

#include <doctest.h>

#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "unit/bsp/test_map_builder.h"

using namespace game;

TEST_CASE("brush surfaces: of two faces on one side, the one with the lower number decides") {
    grim::GdfDocument materials(grim::MemTag::Temp);
    REQUIRE(grim::gdf_parse("material gb_floor { surface stone } material planks { surface wood }", "test", materials));
    SurfaceTable surfaces;
    REQUIRE(surfaces.parse("surface stone { } surface wood { }", "test"));

    bsp_test::TestMapData d = bsp_test::make_test_map_data();
    grim::gbsp::Material planks{};
    std::strcpy(planks.name, "planks");
    planks.width = planks.height = 128;
    d.materials.push_back(planks);
    // Both faces lie on the top of the cube (z = 164), the second a little lower, so that sorting by distance puts it
    // first.
    d.planes.push_back(bsp_test::make_plane(0, 0, 1, 163.97f));
    d.faces[0].plane = 6;
    d.faces[1].plane = static_cast<uint32_t>(d.planes.size() - 1);
    for (grim::gbsp::Face& f : d.faces) {
        bsp_test::set3(f.mins, 100, 100, 163);
        bsp_test::set3(f.maxs, 164, 164, 164);
    }
    for (const uint32_t first : {0u, 1u}) {
        d.faces[0].material = first;
        d.faces[1].material = 1 - first;
        grim::Array<uint8_t> bytes;
        bsp_test::write_test_map(d, bytes);
        grim::BspMap map;
        REQUIRE(map.load(grim::Span<const uint8_t>(bytes.data(), bytes.size())).ok());
        grim::Array<u8> out;
        compute_brush_surfaces(map, &materials, surfaces, out);
        REQUIRE(out.size() == 2);
        CHECK(out[0] == surfaces.find(first == 0 ? "stone" : "wood"));
        CHECK(out[1] == 0);  // the door has no faces
    }

    // Too far below the side to lie on it.
    d.faces[0].plane = d.faces[1].plane;
    d.planes.back().dist = 163.9f;
    grim::Array<uint8_t> bytes;
    bsp_test::write_test_map(d, bytes);
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const uint8_t>(bytes.data(), bytes.size())).ok());
    grim::Array<u8> out;
    compute_brush_surfaces(map, &materials, surfaces, out);
    CHECK(out[0] == 0);
}

TEST_CASE("brush surfaces: a brush is see-through when an alpha-tested face lies on it") {
    enum class Alpha { None, Face, Material, Elsewhere };
    for (const Alpha alpha : {Alpha::None, Alpha::Face, Alpha::Material, Alpha::Elsewhere}) {
        bsp_test::TestMapData d = bsp_test::make_test_map_data();
        d.faces[0].plane = 6;  // the top of the cube; the other face lies on no brush
        bsp_test::set3(d.faces[0].mins, 100, 100, 163);
        bsp_test::set3(d.faces[0].maxs, 164, 164, 164);
        if (alpha == Alpha::Material) {
            d.materials[0].flags |= grim::gbsp::kMatAlphaTest;
        } else if (alpha != Alpha::None) {
            d.faces[0].flags |= grim::gbsp::kFaceAlphaTest;
        }
        if (alpha == Alpha::Elsewhere) bsp_test::set3(d.faces[0].mins, 300, 300, 163);
        if (alpha == Alpha::Elsewhere) bsp_test::set3(d.faces[0].maxs, 364, 364, 164);
        grim::Array<uint8_t> bytes;
        bsp_test::write_test_map(d, bytes);
        grim::BspMap map;
        REQUIRE(map.load(grim::Span<const uint8_t>(bytes.data(), bytes.size())).ok());
        grim::Array<u8> out;
        compute_alpha_tested_brushes(map, out);
        REQUIRE(out.size() == 2);
        CHECK(out[0] == (alpha == Alpha::Face || alpha == Alpha::Material ? 1 : 0));
        CHECK(out[1] == 0);
    }
}

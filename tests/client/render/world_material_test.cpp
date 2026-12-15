// World materials (engine/render/material_defs.h): materials.gdf parsing,
// the liquid alias, prefix fallbacks, file naming rules and the committed
// content/defs/materials.gdf.
#include <doctest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "engine/formats/gbsp.h"
#include "engine/render/material_defs.h"
#include "test_support.h"

using namespace grim;

namespace {

const char* const kSample = R"(
// test materials
material "stone" {
    albedo          "textures/stone_x"
    surface         stone
    detail          "textures/detail_grain"
    detail_scale    8
}
material "plan_style" {
    detail          "textures/detail_b" scale 4
    flags           fullbright alphatest
}
material "*lava1" {
    surface         lava
    flags           liquid
    alpha           0.9
    warp            false
    fog_color       0.8 0.2 0.1
    scroll          0.25 -0.5
}
material "sky_night" {
    flags           sky
    skybox          "textures/sky/night"
}
material "stone" {
    albedo          "textures/stone_override"
}
)";

}  // namespace

TEST_CASE("materials: GDF parsing") {
    MaterialLibrary lib(MemTag::Temp);
    REQUIRE(static_cast<bool>(lib.parse(kSample, "test.gdf")));
    CHECK(lib.count() == 4);  // the duplicate "stone" replaced the first one
    const MaterialDef* stone = lib.find("stone");
    REQUIRE(stone);
    CHECK(stone->albedo.view() == "textures/stone_override");
    CHECK(stone->detail.empty());  // replaced as a whole
    const MaterialDef* plan = lib.find("plan_style");
    REQUIRE(plan);
    CHECK(plan->detail.view() == "textures/detail_b");
    CHECK(plan->detail_scale == 4.0f);
    CHECK(plan->flags == (gbsp::kMatFullbright | gbsp::kMatAlphaTest));
    const MaterialDef* lava = lib.find("*lava1");
    REQUIRE(lava);
    CHECK(lava->alpha == doctest::Approx(0.9f));
    CHECK_FALSE(lava->warp);
    CHECK(lava->has_fog_color);
    CHECK(lava->fog_color.x == doctest::Approx(0.8f));
    CHECK(lava->scroll.x == doctest::Approx(0.25f));
    CHECK(lava->scroll.y == doctest::Approx(-0.5f));
    CHECK(lava->surface.view() == "lava");
    // Liquid alias in both directions.
    CHECK(lib.find("lava1") == lava);
    CHECK(lib.find("!lava1") == lava);
    CHECK(lib.find("nothing") == nullptr);
    // Syntax errors fail cleanly.
    MaterialLibrary bad(MemTag::Temp);
    CHECK_FALSE(static_cast<bool>(bad.parse("material \"x\" { albedo \"unterminated }", "bad.gdf")));
    CHECK(bad.count() == 0);
}

TEST_CASE("materials: resolution with and without a definition") {
    MaterialLibrary lib(MemTag::Temp);
    REQUIRE(static_cast<bool>(lib.parse(kSample, "test.gdf")));
    MaterialResolved r;

    material_resolve(&lib, "*lava1", gbsp::kMatLiquid, &r);
    CHECK(r.from_gdf);
    CHECK(r.albedo.view() == "textures/lava1");  // '*' dropped from the file name
    CHECK((r.flags & gbsp::kMatLiquid) != 0);
    CHECK(r.alpha == doctest::Approx(0.9f));
    CHECK(r.surface.view() == "lava");
    CHECK(r.scroll.x == doctest::Approx(0.25f));

    material_resolve(&lib, "plan_style", 0, &r);
    CHECK(r.albedo.view() == "textures/plan_style");
    CHECK(r.detail_scale == 4.0f);
    CHECK((r.flags & gbsp::kMatFullbright) != 0);

    material_resolve(&lib, "sky_night", 0, &r);
    CHECK(r.skybox.view() == "textures/sky/night");
    CHECK(r.surface.view() == "sky");

    // No definition: name rules.
    material_resolve(nullptr, "*water2", 0, &r);
    CHECK_FALSE(r.from_gdf);
    CHECK(r.albedo.view() == "textures/water2");
    CHECK(r.flags == gbsp::kMatLiquid);
    CHECK(r.surface.view() == "water");
    CHECK(r.alpha == doctest::Approx(0.6f));
    CHECK(r.warp);

    material_resolve(nullptr, "{fence", 0, &r);
    CHECK(r.albedo.view() == "textures/{fence");  // '{' kept
    CHECK(r.flags == gbsp::kMatAlphaTest);
    CHECK(r.surface.view() == "stone");

    material_resolve(nullptr, "sky_day", 0, &r);
    CHECK(r.flags == gbsp::kMatSky);

    material_resolve(nullptr, "+2rune", 0, &r);
    CHECK((r.flags & gbsp::kMatAnimated) != 0);
    CHECK(r.anim_frame == 2);

    material_resolve(nullptr, "clip", 0, &r);
    CHECK(r.flags == gbsp::kMatNoDraw);
    CHECK(r.surface.view() == "none");

    material_resolve(nullptr, "!slime", 0, &r);
    CHECK(r.flags == gbsp::kMatLiquid);
    CHECK(r.albedo.view() == "textures/!slime");

    // .gbsp flags are kept (grimc may know more than the prefixes).
    material_resolve(nullptr, "rune_x", gbsp::kMatFullbright, &r);
    CHECK(r.flags == gbsp::kMatFullbright);
    // A plain name is opaque.
    material_resolve(nullptr, "gb_floor", 0, &r);
    CHECK(r.flags == 0);
    CHECK(r.albedo.view() == "textures/gb_floor");
    CHECK(r.detail.empty());
    CHECK(r.anim_frame == -1);
}

TEST_CASE("materials: prefix flags and animation frame names") {
    CHECK(material_prefix_flags("sky_dusk") == gbsp::kMatSky);
    CHECK(material_prefix_flags("skip") == gbsp::kMatNoDraw);
    CHECK(material_prefix_flags("*water1") == gbsp::kMatLiquid);
    CHECK(material_prefix_flags("{grate1") == gbsp::kMatAlphaTest);
    CHECK(material_prefix_flags("+0lava") == gbsp::kMatAnimated);
    CHECK(material_prefix_flags("+a_alt") == 0);
    CHECK(material_prefix_flags("") == 0);
    for (const char* tool : {"clip", "skip", "hint", "trigger", "origin", "nodraw"}) {
        CHECK(material_prefix_flags(tool) == gbsp::kMatNoDraw);
    }
    FixedString<64> name;
    CHECK(material_anim_frame_name("+0lava", 7, &name));
    CHECK(name.view() == "+7lava");
    CHECK_FALSE(material_anim_frame_name("lava", 1, &name));
    CHECK_FALSE(material_anim_frame_name("+0lava", 10, &name));
    FixedString<128> file;
    material_default_albedo("*water1", &file);
    CHECK(file.view() == "textures/water1");
}

TEST_CASE("materials: the committed materials.gdf") {
    std::ifstream in(grim_test::source_path("content/defs/materials.gdf"));
    REQUIRE(in.good());
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    MaterialLibrary lib(MemTag::Temp);
    REQUIRE(static_cast<bool>(lib.parse(text, "materials.gdf")));
    CHECK(lib.count() >= 30);
    MaterialResolved r;
    material_resolve(&lib, "{grate1", 0, &r);
    CHECK((r.flags & gbsp::kMatAlphaTest) != 0);
    CHECK(r.albedo.view() == "textures/{grate1");
    CHECK(r.surface.view() == "metal");
    material_resolve(&lib, "rune_glow1", 0, &r);
    CHECK((r.flags & gbsp::kMatFullbright) != 0);
    material_resolve(&lib, "*water1", 0, &r);
    CHECK((r.flags & gbsp::kMatLiquid) != 0);
    CHECK(r.albedo.view() == "textures/water1");
    CHECK(r.alpha == doctest::Approx(0.6f));
    CHECK(r.has_fog_color);
    material_resolve(&lib, "water1", 0, &r);  // bare liquid alias
    CHECK(r.from_gdf);
    material_resolve(&lib, "stone_brick1", 0, &r);
    CHECK(r.detail.view() == "textures/detail_grain");
    CHECK(r.detail_scale == 8.0f);
    material_resolve(&lib, "sky_dusk", 0, &r);
    CHECK((r.flags & gbsp::kMatSky) != 0);
    CHECK(r.skybox.view() == "textures/sky/sky_dusk");
    material_resolve(&lib, "clip", 0, &r);
    CHECK((r.flags & gbsp::kMatNoDraw) != 0);
}

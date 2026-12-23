// World materials (engine/render/material_defs.h): materials.gdf parsing, the liquid alias, the texture name rules and
// the committed content/defs/materials.gdf.
#include "engine/render/material_defs.h"

#include <doctest.h>

#include <string>

#include "engine/formats/gbsp.h"
#include "test_support.h"

using namespace grim;
using doctest::Approx;

namespace {

MaterialResolved resolve(const MaterialLibrary* lib, const char* name, u32 bsp_flags = 0) {
    MaterialResolved r;
    material_resolve(lib, name, bsp_flags, &r);
    return r;
}

}  // namespace

TEST_CASE("materials: GDF parsing and resolution") {
    MaterialLibrary lib(MemTag::Temp);
    REQUIRE(lib.parse(R"(
        material "stone" {
            albedo "textures/stone_x"
            detail "textures/detail_grain"
        }
        material "plan_style" {
            detail "textures/detail_b" scale 4
            flags fullbright alphatest
        }
        material "*lava1" {
            surface lava
            flags liquid
            alpha 0.9
            warp false
            fog_color 0.8 0.2 0.1
            scroll 0.25 -0.5
        }
        material "sky_night" {
            flags sky
            skybox "textures/sky/night"
        }
        material "stone" { albedo "textures/stone_override" }
    )",
                      "test.gdf")
                .ok());
    CHECK(lib.count() == 4);
    CHECK(lib.find("stone")->albedo.view() == "textures/stone_override");
    CHECK(lib.find("stone")->detail.empty());  // replaced as a whole
    CHECK(lib.find("nothing") == nullptr);
    const MaterialDef* lava = lib.find("*lava1");
    REQUIRE(lava);
    CHECK((lib.find("lava1") == lava && lib.find("!lava1") == lava));  // liquid aliases
    CHECK((!lava->warp && lava->has_fog_color && lava->fog_color.x == Approx(0.8f)));
    CHECK((lava->scroll.x == 0.25f && lava->scroll.y == -0.5f));

    MaterialResolved r = resolve(&lib, "*lava1", gbsp::kMatLiquid);
    CHECK((r.from_gdf && r.albedo.view() == "textures/lava1" && r.surface.view() == "lava"));  // '*' dropped
    CHECK((r.flags == gbsp::kMatLiquid && r.alpha == Approx(0.9f) && r.scroll.x == 0.25f));
    r = resolve(&lib, "plan_style");
    CHECK((r.albedo.view() == "textures/plan_style" && r.detail.view() == "textures/detail_b"));
    CHECK((r.detail_scale == 4.0f && r.flags == (gbsp::kMatFullbright | gbsp::kMatAlphaTest)));
    r = resolve(&lib, "sky_night");
    CHECK((r.skybox.view() == "textures/sky/night" && r.surface.view() == "sky"));

    MaterialLibrary bad(MemTag::Temp);
    CHECK_FALSE(bad.parse("material \"x\" { albedo \"unterminated }", "bad.gdf").ok());
    CHECK(bad.count() == 0);
}

TEST_CASE("materials: name rules without a definition") {
    struct Case {
        const char* name;
        u32 flags;
        const char* albedo;
        const char* surface;
    };
    for (const Case& c :
         {Case{"*water2", gbsp::kMatLiquid, "textures/water2", "water"},
          Case{"!slime", gbsp::kMatLiquid, "textures/!slime", nullptr},
          Case{"{fence", gbsp::kMatAlphaTest, "textures/{fence", "stone"},
          Case{"sky_day", gbsp::kMatSky, nullptr, nullptr}, Case{"+2rune", gbsp::kMatAnimated, nullptr, nullptr},
          Case{"+a_alt", 0, nullptr, nullptr}, Case{"clip", gbsp::kMatNoDraw, nullptr, "none"},
          Case{"skip", gbsp::kMatNoDraw, nullptr, "none"}, Case{"hint", gbsp::kMatNoDraw, nullptr, "none"},
          Case{"trigger", gbsp::kMatNoDraw, nullptr, "none"}, Case{"origin", gbsp::kMatNoDraw, nullptr, "none"},
          Case{"nodraw", gbsp::kMatNoDraw, nullptr, "none"}, Case{"gb_floor", 0, "textures/gb_floor", nullptr}}) {
        CAPTURE(c.name);
        const MaterialResolved r = resolve(nullptr, c.name);
        CHECK_FALSE(r.from_gdf);
        CHECK(r.flags == c.flags);
        CHECK(material_prefix_flags(c.name) == c.flags);
        if (c.albedo) CHECK(r.albedo.view() == c.albedo);
        if (c.surface) CHECK(r.surface.view() == c.surface);
    }
    CHECK((resolve(nullptr, "*water2").alpha == Approx(0.6f) && resolve(nullptr, "*water2").warp));
    CHECK((resolve(nullptr, "+2rune").anim_frame == 2 && resolve(nullptr, "gb_floor").anim_frame == -1));
    CHECK(resolve(nullptr, "rune_x", gbsp::kMatFullbright).flags == gbsp::kMatFullbright);  // .gbsp flags are kept
    FixedString<64> name;
    CHECK((material_anim_frame_name("+0lava", 7, &name) && name.view() == "+7lava"));
    CHECK_FALSE(material_anim_frame_name("lava", 1, &name));
    CHECK_FALSE(material_anim_frame_name("+0lava", 10, &name));
}

TEST_CASE("materials: the committed materials.gdf") {
    MaterialLibrary lib(MemTag::Temp);
    REQUIRE(lib.parse(grim_test::read_source_text("content/defs/materials.gdf"), "materials.gdf").ok());
    CHECK(lib.count() >= 30);
    const MaterialResolved water = resolve(&lib, "*water1");
    CHECK((water.from_gdf && (water.flags & gbsp::kMatLiquid) != 0 && water.has_fog_color));
    CHECK((resolve(&lib, "{grate1").flags & gbsp::kMatAlphaTest) != 0);
    CHECK((resolve(&lib, "rune_glow1").flags & gbsp::kMatFullbright) != 0);
    CHECK(resolve(&lib, "stone_brick1").detail.view() == "textures/detail_grain");
    CHECK(resolve(&lib, "sky_dusk").skybox.view() == "textures/sky/sky_dusk");
}

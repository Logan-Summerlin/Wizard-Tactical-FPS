// Footsteps by surface (game/client/cl_footsteps.h): surfaces.gdf's sound keys by surface id,
// the variant pick, pitch and volume, the landing sounds, and the shipped file's surfaces.
#include <fstream>
#include <sstream>
#include <string>

#include "doctest.h"

#include "game/client/cl_footsteps.h"
#include "game/shared/surfaces.h"

namespace {

using namespace game;

constexpr const char* kSurfaces = R"(
surface stone {
    footsteps       [ "player/footstep_stone1" "player/footstep_stone2" ]
    footstep_pitch  1.0
    footstep_volume 1.0
    land_sound      "player/land"
}
surface glass {
    footsteps       [ "player/footstep_stone1" ]
    footstep_pitch  1.4
    footstep_volume 0.9
    land_sound      "player/land"
}
surface metal {
    footsteps       [ "player/footstep_metal1" ]
    land_sound      "player/land_hard"
}
surface sky {
    footsteps       [ ]
    land_sound      ""
}
)";

}  // namespace

TEST_CASE("footsteps: the surface id picks the set; unknown ids sound like the first surface") {
    SurfaceSounds t;
    REQUIRE(t.parse(kSurfaces, "test").ok());
    CHECK(t.count() == 4);
    CHECK(surface_footstep(t, 1, 0).name == "player/footstep_stone1");
    CHECK(surface_footstep(t, 1, 3).name == "player/footstep_stone2");  // variant modulo the set
    const StepSound glass = surface_footstep(t, 2, 7);
    CHECK(glass.name == "player/footstep_stone1");
    CHECK(glass.pitch == doctest::Approx(1.4f));
    CHECK(glass.volume == doctest::Approx(0.9f));
    CHECK(surface_footstep(t, 3, 0).name == "player/footstep_metal1");
    CHECK(surface_footstep(t, 4, 0).name.empty());  // sky: no steps
    CHECK(surface_footstep(t, 0, 1).name == "player/footstep_stone2");
    CHECK(surface_footstep(t, 99, 0).name == "player/footstep_stone1");
}

TEST_CASE("footsteps: a landing plays the surface's sound; a hard one adds land_hard") {
    SurfaceSounds t;
    REQUIRE(t.parse(kSurfaces, "test").ok());
    StepSound extra;
    StepSound soft = surface_landing(t, 1, false, &extra);
    CHECK(soft.name == "player/land");
    CHECK(soft.volume == doctest::Approx(1.0f));
    CHECK(extra.name.empty());
    StepSound hard = surface_landing(t, 1, true, &extra);
    CHECK(hard.name == "player/land");
    CHECK(hard.volume < 1.0f);
    CHECK(extra.name == "player/land_hard");
    hard = surface_landing(t, 3, true, &extra);  // metal lands hard already: once
    CHECK(hard.name.empty());
    CHECK(extra.name == "player/land_hard");
    CHECK(cloth_sound(0) == "player/cloth1");
    CHECK(cloth_sound(5) == "player/cloth3");
}

TEST_CASE("footsteps: without content the steps are stone") {
    SurfaceSounds t;
    t.load_builtin();
    CHECK(surface_footstep(t, 5, 2).name == "player/footstep_stone3");
    StepSound extra;
    CHECK(surface_landing(t, 0, false, &extra).name == "player/land");
}

TEST_CASE("footsteps: the shipped surfaces.gdf numbers its surfaces as the game does") {
    std::ifstream in("content/defs/surfaces.gdf", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    REQUIRE(!text.empty());
    SurfaceSounds sounds;
    REQUIRE(sounds.parse(text, "surfaces.gdf").ok());
    SurfaceTable ids;
    REQUIRE(ids.parse(text, "surfaces.gdf").ok());
    CHECK(sounds.count() == ids.count());
    for (const char* name : {"stone", "dirt", "grass", "metal", "water", "snow", "ice", "carpet", "mud"}) {
        INFO(name);
        const u8 id = ids.find(name);
        REQUIRE(id != 0);
        const StepSound step = surface_footstep(sounds, id, 0);
        CHECK(step.name == std::string("player/footstep_") + name + "1");
    }
    StepSound extra;
    CHECK(surface_landing(sounds, ids.find("water"), false, &extra).name == "player/land_water");
    CHECK(surface_landing(sounds, ids.find("snow"), false, &extra).name == "player/land_soft");
}

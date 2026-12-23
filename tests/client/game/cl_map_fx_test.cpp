// The map's own glows and flames (game/client/cl_map_fx.h): what the client draws from a map's
// entity lump.
#include <doctest.h>

#include <memory>

#include "game/client/cl_map_fx.h"

using game::MapFx;
using grim::Vec3;

namespace {

constexpr const char* kSprites = R"(
sprite glow_soft { texture "sprites/glow_soft" frames 1 columns 1 rows 1 frame_size 64 64 fps 0 render glow }
sprite ember { texture "sprites/ember" frames 1 columns 1 rows 1 frame_size 16 16 fps 0 render additive }
sprite flame { texture "sprites/flame" frames 8 columns 8 rows 1 frame_size 32 64 fps 12 loop true render additive }
)";

struct SpriteDefs {
    SpriteDefs() { REQUIRE(grim::sprite_defs_parse(kSprites, "test", false).ok()); }
    ~SpriteDefs() { grim::sprite_defs_clear(); }
    SpriteDefs(const SpriteDefs&) = delete;
    SpriteDefs& operator=(const SpriteDefs&) = delete;
};

std::unique_ptr<MapFx> parse(const char* entities) {
    auto fx = std::make_unique<MapFx>();
    game::map_fx_parse(entities, fx.get());
    return fx;
}

}  // namespace

TEST_CASE("map fx: a lantern's halo and a torch's flame are drawn as the mapper set them") {
    // Regression: only the model viewer drew env_glow, and nothing drew env_sprite, so in the game no
    // torch, brazier or lantern of any map had a flame or a halo.
    const SpriteDefs defs;
    const auto fx = parse(R"({ "classname" "worldspawn" }
{ "classname" "env_glow" "origin" "10 20 30" "model" "sprites/glow_soft" "rendercolor" "255 0 51" "renderamt" "51"
  "scale" "0.5" "fade_distance" "1000" }
{ "classname" "light" "origin" "0 0 0" }
{ "classname" "env_sprite" "origin" "1 2 3" "model" "sprites/flame" "scale" "0.75" "framerate" "24" }
{ "classname" "env_sprite" "origin" "4 5 6" "model" "sprites/flame" })");
    REQUIRE(fx->glow_count == 1);
    const grim::GlowDesc& g = fx->glows[0];
    CHECK(g.origin == Vec3(10, 20, 30));
    CHECK(g.id != 0);
    CHECK(g.sprite == grim::sprite_find("glow_soft"));
    CHECK(g.size == doctest::Approx(32.0f));
    CHECK(g.color.x == doctest::Approx(1.0f));
    CHECK(g.color.z == doctest::Approx(0.2f));
    CHECK(g.color.w == doctest::Approx(0.2f));
    CHECK(g.fade_distance == doctest::Approx(1000.0f));
    REQUIRE(fx->sprite_count == 2);
    CHECK(fx->sprites[0].desc.sprite == grim::sprite_find("flame"));
    CHECK(fx->sprites[0].desc.origin == Vec3(1, 2, 3));
    CHECK(fx->sprites[0].desc.scale == doctest::Approx(0.75f));
    CHECK(fx->sprites[0].rate == doctest::Approx(2.0f));  // 24 frames a second of a 12 fps sprite
    CHECK(fx->sprites[0].phase != fx->sprites[1].phase);
}

TEST_CASE("map fx: defaults, switched-off sprites, unknown names and a new map") {
    const SpriteDefs defs;
    const auto fx = parse(R"({ "classname" "env_glow" "origin" "0 0 8" }
{ "classname" "env_sprite" "spawnflags" "1" "model" "sprites/flame" }
{ "classname" "env_sprite" "model" "sprites/no_such_sprite" })");
    REQUIRE(fx->glow_count == 1);
    CHECK(fx->glows[0].size == doctest::Approx(64.0f));
    CHECK(fx->glows[0].fade_distance == doctest::Approx(2048.0f));
    CHECK(fx->sprite_count == 0);
    game::map_fx_parse("{ \"classname\" \"worldspawn\" }", fx.get());
    CHECK(fx->glow_count == 0);
}

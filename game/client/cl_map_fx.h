// The glows and flames a mapper placed: the env_glow halos and env_sprite sprites of the map's entity lump
// (content/defs/entities.gdf), drawn by the client every frame.
#pragma once

#include <string_view>

#include "engine/core/types.h"
#include "engine/render/glow.h"
#include "engine/render/sprite.h"

namespace game {

inline constexpr grim::u32 kMaxMapGlows = 256;
inline constexpr grim::u32 kMaxMapSprites = 256;

struct MapSprite {
    grim::SpriteDrawDesc desc;
    grim::f32 rate = 1.0f;   // playback speed: the entity's frame rate over the sprite's own
    grim::f32 phase = 0.0f;  // seconds: two torches side by side do not flicker together
};

struct MapFx {
    grim::GlowDesc glows[kMaxMapGlows];
    MapSprite sprites[kMaxMapSprites];
    grim::u32 glow_count = 0;
    grim::u32 sprite_count = 0;
};

// Fills `out` from an entity lump; an entity whose sprite is unknown is skipped (logged once per map).
void map_fx_parse(std::string_view entities, MapFx* out);

void map_fx_load(std::string_view entities);
void map_fx_clear();
void map_fx_draw(grim::f32 dt);

}  // namespace game

// The env_glow halos and env_sprite flames of the bound map (see cl_map_fx.h).
#include "game/client/cl_map_fx.h"

#include "engine/bsp/entity_list.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/render/render.h"

namespace game {

using grim::f32;
using grim::u32;
using grim::Vec3;
using grim::Vec4;

namespace {

constexpr u32 kGlowIdSlot = 0x6C0u;      // glow_make_id slot of the map's glows (their occlusion fades)
constexpr f32 kPhaseStep = 0.37f;        // s between the playback of one sprite and the next
constexpr u32 kSpriteFlagStartOff = 1u;  // env_sprite "Start off"

struct MapFxState {
    MapFx fx;
    grim::f64 time = 0.0;  // s since the map was bound
};

MapFxState& state() {
    static MapFxState s;
    return s;
}

// The sprite an entity's `model` key names ("sprites/flame"); kSpriteNone when there is none.
grim::SpriteId sprite_of(const grim::EntityList& ents, u32 i, std::string_view fallback) {
    std::string_view name = ents.value(i, "model");
    if (grim::str_starts_with(name, "sprites/")) name.remove_prefix(8);
    return grim::sprite_find(name.empty() ? fallback : name);
}

Vec4 colour_of(const grim::EntityList& ents, u32 i, f32 default_amount) {
    const Vec3 rgb = ents.value_vec3(i, "rendercolor", Vec3(255.0f, 255.0f, 255.0f)) / 255.0f;
    return Vec4(rgb, ents.value_f32(i, "renderamt", default_amount) / 255.0f);
}

void add_glow(const grim::EntityList& ents, u32 i, grim::SpriteId sprite, MapFx* out) {
    grim::GlowDesc& g = out->glows[out->glow_count++];
    g = grim::GlowDesc{};
    g.id = grim::glow_make_id(i, kGlowIdSlot);
    g.origin = ents.origin(i);
    g.sprite = sprite;
    g.color = colour_of(ents, i, 200.0f);
    g.size = static_cast<f32>(grim::sprite_def(sprite)->frame_width) * ents.value_f32(i, "scale", 1.0f);
    g.fade_distance = ents.value_f32(i, "fade_distance", 2048.0f);
}

void add_sprite(const grim::EntityList& ents, u32 i, grim::SpriteId sprite, MapFx* out) {
    MapSprite& m = out->sprites[out->sprite_count];
    m = MapSprite{};
    m.desc.sprite = sprite;
    m.desc.origin = ents.origin(i);
    m.desc.scale = ents.value_f32(i, "scale", 1.0f);
    m.desc.color = colour_of(ents, i, 255.0f);
    const f32 fps = grim::sprite_def(sprite)->fps;
    if (fps > 0.0f) m.rate = ents.value_f32(i, "framerate", 10.0f) / fps;
    m.phase = kPhaseStep * static_cast<f32>(out->sprite_count);
    ++out->sprite_count;
}

}  // namespace

void map_fx_parse(std::string_view entities, MapFx* out) {
    out->glow_count = 0;
    out->sprite_count = 0;
    grim::EntityList ents;
    if (!ents.parse(entities, grim::MemTag::Temp)) return;  // the world load has reported it
    u32 unknown = 0;
    u32 dropped = 0;
    for (u32 i = 0; i < ents.count(); ++i) {
        const std::string_view cls = ents.classname(i);
        const bool glow = cls == "env_glow";
        if (!glow && cls != "env_sprite") continue;
        if (!glow && (static_cast<u32>(ents.value_i32(i, "spawnflags")) & kSpriteFlagStartOff)) continue;
        const grim::SpriteId sprite = sprite_of(ents, i, glow ? "glow_soft" : "ember");
        if (!grim::sprite_def(sprite)) {
            ++unknown;
        } else if (glow ? out->glow_count >= kMaxMapGlows : out->sprite_count >= kMaxMapSprites) {
            ++dropped;
        } else if (glow) {
            add_glow(ents, i, sprite, out);
        } else {
            add_sprite(ents, i, sprite, out);
        }
    }
    if (unknown > 0) grim::log_warn("client: %u map glow(s) or sprite(s) name no sprite of sprites.gdf", unknown);
    if (dropped > 0) {
        grim::log_warn("client: %u map glow(s) or sprite(s) over the limit (%u, %u)", dropped, kMaxMapGlows,
                       kMaxMapSprites);
    }
}

void map_fx_load(std::string_view entities) {
    MapFxState& s = state();
    map_fx_parse(entities, &s.fx);
    s.time = 0.0;
}

void map_fx_clear() {
    state().fx.glow_count = 0;
    state().fx.sprite_count = 0;
}

void map_fx_draw(f32 dt) {
    MapFxState& s = state();
    grim::f64 now = s.time + static_cast<grim::f64>(dt);
    grim::render_time_frozen(&now);  // reference pictures: the same frame every time
    s.time = now;
    for (u32 i = 0; i < s.fx.glow_count; ++i) grim::glow_add(s.fx.glows[i]);
    for (u32 i = 0; i < s.fx.sprite_count; ++i) {
        MapSprite& m = s.fx.sprites[i];
        m.desc.time = (static_cast<f32>(s.time) + m.phase) * m.rate;
        grim::sprite_add(m.desc);
    }
}

}  // namespace game

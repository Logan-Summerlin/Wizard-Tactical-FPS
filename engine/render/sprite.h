// Sprites: flipbook definitions from sprites/sprites.gdf and per-frame camera-facing / axial quads, batched by texture
// and blend mode into one streaming vertex buffer per frame (engine/render/sprite_batch.h).
#pragma once

#include <string_view>

#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/render/texture.h"

namespace grim {

using SpriteId = u16;
inline constexpr SpriteId kSpriteNone = 0xFFFF;
inline constexpr u32 kMaxSpriteDefs = 128;

enum class SpriteRender : u8 { Alpha, Additive, AlphaTest, Glow };
enum class SpriteOrientation : u8 { Facing, Axial };
enum class SpriteUsage : u8 { Effect, Particle, Beam, Decal, Hud };

struct SpriteDef {
    char name[32] = {};
    char texture[64] = {};  // VFS texture name without extension ("sprites/fireball")
    u16 frames = 1;
    u16 columns = 1;
    u16 rows = 1;
    u16 frame_width = 1;  // pixels (= world units at scale 1)
    u16 frame_height = 1;
    f32 fps = 0.0f;
    bool loop = false;
    SpriteRender render = SpriteRender::Additive;
    SpriteOrientation orientation = SpriteOrientation::Facing;
    SpriteUsage usage = SpriteUsage::Effect;
    TextureHandle texture_handle;  // loaded by sprite_defs_load when the renderer is up
};

// Parses sprites.gdf text into the global table (replacing it). Unknown keys are warnings; missing or invalid
// frames/grid sizes are errors that skip the sprite.
Status sprite_defs_parse(std::string_view text, const char* source_name, bool load_textures, u32* warnings = nullptr);
// Reads and parses `path` through the VFS (textures loaded).
Status sprite_defs_load(std::string_view path = "sprites/sprites.gdf");
// Releases the textures and empties the table.
void sprite_defs_clear();

// Changes whenever the table is read or cleared: every SpriteId found before may name another sprite.
u32 sprite_defs_version();
u32 sprite_def_count();
SpriteId sprite_find(std::string_view name);  // kSpriteNone when unknown
const SpriteDef* sprite_def(SpriteId id);     // nullptr when invalid

// A sprite looked up by name once and again whenever the table was read again. For a module's fallback sprite: `SpriteByName fallback{"glow_soft"}; fallback.get()`.
class SpriteByName {
public:
    explicit constexpr SpriteByName(const char* name) : name_(name) {}
    SpriteId get();  // kSpriteNone while no definition has that name

private:
    const char* name_;
    SpriteId id_ = kSpriteNone;
    u32 version_ = 0;  // sprite_defs_version() at the last lookup
};

// Flipbook helpers (pure; tested).
u32 sprite_frame_at(const SpriteDef& def, f32 time_seconds);
// Playback length of a non-looping flipbook (frames / fps), 0 for static or
// looping sprites.
f32 sprite_duration(const SpriteDef& def);
// UV rectangle of `frame` (clamped to the frame count): top-left uv0, bottom-right uv1, half a texel inset so bilinear
// filtering never bleeds into the neighbouring frame.
void sprite_frame_uv(const SpriteDef& def, u32 frame, Vec2* uv0, Vec2* uv1);

enum SpriteDrawFlags : u32 {
    SPRITE_NONE = 0,
    SPRITE_NO_DEPTH = 1u << 0,      // draw on top (glow layer)
    SPRITE_VIEWMODEL = 1u << 1,     // drawn after the viewmodel with the viewmodel projection
                                    // (first-person cast flares at the staff tip)
    SPRITE_RANDOM_FRAME = 1u << 2,  // frame chosen from `seed` (static variants)
};

struct SpriteDrawDesc {
    SpriteId sprite = kSpriteNone;
    Vec3 origin;
    f32 scale = 1.0f;                           // world size = frame size * scale
    f32 rotation = 0.0f;                        // degrees, in the view plane (facing) / about the axis (axial)
    Vec4 color = Vec4(1.0f, 1.0f, 1.0f, 1.0f);  // rgb tint and alpha (fade)
    f32 time = 0.0f;                            // playback time in seconds (frame = sprite_frame_at)
    i32 frame = -1;                             // >= 0 overrides `time`
    Vec3 axis = Vec3(0.0f, 0.0f, 1.0f);         // axial orientation: the quad's +u axis
    f32 min_pixels = 0.0f;                      // the quad never projects smaller than this (pixels at 720p)
    u32 flags = SPRITE_NONE;
    u32 seed = 0;  // SPRITE_RANDOM_FRAME
};

// Queues one sprite quad for this frame. Returns false when the sprite is
// unknown, the frame has no view yet, or the batcher is full (dropped).
bool sprite_add(const SpriteDrawDesc& desc);

}  // namespace grim

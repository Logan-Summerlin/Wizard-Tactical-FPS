// Decals: Quake 3-style "mark fragments" projected onto the world's BSP faces and clipped to them.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/sprite.h"

namespace grim {

inline constexpr u32 kMaxDecals = 256;
inline constexpr u32 kMaxDecalVertices = 96;         // triangle-list vertices per decal (32 triangles)
inline constexpr u32 kMaxDecalPolygonVertices = 16;  // per clipped fragment polygon

struct DecalDesc {
    SpriteId sprite = kSpriteNone;         // frame 0 of the sprite (usage decal)
    Vec3 origin;                           // impact point
    Vec3 normal = Vec3(0.0f, 0.0f, 1.0f);  // surface normal at the impact (points out of the surface)
    f32 size = 16.0f;                      // half width of the square decal (units)
    f32 depth = 0.0f;                      // half depth of the projection box (0 = size)
    f32 rotation = 0.0f;                   // degrees about the normal
    Vec4 color = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
    f32 lifetime = -1.0f;  // seconds before fading (< 0 = r_decal_time / preset)
    f32 fade_time = 2.0f;  // seconds of fade-out at the end
};

// Places a decal on the bound map's faces. Returns false when decals are off,
// there is no map, the sprite is unknown or nothing was hit.
bool decal_add(const DecalDesc& desc);
// Removes every decal.
void decals_clear_all();

// ---- Pure helpers (tested with synthetic faces) ----

struct DecalProjector {
    Vec3 origin;
    Vec3 normal;  // unit
    Vec3 right;   // unit, decal +u
    Vec3 up;      // unit, decal -v
    f32 half_size = 0.0f;
    f32 half_depth = 0.0f;
    Plane planes[6];  // inward facing: a point is inside when distance >= 0 for all
    Bounds bounds;    // world AABB of the projection box
};

DecalProjector decal_make_projector(Vec3 origin, Vec3 normal, f32 half_size, f32 half_depth, f32 rotation_deg);
// Clips a convex polygon against the projector's planes. Writes at most `max_out` vertices and returns the count (0
// when fully outside; >= 3 otherwise).
u32 decal_clip_polygon(const DecalProjector& p, const Vec3* in, u32 count, Vec3* out, u32 max_out);
// Decal texture coordinates of a point (0..1 across the box).
Vec2 decal_uv(const DecalProjector& p, Vec3 point);

}  // namespace grim

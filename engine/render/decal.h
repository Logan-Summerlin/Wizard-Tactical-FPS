// Decals (PROJECT_PLAN 6.7): Quake 3-style "mark fragments" projected onto
// the world's BSP faces and clipped to them.
//
//   DecalDesc d; d.sprite = sprite_find("scorch"); d.origin = hit; d.normal = n; d.size = 24;
//   decal_add(d);
//
// Placement (CPU, at decal_add): the decal box (half size `size` across,
// `depth` along the normal) is turned into a projector with 6 planes; the
// leafs touching the box are collected with BspMap::leafs_in_bounds, their
// faces (model 0 only: decals do not stick to brush entities in v1) that are
// drawn, not sky/liquid/alpha-tested, and that face the projector
// (dot(face normal, decal normal) > 0.1) are clipped triangle by triangle
// against the 6 planes (Sutherland-Hodgman). Each fragment vertex gets the
// decal UV (planar projection) and its light: the face's lightmap is sampled
// on the CPU at the vertex (bilinear over the face's luxel block, every
// style layer weighted by its current light style value), so decals match
// the world lighting without access to the world renderer's GPU pages; faces
// without a lightmap use the light grid at the impact point. Dynamic lights
// do not light decals in v1.
//
// Pool: 256 decals (PROJECT_PLAN 5.6) of up to kMaxDecalVertices vertices,
// oldest-first reuse. Lifetime: render_scene_decal_lifetime() (cosmetic,
// by preset) unless the desc gives one, then a fade-out. r_decals 0
// disables new decals and hides existing ones. Drawn in the Ground layer
// (stage 650) with polygon offset and a 0.25 unit lift along the face normal.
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
u32 decal_count();
// Removes every decal.
void decals_clear_all();

// ---------------------------------------------------------------------------
// Pure helpers (tested with synthetic faces)
// ---------------------------------------------------------------------------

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
// Clips a convex polygon against the projector's planes. Writes at most
// `max_out` vertices and returns the count (0 when fully outside; >= 3
// otherwise).
u32 decal_clip_polygon(const DecalProjector& p, const Vec3* in, u32 count, Vec3* out, u32 max_out);
// Decal texture coordinates of a point (0..1 across the box).
Vec2 decal_uv(const DecalProjector& p, Vec3 point);

}  // namespace grim

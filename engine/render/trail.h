// Trails (PROJECT_PLAN 6.7): ribbon strips attached to a moving point
// (projectiles: Fireball embers, Arcane Darts, Frostshards).
//
//   TrailDesc d; d.sprite = sprite_find("ember"); d.width_start = 10; d.life = 0.35f;
//   TrailHandle t = trail_create(d, origin);
//   ... every frame: trail_set_head(t, projectile_origin);
//   ... on impact:   trail_release(t);       // stops following; the tail fades out
//
// Each trail keeps a fixed ring of up to kMaxTrailPoints points. A point is
// added when the head has moved `min_distance` from the last one; otherwise
// the newest point follows the head. Points age and disappear after `life`
// seconds; width, colour and alpha interpolate from the head (start) to the
// tail (end) by age. A released trail frees itself once its last point died.
// The ribbon is camera-facing and its texture runs along the trail.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/sprite.h"

namespace grim {

inline constexpr u32 kMaxTrails = 128;
inline constexpr u32 kMaxTrailPoints = 32;

struct TrailHandle {
    u32 index = 0;
    u32 generation = 0;  // 0 = invalid
    constexpr bool valid() const { return generation != 0; }
    constexpr bool operator==(const TrailHandle&) const = default;
};

struct TrailDesc {
    SpriteId sprite = kSpriteNone;     // kSpriteNone = glow_soft
    f32 width_start = 8.0f;            // at the head
    f32 width_end = 0.0f;              // at the tail
    Vec4 color_start = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
    Vec4 color_end = Vec4(1.0f, 1.0f, 1.0f, 0.0f);
    f32 life = 0.4f;                   // seconds a point lives
    f32 min_distance = 12.0f;          // units between points
    u32 max_points = kMaxTrailPoints;
    f32 min_pixels = 1.5f;             // minimum projected width (pixels at 720p)
    bool additive = true;              // else alpha blended
    bool viewmodel = false;
};

// Returns an invalid handle when the pool is full or the input is invalid.
TrailHandle trail_create(const TrailDesc& desc, Vec3 start);
void trail_set_head(TrailHandle trail, Vec3 position);
// Stops following; the trail fades out and frees itself.
void trail_release(TrailHandle trail);
// Removes the trail now.
void trail_destroy(TrailHandle trail);
bool trail_alive(TrailHandle trail);
// Ages every trail (fx_update calls it).
void trails_update(f32 dt);
u32 trail_count();
// Live points of a trail (tests).
u32 trail_point_count(TrailHandle trail);

}  // namespace grim

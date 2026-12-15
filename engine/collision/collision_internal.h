// Internal helpers shared by the engine/collision implementation files:
// the swept-box segment description, the box-vs-convex-brush clip kernel and
// slab tests. Not part of the public API.
//
// The clip kernel is written from the publicly documented behaviour of
// Quake-family box traces (PROJECT_PLAN 7.5, 22: clean-room): planes are
// pushed out by the box support distance, entry/exit fractions are found per
// plane, entries are pulled back by kDistEpsilon. Two deliberate differences
// from Quake III make "a trace that starts outside never ends inside" hold:
// the entry starts at -FLT_MAX instead of -1 and exits are exact (see
// docs/design/collision.md section 3).
#pragma once

#include <cfloat>

#include "engine/collision/collision.h"
#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim::collision_detail {

// Extra growth of node/brush bounds beyond the box extents when culling. Must
// exceed kDistEpsilon: a brush can stop a trace whose box only comes within
// kDistEpsilon of it (its expanded planes, bevels included, are contained in
// its bounds grown by the box extents plus kDistEpsilon).
inline constexpr f32 kCullMargin = 2.0f * kDistEpsilon;

// Inverse direction used for (near) zero direction components: finite, so
// slab products never produce inf * 0 = NaN for coordinates of sane size.
inline constexpr f32 kHugeInverse = 1e30f;

// Coordinates beyond this are rejected by queries (they would overflow the
// slab arithmetic); maps live well inside +-65536.
inline constexpr f32 kMaxQueryCoord = 1e7f;

// A swept box reduced to its centre: the box [c - extents, c + extents]
// moves from `start` to `end`.
struct SweptBox {
    Vec3 start;
    Vec3 end;
    Vec3 delta;      // end - start
    Vec3 inv_delta;  // 1 / delta per axis (kHugeInverse with the sign of delta for ~0)
    Vec3 extents;    // half size, >= 0
    Vec3 grow;       // extents + kCullMargin (bounds growth for culling)
    bool is_ray;     // extents == 0
};

inline f32 safe_inverse(f32 d) {
    if (d > 1e-20f) return 1.0f / d;
    if (d < -1e-20f) return 1.0f / d;
    return d < 0.0f ? -kHugeInverse : kHugeInverse;
}

inline void init_swept_box(SweptBox* s, Vec3 start, Vec3 end, Vec3 extents) {
    s->start = start;
    s->end = end;
    s->delta = end - start;
    s->inv_delta = Vec3(safe_inverse(s->delta.x), safe_inverse(s->delta.y), safe_inverse(s->delta.z));
    s->extents = extents;
    s->grow = extents + Vec3(kCullMargin);
    s->is_ray = extents.x == 0.0f && extents.y == 0.0f && extents.z == 0.0f;
}

// Slab test of the segment against [lo, hi]. Returns false when the segment
// misses the box or only reaches it after `limit`; otherwise writes the entry
// fraction clamped to >= 0.
GRIM_FORCEINLINE bool segment_vs_bounds(const SweptBox& s, Vec3 lo, Vec3 hi, f32 limit, f32* t_enter) {
    f32 t0 = (lo.x - s.start.x) * s.inv_delta.x;
    f32 t1 = (hi.x - s.start.x) * s.inv_delta.x;
    f32 tmin = t0 < t1 ? t0 : t1;
    f32 tmax = t0 < t1 ? t1 : t0;
    t0 = (lo.y - s.start.y) * s.inv_delta.y;
    t1 = (hi.y - s.start.y) * s.inv_delta.y;
    f32 a = t0 < t1 ? t0 : t1;
    f32 b = t0 < t1 ? t1 : t0;
    tmin = a > tmin ? a : tmin;
    tmax = b < tmax ? b : tmax;
    t0 = (lo.z - s.start.z) * s.inv_delta.z;
    t1 = (hi.z - s.start.z) * s.inv_delta.z;
    a = t0 < t1 ? t0 : t1;
    b = t0 < t1 ? t1 : t0;
    tmin = a > tmin ? a : tmin;
    tmax = b < tmax ? b : tmax;
    if (tmin > tmax || tmax < 0.0f || tmin > 1.0f || tmin > limit) return false;
    *t_enter = tmin > 0.0f ? tmin : 0.0f;
    return true;
}

// Swept-box test against brush/node bounds grown by the box extents and the
// cull margin.
GRIM_FORCEINLINE bool swept_box_vs_bounds(const SweptBox& s, Vec3 mins, Vec3 maxs, f32 limit, f32* t_enter) {
    return segment_vs_bounds(s, mins - s.grow, maxs + s.grow, limit, t_enter);
}

enum class ClipResult : u8 {
    Miss,        // the brush does not stop the move
    Hit,         // entered at *enter (may be < 0: clamp to 0)
    StartSolid,  // starts inside, ends outside
    AllSolid,    // starts and ends inside
};

// Clips the swept box against one convex brush given by `count` planes
// (normal.xyz, dist), the brush on their back side. `limit` is the best
// fraction found so far: once the entry is known to be later the function
// returns Miss early (ties are still reported for deterministic tie-breaking).
template <bool IsRay>
GRIM_FORCEINLINE ClipResult clip_box_to_brush(const Vec4* planes, u32 count, const SweptBox& s, f32 limit,
                                              f32* out_enter, u32* out_plane) {
    // `enter` starts at -FLT_MAX (not Quake III's -1): very negative entry
    // fractions still count as a hit at fraction 0, so a box resting within
    // kDistEpsilon of a face can never creep inside it.
    f32 enter = -FLT_MAX;
    f32 leave = 1.0f;
    u32 enter_plane = 0;
    bool start_out = false;
    bool end_out = false;
    for (u32 i = 0; i < count; ++i) {
        const Vec4 p = planes[i];
        f32 dist = p.w;
        if constexpr (!IsRay) {
            dist += abs(p.x) * s.extents.x + abs(p.y) * s.extents.y + abs(p.z) * s.extents.z;
        }
        const f32 d1 = p.x * s.start.x + p.y * s.start.y + p.z * s.start.z - dist;
        const f32 d2 = p.x * s.end.x + p.y * s.end.y + p.z * s.end.z - dist;
        if (d1 >= 0.0f) {
            // Starts in front of (or touching) this plane.
            start_out = true;
            // Ends in front as well, or does not approach: separated.
            if (d2 >= d1 || d2 >= kDistEpsilon) return ClipResult::Miss;
            // Entering: stop kDistEpsilon in front of the plane.
            const f32 f = (d1 - kDistEpsilon) / (d1 - d2);
            if (f > enter) {
                enter = f;
                enter_plane = i;
            }
        } else {
            if (d2 < 0.0f) continue;  // stays behind this plane
            end_out = true;
            // Leaving: at the exact crossing. (Quake II/III move the exit
            // kDistEpsilon earlier, which lets a box skim through a brush
            // corner without a hit; if another brush then stops the move
            // mid-skim, the box is left inside. With exact exits a missed
            // brush is never entered at any point of the move.)
            const f32 f = d1 / (d1 - d2);
            if (f < leave) leave = f;
        }
        if (enter >= leave) return ClipResult::Miss;  // start_out is true whenever enter was set
        if (enter > limit) return ClipResult::Miss;   // cannot beat the current best
    }
    if (!start_out) return end_out ? ClipResult::StartSolid : ClipResult::AllSolid;
    *out_enter = enter;
    *out_plane = enter_plane;
    return ClipResult::Hit;
}

// Inclusive point-in-brush test.
GRIM_FORCEINLINE bool point_in_brush(const Vec4* planes, u32 count, Vec3 p) {
    for (u32 i = 0; i < count; ++i) {
        const Vec4 pl = planes[i];
        if (pl.x * p.x + pl.y * p.y + pl.z * p.z - pl.w > 0.0f) return false;
    }
    return true;
}

// Inclusive box-overlaps-brush test (separating axes = brush planes, exact
// with bevels).
GRIM_FORCEINLINE bool box_in_brush(const Vec4* planes, u32 count, Vec3 center, Vec3 extents) {
    for (u32 i = 0; i < count; ++i) {
        const Vec4 pl = planes[i];
        const f32 support = abs(pl.x) * extents.x + abs(pl.y) * extents.y + abs(pl.z) * extents.z;
        if (pl.x * center.x + pl.y * center.y + pl.z * center.z - pl.w - support > 0.0f) return false;
    }
    return true;
}

inline bool coords_ok(Vec3 v) {
    return is_finite(v) && abs(v.x) <= kMaxQueryCoord && abs(v.y) <= kMaxQueryCoord && abs(v.z) <= kMaxQueryCoord;
}

}  // namespace grim::collision_detail

// Geometric primitives: Plane, Bounds (AABB) and Frustum.
//
// Plane convention (shared with .gbsp, engine/formats/gbsp.h): a point p is ON
// the plane when dot(normal, p) == dist, in FRONT when dot(normal, p) > dist.
#pragma once

#include <cfloat>

#include "engine/core/math_angles.h"
#include "engine/core/math_mat.h"
#include "engine/core/math_vec.h"
#include "engine/core/types.h"

namespace grim {

struct Plane {
    Vec3 normal = Vec3(0.0f, 0.0f, 1.0f);
    f32 dist = 0.0f;

    constexpr Plane() = default;
    constexpr Plane(Vec3 n, f32 d) : normal(n), dist(d) {}

    // Signed distance (positive in front) for a unit normal.
    constexpr f32 distance(Vec3 p) const { return dot(normal, p) - dist; }
    constexpr Plane flipped() const { return Plane(-normal, -dist); }
    // Plane through a, b, c with normal = normalize(cross(b - a, c - a)), i.e.
    // the front side sees a, b, c counter-clockwise. Degenerate input yields
    // a zero normal.
    static Plane from_points(Vec3 a, Vec3 b, Vec3 c);
    static Plane from_point_normal(Vec3 point, Vec3 unit_normal) { return Plane(unit_normal, dot(unit_normal, point)); }
    // Scales normal and dist so the normal has unit length.
    Plane normalized() const;
};

struct Bounds {
    Vec3 mins = Vec3(FLT_MAX, FLT_MAX, FLT_MAX);
    Vec3 maxs = Vec3(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    constexpr Bounds() = default;  // empty
    constexpr Bounds(Vec3 mins_, Vec3 maxs_) : mins(mins_), maxs(maxs_) {}
    static constexpr Bounds empty_bounds() { return Bounds(); }
    static constexpr Bounds from_center_extents(Vec3 center, Vec3 half_size) {
        return Bounds(center - half_size, center + half_size);
    }

    constexpr bool empty() const { return mins.x > maxs.x || mins.y > maxs.y || mins.z > maxs.z; }
    constexpr void clear() { *this = Bounds(); }
    constexpr void add_point(Vec3 p) {
        mins = min(mins, p);
        maxs = max(maxs, p);
    }
    constexpr void add_bounds(const Bounds& b) {
        if (b.empty()) return;
        mins = min(mins, b.mins);
        maxs = max(maxs, b.maxs);
    }
    constexpr Vec3 center() const { return (mins + maxs) * 0.5f; }
    // Half size.
    constexpr Vec3 extents() const { return (maxs - mins) * 0.5f; }
    constexpr Vec3 size() const { return maxs - mins; }
    // Inclusive containment.
    constexpr bool contains(Vec3 p) const {
        return p.x >= mins.x && p.x <= maxs.x && p.y >= mins.y && p.y <= maxs.y && p.z >= mins.z && p.z <= maxs.z;
    }
    constexpr bool contains(const Bounds& b) const { return contains(b.mins) && contains(b.maxs); }
    // Overlap test; touching boxes intersect.
    constexpr bool intersects(const Bounds& b) const {
        return mins.x <= b.maxs.x && maxs.x >= b.mins.x && mins.y <= b.maxs.y && maxs.y >= b.mins.y &&
               mins.z <= b.maxs.z && maxs.z >= b.mins.z;
    }
    // Grows by `amount` on every side.
    constexpr Bounds expanded(f32 amount) const { return Bounds(mins - Vec3(amount), maxs + Vec3(amount)); }
    constexpr Bounds expanded(Vec3 amount) const { return Bounds(mins - amount, maxs + amount); }
    constexpr void expand(f32 amount) { *this = expanded(amount); }
    constexpr Bounds translated(Vec3 offset) const { return Bounds(mins + offset, maxs + offset); }
    constexpr bool operator==(const Bounds&) const = default;
};

// Bounds of a box after an affine transform (conservative, exact for
// rotations of the box corners).
Bounds transform_bounds(const Mat4& m, const Bounds& b);

// Six inward-facing planes: a point is inside when distance >= 0 for all.
struct Frustum {
    enum PlaneIndex { kLeft, kRight, kBottom, kTop, kNear, kFar, kPlaneCount };
    Plane planes[kPlaneCount];

    // Extracts planes from a view-projection matrix (world -> clip) built
    // with the given depth convention.
    static Frustum from_matrix(const Mat4& view_projection, bool depth_zero_to_one);
    // Frustum of a camera at `eye` with `angles` (engine space).
    static Frustum from_camera(Vec3 eye, const Angles& angles, f32 hfov_radians, f32 aspect, f32 znear, f32 zfar);

    // False only when the box is entirely outside one plane (conservative).
    bool test_bounds(const Bounds& b) const;
    bool test_sphere(Vec3 center, f32 radius) const;
    bool test_point(Vec3 p) const { return test_sphere(p, 0.0f); }
};

}  // namespace grim

// Load-time brush geometry for engine/collision (internal): exact brush
// polytopes from their planes (double precision), bounds, and the bevel
// planes that make axis-aligned box sweeps exact.
//
// Used by CollisionWorld::build (runtime load) and CollisionBuilder (tests,
// golden worlds). Never called per frame. Allocates only through the
// workspace's arrays (MemTag::Temp), which are reused across brushes.
#pragma once

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim::collision_detail {

// Brushes whose polytope reaches beyond +-kWorldLimit are unbounded/corrupt.
inline constexpr f64 kWorldLimit = 131072.0;
// Upper bound on the planes of one brush at runtime (input sides + bevels).
inline constexpr u32 kMaxBrushPlanes = 255;
// Input sides per brush accepted by CollisionWorld::build.
inline constexpr u32 kMaxBrushSides = 128;

struct DVec3 {
    f64 x = 0.0, y = 0.0, z = 0.0;
};

struct DPlane {
    DVec3 n;        // unit normal
    f64 d = 0.0;    // dot(n, p) == d on the plane; the brush is behind (dot < d)
    u32 flags = 0;  // gbsp::BrushSideFlags
};

inline f64 ddot(DVec3 a, DVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Reusable scratch storage for polytope computations.
class BrushGeometry {
public:
    BrushGeometry();

    // Computes the polytope of the brush given by `planes` (count >= 1).
    // Returns false when the brush has no volume (empty, thinner than
    // ~1e-3 units) or is unbounded (reaches kWorldLimit).
    bool compute(const DPlane* planes, u32 count);

    // Valid after a successful compute().
    DVec3 mins() const { return mins_; }
    DVec3 maxs() const { return maxs_; }
    u32 vertex_count() const { return static_cast<u32>(vertices_.size()); }
    const DVec3* vertices() const { return vertices_.data(); }
    u32 edge_count() const { return static_cast<u32>(edges_.size() / 2); }
    // Edge i runs from edge_points()[2i] to edge_points()[2i + 1].
    const DVec3* edge_points() const { return edges_.data(); }
    // True when plane i touches the polytope (a face, edge or vertex lies on
    // it). False for redundant planes that lie entirely in front of it.
    bool plane_touches(u32 i) const { return i < touches_.size() && touches_[i] != 0; }

    // Appends the axial bevel planes (+-X, +-Y, +-Z at the bounds) that are
    // missing from `planes`, flagged kSideBevel. Returns the number added.
    u32 add_axial_bevels(Array<DPlane>& planes) const;
    // Appends edge bevels: for every non-axial polytope edge and each axis,
    // the plane containing the edge and that axis direction, when it
    // supports the brush and no plane with that normal exists yet (flagged
    // kSideBevel). Stops at kMaxBrushPlanes. Returns the number added.
    u32 add_edge_bevels(Array<DPlane>& planes) const;

private:
    Array<DVec3> winding_a_;
    Array<DVec3> winding_b_;
    Array<DVec3> vertices_;
    Array<DVec3> edges_;
    Array<u8> touches_;
    DVec3 mins_;
    DVec3 maxs_;
};

// Rounds a double bound outward to float.
f32 round_down_f32(f64 v);
f32 round_up_f32(f64 v);

// Normalises a plane given in float (returns false for a zero/non-finite
// normal or a non-finite distance).
bool make_dplane(const f32 normal[3], f32 dist, u32 flags, DPlane* out);

}  // namespace grim::collision_detail

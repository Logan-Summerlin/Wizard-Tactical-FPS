// Segment queries against convex brushes (light grid visibility rays).
//
// A brush is the intersection of the back half-spaces of its planes. A
// segment a->b is clipped against every plane (Liang-Barsky style): entering
// fraction = max over planes the segment crosses front->back, leaving
// fraction = min over back->front crossings; the segment hits the brush if
// it is never fully in front of a plane and enter <= leave. Brushes are kept
// in an AABB tree (median split) so a trace tests only nearby brushes.
#pragma once

#include <vector>

#include "tools/grimc/grimc_common.h"

namespace grimc {

struct TraceBrush {
    std::vector<DPlane> planes;
    DBounds bounds;
    u32 contents = 0;
};

struct TraceResult {
    bool hit = false;
    double fraction = 1.0;  // along a->b
    u32 contents = 0;       // contents of the brush hit first
    DVec3 normal;           // plane normal at the hit
};

class BrushTracer {
public:
    void build(std::vector<TraceBrush> brushes);
    size_t brush_count() const { return brushes_.size(); }

    // Nearest hit among brushes whose contents intersect `mask`.
    TraceResult trace(DVec3 a, DVec3 b, u32 mask) const;
    // True if any brush matching `mask` intersects the segment (early out).
    bool blocked(DVec3 a, DVec3 b, u32 mask) const;
    // True if p is strictly inside a brush matching `mask` (by `epsilon`).
    bool point_inside(DVec3 p, u32 mask, double epsilon = 0.01) const;

    // Clips a segment against one brush: returns the entering fraction or
    // -1 when there is no intersection (exposed for tests).
    static double clip_segment(const TraceBrush& brush, DVec3 a, DVec3 b, DVec3* normal);

private:
    struct Node {
        DBounds bounds;
        u32 left = 0, right = 0;   // children (internal)
        u32 first = 0, count = 0;  // brush range in order_ (leaf when count > 0)
    };
    u32 build_node(u32 first, u32 count, int depth);
    template <typename Fn>
    void visit(DVec3 a, DVec3 b, Fn&& fn) const;

    std::vector<TraceBrush> brushes_;
    std::vector<u32> order_;
    std::vector<Node> nodes_;
};

}  // namespace grimc

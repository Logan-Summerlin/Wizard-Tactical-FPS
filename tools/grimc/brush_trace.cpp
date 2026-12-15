// BrushTracer: a bounding-box tree over brushes and the segment and point queries on it (see brush_trace.h).
#include "tools/grimc/brush_trace.h"

#include <algorithm>

namespace grimc {

namespace {

// Segment vs AABB slab test (expanded by eps).
bool segment_hits_box(DVec3 a, DVec3 b, const DBounds& box, double eps = 0.5) {
    double t0 = 0.0, t1 = 1.0;
    for (int i = 0; i < 3; ++i) {
        const double d = b[i] - a[i];
        const double lo = box.mins[i] - eps, hi = box.maxs[i] + eps;
        if (std::fabs(d) < 1e-12) {
            if (a[i] < lo || a[i] > hi) return false;
            continue;
        }
        double ta = (lo - a[i]) / d, tb = (hi - a[i]) / d;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    return true;
}

}  // namespace

double BrushTracer::clip_segment(const TraceBrush& brush, DVec3 a, DVec3 b, DVec3* normal) {
    constexpr double kEps = 1e-6;
    double enter = -1.0, leave = 1.0;
    DVec3 enter_normal;
    bool starts_inside = true;
    for (const DPlane& p : brush.planes) {
        const double da = p.distance(a);
        const double db = p.distance(b);
        if (da > kEps) starts_inside = false;
        if (da > kEps && db > kEps) return -1.0;  // fully in front of one plane
        if (da <= kEps && db <= kEps) continue;   // fully behind
        const double t = da / (da - db);
        if (da > db) {  // entering
            if (t > enter) {
                enter = t;
                enter_normal = p.normal;
            }
        } else {  // leaving
            leave = std::min(leave, t);
        }
    }
    if (starts_inside) {
        if (normal) *normal = DVec3();
        return 0.0;
    }
    if (enter < 0.0) enter = 0.0;
    if (enter > leave) return -1.0;
    if (normal) *normal = enter_normal;
    return enter;
}

void BrushTracer::build(std::vector<TraceBrush> brushes) {
    brushes_ = std::move(brushes);
    order_.resize(brushes_.size());
    for (u32 i = 0; i < order_.size(); ++i) order_[i] = i;
    nodes_.clear();
    if (!brushes_.empty()) {
        nodes_.reserve(brushes_.size() * 2);
        build_node(0, static_cast<u32>(brushes_.size()), 0);
    }
}

u32 BrushTracer::build_node(u32 first, u32 count, int depth) {
    const u32 index = static_cast<u32>(nodes_.size());
    nodes_.push_back(Node{});
    DBounds bounds;
    for (u32 i = first; i < first + count; ++i) bounds.add(brushes_[order_[i]].bounds);
    nodes_[index].bounds = bounds;
    if (count <= 4 || depth > 48) {
        nodes_[index].first = first;
        nodes_[index].count = count;
        return index;
    }
    const DVec3 size = bounds.maxs - bounds.mins;
    const int axis = (size.x >= size.y && size.x >= size.z) ? 0 : (size.y >= size.z ? 1 : 2);
    const u32 mid = first + count / 2;
    std::nth_element(order_.begin() + first, order_.begin() + mid, order_.begin() + first + count, [&](u32 x, u32 y) {
        return brushes_[x].bounds.center()[axis] < brushes_[y].bounds.center()[axis];
    });
    const u32 left = build_node(first, mid - first, depth + 1);
    const u32 right = build_node(mid, first + count - mid, depth + 1);
    nodes_[index].left = left;
    nodes_[index].right = right;
    return index;
}

template <typename Fn>
void BrushTracer::visit(DVec3 a, DVec3 b, Fn&& fn) const {
    if (nodes_.empty()) return;
    u32 stack[128];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node& n = nodes_[stack[--top]];
        if (!segment_hits_box(a, b, n.bounds)) continue;
        if (n.count > 0) {
            for (u32 i = n.first; i < n.first + n.count; ++i) {
                if (!fn(brushes_[order_[i]])) return;
            }
        } else if (top + 2 <= 128) {
            stack[top++] = n.right;
            stack[top++] = n.left;
        }
    }
}

TraceResult BrushTracer::trace(DVec3 a, DVec3 b, u32 mask) const {
    TraceResult r;
    visit(a, b, [&](const TraceBrush& brush) {
        if (!(brush.contents & mask)) return true;
        if (!segment_hits_box(a, b, brush.bounds, 0.01)) return true;
        DVec3 n;
        const double t = clip_segment(brush, a, b, &n);
        if (t >= 0.0 && (!r.hit || t < r.fraction)) {
            r.hit = true;
            r.fraction = t;
            r.contents = brush.contents;
            r.normal = n;
        }
        return true;
    });
    return r;
}

bool BrushTracer::blocked(DVec3 a, DVec3 b, u32 mask) const {
    bool hit = false;
    visit(a, b, [&](const TraceBrush& brush) {
        if (!(brush.contents & mask)) return true;
        if (!segment_hits_box(a, b, brush.bounds, 0.01)) return true;
        if (clip_segment(brush, a, b, nullptr) >= 0.0) {
            hit = true;
            return false;
        }
        return true;
    });
    return hit;
}

bool BrushTracer::point_inside(DVec3 p, u32 mask, double epsilon) const {
    bool inside = false;
    visit(p, p, [&](const TraceBrush& brush) {
        if (!(brush.contents & mask) || !brush.bounds.contains(p)) return true;
        for (const DPlane& pl : brush.planes) {
            if (pl.distance(p) > -epsilon) return true;
        }
        inside = true;
        return false;
    });
    return inside;
}

}  // namespace grimc

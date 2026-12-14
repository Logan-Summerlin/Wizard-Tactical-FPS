// Load-time brush geometry: polytopes, bounds and bevels (see
// collision_geometry.h). Double precision throughout; results are converted
// to float with outward rounding so float planes/bounds never cut into a
// brush.
#include "engine/collision/collision_geometry.h"

#include <cmath>

#include "engine/formats/gbsp.h"

namespace grim::collision_detail {

namespace {

// Points closer than this to a clip plane count as on it.
constexpr f64 kOnEpsilon = 1e-6;
// Half size of the initial square of each face winding.
constexpr f64 kBaseWindingSize = kWorldLimit * 4.0;
// A brush whose vertex average is not at least this far behind every plane
// has (practically) no volume.
constexpr f64 kMinInteriorDepth = 1e-4;
// Edge bevel candidates are accepted when no vertex lies further than this in
// front of the plane through the edge.
constexpr f64 kSupportTolerance = 1e-2;
// Two unit normals with a dot product above this are the same direction.
constexpr f64 kSameNormalDot = 1.0 - 1e-6;

DVec3 dsub(DVec3 a, DVec3 b) { return DVec3{a.x - b.x, a.y - b.y, a.z - b.z}; }
DVec3 dadd(DVec3 a, DVec3 b) { return DVec3{a.x + b.x, a.y + b.y, a.z + b.z}; }
DVec3 dscale(DVec3 a, f64 s) { return DVec3{a.x * s, a.y * s, a.z * s}; }
DVec3 dcross(DVec3 a, DVec3 b) { return DVec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
f64 dlength(DVec3 a) { return std::sqrt(ddot(a, a)); }
f64 dcomp(DVec3 a, int axis) { return axis == 0 ? a.x : (axis == 1 ? a.y : a.z); }
DVec3 daxis(int axis, f64 sign) {
    DVec3 r;
    if (axis == 0) r.x = sign;
    if (axis == 1) r.y = sign;
    if (axis == 2) r.z = sign;
    return r;
}

// Index of the axis the (unit) vector lies along, or -1.
int axial_index(DVec3 v, f64 tolerance) {
    const f64 ax = std::fabs(v.x), ay = std::fabs(v.y), az = std::fabs(v.z);
    if (ay <= tolerance && az <= tolerance) return 0;
    if (ax <= tolerance && az <= tolerance) return 1;
    if (ax <= tolerance && ay <= tolerance) return 2;
    return -1;
}

void base_winding(const DPlane& plane, Array<DVec3>& out) {
    out.clear();
    // Pick a helper axis that is not parallel to the normal.
    const f64 ax = std::fabs(plane.n.x), ay = std::fabs(plane.n.y), az = std::fabs(plane.n.z);
    DVec3 up = (az >= ax && az >= ay) ? DVec3{1.0, 0.0, 0.0} : DVec3{0.0, 0.0, 1.0};
    up = dsub(up, dscale(plane.n, ddot(up, plane.n)));
    up = dscale(up, 1.0 / dlength(up));
    const DVec3 right = dcross(up, plane.n);
    const DVec3 org = dscale(plane.n, plane.d);
    const DVec3 u = dscale(up, kBaseWindingSize);
    const DVec3 r = dscale(right, kBaseWindingSize);
    out.push_back(dadd(dsub(org, r), u));
    out.push_back(dadd(dadd(org, r), u));
    out.push_back(dsub(dadd(org, r), u));
    out.push_back(dsub(dsub(org, r), u));
}

// Keeps the part of `in` behind (or on) the plane. Output may be empty.
void clip_winding(const Array<DVec3>& in, const DPlane& plane, Array<DVec3>& out) {
    out.clear();
    const usize n = in.size();
    if (n == 0) return;
    bool any_front = false;
    bool any_back = false;
    for (usize i = 0; i < n; ++i) {
        const f64 d = ddot(plane.n, in[i]) - plane.d;
        any_front |= d > kOnEpsilon;
        any_back |= d < -kOnEpsilon;
    }
    if (!any_front) {  // entirely behind or on: keep all
        out.copy_from(in);
        return;
    }
    if (!any_back) {
        // Entirely in front, possibly touching at points: the face is gone.
        return;
    }
    const int snap_axis = axial_index(plane.n, 0.0);
    for (usize i = 0; i < n; ++i) {
        const DVec3 p = in[i];
        const DVec3 q = in[(i + 1) % n];
        const f64 dp = ddot(plane.n, p) - plane.d;
        const f64 dq = ddot(plane.n, q) - plane.d;
        const int sp = dp > kOnEpsilon ? 1 : (dp < -kOnEpsilon ? -1 : 0);
        const int sq = dq > kOnEpsilon ? 1 : (dq < -kOnEpsilon ? -1 : 0);
        if (sp <= 0) out.push_back(p);
        if (sp == 0 || sq == 0 || sp == sq) continue;
        // The edge crosses the plane strictly.
        const f64 t = dp / (dp - dq);
        DVec3 mid = dadd(p, dscale(dsub(q, p), t));
        if (snap_axis >= 0) {
            // Exact coordinate on axial planes.
            const f64 v = plane.d * dcomp(plane.n, snap_axis);
            if (snap_axis == 0) mid.x = v;
            if (snap_axis == 1) mid.y = v;
            if (snap_axis == 2) mid.z = v;
        }
        out.push_back(mid);
    }
}

bool same_plane(const DPlane& a, const DPlane& b) {
    return a.n.x == b.n.x && a.n.y == b.n.y && a.n.z == b.n.z && a.d == b.d;
}

}  // namespace

BrushGeometry::BrushGeometry()
    : winding_a_(MemTag::Temp),
      winding_b_(MemTag::Temp),
      vertices_(MemTag::Temp),
      edges_(MemTag::Temp),
      touches_(MemTag::Temp) {}

bool BrushGeometry::compute(const DPlane* planes, u32 count) {
    vertices_.clear();
    edges_.clear();
    touches_.clear();
    touches_.resize(count, u8(0));
    mins_ = DVec3{kWorldLimit * 8.0, kWorldLimit * 8.0, kWorldLimit * 8.0};
    maxs_ = DVec3{-kWorldLimit * 8.0, -kWorldLimit * 8.0, -kWorldLimit * 8.0};
    if (count == 0) return false;

    // World limit planes bound otherwise open brushes so the result is finite.
    DPlane limits[6];
    for (int axis = 0; axis < 3; ++axis) {
        limits[axis * 2] = DPlane{daxis(axis, 1.0), kWorldLimit, 0};
        limits[axis * 2 + 1] = DPlane{daxis(axis, -1.0), kWorldLimit, 0};
    }

    for (u32 i = 0; i < count; ++i) {
        base_winding(planes[i], winding_a_);
        Array<DVec3>* cur = &winding_a_;
        Array<DVec3>* next = &winding_b_;
        for (u32 j = 0; j < count && !cur->empty(); ++j) {
            if (j == i || same_plane(planes[i], planes[j])) continue;
            clip_winding(*cur, planes[j], *next);
            Array<DVec3>* t = cur;
            cur = next;
            next = t;
        }
        for (int k = 0; k < 6 && !cur->empty(); ++k) {
            clip_winding(*cur, limits[k], *next);
            Array<DVec3>* t = cur;
            cur = next;
            next = t;
        }
        if (cur->size() < 3) continue;
        touches_[i] = 1;
        const usize n = cur->size();
        for (usize k = 0; k < n; ++k) {
            const DVec3 p = (*cur)[k];
            vertices_.push_back(p);
            edges_.push_back(p);
            edges_.push_back((*cur)[(k + 1) % n]);
            mins_.x = p.x < mins_.x ? p.x : mins_.x;
            mins_.y = p.y < mins_.y ? p.y : mins_.y;
            mins_.z = p.z < mins_.z ? p.z : mins_.z;
            maxs_.x = p.x > maxs_.x ? p.x : maxs_.x;
            maxs_.y = p.y > maxs_.y ? p.y : maxs_.y;
            maxs_.z = p.z > maxs_.z ? p.z : maxs_.z;
        }
    }
    if (vertices_.size() < 4) return false;

    // Unbounded (open) brushes reach the world limit.
    const f64 reach = kWorldLimit * 0.999;
    if (mins_.x <= -reach || mins_.y <= -reach || mins_.z <= -reach || maxs_.x >= reach || maxs_.y >= reach ||
        maxs_.z >= reach) {
        return false;
    }

    // Volume check: the vertex average of a solid polytope is strictly behind
    // every plane.
    DVec3 c;
    for (const DVec3& v : vertices_) c = dadd(c, v);
    c = dscale(c, 1.0 / static_cast<f64>(vertices_.size()));
    for (u32 i = 0; i < count; ++i) {
        if (ddot(planes[i].n, c) - planes[i].d > -kMinInteriorDepth) return false;
    }

    // Planes touching only at an edge or vertex (bevel-like) also support it.
    for (u32 i = 0; i < count; ++i) {
        if (touches_[i]) continue;
        f64 best = -1e300;
        for (const DVec3& v : vertices_) {
            const f64 d = ddot(planes[i].n, v) - planes[i].d;
            best = d > best ? d : best;
        }
        if (best >= -kSupportTolerance * 0.1) touches_[i] = 1;
    }
    return true;
}

u32 BrushGeometry::add_axial_bevels(Array<DPlane>& planes) const {
    u32 added = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (int s = 0; s < 2; ++s) {
            const f64 sign = s == 0 ? 1.0 : -1.0;
            const f64 bound = s == 0 ? dcomp(maxs_, axis) : -dcomp(mins_, axis);
            bool found = false;
            for (const DPlane& p : planes) {
                if (dcomp(p.n, axis) * sign >= kSameNormalDot && p.d <= bound + 1e-3) {
                    found = true;
                    break;
                }
            }
            if (found || planes.size() >= kMaxBrushPlanes) continue;
            planes.push_back(DPlane{daxis(axis, sign), bound, gbsp::kSideBevel});
            ++added;
        }
    }
    return added;
}

u32 BrushGeometry::add_edge_bevels(Array<DPlane>& planes) const {
    u32 added = 0;
    const u32 edge_total = edge_count();
    for (u32 e = 0; e < edge_total; ++e) {
        const DVec3 a = edges_[e * 2];
        const DVec3 b = edges_[e * 2 + 1];
        DVec3 dir = dsub(b, a);
        const f64 len = dlength(dir);
        if (len < 1e-3) continue;
        dir = dscale(dir, 1.0 / len);
        if (axial_index(dir, 1e-6) >= 0) continue;  // axial edges are covered by axial bevels
        for (int axis = 0; axis < 3; ++axis) {
            DVec3 n = dcross(dir, daxis(axis, 1.0));
            const f64 nl = dlength(n);
            if (nl < 1e-6) continue;
            n = dscale(n, 1.0 / nl);
            if (axial_index(n, 1e-9) >= 0) continue;  // axial: covered by axial bevels
            for (int s = 0; s < 2; ++s) {
                const DVec3 nn = s == 0 ? n : dscale(n, -1.0);
                bool exists = false;
                for (const DPlane& p : planes) {
                    if (ddot(p.n, nn) >= kSameNormalDot) {
                        exists = true;
                        break;
                    }
                }
                if (exists) continue;
                const f64 d_edge = ddot(nn, a);
                f64 d_max = d_edge;
                bool supports = true;
                for (const DVec3& v : vertices_) {
                    const f64 dv = ddot(nn, v);
                    if (dv - d_edge > kSupportTolerance) {
                        supports = false;
                        break;
                    }
                    d_max = dv > d_max ? dv : d_max;
                }
                if (!supports) continue;
                if (planes.size() >= kMaxBrushPlanes) return added;
                planes.push_back(DPlane{nn, d_max, gbsp::kSideBevel});
                ++added;
            }
        }
    }
    return added;
}

f32 round_down_f32(f64 v) {
    f32 f = static_cast<f32>(v);
    if (static_cast<f64>(f) > v) f = std::nextafter(f, -FLT_MAX);
    return f;
}

f32 round_up_f32(f64 v) {
    f32 f = static_cast<f32>(v);
    if (static_cast<f64>(f) < v) f = std::nextafter(f, FLT_MAX);
    return f;
}

bool make_dplane(const f32 normal[3], f32 dist, u32 flags, DPlane* out) {
    if (!std::isfinite(normal[0]) || !std::isfinite(normal[1]) || !std::isfinite(normal[2]) || !std::isfinite(dist)) {
        return false;
    }
    const DVec3 n{normal[0], normal[1], normal[2]};
    const f64 len = dlength(n);
    if (len < 1e-6) return false;
    out->n = dscale(n, 1.0 / len);
    out->d = static_cast<f64>(dist) / len;
    out->flags = flags;
    return true;
}

}  // namespace grim::collision_detail

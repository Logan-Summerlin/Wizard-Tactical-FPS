// Helpers shared by the engine/collision unit tests. The reference checks are independent of the implementation: brush
// vertices come from brute-force plane intersections and penetration from an exact separating-axis test.
#pragma once

#include <doctest.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

#include "engine/collision/collision.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/math.h"
#include "engine/core/rng.h"

namespace coltest {

namespace gbsp = grim::gbsp;
using grim::CollisionBuilder;
using grim::CollisionData;
using grim::CollisionWorld;
using grim::f32;
using grim::i32;
using grim::kDistEpsilon;
using grim::Plane;
using grim::RampDir;
using grim::Rng;
using grim::Span;
using grim::TraceResult;
using grim::u32;
using grim::usize;
using grim::Vec2;
using grim::Vec3;

inline constexpr f32 kEps = kDistEpsilon;
inline const Vec3 kPlayerMins(-16.0f, -16.0f, 0.0f);
inline const Vec3 kPlayerMaxs(16.0f, 16.0f, 72.0f);
inline const Vec3 kZero(0.0f, 0.0f, 0.0f);

inline bool approx(f32 a, f32 b, f32 tol = 1e-4f) { return std::fabs(a - b) <= tol; }
inline bool approx(Vec3 a, Vec3 b, f32 tol = 1e-4f) { return nearly_equal(a, b, tol); }

struct D3 {
    double x, y, z;
};
inline D3 d3(Vec3 v) { return D3{v.x, v.y, v.z}; }
inline double ddot(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline D3 dcross(D3 a, D3 b) { return D3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline D3 dsub(D3 a, D3 b) { return D3{a.x - b.x, a.y - b.y, a.z - b.z}; }

// A brush as plain planes (from CollisionData) plus brute-force vertices.
struct RefBrush {
    std::vector<D3> normals;
    std::vector<double> dists;
    std::vector<D3> verts;
    grim::Bounds bounds;
    u32 contents = 0;
};

inline bool solve3(const D3& n1, double d1, const D3& n2, double d2, const D3& n3, double d3_, D3* out) {
    const D3 c23 = dcross(n2, n3);
    const double det = ddot(n1, c23);
    if (std::fabs(det) < 1e-9) return false;
    const D3 c31 = dcross(n3, n1);
    const D3 c12 = dcross(n1, n2);
    out->x = (d1 * c23.x + d2 * c31.x + d3_ * c12.x) / det;
    out->y = (d1 * c23.y + d2 * c31.y + d3_ * c12.y) / det;
    out->z = (d1 * c23.z + d2 * c31.z + d3_ * c12.z) / det;
    return true;
}

// Extracts every brush of `data` with its vertices (O(n^3) per brush).
inline std::vector<RefBrush> reference_brushes(const CollisionData& data) {
    std::vector<RefBrush> out;
    for (const gbsp::Brush& b : data.brushes) {
        RefBrush rb;
        rb.contents = b.contents;
        for (u32 s = 0; s < b.num_sides; ++s) {
            const gbsp::Plane& p = data.planes[data.sides[b.first_side + s].plane];
            rb.normals.push_back(D3{p.normal[0], p.normal[1], p.normal[2]});
            rb.dists.push_back(p.dist);
        }
        const usize n = rb.normals.size();
        for (usize i = 0; i < n; ++i) {
            for (usize j = i + 1; j < n; ++j) {
                for (usize k = j + 1; k < n; ++k) {
                    D3 v;
                    if (!solve3(rb.normals[i], rb.dists[i], rb.normals[j], rb.dists[j], rb.normals[k], rb.dists[k],
                                &v)) {
                        continue;
                    }
                    bool inside = true;
                    for (usize q = 0; q < n && inside; ++q) inside = ddot(rb.normals[q], v) - rb.dists[q] <= 1e-3;
                    if (!inside) continue;
                    rb.verts.push_back(v);
                    rb.bounds.add_point(Vec3(static_cast<f32>(v.x), static_cast<f32>(v.y), static_cast<f32>(v.z)));
                }
            }
        }
        out.push_back(rb);
    }
    return out;
}

// Exact penetration depth of the box [pos + mins, pos + maxs] into a convex brush (separating-axis test over box axes,
// brush normals and box axis x vertex-pair directions, a superset of the edge axes). <= 0 when separated or touching.
inline double penetration(const RefBrush& b, Vec3 pos, Vec3 mins, Vec3 maxs) {
    if (b.verts.empty()) return -1.0;
    const D3 lo = d3(pos + mins);
    const D3 hi = d3(pos + maxs);
    const D3 bc{(lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5, (lo.z + hi.z) * 0.5};
    const D3 be{(hi.x - lo.x) * 0.5, (hi.y - lo.y) * 0.5, (hi.z - lo.z) * 0.5};
    double depth = 1e30;
    auto test_axis = [&](D3 axis) {
        const double len = std::sqrt(ddot(axis, axis));
        if (len < 1e-9) return;
        axis = D3{axis.x / len, axis.y / len, axis.z / len};
        double pmin = 1e300, pmax = -1e300;
        for (const D3& v : b.verts) {
            const double d = ddot(axis, v);
            pmin = std::min(pmin, d);
            pmax = std::max(pmax, d);
        }
        const double c = ddot(axis, bc);
        const double r = std::fabs(axis.x) * be.x + std::fabs(axis.y) * be.y + std::fabs(axis.z) * be.z;
        const double overlap = std::min(pmax - (c - r), (c + r) - pmin);
        depth = std::min(depth, overlap);
    };
    test_axis(D3{1, 0, 0});
    test_axis(D3{0, 1, 0});
    test_axis(D3{0, 0, 1});
    for (const D3& n : b.normals) test_axis(n);
    const D3 axes[3] = {D3{1, 0, 0}, D3{0, 1, 0}, D3{0, 0, 1}};
    for (usize i = 0; i < b.verts.size(); ++i) {
        for (usize j = i + 1; j < b.verts.size(); ++j) {
            const D3 e = dsub(b.verts[j], b.verts[i]);
            for (const D3& a : axes) test_axis(dcross(e, a));
        }
    }
    return depth;
}

// Deepest penetration of the box into any brush matching `mask`.
inline double max_penetration(const std::vector<RefBrush>& brushes, Vec3 pos, Vec3 mins, Vec3 maxs, u32 mask) {
    double deepest = -1e30;
    const grim::Bounds box(pos + mins, pos + maxs);
    for (const RefBrush& b : brushes) {
        if ((b.contents & mask) && b.bounds.expanded(1.0f).intersects(box)) {
            deepest = std::max(deepest, penetration(b, pos, mins, maxs));
        }
    }
    return deepest;
}

// Straightforward brute-force swept-box trace over the raw data planes, implementing the documented semantics. Exact
// only for brushes whose data planes already form the full Minkowski set (axis-aligned boxes).
struct RefTrace {
    f32 fraction = 1.0f;
    bool start_solid = false;
    bool all_solid = false;
};

inline RefTrace reference_trace(const CollisionData& data, Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) {
    RefTrace r;
    const Vec3 off = (mins + maxs) * 0.5f;
    const Vec3 ext = (maxs - mins) * 0.5f;
    const Vec3 s = start + off;
    const Vec3 e = end + off;
    for (const gbsp::Brush& b : data.brushes) {
        if (!(b.contents & mask)) continue;
        f32 enter = -FLT_MAX, leave = 1.0f;
        bool out_start = false, out_end = false, miss = false;
        for (u32 k = 0; k < b.num_sides; ++k) {
            const gbsp::Plane& p = data.planes[data.sides[b.first_side + k].plane];
            const f32 dist = p.dist + std::fabs(p.normal[0]) * ext.x + std::fabs(p.normal[1]) * ext.y +
                             std::fabs(p.normal[2]) * ext.z;
            const f32 d1 = p.normal[0] * s.x + p.normal[1] * s.y + p.normal[2] * s.z - dist;
            const f32 d2 = p.normal[0] * e.x + p.normal[1] * e.y + p.normal[2] * e.z - dist;
            if (d1 >= 0.0f) {
                out_start = true;
                if (d2 >= d1 || d2 >= kEps) {
                    miss = true;
                    break;
                }
                enter = std::max(enter, (d1 - kEps) / (d1 - d2));
            } else if (d2 >= 0.0f) {
                out_end = true;
                leave = std::min(leave, d1 / (d1 - d2));
            }
        }
        if (miss) continue;
        if (!out_start) {
            r.start_solid = true;
            if (!out_end) {
                r.all_solid = true;
                r.fraction = 0.0f;
            }
            continue;
        }
        if (enter < leave) r.fraction = std::min(r.fraction, std::max(enter, 0.0f));
    }
    if (r.all_solid) r.fraction = 0.0f;
    return r;
}

// Builds the collision world of `b`.
inline void build(CollisionWorld& w, CollisionBuilder& b) {
    const grim::Status st = w.build(b.data());
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
}

// Regular octahedron |x - c.x| + |y - c.y| + |z - c.z| <= radius (non-axial
// edges: needs edge bevels for exact box sweeps).
inline i32 add_octahedron(CollisionBuilder& b, Vec3 c, f32 radius, u32 contents = gbsp::kContentsSolid) {
    std::vector<Plane> planes;
    const f32 inv = 1.0f / std::sqrt(3.0f);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            for (int sz = -1; sz <= 1; sz += 2) {
                const Vec3 n(static_cast<f32>(sx) * inv, static_cast<f32>(sy) * inv, static_cast<f32>(sz) * inv);
                planes.push_back(Plane(n, dot(n, c) + radius * inv));
            }
        }
    }
    return b.add_convex(Span<const Plane>(planes.data(), planes.size()), contents);
}

// Random convex brush: a box with a few random corner cuts.
inline i32 add_random_convex(CollisionBuilder& b, Rng& rng, Vec3 c, f32 size, u32 contents = gbsp::kContentsSolid) {
    std::vector<Plane> planes;
    const Vec3 h{rng.range_f32(0.3f, 1.0f) * size, rng.range_f32(0.3f, 1.0f) * size, rng.range_f32(0.3f, 1.0f) * size};
    for (usize axis = 0; axis < 3; ++axis) {
        Vec3 plus, minus;  // not -plus: its zeros would be negative and change the determinism hash
        plus[axis] = 1.0f;
        minus[axis] = -1.0f;
        planes.push_back(Plane(plus, c[axis] + h[axis]));
        planes.push_back(Plane(minus, -c[axis] + h[axis]));
    }
    const int cuts = rng.range_i32(1, 4);
    for (int i = 0; i < cuts; ++i) {
        Vec3 n = normalize(Vec3{rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)});
        if (length_sq(n) < 0.5f) continue;
        // Cut at 50..95% of the box's support in that direction.
        const f32 support = std::fabs(n.x) * h.x + std::fabs(n.y) * h.y + std::fabs(n.z) * h.z;
        planes.push_back(Plane(n, dot(n, c) + support * rng.range_f32(0.5f, 0.95f)));
    }
    return b.add_convex(Span<const Plane>(planes.data(), planes.size()), contents);
}

// Mixed random world: boxes, yawed boxes, ramps, octahedra and cut boxes inside [-extent, extent]^2 x [0, height].
inline void build_random_world(CollisionBuilder& b, Rng& rng, int count, f32 extent, bool axial_only = false) {
    for (int i = 0; i < count; ++i) {
        const Vec3 c{rng.range_f32(-extent, extent), rng.range_f32(-extent, extent),
                     rng.range_f32(0.0f, extent * 0.5f)};
        const int kind = axial_only ? 0 : rng.range_i32(0, 4);
        const f32 s = rng.range_f32(4.0f, 96.0f);
        switch (kind) {
            case 0: {
                const Vec3 h{rng.range_f32(1.0f, s), rng.range_f32(1.0f, s), rng.range_f32(1.0f, s)};
                b.add_box(c - h, c + h);
                break;
            }
            case 1: {
                const Vec3 h{rng.range_f32(1.0f, s), rng.range_f32(1.0f, s), rng.range_f32(1.0f, s)};
                const f32 yaw = rng.range_f32(0.0f, 360.0f);
                b.add_yawed_box(c, h, yaw);
                break;
            }
            case 2: {
                const Vec2 footprint{rng.range_f32(8.0f, 2 * s), rng.range_f32(8.0f, 2 * s)};
                const RampDir dir = static_cast<RampDir>(rng.range_i32(0, 3));
                const f32 angle = rng.range_f32(5.0f, 70.0f);
                const f32 base = rng.range_f32(0.0f, 16.0f);
                b.add_ramp(c, footprint, dir, angle, base);
                break;
            }
            case 3: add_octahedron(b, c, s); break;
            default: add_random_convex(b, rng, c, s); break;
        }
    }
}

inline Vec3 random_point(Rng& rng, f32 extent, f32 zmin, f32 zmax) {
    return Vec3{rng.range_f32(-extent, extent), rng.range_f32(-extent, extent), rng.range_f32(zmin, zmax)};
}

}  // namespace coltest

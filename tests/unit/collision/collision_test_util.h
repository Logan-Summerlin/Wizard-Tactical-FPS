// Helpers shared by the engine/collision unit tests.
//
// The checks here are deliberately independent of the implementation under
// test: brush vertices come from brute-force triple-plane intersection and
// penetration is measured with an exact separating-axis test, so they can
// validate the runtime's bevels, BVH and epsilon handling.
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
    std::vector<bool> bevel;
    std::vector<D3> verts;
    u32 contents = 0;
    i32 model = 0;
    i32 index = 0;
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
    for (usize mi = 0; mi < data.models.size(); ++mi) {
        const gbsp::Model& m = data.models[mi];
        for (u32 bi = m.first_brush; bi < m.first_brush + m.num_brushes; ++bi) {
            const gbsp::Brush& b = data.brushes[bi];
            RefBrush rb;
            rb.contents = b.contents;
            rb.model = static_cast<i32>(mi);
            rb.index = static_cast<i32>(bi);
            for (u32 s = 0; s < b.num_sides; ++s) {
                const gbsp::BrushSide& side = data.sides[b.first_side + s];
                const gbsp::Plane& p = data.planes[side.plane];
                rb.normals.push_back(D3{p.normal[0], p.normal[1], p.normal[2]});
                rb.dists.push_back(p.dist);
                rb.bevel.push_back((side.flags & gbsp::kSideBevel) != 0);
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
                        if (inside) rb.verts.push_back(v);
                    }
                }
            }
            out.push_back(rb);
        }
    }
    return out;
}

// Exact penetration depth of the box [pos + mins, pos + maxs] into a convex
// brush (separating-axis test over box axes, brush normals and box axis x
// vertex-pair directions, a superset of the edge axes). <= 0 when separated
// or touching.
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
inline double max_penetration(const std::vector<RefBrush>& brushes, Vec3 pos, Vec3 mins, Vec3 maxs, u32 mask,
                              const RefBrush** worst = nullptr) {
    double best = -1e30;
    const Vec3 lo = pos + mins;
    const Vec3 hi = pos + maxs;
    for (const RefBrush& b : brushes) {
        if (!(b.contents & mask) || b.verts.empty()) continue;
        // Separated along an axis by more than the tolerance of interest:
        // the exact test cannot report a meaningful penetration.
        bool far_apart = false;
        for (int k = 0; k < 3 && !far_apart; ++k) {
            double vmin = 1e300, vmax = -1e300;
            for (const D3& v : b.verts) {
                const double c = k == 0 ? v.x : (k == 1 ? v.y : v.z);
                vmin = std::min(vmin, c);
                vmax = std::max(vmax, c);
            }
            far_apart = vmin > hi[static_cast<usize>(k)] + 1.0 || vmax < lo[static_cast<usize>(k)] - 1.0;
        }
        if (far_apart) continue;
        const double p = penetration(b, pos, mins, maxs);
        if (p > best) {
            best = p;
            if (worst) *worst = &b;
        }
    }
    return best;
}

// Straightforward brute-force swept-box trace over the raw data planes,
// implementing the documented semantics. Exact only for brushes whose data
// planes already form the full Minkowski set (axis-aligned boxes).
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
    planes.push_back(Plane(Vec3(1, 0, 0), c.x + h.x));
    planes.push_back(Plane(Vec3(-1, 0, 0), -c.x + h.x));
    planes.push_back(Plane(Vec3(0, 1, 0), c.y + h.y));
    planes.push_back(Plane(Vec3(0, -1, 0), -c.y + h.y));
    planes.push_back(Plane(Vec3(0, 0, 1), c.z + h.z));
    planes.push_back(Plane(Vec3(0, 0, -1), -c.z + h.z));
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

// Mixed random world: boxes, yawed boxes, ramps, octahedra and cut boxes
// inside [-extent, extent]^2 x [0, height].
//
// Note: every helper draws random numbers in a sequenced order (braced
// initialisers, one draw per statement), never as several arguments of one
// call, whose evaluation order differs between GCC and Clang: the generated
// worlds are identical on every compiler.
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

// Quake-style velocity clipping (PROJECT_PLAN 7.5).
inline Vec3 clip_velocity(Vec3 vel, Vec3 normal, f32 overbounce = 1.0f) {
    const f32 backoff = dot(vel, normal) * overbounce;
    Vec3 out = vel - normal * backoff;
    if (std::fabs(out.x) < 0.0001f) out.x = 0.0f;
    if (std::fabs(out.y) < 0.0001f) out.y = 0.0f;
    if (std::fabs(out.z) < 0.0001f) out.z = 0.0f;
    return out;
}

// Minimal fly-move (4 bumps, clip against each hit plane; two-plane creases
// slide along their cross product). Returns the final position.
inline Vec3 slide_move(const CollisionWorld& w, Vec3 pos, Vec3& vel, f32 dt, Vec3 mins, Vec3 maxs, u32 mask,
                       bool* stuck = nullptr) {
    Vec3 planes[5];
    int num_planes = 0;
    f32 time_left = dt;
    for (int bump = 0; bump < 4; ++bump) {
        const Vec3 target = pos + vel * time_left;
        const TraceResult tr = w.trace(pos, target, mins, maxs, mask);
        if (tr.all_solid) {
            if (stuck) *stuck = true;
            vel = Vec3();
            return pos;
        }
        if (tr.fraction > 0.0f) {
            pos = tr.end_pos;
            num_planes = 0;
        }
        if (tr.fraction == 1.0f) break;
        time_left -= time_left * tr.fraction;
        if (num_planes >= 5) {
            vel = Vec3();
            break;
        }
        planes[num_planes++] = tr.normal;
        // Find a velocity that does not go into any plane.
        Vec3 nv = vel;
        bool ok = false;
        for (int i = 0; i < num_planes && !ok; ++i) {
            nv = clip_velocity(vel, planes[i], 1.001f);
            ok = true;
            for (int j = 0; j < num_planes; ++j) {
                if (j != i && dot(nv, planes[j]) < 0.0f) ok = false;
            }
        }
        if (!ok) {
            if (num_planes != 2) {
                vel = Vec3();
                break;
            }
            const Vec3 crease = normalize(cross(planes[0], planes[1]));
            nv = crease * dot(crease, vel);
        }
        vel = nv;
        if (length_sq(vel) < 1e-6f) break;
    }
    return pos;
}

}  // namespace coltest

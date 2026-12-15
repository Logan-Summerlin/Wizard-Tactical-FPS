// CollisionBuilder: programmatic collision data in the .gbsp layout.
#include "engine/collision/collision_builder.h"

#include <array>
#include <cmath>
#include <cstring>
#include <map>

#include "engine/collision/collision_geometry.h"

namespace grim {

using namespace collision_detail;

namespace {

// gbsp::Plane::type: 0/1/2 only for exactly +X/+Y/+Z (so dot(n, p) == p[type]);
// every other normal, negative axial ones included, is 3 (as grimc writes).
u32 plane_type(Vec3 n) {
    if (n.x == 1.0f && n.y == 0.0f && n.z == 0.0f) return 0;
    if (n.x == 0.0f && n.y == 1.0f && n.z == 0.0f) return 1;
    if (n.x == 0.0f && n.y == 0.0f && n.z == 1.0f) return 2;
    return 3;
}

u32 float_bits(f32 v) {
    u32 b;
    std::memcpy(&b, &v, sizeof(b));
    return b;
}

// Along-axis (0 = X, 1 = Y) and sign of a rise direction.
void rise_axis(RampDir dir, int* axis, f32* sign) {
    switch (dir) {
        case RampDir::PosX: *axis = 0, *sign = 1.0f; break;
        case RampDir::NegX: *axis = 0, *sign = -1.0f; break;
        case RampDir::PosY: *axis = 1, *sign = 1.0f; break;
        case RampDir::NegY: *axis = 1, *sign = -1.0f; break;
    }
}

}  // namespace

CollisionBuilder::CollisionBuilder() { clear(); }

void CollisionBuilder::clear() {
    models_.clear();
    models_.push_back(PendingModel{});  // world
    current_model_ = 0;
    dirty_ = true;
    planes_.clear();
    brushes_.clear();
    sides_.clear();
    models_out_.clear();
    view_ = CollisionData{};
}

u32 CollisionBuilder::begin_model(Vec3 rotation_origin) {
    GRIM_ASSERTF(current_model_ == 0, "CollisionBuilder: begin_model inside model %u", current_model_);
    PendingModel m;
    m.origin = rotation_origin;
    models_.push_back(m);
    current_model_ = static_cast<u32>(models_.size() - 1);
    dirty_ = true;
    return current_model_;
}

u32 CollisionBuilder::end_model() {
    GRIM_ASSERTF(current_model_ != 0, "CollisionBuilder: end_model without begin_model");
    const u32 m = current_model_;
    current_model_ = 0;
    return m;
}

u32 CollisionBuilder::brush_count() const {
    u32 n = 0;
    for (const PendingModel& m : models_) n += static_cast<u32>(m.brushes.size());
    return n;
}

u32 CollisionBuilder::model_brush_count(u32 model) const {
    return model < models_.size() ? static_cast<u32>(models_[model].brushes.size()) : 0u;
}

u32 CollisionBuilder::global_brush_index(u32 model, u32 local) const {
    u32 base = 0;
    for (u32 i = 0; i < model && i < models_.size(); ++i) base += static_cast<u32>(models_[i].brushes.size());
    return base + local;
}

i32 CollisionBuilder::add_brush(const PendingPlane* planes, u32 count, u32 contents) {
    if (count == 0 || count > kMaxBrushSides) return -1;
    Array<DPlane> dplanes(MemTag::Temp);
    dplanes.reserve(count + 6);
    for (u32 i = 0; i < count; ++i) {
        const f32 n[3] = {planes[i].normal.x, planes[i].normal.y, planes[i].normal.z};
        DPlane dp;
        if (!make_dplane(n, planes[i].dist, planes[i].flags, &dp)) return -1;
        dplanes.push_back(dp);
    }
    BrushGeometry geo;
    if (!geo.compute(dplanes.data(), count)) return -1;

    PendingBrush brush;
    brush.contents = contents;
    for (u32 i = 0; i < count; ++i) {
        // Store unit normals (renormalised in double when needed).
        const f64 len = std::sqrt(static_cast<f64>(planes[i].normal.x) * planes[i].normal.x +
                                  static_cast<f64>(planes[i].normal.y) * planes[i].normal.y +
                                  static_cast<f64>(planes[i].normal.z) * planes[i].normal.z);
        if (std::fabs(len - 1.0) <= 1e-6) {
            brush.planes.push_back(planes[i]);
        } else {
            brush.planes.push_back(PendingPlane{
                Vec3(static_cast<f32>(dplanes[i].n.x), static_cast<f32>(dplanes[i].n.y),
                     static_cast<f32>(dplanes[i].n.z)),
                round_up_f32(dplanes[i].d), planes[i].flags});
        }
    }
    // Axial bevels the brush lacks (exact: axial normals, bounds rounded out).
    const usize before = dplanes.size();
    geo.add_axial_bevels(dplanes);
    for (usize i = before; i < dplanes.size(); ++i) {
        const DPlane& dp = dplanes[i];
        const Vec3 n(static_cast<f32>(dp.n.x), static_cast<f32>(dp.n.y), static_cast<f32>(dp.n.z));
        brush.planes.push_back(PendingPlane{n, round_up_f32(dp.d), gbsp::kSideBevel});
    }
    brush.mins = Vec3(round_down_f32(geo.mins().x), round_down_f32(geo.mins().y), round_down_f32(geo.mins().z));
    brush.maxs = Vec3(round_up_f32(geo.maxs().x), round_up_f32(geo.maxs().y), round_up_f32(geo.maxs().z));

    PendingModel& model = models_[current_model_];
    model.brushes.push_back(std::move(brush));
    dirty_ = true;
    return static_cast<i32>(model.brushes.size() - 1);
}

i32 CollisionBuilder::add_box(Vec3 mins, Vec3 maxs, u32 contents) {
    if (!is_finite(mins) || !is_finite(maxs) || !(mins.x < maxs.x && mins.y < maxs.y && mins.z < maxs.z)) return -1;
    const PendingPlane planes[6] = {
        {Vec3(1, 0, 0), maxs.x, 0},  {Vec3(-1, 0, 0), -mins.x, 0}, {Vec3(0, 1, 0), maxs.y, 0},
        {Vec3(0, -1, 0), -mins.y, 0}, {Vec3(0, 0, 1), maxs.z, 0},  {Vec3(0, 0, -1), -mins.z, 0},
    };
    return add_brush(planes, 6, contents);
}

i32 CollisionBuilder::add_wedge(Vec3 min_corner, Vec2 footprint, RampDir rise, f32 low_height, f32 high_height,
                                u32 contents) {
    if (!is_finite(min_corner) || !is_finite(footprint.x) || !is_finite(footprint.y) || !is_finite(low_height) ||
        !is_finite(high_height)) {
        return -1;
    }
    if (!(footprint.x > 0.0f && footprint.y > 0.0f && low_height >= 0.0f && high_height >= low_height &&
          high_height > 0.0f)) {
        return -1;
    }
    int axis = 0;
    f32 sign = 1.0f;
    rise_axis(rise, &axis, &sign);
    const Vec3 maxs(min_corner.x + footprint.x, min_corner.y + footprint.y, min_corner.z + high_height);
    const f64 run = axis == 0 ? footprint.x : footprint.y;
    const f64 slope = (static_cast<f64>(high_height) - low_height) / run;
    // Top plane: normal (-sign * slope along the axis, 1 up), normalised.
    const f64 inv_len = 1.0 / std::sqrt(slope * slope + 1.0);
    f64 n[3] = {0.0, 0.0, inv_len};
    n[axis] = -static_cast<f64>(sign) * slope * inv_len;
    // A point on the top's low edge.
    f64 p[3] = {min_corner.x, min_corner.y, static_cast<f64>(min_corner.z) + low_height};
    if (sign < 0.0f) p[axis] = axis == 0 ? maxs.x : maxs.y;
    const Vec3 top_n(static_cast<f32>(n[0]), static_cast<f32>(n[1]), static_cast<f32>(n[2]));
    // Distance from the float normal so the plane passes through the edge.
    const f64 top_d = static_cast<f64>(top_n.x) * p[0] + static_cast<f64>(top_n.y) * p[1] +
                      static_cast<f64>(top_n.z) * p[2];
    const PendingPlane planes[6] = {
        {Vec3(0, 0, -1), -min_corner.z, 0},
        {Vec3(1, 0, 0), maxs.x, 0},
        {Vec3(-1, 0, 0), -min_corner.x, 0},
        {Vec3(0, 1, 0), maxs.y, 0},
        {Vec3(0, -1, 0), -min_corner.y, 0},
        {top_n, static_cast<f32>(top_d), 0},
    };
    return add_brush(planes, 6, contents);
}

i32 CollisionBuilder::add_ramp(Vec3 min_corner, Vec2 footprint, RampDir rise, f32 angle_deg, f32 base_height,
                               u32 contents) {
    if (!is_finite(angle_deg) || !(angle_deg > 0.0f && angle_deg < 90.0f)) return -1;
    int axis = 0;
    f32 sign = 1.0f;
    rise_axis(rise, &axis, &sign);
    const f32 run = axis == 0 ? footprint.x : footprint.y;
    const f32 high = base_height + run * det_tan(angle_deg * kDegToRad);
    return add_wedge(min_corner, footprint, rise, base_height, high, contents);
}

i32 CollisionBuilder::add_stairs(Vec3 min_corner, RampDir rise, u32 step_count, f32 step_run, f32 step_rise,
                                 f32 width, u32 contents) {
    if (step_count == 0 || !(step_run > 0.0f && step_rise > 0.0f && width > 0.0f)) return -1;
    int axis = 0;
    f32 sign = 1.0f;
    rise_axis(rise, &axis, &sign);
    const f32 length = step_run * static_cast<f32>(step_count);
    i32 first = -1;
    for (u32 i = 0; i < step_count; ++i) {
        // Distance along the rise axis of step i's near and far edges.
        const f32 a0 = sign > 0.0f ? step_run * static_cast<f32>(i) : length - step_run * static_cast<f32>(i + 1);
        const f32 a1 = sign > 0.0f ? step_run * static_cast<f32>(i + 1) : length - step_run * static_cast<f32>(i);
        Vec3 lo = min_corner;
        Vec3 hi = min_corner;
        hi.z = min_corner.z + step_rise * static_cast<f32>(i + 1);
        if (axis == 0) {
            lo.x = min_corner.x + a0;
            hi.x = min_corner.x + a1;
            hi.y = min_corner.y + width;
        } else {
            lo.y = min_corner.y + a0;
            hi.y = min_corner.y + a1;
            hi.x = min_corner.x + width;
        }
        const i32 idx = add_box(lo, hi, contents);
        if (idx < 0) return -1;
        if (first < 0) first = idx;
    }
    return first;
}

i32 CollisionBuilder::add_yawed_box(Vec3 center, Vec3 half_extents, f32 yaw_deg, u32 contents) {
    if (!is_finite(center) || !is_finite(half_extents) || !is_finite(yaw_deg)) return -1;
    if (!(half_extents.x > 0.0f && half_extents.y > 0.0f && half_extents.z > 0.0f)) return -1;
    f32 s = 0.0f, c = 1.0f;
    det_sincos(yaw_deg * kDegToRad, &s, &c);
    const Vec3 fwd(c, s, 0.0f);
    const Vec3 left(-s, c, 0.0f);
    const PendingPlane planes[6] = {
        {fwd, dot(fwd, center) + half_extents.x, 0},
        {-fwd, -dot(fwd, center) + half_extents.x, 0},
        {left, dot(left, center) + half_extents.y, 0},
        {-left, -dot(left, center) + half_extents.y, 0},
        {Vec3(0, 0, 1), center.z + half_extents.z, 0},
        {Vec3(0, 0, -1), -center.z + half_extents.z, 0},
    };
    return add_brush(planes, 6, contents);
}

i32 CollisionBuilder::add_convex(Span<const Plane> planes, u32 contents) {
    if (planes.empty() || planes.size() > kMaxBrushSides) return -1;
    PendingPlane pending[kMaxBrushSides];
    for (usize i = 0; i < planes.size(); ++i) pending[i] = PendingPlane{planes[i].normal, planes[i].dist, 0};
    return add_brush(pending, static_cast<u32>(planes.size()), contents);
}

const CollisionData& CollisionBuilder::data() {
    if (!dirty_) return view_;
    planes_.clear();
    brushes_.clear();
    sides_.clear();
    models_out_.clear();

    std::map<std::array<u32, 4>, u32> plane_index;
    auto intern = [&](const PendingPlane& p) -> u32 {
        const std::array<u32, 4> key = {float_bits(p.normal.x), float_bits(p.normal.y), float_bits(p.normal.z),
                                        float_bits(p.dist)};
        auto it = plane_index.find(key);
        if (it != plane_index.end()) return it->second;
        gbsp::Plane gp;
        gp.normal[0] = p.normal.x;
        gp.normal[1] = p.normal.y;
        gp.normal[2] = p.normal.z;
        gp.dist = p.dist;
        gp.type = plane_type(p.normal);
        const u32 index = static_cast<u32>(planes_.size());
        planes_.push_back(gp);
        plane_index.emplace(key, index);
        return index;
    };

    for (const PendingModel& pm : models_) {
        gbsp::Model gm{};
        gm.origin[0] = pm.origin.x;
        gm.origin[1] = pm.origin.y;
        gm.origin[2] = pm.origin.z;
        gm.first_face = 0;
        gm.num_faces = 0;
        gm.first_brush = static_cast<u32>(brushes_.size());
        gm.num_brushes = static_cast<u32>(pm.brushes.size());
        gm.head_node = -1;  // collision does not use the BSP tree
        Bounds bounds;
        for (const PendingBrush& pb : pm.brushes) {
            gbsp::Brush gb{};
            gb.first_side = static_cast<u32>(sides_.size());
            gb.num_sides = static_cast<u32>(pb.planes.size());
            gb.contents = pb.contents;
            gb.pad = 0;
            for (int k = 0; k < 3; ++k) {
                gb.mins[k] = pb.mins[static_cast<usize>(k)];
                gb.maxs[k] = pb.maxs[static_cast<usize>(k)];
            }
            for (const PendingPlane& pp : pb.planes) sides_.push_back(gbsp::BrushSide{intern(pp), pp.flags});
            brushes_.push_back(gb);
            bounds.add_bounds(Bounds(pb.mins, pb.maxs));
        }
        if (bounds.empty()) bounds = Bounds(Vec3(), Vec3());
        for (int k = 0; k < 3; ++k) {
            gm.mins[k] = bounds.mins[static_cast<usize>(k)];
            gm.maxs[k] = bounds.maxs[static_cast<usize>(k)];
        }
        models_out_.push_back(gm);
    }

    view_.planes = Span<const gbsp::Plane>(planes_.data(), planes_.size());
    view_.brushes = Span<const gbsp::Brush>(brushes_.data(), brushes_.size());
    view_.sides = Span<const gbsp::BrushSide>(sides_.data(), sides_.size());
    view_.models = Span<const gbsp::Model>(models_out_.data(), models_out_.size());
    dirty_ = false;
    return view_;
}

}  // namespace grim

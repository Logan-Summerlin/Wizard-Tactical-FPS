// CollisionWorld queries: swept-box/ray traces, point and box contents and
// trigger overlap. No allocation; every query keeps its state on the stack.
#include "engine/collision/collision.h"
#include "engine/collision/collision_internal.h"

namespace grim {

using namespace collision_detail;

namespace {

constexpr u32 kStackSize = 64;  // the build limits BVH depth to 60

// (model, brush) lexicographic order used to break exact ties.
bool precedes(i32 model_a, i32 brush_a, i32 model_b, i32 brush_b) {
    return model_a != model_b ? model_a < model_b : brush_a < brush_b;
}

}  // namespace

struct CollisionWorld::Segment {
    Vec3 start;           // requested box origins (world)
    Vec3 end;
    Vec3 center_offset;   // (mins + maxs) / 2
    Vec3 extents;         // (maxs - mins) / 2
    SweptBox box;         // world-space sweep of the box centre
    Bounds swept_bounds;  // world bounds of the whole sweep, grown by the cull margin
    bool valid = false;
};

struct CollisionWorld::TraceAccum {
    f32 fraction = 1.0f;
    // Earliest hit.
    bool has_hit = false;
    i32 hit_model = -1;
    i32 hit_brush = -1;
    u32 hit_plane = 0;  // index into planes_
    u32 hit_contents = 0;
    // All-solid brush (wins over everything).
    bool all_solid = false;
    i32 all_model = -1;
    i32 all_brush = -1;
    u32 all_contents = 0;
    // Start-solid brushes.
    bool start_solid = false;
    i32 start_model = -1;
    i32 start_brush = -1;
    u32 start_contents = 0;
};

namespace {

void make_segment(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, CollisionWorld::Segment* s) {
    s->start = start;
    s->end = end;
    s->valid = coords_ok(start) && coords_ok(end) && coords_ok(mins) && coords_ok(maxs);
    if (!s->valid) return;
    const Vec3 lo = min(mins, maxs);
    const Vec3 hi = max(mins, maxs);
    s->center_offset = (lo + hi) * 0.5f;
    s->extents = (hi - lo) * 0.5f;
    init_swept_box(&s->box, start + s->center_offset, end + s->center_offset, s->extents);
    const Vec3 grow = s->box.grow;
    s->swept_bounds = Bounds(min(s->box.start, s->box.end) - grow, max(s->box.start, s->box.end) + grow);
}

}  // namespace

// ---------------------------------------------------------------------------
// Traces
// ---------------------------------------------------------------------------

template <bool kRay>
void CollisionWorld::trace_bvh(const RtModel& m, u32 model_index, const Segment& seg, u32 mask,
                               TraceAccum& acc) const {
    // `seg.box` is in model space here (see trace_one_model).
    const SweptBox& box = seg.box;
    const RtNode* nodes = nodes_.data();
    const RtBrush* brushes = brushes_.data();
    const Vec4* planes = planes_.data();
    const i32 mi = static_cast<i32>(model_index);

    struct Entry {
        u32 node;
        f32 t;
    };
    Entry stack[kStackSize];
    u32 sp = 0;

    f32 t = 0.0f;
    {
        const RtNode& root = nodes[m.root];
        if (!(root.contents & mask) || !swept_box_vs_bounds(box, root.mins, root.maxs, acc.fraction, &t)) return;
    }
    u32 node = m.root;
    for (;;) {
        const RtNode& n = nodes[node];
        const u32 leaf_count = n.data >> kLeafShift;
        bool descended = false;
        if (leaf_count != 0) {
            const u32 first = n.data & kIndexMask;
            for (u32 i = 0; i < leaf_count; ++i) {
                const RtBrush& b = brushes[first + i];
                if (!(b.contents & mask)) continue;
                f32 tb;
                if (!swept_box_vs_bounds(box, b.mins, b.maxs, acc.fraction, &tb)) continue;
                f32 enter = 0.0f;
                u32 plane = 0;
                switch (clip_box_to_brush<kRay>(planes + b.first_plane, b.num_planes, box, acc.fraction, &enter,
                                                &plane)) {
                    case ClipResult::Miss:
                        break;
                    case ClipResult::Hit: {
                        if (acc.all_solid) break;
                        const f32 f = enter > 0.0f ? enter : 0.0f;
                        if (f < acc.fraction ||
                            (f == acc.fraction && acc.has_hit &&
                             precedes(mi, b.source_index, acc.hit_model, acc.hit_brush))) {
                            acc.fraction = f;
                            acc.has_hit = true;
                            acc.hit_model = mi;
                            acc.hit_brush = b.source_index;
                            acc.hit_plane = b.first_plane + plane;
                            acc.hit_contents = b.contents;
                        }
                        break;
                    }
                    case ClipResult::StartSolid:
                        acc.start_solid = true;
                        acc.start_contents |= b.contents;
                        if (acc.start_model < 0 || precedes(mi, b.source_index, acc.start_model, acc.start_brush)) {
                            acc.start_model = mi;
                            acc.start_brush = b.source_index;
                        }
                        break;
                    case ClipResult::AllSolid:
                        acc.start_solid = true;
                        acc.start_contents |= b.contents;
                        if (!acc.all_solid || precedes(mi, b.source_index, acc.all_model, acc.all_brush)) {
                            acc.all_model = mi;
                            acc.all_brush = b.source_index;
                            acc.all_contents = b.contents;
                        }
                        if (acc.start_model < 0 || precedes(mi, b.source_index, acc.start_model, acc.start_brush)) {
                            acc.start_model = mi;
                            acc.start_brush = b.source_index;
                        }
                        acc.all_solid = true;
                        acc.fraction = 0.0f;
                        break;
                }
            }
        } else {
            const u32 left = n.data;
            const RtNode& a = nodes[left];
            const RtNode& c = nodes[left + 1];
            f32 ta = 0.0f, tc = 0.0f;
            const bool ha = (a.contents & mask) && swept_box_vs_bounds(box, a.mins, a.maxs, acc.fraction, &ta);
            const bool hc = (c.contents & mask) && swept_box_vs_bounds(box, c.mins, c.maxs, acc.fraction, &tc);
            if (ha && hc) {
                // Nearer child first; the other waits on the stack.
                GRIM_ASSERT(sp < kStackSize);
                if (tc < ta) {
                    stack[sp++] = Entry{left, ta};
                    node = left + 1;
                } else {
                    stack[sp++] = Entry{left + 1, tc};
                    node = left;
                }
                descended = true;
            } else if (ha) {
                node = left;
                descended = true;
            } else if (hc) {
                node = left + 1;
                descended = true;
            }
        }
        if (descended) continue;
        // Pop the next subtree that can still improve the result.
        for (;;) {
            if (sp == 0) return;
            --sp;
            if (stack[sp].t <= acc.fraction) {
                node = stack[sp].node;
                break;
            }
        }
    }
}

void CollisionWorld::trace_one_model(u32 model_index, const Segment& world_seg, u32 mask, TraceAccum& acc) const {
    const RtModel& m = models_[model_index];
    if (m.root == kNoNode || !(m.contents & mask)) return;
    if (!m.rotated && !world_seg.swept_bounds.intersects(m.world_bounds)) return;

    if (!m.moved) {
        if (world_seg.box.is_ray) {
            trace_bvh<true>(m, model_index, world_seg, mask, acc);
        } else {
            trace_bvh<false>(m, model_index, world_seg, mask, acc);
        }
        return;
    }

    // Move the sweep into the model's compiled frame.
    Segment local = world_seg;
    Vec3 s = world_seg.box.start - m.offset;
    Vec3 e = world_seg.box.end - m.offset;
    Vec3 ext = world_seg.extents;
    if (m.rotated) {
        const Vec3 o = m.rotation_origin;
        const f32 c = m.cos_yaw, sn = m.sin_yaw;
        const Vec3 rs = s - o;
        const Vec3 re = e - o;
        // Inverse rotation (by -yaw).
        s = Vec3(c * rs.x + sn * rs.y, -sn * rs.x + c * rs.y, rs.z) + o;
        e = Vec3(c * re.x + sn * re.y, -sn * re.x + c * re.y, re.z) + o;
        // AABB of the rotated box (conservative).
        const f32 ac = abs(c), as = abs(sn);
        ext = Vec3(ac * ext.x + as * ext.y, as * ext.x + ac * ext.y, ext.z);
    }
    init_swept_box(&local.box, s, e, ext);
    if (local.box.is_ray) {
        trace_bvh<true>(m, model_index, local, mask, acc);
    } else {
        trace_bvh<false>(m, model_index, local, mask, acc);
    }
}

void CollisionWorld::finish_trace(const Segment& seg, const TraceAccum& acc, TraceResult* out) const {
    out->start_solid = acc.start_solid;
    out->all_solid = acc.all_solid;
    if (acc.all_solid) {
        out->fraction = 0.0f;
        out->end_pos = seg.start;
        out->contents = acc.all_contents;
        out->model = acc.all_model;
        out->brush = acc.all_brush;
        return;
    }
    if (acc.has_hit) {
        out->fraction = acc.fraction;
        out->end_pos = acc.fraction > 0.0f ? seg.start + (seg.end - seg.start) * acc.fraction : seg.start;
        out->contents = acc.hit_contents;
        out->model = acc.hit_model;
        out->brush = acc.hit_brush;
        const Vec4 p = planes_[acc.hit_plane];
        const RtModel& m = models_[static_cast<u32>(acc.hit_model)];
        Vec3 n(p.x, p.y, p.z);
        f32 d = p.w;
        if (m.rotated) {
            const Vec3 o = m.rotation_origin;
            const Vec3 nw(m.cos_yaw * n.x - m.sin_yaw * n.y, m.sin_yaw * n.x + m.cos_yaw * n.y, n.z);
            d = d - dot(n, o) + dot(nw, o + m.offset);
            n = nw;
        } else if (m.moved) {
            d += dot(n, m.offset);
        }
        out->normal = n;
        out->plane_dist = d;
        return;
    }
    out->fraction = 1.0f;
    out->end_pos = seg.end;
    if (acc.start_solid) {
        out->contents = acc.start_contents;
        out->model = acc.start_model;
        out->brush = acc.start_brush;
    }
}

namespace {

// Result for unusable input (NaN/inf or absurd coordinates): blocked in place.
TraceResult invalid_trace(Vec3 start) {
    TraceResult r;
    r.fraction = 0.0f;
    r.end_pos = is_finite(start) ? start : Vec3();
    r.start_solid = true;
    r.all_solid = true;
    return r;
}

}  // namespace

TraceResult CollisionWorld::trace(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 content_mask,
                                  i32 skip_model) const {
    Segment seg;
    make_segment(start, end, mins, maxs, &seg);
    if (!seg.valid) return invalid_trace(start);
    TraceAccum acc;
    const u32 count = static_cast<u32>(models_.size());
    for (u32 mi = 0; mi < count; ++mi) {
        if (!models_[mi].solid || static_cast<i32>(mi) == skip_model) continue;
        trace_one_model(mi, seg, content_mask, acc);
    }
    TraceResult r;
    finish_trace(seg, acc, &r);
    return r;
}

TraceResult CollisionWorld::trace_model(u32 model, Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs,
                                        u32 content_mask) const {
    Segment seg;
    make_segment(start, end, mins, maxs, &seg);
    if (!seg.valid) return invalid_trace(start);
    TraceAccum acc;
    if (model < models_.size()) trace_one_model(model, seg, content_mask, acc);
    TraceResult r;
    finish_trace(seg, acc, &r);
    return r;
}

// ---------------------------------------------------------------------------
// Contents and overlap
// ---------------------------------------------------------------------------

u32 CollisionWorld::point_contents_model(const RtModel& m, Vec3 p, u32 mask) const {
    if (m.root == kNoNode || !(m.contents & mask)) return 0;
    if (m.moved) {
        p = p - m.offset;
        if (m.rotated) {
            const Vec3 r = p - m.rotation_origin;
            p = Vec3(m.cos_yaw * r.x + m.sin_yaw * r.y, -m.sin_yaw * r.x + m.cos_yaw * r.y, r.z) + m.rotation_origin;
        }
    }
    const RtNode* nodes = nodes_.data();
    const RtBrush* brushes = brushes_.data();
    const Vec4* planes = planes_.data();
    u32 stack[kStackSize];
    u32 sp = 0;
    stack[sp++] = m.root;
    u32 result = 0;
    while (sp > 0) {
        const RtNode& n = nodes[stack[--sp]];
        if (!(n.contents & mask) || (n.contents & mask & ~result) == 0) continue;  // nothing new below
        if (!Bounds(n.mins, n.maxs).contains(p)) continue;
        const u32 leaf_count = n.data >> kLeafShift;
        if (leaf_count != 0) {
            const u32 first = n.data & kIndexMask;
            for (u32 i = 0; i < leaf_count; ++i) {
                const RtBrush& b = brushes[first + i];
                if (!(b.contents & mask) || (b.contents & mask & ~result) == 0) continue;
                if (!Bounds(b.mins, b.maxs).contains(p)) continue;
                if (point_in_brush(planes + b.first_plane, b.num_planes, p)) result |= b.contents;
            }
        } else {
            GRIM_ASSERT(sp + 2 <= kStackSize);
            stack[sp++] = n.data + 1;
            stack[sp++] = n.data;
        }
    }
    return result & mask;
}

u32 CollisionWorld::box_contents_model(const RtModel& m, Vec3 center, Vec3 extents, u32 mask,
                                       bool stop_at_first) const {
    if (m.root == kNoNode || !(m.contents & mask)) return 0;
    if (m.moved) {
        center = center - m.offset;
        if (m.rotated) {
            const Vec3 r = center - m.rotation_origin;
            const f32 c = m.cos_yaw, s = m.sin_yaw;
            center = Vec3(c * r.x + s * r.y, -s * r.x + c * r.y, r.z) + m.rotation_origin;
            const f32 ac = abs(c), as = abs(s);
            extents = Vec3(ac * extents.x + as * extents.y, as * extents.x + ac * extents.y, extents.z);
        }
    }
    const Bounds query(center - extents, center + extents);
    const RtNode* nodes = nodes_.data();
    const RtBrush* brushes = brushes_.data();
    const Vec4* planes = planes_.data();
    u32 stack[kStackSize];
    u32 sp = 0;
    stack[sp++] = m.root;
    u32 result = 0;
    while (sp > 0) {
        const RtNode& n = nodes[stack[--sp]];
        if (!(n.contents & mask) || (n.contents & mask & ~result) == 0) continue;
        if (!query.intersects(Bounds(n.mins, n.maxs))) continue;
        const u32 leaf_count = n.data >> kLeafShift;
        if (leaf_count != 0) {
            const u32 first = n.data & kIndexMask;
            for (u32 i = 0; i < leaf_count; ++i) {
                const RtBrush& b = brushes[first + i];
                if (!(b.contents & mask) || (b.contents & mask & ~result) == 0) continue;
                if (!query.intersects(Bounds(b.mins, b.maxs))) continue;
                if (box_in_brush(planes + b.first_plane, b.num_planes, center, extents)) {
                    result |= b.contents;
                    if (stop_at_first) return result & mask;
                }
            }
        } else {
            GRIM_ASSERT(sp + 2 <= kStackSize);
            stack[sp++] = n.data + 1;
            stack[sp++] = n.data;
        }
    }
    return result & mask;
}

u32 CollisionWorld::point_contents(Vec3 p, u32 mask) const {
    if (!coords_ok(p)) return 0;
    u32 result = 0;
    for (const RtModel& m : models_) {
        if (!m.solid) continue;
        if (!m.rotated && !m.world_bounds.contains(p)) continue;
        result |= point_contents_model(m, p, mask);
    }
    return result;
}

u32 CollisionWorld::box_contents(Vec3 mins, Vec3 maxs, u32 mask) const {
    if (!coords_ok(mins) || !coords_ok(maxs)) return 0;
    const Vec3 lo = min(mins, maxs);
    const Vec3 hi = max(mins, maxs);
    const Bounds query(lo, hi);
    const Vec3 center = (lo + hi) * 0.5f;
    const Vec3 extents = (hi - lo) * 0.5f;
    u32 result = 0;
    for (const RtModel& m : models_) {
        if (!m.solid) continue;
        if (!m.rotated && !query.intersects(m.world_bounds)) continue;
        result |= box_contents_model(m, center, extents, mask, false);
    }
    return result;
}

u32 CollisionWorld::models_touching_box(const Bounds& box, u32 content_mask, ModelVisitFn fn, void* user) const {
    if (box.empty() || !coords_ok(box.mins) || !coords_ok(box.maxs)) return 0;
    const Vec3 center = box.center();
    const Vec3 extents = box.extents();
    u32 reported = 0;
    for (u32 mi = 1; mi < models_.size(); ++mi) {
        const RtModel& m = models_[mi];
        if (!m.solid || !(m.contents & content_mask)) continue;
        if (!m.rotated && !box.intersects(m.world_bounds)) continue;
        if (box_contents_model(m, center, extents, content_mask, true) != 0) {
            ++reported;
            if (fn) fn(mi, user);
        }
    }
    return reported;
}

}  // namespace grim

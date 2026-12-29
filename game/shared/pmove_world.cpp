// CollisionPmoveWorld: PmoveWorld over an engine CollisionWorld plus a list
// of solid boxes (other players' hulls).
#include "game/shared/pmove.h"

namespace game {

namespace {

TraceResult miss_result(Vec3 end) {
    TraceResult r;
    r.end_pos = end;
    return r;
}

// Combines the world trace with one more candidate: the earlier hit wins,
// ties keep the current result (world first, then lower box indices).
void merge_trace(TraceResult& best, const TraceResult& other) {
    if (best.all_solid) return;
    if (other.all_solid) {
        best = other;
        return;
    }
    const bool start_solid = best.start_solid || other.start_solid;
    if (other.fraction < best.fraction) best = other;
    best.start_solid = start_solid;
}

}  // namespace

TraceResult CollisionPmoveWorld::trace(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const {
    TraceResult best = world_ ? world_->trace(start, end, mins, maxs, mask, skip_model_) : miss_result(end);
    const Vec3 margin(2.0f * grim::kDistEpsilon);
    const grim::Bounds swept(min(start, end) + min(mins, maxs) - margin, max(start, end) + max(mins, maxs) + margin);
    for (usize i = 0; i < boxes_.size(); ++i) {
        const PmoveBox& box = boxes_[i];
        if ((box.contents & mask) == 0) continue;
        if (!swept.intersects(grim::Bounds(box.mins, box.maxs))) continue;
        TraceResult tr = grim::trace_box_vs_aabb(start, end, mins, maxs, box.mins, box.maxs, box.contents);
        if (tr.fraction >= 1.0f && !tr.start_solid) continue;
        tr.model = -2 - static_cast<i32>(i);
        tr.brush = -1;
        merge_trace(best, tr);
    }
    return best;
}

u32 CollisionPmoveWorld::point_contents(Vec3 p) const { return world_ ? world_->point_contents(p) : 0u; }

u32 CollisionPmoveWorld::box_contents(Vec3 abs_mins, Vec3 abs_maxs) const {
    return world_ ? world_->box_contents(abs_mins, abs_maxs) : 0u;
}

u8 CollisionPmoveWorld::surface_at(const TraceResult& ground) const {
    if (ground.brush < 0) return 0;
    const usize index = static_cast<usize>(ground.brush);
    return index < brush_surfaces_.size() ? brush_surfaces_[index] : 0;
}

}  // namespace game

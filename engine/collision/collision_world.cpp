// CollisionWorld: build (validation, polytopes, bevels, per-model BVH),
// model transforms, statistics and the col_stats console command.
#include <algorithm>
#include <atomic>
#include <cmath>

#include "engine/collision/collision.h"
#include "engine/collision/collision_geometry.h"
#include "engine/collision/collision_internal.h"
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/time.h"

namespace grim {

using namespace collision_detail;

namespace {

// ---------------------------------------------------------------------------
// Limits applied to untrusted data
// ---------------------------------------------------------------------------
constexpr usize kMaxModels = 65536;
constexpr usize kMaxBrushes = usize(1) << 22;
constexpr usize kMaxSides = usize(1) << 24;
constexpr usize kMaxPlanes = usize(1) << 24;

// ---------------------------------------------------------------------------
// BVH build parameters
// ---------------------------------------------------------------------------
constexpr u32 kSahBins = 16;
constexpr u32 kMaxLeafBrushes = 4;     // SAH may stop splitting at this size
constexpr u32 kMaxLeafHard = 15;       // encoding limit (4 bits)
constexpr u32 kForceMedianDepth = 32;  // beyond this, split at the object median
constexpr f64 kTraversalCost = 1.0;    // relative to one brush test
constexpr u32 kMaxBvhDepth = 60;       // traversal stacks hold 64 entries

// ---------------------------------------------------------------------------
// Registry of live worlds for col_stats (lock-free slots)
// ---------------------------------------------------------------------------
constexpr u32 kMaxRegisteredWorlds = 8;
std::atomic<CollisionWorld*> g_worlds[kMaxRegisteredWorlds];

void register_world(CollisionWorld* w) {
    for (auto& slot : g_worlds) {
        if (slot.load() == w) return;
    }
    for (auto& slot : g_worlds) {
        CollisionWorld* expected = nullptr;
        if (slot.compare_exchange_strong(expected, w)) return;
    }
}

void unregister_world(CollisionWorld* w) {
    for (auto& slot : g_worlds) {
        CollisionWorld* expected = w;
        slot.compare_exchange_strong(expected, nullptr);
    }
}

void cmd_col_stats(const CmdArgs&) {
    u32 shown = 0;
    for (auto& slot : g_worlds) {
        const CollisionWorld* w = slot.load();
        if (!w || !w->built()) continue;
        const CollisionStats s = w->stats();
        log_info(
            "collision world %u: %u models, %u brushes, %u planes (%u bevels: %u axial + %u edge added), "
            "%u BVH nodes (max depth %u), %u brushes dropped, %.1f KiB, built in %.2f ms",
            shown, s.models, s.brushes, s.planes, s.bevel_planes, s.axial_bevels_added, s.edge_bevels_added, s.nodes,
            s.max_depth, s.dropped_brushes, static_cast<f64>(s.memory_bytes) / 1024.0, s.build_ms);
        ++shown;
    }
    if (shown == 0) log_info("col_stats: no collision world loaded");
}

ConCommand g_col_stats_cmd("col_stats", cmd_col_stats,
                           "Prints collision world statistics (models, brushes, planes, BVH)");

// ---------------------------------------------------------------------------
// BVH builder
// ---------------------------------------------------------------------------
struct BuildRef {
    Vec3 mins;
    Vec3 maxs;
    Vec3 centroid;
    u32 brush;  // index into the world's brush array (before reordering)
};

f64 half_area(Vec3 mins, Vec3 maxs) {
    const f64 dx = static_cast<f64>(maxs.x) - mins.x;
    const f64 dy = static_cast<f64>(maxs.y) - mins.y;
    const f64 dz = static_cast<f64>(maxs.z) - mins.z;
    return dx * dy + dy * dz + dz * dx;
}

class BvhBuilder {
public:
    BvhBuilder(Array<CollisionWorld::RtNode>& nodes, Array<BuildRef>& refs, Array<u32>& order)
        : nodes_(nodes), refs_(refs), order_(order), scratch_(MemTag::Temp) {}

    // Builds a tree over refs_[0, count); returns the root node index. Leaf
    // brush indices are relative to `first_out` (the model's first brush).
    u32 build(u32 first_out) {
        first_out_ = first_out;
        scratch_.resize(refs_.size());
        const u32 root = static_cast<u32>(nodes_.size());
        nodes_.push_back(CollisionWorld::RtNode{});
        build_node(root, 0, static_cast<u32>(refs_.size()), 1);
        return root;
    }
    u32 max_depth() const { return max_depth_; }

private:
    void make_leaf(u32 node, u32 begin, u32 end) {
        const u32 first = first_out_ + static_cast<u32>(order_.size());
        for (u32 i = begin; i < end; ++i) order_.push_back(refs_[i].brush);
        nodes_[node].data = ((end - begin) << CollisionWorld::kLeafShift) | first;
    }

    void build_node(u32 node, u32 begin, u32 end, u32 depth) {
        if (depth > max_depth_) max_depth_ = depth;
        const u32 count = end - begin;
        Bounds b;
        Bounds cb;
        for (u32 i = begin; i < end; ++i) {
            b.add_bounds(Bounds(refs_[i].mins, refs_[i].maxs));
            cb.add_point(refs_[i].centroid);
        }
        nodes_[node].mins = b.mins;
        nodes_[node].maxs = b.maxs;
        // contents are filled in by the caller (needs the brush array)

        if (count <= 2 || (depth >= kMaxBvhDepth && count <= kMaxLeafHard)) {
            make_leaf(node, begin, end);
            return;
        }
        const Vec3 cext = cb.maxs - cb.mins;
        const bool degenerate = cext.x <= 0.0f && cext.y <= 0.0f && cext.z <= 0.0f;
        u32 mid = 0;
        if (degenerate) {
            // Every centroid coincides: no spatial split is possible.
            if (count <= kMaxLeafHard) {
                make_leaf(node, begin, end);
                return;
            }
            mid = begin + count / 2;  // split by order
        } else if (depth >= kForceMedianDepth) {
            // Object-median splits halve the range, so the depth stays below
            // kForceMedianDepth + log2(kMaxBrushes) = 54 < kMaxBvhDepth.
            mid = median_split(begin, end, cext);
        } else {
            int axis = -1;
            u32 split_bin = 0;
            f64 best_cost = 0.0;
            find_sah_split(begin, end, cb, &axis, &split_bin, &best_cost);
            const f64 parent_area = half_area(b.mins, b.maxs);
            const f64 leaf_cost = static_cast<f64>(count);
            const f64 split_cost =
                parent_area > 0.0 ? kTraversalCost + best_cost / parent_area : kTraversalCost + leaf_cost;
            if (count <= kMaxLeafBrushes && (axis < 0 || leaf_cost <= split_cost)) {
                make_leaf(node, begin, end);
                return;
            }
            if (axis < 0) {
                mid = median_split(begin, end, cext);
            } else {
                mid = partition_by_bin(begin, end, cb, axis, split_bin);
            }
        }
        if (mid <= begin || mid >= end) mid = begin + count / 2;

        const u32 left = static_cast<u32>(nodes_.size());
        nodes_.push_back(CollisionWorld::RtNode{});
        nodes_.push_back(CollisionWorld::RtNode{});
        nodes_[node].data = left;
        build_node(left, begin, mid, depth + 1);
        build_node(left + 1, mid, end, depth + 1);
    }

    static u32 bin_of(f32 c, f32 lo, f32 scale) {
        const f32 f = (c - lo) * scale;
        u32 bin = f > 0.0f ? static_cast<u32>(f) : 0u;
        return bin < kSahBins ? bin : kSahBins - 1;
    }

    void find_sah_split(u32 begin, u32 end, const Bounds& cb, int* out_axis, u32* out_bin, f64* out_cost) const {
        f64 best = 0.0;
        int best_axis = -1;
        u32 best_bin = 0;
        for (int axis = 0; axis < 3; ++axis) {
            const usize a = static_cast<usize>(axis);
            const f32 extent = cb.maxs[a] - cb.mins[a];
            if (!(extent > 0.0f)) continue;
            const f32 scale = static_cast<f32>(kSahBins) / extent;
            Bounds bin_bounds[kSahBins];
            u32 bin_count[kSahBins] = {};
            for (u32 i = begin; i < end; ++i) {
                const u32 bin = bin_of(refs_[i].centroid[a], cb.mins[a], scale);
                bin_bounds[bin].add_bounds(Bounds(refs_[i].mins, refs_[i].maxs));
                ++bin_count[bin];
            }
            // Sweep from the right to get suffix areas.
            f64 right_area[kSahBins] = {};
            u32 right_count[kSahBins] = {};
            Bounds acc;
            u32 n = 0;
            for (u32 i = kSahBins - 1; i > 0; --i) {
                acc.add_bounds(bin_bounds[i]);
                n += bin_count[i];
                right_area[i] = acc.empty() ? 0.0 : half_area(acc.mins, acc.maxs);
                right_count[i] = n;
            }
            acc.clear();
            n = 0;
            for (u32 i = 0; i + 1 < kSahBins; ++i) {
                acc.add_bounds(bin_bounds[i]);
                n += bin_count[i];
                const u32 rn = right_count[i + 1];
                if (n == 0 || rn == 0) continue;
                const f64 cost = half_area(acc.mins, acc.maxs) * n + right_area[i + 1] * rn;
                if (best_axis < 0 || cost < best) {
                    best = cost;
                    best_axis = axis;
                    best_bin = i;  // left = bins [0, i]
                }
            }
        }
        *out_axis = best_axis;
        *out_bin = best_bin;
        *out_cost = best;
    }

    // Stable partition: bins <= split_bin go left.
    u32 partition_by_bin(u32 begin, u32 end, const Bounds& cb, int axis, u32 split_bin) {
        const usize a = static_cast<usize>(axis);
        const f32 scale = static_cast<f32>(kSahBins) / (cb.maxs[a] - cb.mins[a]);
        u32 w = begin;
        u32 r = 0;
        for (u32 i = begin; i < end; ++i) {
            if (bin_of(refs_[i].centroid[a], cb.mins[a], scale) <= split_bin) {
                scratch_[w++] = refs_[i];
            } else {
                // stash right-side items at the end of scratch in order
                scratch_[end - 1 - r] = refs_[i];
                ++r;
            }
        }
        // Right items were written in reverse; restore their order.
        std::reverse(scratch_.begin() + w, scratch_.begin() + end);
        for (u32 i = begin; i < end; ++i) refs_[i] = scratch_[i];
        return w;
    }

    // Splits at the object median along the widest centroid axis (total
    // order: centroid, then brush index, so the result is deterministic).
    u32 median_split(u32 begin, u32 end, Vec3 cext) {
        usize axis = 0;
        if (cext.y > cext[axis]) axis = 1;
        if (cext.z > cext[axis]) axis = 2;
        std::sort(refs_.begin() + begin, refs_.begin() + end, [axis](const BuildRef& a, const BuildRef& b) {
            if (a.centroid[axis] != b.centroid[axis]) return a.centroid[axis] < b.centroid[axis];
            return a.brush < b.brush;
        });
        return begin + (end - begin) / 2;
    }

    Array<CollisionWorld::RtNode>& nodes_;
    Array<BuildRef>& refs_;
    Array<u32>& order_;
    Array<BuildRef> scratch_;
    u32 first_out_ = 0;
    u32 max_depth_ = 0;
};

// Fills node contents bottom-up (children always follow their parent).
void compute_node_contents(Array<CollisionWorld::RtNode>& nodes, const Array<CollisionWorld::RtBrush>& brushes,
                           u32 first_node) {
    for (usize i = nodes.size(); i-- > first_node;) {
        CollisionWorld::RtNode& n = nodes[i];
        const u32 leaf_count = n.data >> CollisionWorld::kLeafShift;
        u32 contents = 0;
        if (leaf_count) {
            const u32 first = n.data & CollisionWorld::kIndexMask;
            for (u32 k = 0; k < leaf_count; ++k) contents |= brushes[first + k].contents;
        } else {
            contents = nodes[n.data].contents | nodes[n.data + 1].contents;
        }
        n.contents = contents;
    }
}

bool vec_finite(const f32 v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

}  // namespace

// ---------------------------------------------------------------------------
// Build
// ---------------------------------------------------------------------------

CollisionWorld::~CollisionWorld() { clear(); }

void CollisionWorld::clear() {
    unregister_world(this);
    planes_.reset();
    plane_flags_.reset();
    brushes_.reset();
    nodes_.reset();
    models_.reset();
    stats_ = CollisionStats{};
    built_ = false;
}

Status CollisionWorld::build(const CollisionData& data, MemTag tag) {
    clear();
    Stopwatch watch;

    if (data.models.size() > kMaxModels) {
        return make_error(ErrorCode::LimitExceeded, "collision: %zu models (max %zu)", data.models.size(), kMaxModels);
    }
    if (data.brushes.size() > kMaxBrushes) {
        return make_error(ErrorCode::LimitExceeded, "collision: %zu brushes (max %zu)", data.brushes.size(),
                          kMaxBrushes);
    }
    if (data.sides.size() > kMaxSides) {
        return make_error(ErrorCode::LimitExceeded, "collision: %zu brush sides (max %zu)", data.sides.size(),
                          kMaxSides);
    }
    if (data.planes.size() > kMaxPlanes) {
        return make_error(ErrorCode::LimitExceeded, "collision: %zu planes (max %zu)", data.planes.size(), kMaxPlanes);
    }

    planes_ = Array<Vec4>(tag);
    plane_flags_ = Array<u8>(tag);
    brushes_ = Array<RtBrush>(tag);
    nodes_ = Array<RtNode>(tag);
    models_ = Array<RtModel>(tag);

    const bool implicit_world = data.models.empty();
    const usize model_total = implicit_world ? 1 : data.models.size();
    models_.resize(model_total);
    brushes_.reserve(data.brushes.size());
    planes_.reserve(data.sides.size() + data.sides.size() / 2);
    plane_flags_.reserve(planes_.capacity());
    nodes_.reserve(data.brushes.size() * 2 + model_total);

    BrushGeometry geo;
    Array<DPlane> dplanes(MemTag::Temp);
    Array<DPlane> kept(MemTag::Temp);
    Array<Vec4> kept_f32(MemTag::Temp);
    Array<BuildRef> refs(MemTag::Temp);
    Array<u32> order(MemTag::Temp);
    Array<RtBrush> reorder(MemTag::Temp);
    Array<Vec4> plane_scratch(MemTag::Temp);
    dplanes.reserve(kMaxBrushPlanes);
    kept.reserve(kMaxBrushPlanes);
    kept_f32.reserve(kMaxBrushPlanes);

    CollisionStats stats;
    // Problems are summarised once (a hostile file must not flood the log).
    u32 too_many_sides = 0, first_too_many = 0;
    u32 degenerate = 0, first_degenerate = 0;
    auto fail = [this](const Error& e) -> Status {
        clear();
        return e;
    };

    for (usize mi = 0; mi < model_total; ++mi) {
        RtModel& rt = models_[mi];
        rt = RtModel{};
        u32 first = 0;
        u32 num = static_cast<u32>(data.brushes.size());
        if (!implicit_world) {
            const gbsp::Model& src = data.models[mi];
            first = src.first_brush;
            num = src.num_brushes;
            if (first > data.brushes.size() || num > data.brushes.size() - first) {
                return fail(make_error(ErrorCode::Corrupt, "collision: model %zu brush range %u+%u out of bounds (%zu)",
                                       mi, first, num, data.brushes.size()));
            }
            if (!vec_finite(src.origin)) {
                return fail(make_error(ErrorCode::Corrupt, "collision: model %zu has a non-finite origin", mi));
            }
            rt.rotation_origin = Vec3(src.origin[0], src.origin[1], src.origin[2]);
        }
        rt.first_brush = static_cast<u32>(brushes_.size());

        for (u32 bi = first; bi < first + num; ++bi) {
            const gbsp::Brush& src = data.brushes[bi];
            if (src.first_side > data.sides.size() || src.num_sides > data.sides.size() - src.first_side) {
                return fail(make_error(ErrorCode::Corrupt, "collision: brush %u side range %u+%u out of bounds (%zu)",
                                       bi, src.first_side, src.num_sides, data.sides.size()));
            }
            dplanes.clear();
            const u32 side_count = src.num_sides < kMaxBrushSides ? src.num_sides : kMaxBrushSides;
            for (u32 s = 0; s < side_count; ++s) {
                const gbsp::BrushSide& side = data.sides[src.first_side + s];
                if (side.plane >= data.planes.size()) {
                    return fail(make_error(ErrorCode::Corrupt,
                                           "collision: brush %u side %u plane %u out of bounds (%zu)", bi, s,
                                           side.plane, data.planes.size()));
                }
                const gbsp::Plane& pl = data.planes[side.plane];
                DPlane dp;
                if (!make_dplane(pl.normal, pl.dist, side.flags & gbsp::kSideBevel, &dp)) {
                    return fail(
                        make_error(ErrorCode::Corrupt, "collision: plane %u is degenerate or not finite", side.plane));
                }
                dplanes.push_back(dp);
            }
            if (src.contents == 0 || src.num_sides == 0) {
                ++stats.dropped_brushes;  // never participates in any query
                continue;
            }
            if (src.num_sides > kMaxBrushSides) {
                if (too_many_sides++ == 0) first_too_many = bi;
                ++stats.dropped_brushes;
                continue;
            }
            if (!geo.compute(dplanes.data(), static_cast<u32>(dplanes.size()))) {
                if (degenerate++ == 0) first_degenerate = bi;
                ++stats.dropped_brushes;
                continue;
            }

            // Keep the planes that touch the polytope (drops redundant ones).
            kept.clear();
            kept_f32.clear();
            for (u32 s = 0; s < dplanes.size(); ++s) {
                if (!geo.plane_touches(s)) continue;
                const gbsp::Plane& pl = data.planes[data.sides[src.first_side + s].plane];
                const f64 len = std::sqrt(static_cast<f64>(pl.normal[0]) * pl.normal[0] +
                                          static_cast<f64>(pl.normal[1]) * pl.normal[1] +
                                          static_cast<f64>(pl.normal[2]) * pl.normal[2]);
                Vec4 f(pl.normal[0], pl.normal[1], pl.normal[2], pl.dist);
                if (std::fabs(len - 1.0) > 1e-5) {
                    // Not unit length: renormalise (rounding the distance outward).
                    f = Vec4(static_cast<f32>(dplanes[s].n.x), static_cast<f32>(dplanes[s].n.y),
                             static_cast<f32>(dplanes[s].n.z), round_up_f32(dplanes[s].d));
                }
                kept.push_back(dplanes[s]);
                kept_f32.push_back(f);
            }
            const u32 input_kept = static_cast<u32>(kept.size());
            const u32 axial_added = geo.add_axial_bevels(kept);
            const u32 edge_added = geo.add_edge_bevels(kept);
            stats.axial_bevels_added += axial_added;
            stats.edge_bevels_added += edge_added;
            // Bevels: float normal, distance from the polytope with that
            // exact normal, rounded outward, so they never cut the brush.
            for (u32 k = input_kept; k < kept.size(); ++k) {
                const DPlane& dp = kept[k];
                const Vec4 nf(static_cast<f32>(dp.n.x), static_cast<f32>(dp.n.y), static_cast<f32>(dp.n.z), 0.0f);
                f64 dmax = -1e300;
                for (u32 v = 0; v < geo.vertex_count(); ++v) {
                    const DVec3 p = geo.vertices()[v];
                    const f64 d =
                        static_cast<f64>(nf.x) * p.x + static_cast<f64>(nf.y) * p.y + static_cast<f64>(nf.z) * p.z;
                    dmax = d > dmax ? d : dmax;
                }
                kept_f32.push_back(Vec4(nf.x, nf.y, nf.z, round_up_f32(dmax)));
            }

            RtBrush rb;
            rb.first_plane = static_cast<u32>(planes_.size());
            rb.num_planes = static_cast<u16>(kept.size());
            rb.contents = src.contents;
            rb.source_index = static_cast<i32>(bi);
            rb.mins = Vec3(round_down_f32(geo.mins().x), round_down_f32(geo.mins().y), round_down_f32(geo.mins().z));
            rb.maxs = Vec3(round_up_f32(geo.maxs().x), round_up_f32(geo.maxs().y), round_up_f32(geo.maxs().z));
            for (u32 k = 0; k < kept.size(); ++k) {
                planes_.push_back(kept_f32[k]);
                plane_flags_.push_back(static_cast<u8>(kept[k].flags & 0xFFu));
                if (kept[k].flags & gbsp::kSideBevel) ++stats.bevel_planes;
            }
            brushes_.push_back(rb);
            rt.contents |= src.contents;
            rt.local_bounds.add_bounds(Bounds(rb.mins, rb.maxs));
        }
        rt.num_brushes = static_cast<u32>(brushes_.size()) - rt.first_brush;

        // BVH over this model's brushes, then reorder them into leaf order.
        if (rt.num_brushes > 0) {
            refs.clear();
            order.clear();
            refs.reserve(rt.num_brushes);
            for (u32 k = 0; k < rt.num_brushes; ++k) {
                const RtBrush& b = brushes_[rt.first_brush + k];
                refs.push_back(BuildRef{b.mins, b.maxs, (b.mins + b.maxs) * 0.5f, rt.first_brush + k});
            }
            const u32 first_node = static_cast<u32>(nodes_.size());
            BvhBuilder builder(nodes_, refs, order);
            rt.root = builder.build(rt.first_brush);
            if (builder.max_depth() > stats.max_depth) stats.max_depth = builder.max_depth();
            GRIM_ASSERT(order.size() == rt.num_brushes);
            reorder.clear();
            for (u32 k = 0; k < order.size(); ++k) reorder.push_back(brushes_[order[k]]);
            for (u32 k = 0; k < order.size(); ++k) brushes_[rt.first_brush + k] = reorder[k];
            compute_node_contents(nodes_, brushes_, first_node);
        }
        update_model_transform(rt);
    }

    if (too_many_sides > 0) {
        log_warn("collision: %u brushes with more than %u sides dropped (first: brush %u)", too_many_sides,
                 kMaxBrushSides, first_too_many);
    }
    if (degenerate > 0) {
        log_debug("collision: %u brushes without volume or unbounded dropped (first: brush %u)", degenerate,
                  first_degenerate);
    }
    // Release the reservation slack (load time).
    planes_.shrink_to_fit();
    plane_flags_.shrink_to_fit();
    brushes_.shrink_to_fit();
    nodes_.shrink_to_fit();

    stats.models = static_cast<u32>(models_.size());
    stats.brushes = static_cast<u32>(brushes_.size());
    stats.planes = static_cast<u32>(planes_.size());
    stats.nodes = static_cast<u32>(nodes_.size());
    stats.memory_bytes = planes_.size_bytes() + plane_flags_.size_bytes() + brushes_.size_bytes() +
                         nodes_.size_bytes() + models_.size_bytes();
    stats.build_ms = watch.elapsed_ms();
    stats_ = stats;
    built_ = true;
    register_world(this);
    log_debug("collision: %u models, %u brushes, %u planes, %u nodes in %.2f ms", stats.models, stats.brushes,
              stats.planes, stats.nodes, stats.build_ms);
    return {};
}

// ---------------------------------------------------------------------------
// Model transforms
// ---------------------------------------------------------------------------

void CollisionWorld::update_model_transform(RtModel& m) {
    m.rotated = m.yaw != 0.0f;
    if (m.rotated) {
        det_sincos(m.yaw * kDegToRad, &m.sin_yaw, &m.cos_yaw);
    } else {
        m.sin_yaw = 0.0f;
        m.cos_yaw = 1.0f;
    }
    m.moved = m.rotated || m.offset.x != 0.0f || m.offset.y != 0.0f || m.offset.z != 0.0f;
    if (m.local_bounds.empty()) {
        m.world_bounds = Bounds();
        return;
    }
    if (!m.rotated) {
        m.world_bounds = m.local_bounds.translated(m.offset);
        return;
    }
    // Rotate the eight corners about the rotation origin.
    Bounds wb;
    const Vec3 o = m.rotation_origin;
    for (int i = 0; i < 8; ++i) {
        const Vec3 c((i & 1) ? m.local_bounds.maxs.x : m.local_bounds.mins.x,
                     (i & 2) ? m.local_bounds.maxs.y : m.local_bounds.mins.y,
                     (i & 4) ? m.local_bounds.maxs.z : m.local_bounds.mins.z);
        const Vec3 r = c - o;
        wb.add_point(Vec3(m.cos_yaw * r.x - m.sin_yaw * r.y, m.sin_yaw * r.x + m.cos_yaw * r.y, r.z) + o + m.offset);
    }
    // Rounding of the rotated corners: grow by a hair so the bounds stay
    // conservative.
    m.world_bounds = wb.expanded(1.0f / 256.0f);
}

void CollisionWorld::set_model_origin(u32 model, Vec3 offset) {
    if (model >= models_.size() || !is_finite(offset)) return;
    models_[model].offset = offset;
    update_model_transform(models_[model]);
}

void CollisionWorld::set_model_yaw(u32 model, f32 yaw_degrees) {
    if (model >= models_.size() || !is_finite(yaw_degrees)) return;
    models_[model].yaw = yaw_degrees;
    update_model_transform(models_[model]);
}

void CollisionWorld::set_model_transform(u32 model, Vec3 offset, f32 yaw_degrees) {
    if (model >= models_.size() || !is_finite(offset) || !is_finite(yaw_degrees)) return;
    models_[model].offset = offset;
    models_[model].yaw = yaw_degrees;
    update_model_transform(models_[model]);
}

void CollisionWorld::set_model_solid(u32 model, bool solid) {
    if (model >= models_.size()) return;
    models_[model].solid = solid;
}

bool CollisionWorld::model_solid(u32 model) const { return model < models_.size() && models_[model].solid; }
Vec3 CollisionWorld::model_offset(u32 model) const { return model < models_.size() ? models_[model].offset : Vec3(); }
f32 CollisionWorld::model_yaw(u32 model) const { return model < models_.size() ? models_[model].yaw : 0.0f; }
u32 CollisionWorld::model_contents(u32 model) const { return model < models_.size() ? models_[model].contents : 0u; }

Bounds CollisionWorld::model_world_bounds(u32 model) const {
    return model < models_.size() ? models_[model].world_bounds : Bounds();
}

CollisionStats CollisionWorld::stats() const { return stats_; }

}  // namespace grim

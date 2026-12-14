// Dynamic boxes and hitboxes: swept AABB vs. static AABB (same rules as the
// brush traces), ray vs. AABB and ray vs. OBB (exact slab tests).
#include "engine/collision/collision.h"
#include "engine/collision/collision_internal.h"

namespace grim {

using namespace collision_detail;

TraceResult trace_box_vs_aabb(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, Vec3 box_mins, Vec3 box_maxs,
                              u32 contents) {
    TraceResult r;
    r.end_pos = end;
    if (!coords_ok(start) || !coords_ok(end) || !coords_ok(mins) || !coords_ok(maxs) || !coords_ok(box_mins) ||
        !coords_ok(box_maxs)) {
        r.fraction = 0.0f;
        r.end_pos = is_finite(start) ? start : Vec3();
        r.start_solid = r.all_solid = true;
        return r;
    }
    // An inverted (empty) static box blocks nothing.
    if (box_mins.x > box_maxs.x || box_mins.y > box_maxs.y || box_mins.z > box_maxs.z) return r;

    const Vec3 lo = min(mins, maxs);
    const Vec3 hi = max(mins, maxs);
    const Vec3 offset = (lo + hi) * 0.5f;
    SweptBox s;
    init_swept_box(&s, start + offset, end + offset, (hi - lo) * 0.5f);

    const Vec4 planes[6] = {
        Vec4(1.0f, 0.0f, 0.0f, box_maxs.x),  Vec4(-1.0f, 0.0f, 0.0f, -box_mins.x),
        Vec4(0.0f, 1.0f, 0.0f, box_maxs.y),  Vec4(0.0f, -1.0f, 0.0f, -box_mins.y),
        Vec4(0.0f, 0.0f, 1.0f, box_maxs.z),  Vec4(0.0f, 0.0f, -1.0f, -box_mins.z),
    };
    f32 enter = 0.0f;
    u32 plane = 0;
    switch (clip_box_to_brush<false>(planes, 6, s, 1.0f, &enter, &plane)) {
        case ClipResult::Miss:
            break;
        case ClipResult::Hit: {
            const f32 f = enter > 0.0f ? enter : 0.0f;
            r.fraction = f;
            r.end_pos = f > 0.0f ? start + (end - start) * f : start;
            r.normal = planes[plane].xyz();
            r.plane_dist = planes[plane].w;
            r.contents = contents;
            break;
        }
        case ClipResult::StartSolid:
            r.start_solid = true;
            r.contents = contents;
            break;
        case ClipResult::AllSolid:
            r.start_solid = r.all_solid = true;
            r.fraction = 0.0f;
            r.end_pos = start;
            r.contents = contents;
            break;
    }
    return r;
}

bool ray_vs_aabb(Vec3 origin, Vec3 dir, f32 max_dist, Vec3 mins, Vec3 maxs, f32* t_hit, Vec3* normal) {
    if (!is_finite(origin) || !is_finite(dir) || !is_finite(mins) || !is_finite(maxs) || !(max_dist >= 0.0f)) {
        return false;
    }
    f32 t_enter = -FLT_MAX;
    f32 t_exit = FLT_MAX;
    int enter_axis = -1;
    f32 enter_sign = 0.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const usize a = static_cast<usize>(axis);
        const f32 o = origin[a];
        const f32 d = dir[a];
        const f32 lo = mins[a];
        const f32 hi = maxs[a];
        if (lo > hi) return false;  // empty box
        if (d == 0.0f) {
            // Parallel to this slab: inside it or never.
            if (o < lo || o > hi) return false;
            continue;
        }
        const f32 inv = 1.0f / d;
        f32 t0 = (lo - o) * inv;
        f32 t1 = (hi - o) * inv;
        f32 sign = -1.0f;  // entering through the min face (normal -axis) when moving +
        if (d < 0.0f) {    // moving -: the max face is entered (also for a flat slab, t0 == t1)
            const f32 t = t0;
            t0 = t1;
            t1 = t;
            sign = 1.0f;
        }
        if (t0 > t_enter) {
            t_enter = t0;
            enter_axis = axis;
            enter_sign = sign;
        }
        if (t1 < t_exit) t_exit = t1;
        if (t_enter > t_exit) return false;
    }
    if (t_exit < 0.0f) return false;  // the box is behind the origin
    if (enter_axis >= 0 && t_enter >= 0.0f) {
        // Enters through a face (t_enter == 0: starts on that face, moving in).
        if (t_enter > max_dist) return false;
        if (t_hit) *t_hit = t_enter;
        if (normal) {
            Vec3 n;
            n[static_cast<usize>(enter_axis)] = enter_sign;
            *normal = n;
        }
        return true;
    }
    // The origin is inside the box.
    if (t_hit) *t_hit = 0.0f;
    if (normal) *normal = -normalize(dir);
    return true;
}

bool ray_vs_obb(Vec3 origin, Vec3 dir, f32 max_dist, const Obb& box, f32* t_hit, Vec3* normal) {
    // Express the ray in the box frame (axes orthonormal: the inverse is the
    // transpose).
    const Vec3 rel = origin - box.center;
    const Vec3 local_origin(dot(rel, box.axes[0]), dot(rel, box.axes[1]), dot(rel, box.axes[2]));
    const Vec3 local_dir(dot(dir, box.axes[0]), dot(dir, box.axes[1]), dot(dir, box.axes[2]));
    Vec3 local_normal;
    f32 t = 0.0f;
    if (!ray_vs_aabb(local_origin, local_dir, max_dist, -box.half_extents, box.half_extents, &t, &local_normal)) {
        return false;
    }
    if (t_hit) *t_hit = t;
    if (normal) {
        *normal = box.axes[0] * local_normal.x + box.axes[1] * local_normal.y + box.axes[2] * local_normal.z;
    }
    return true;
}

}  // namespace grim

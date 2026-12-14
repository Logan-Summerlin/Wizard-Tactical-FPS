// pmove core algorithms (PROJECT_PLAN 7.5): acceleration, friction, velocity
// clipping and the multi-plane slide move. Written from the plan's
// description of Quake-family movement (PROJECT_PLAN 22: no code copied).
#include <cmath>

#include "game/shared/pmove.h"

namespace game {

using grim::cross;
using grim::dot;

void pmove_accelerate(Vec3& vel, Vec3 wishdir, f32 wishspeed, f32 accel, f32 rate_floor, f32 dt) {
    // Speed already gained along the wish direction; only the shortfall is
    // added, so turning keeps momentum and the target is never exceeded.
    const f32 current = dot(vel, wishdir);
    const f32 add = wishspeed - current;
    if (add <= 0.0f) return;
    // D-11 fix B: the RATE never drops below rate_floor (slow wish speeds
    // would otherwise lose to friction every tick); the TARGET stays wishspeed.
    const f32 rate = grim::max(wishspeed, rate_floor);
    const f32 step = grim::min(accel * rate * dt, add);
    vel.x += wishdir.x * step;
    vel.y += wishdir.y * step;
    vel.z += wishdir.z * step;
}

void pmove_air_accelerate(Vec3& vel, Vec3 wishdir, f32 wishspeed, f32 accel, f32 wishcap, f32 dt) {
    // Target capped (air strafing), rate from the full wish speed.
    const f32 capped = grim::min(wishspeed, wishcap);
    const f32 current = dot(vel, wishdir);
    const f32 add = capped - current;
    if (add <= 0.0f) return;
    const f32 step = grim::min(accel * wishspeed * dt, add);
    vel.x += wishdir.x * step;
    vel.y += wishdir.y * step;
    vel.z += wishdir.z * step;
}

void pmove_friction(Vec3& vel, f32 friction, f32 stopspeed, f32 edge_mult, f32 dt) {
    const f32 speed = grim::length(vel);
    if (speed < kStopEpsilon) {
        // Residual creep would never die out (friction skips tiny speeds), so
        // finish the stop here.
        vel = Vec3();
        return;
    }
    const f32 control = grim::max(speed, stopspeed);
    const f32 drop = control * friction * edge_mult * dt;
    const f32 newspeed = grim::max(speed - drop, 0.0f);
    const f32 scale = newspeed / speed;
    vel.x *= scale;
    vel.y *= scale;
    vel.z *= scale;
}

Vec3 pmove_clip_velocity(Vec3 vel, Vec3 normal, f32 overbounce) {
    const f32 backoff = dot(vel, normal) * overbounce;
    Vec3 out(vel.x - normal.x * backoff, vel.y - normal.y * backoff, vel.z - normal.z * backoff);
    if (std::fabs(out.x) < 1e-4f) out.x = 0.0f;
    if (std::fabs(out.y) < 1e-4f) out.y = 0.0f;
    if (std::fabs(out.z) < 1e-4f) out.z = 0.0f;
    return out;
}

namespace {

bool is_zero(Vec3 v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; }

void classify_hit(PmoveSlideResult& r, const TraceResult& tr, f32 standable_normal) {
    ++r.hits;
    if (tr.normal.z >= standable_normal) {
        if (!r.floor) r.floor_trace = tr;
        r.floor = true;
    } else if (tr.normal.z < -standable_normal) {
        r.ceiling = true;
    } else {
        r.wall = true;
    }
}

}  // namespace

PmoveSlideResult pmove_slide_move(const PmoveWorld& world, Vec3& origin, Vec3& velocity, Vec3 mins, Vec3 maxs,
                                  f32 dt, u32 mask, f32 standable_normal) {
    PmoveSlideResult result;
    Vec3 planes[kPmoveMaxClipPlanes];
    i32 num_planes = 0;
    const Vec3 primal_velocity = velocity;  // velocity on entry: never reverse it
    Vec3 base_velocity = velocity;          // velocity at the last position actually reached
    f32 time_left = dt;

    for (i32 bump = 0; bump < kPmoveMaxBumps; ++bump) {
        if (is_zero(velocity)) break;
        const Vec3 end(origin.x + velocity.x * time_left, origin.y + velocity.y * time_left,
                       origin.z + velocity.z * time_left);
        const TraceResult tr = world.trace(origin, end, mins, maxs, mask);
        if (tr.all_solid) {
            // Inside solid: nothing sensible to slide along.
            velocity = Vec3();
            result.all_solid = true;
            return result;
        }
        if (tr.fraction > 0.0f) {
            // Real progress: earlier planes no longer constrain the next leg.
            origin = tr.end_pos;
            base_velocity = velocity;
            num_planes = 0;
        }
        if (tr.fraction >= 1.0f) break;  // reached the end of the move

        classify_hit(result, tr, standable_normal);
        time_left -= time_left * tr.fraction;

        // The same plane again (float noise after a clip): push off it a
        // little instead of treating it as a crease with itself.
        bool duplicate = false;
        for (i32 k = 0; k < num_planes && !duplicate; ++k) duplicate = dot(tr.normal, planes[k]) > 0.99f;
        if (duplicate) {
            velocity += tr.normal;
            continue;
        }
        if (num_planes >= kPmoveMaxClipPlanes) {
            velocity = Vec3();
            break;
        }
        planes[num_planes++] = tr.normal;

        // Find a velocity, clipped against one of the planes, that does not
        // move into any of the others.
        i32 i = 0;
        for (; i < num_planes; ++i) {
            const Vec3 candidate = pmove_clip_velocity(base_velocity, planes[i], kPmoveOverclip);
            i32 j = 0;
            for (; j < num_planes; ++j) {
                if (j != i && dot(candidate, planes[j]) < 0.0f) break;
            }
            if (j == num_planes) {
                velocity = candidate;
                break;
            }
        }
        if (i == num_planes) {
            // No single plane works. Two planes form a crease: slide along
            // their intersection line. Three or more planes: wedged, stop.
            if (num_planes != 2) {
                velocity = Vec3();
                break;
            }
            const Vec3 dir = grim::normalize(cross(planes[0], planes[1]));
            const f32 along = dot(dir, base_velocity);  // zero dir (parallel planes) stops
            velocity = dir * along;
        }
        // Bouncing back against the original direction (sharp inside
        // corners) is never allowed: stop dead instead of jittering.
        if (dot(velocity, primal_velocity) <= 0.0f) {
            velocity = Vec3();
            break;
        }
    }
    return result;
}

}  // namespace game

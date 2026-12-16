// Bot brains: idle, wander, route following with bunny hops
// (docs/design/game.md 11).
#include "game/server/bot.h"

#include "engine/core/log.h"

namespace game {

namespace {

constexpr f32 kRad2Deg = 180.0f / grim::kPi;

f32 yaw_to(Vec3 from, Vec3 to) {
    const f32 dx = to.x - from.x;
    const f32 dy = to.y - from.y;
    if (dx == 0.0f && dy == 0.0f) return 0.0f;
    return grim::det_atan2(dy, dx) * kRad2Deg;
}

f32 dist2d(Vec3 a, Vec3 b) {
    const f32 dx = b.x - a.x;
    const f32 dy = b.y - a.y;
    return grim::det_sqrt(dx * dx + dy * dy);
}

}  // namespace

const char* bot_behavior_name(BotBehavior b) {
    switch (b) {
        case BotBehavior::Idle: return "idle";
        case BotBehavior::Wander: return "wander";
        case BotBehavior::Route: return "route";
    }
    return "?";
}

void BotBrain::set_idle() {
    behavior_ = BotBehavior::Idle;
    finished_ = false;
}

void BotBrain::set_wander(u64 seed) {
    behavior_ = BotBehavior::Wander;
    seed_ = seed;
    wander_next_tick_ = 0;
    wander_decisions_ = 0;
    slow_ticks_ = 0;
    finished_ = false;
}

bool BotBrain::set_route(const Route& route) {
    if (route.count == 0) return false;
    route_ = route;
    behavior_ = BotBehavior::Route;
    restart();
    return true;
}

void BotBrain::set_goto(Vec3 target, std::string_view name) {
    Route r;
    r.name.assign(name);
    r.count = 1;
    r.points[0].pos = target;
    r.points[0].radius = 24.0f;
    r.points[0].flags = kRouteRun | kRoutePrecise;
    set_route(r);
}

UserCmd BotBrain::think_use(const GameWorld& world, const PlayerComponent& p) {
    UserCmd c = base_cmd(world, 0.0f, yaw_);
    c.buttons = kButtonUse;
    // Planting needs the Rift Seed in hand: select it first, press use from the next tick.
    for (u32 i = 0; i < p.inventory_count; ++i) {
        if (world.items().at(p.inventory[i]).slot != ItemSlot::Objective) continue;
        if (p.held_index != i) {
            c.item_select = static_cast<u8>(i + 1);
            c.buttons = 0;
        }
        break;
    }
    jump_was_held_ = false;
    return c;
}

void BotBrain::restart() {
    waypoint_ = 0;
    from_previous_ = false;
    lap_start_ = 0;
    joining_ = false;
    join_check_tick_ = 0;
    finished_ = false;
    want_jump_ = false;
    window_start_tick_ = 0;
    window_best_dist_ = 1e30f;
    waypoint_start_tick_ = 0;
    last_progress_tick_ = 0;
    run_until_tick_ = 0;
    have_last_pos_ = false;
    stats_ = BotStats{};
    // Not 0: a route set in the middle of a match (bot_goto) would count the time since tick 0 as
    // "no progress" and skip its first waypoint at once.
    restart_windows_ = true;
}

UserCmd BotBrain::base_cmd(const GameWorld& world, f32 pitch, f32 yaw) {
    UserCmd c{};
    c.command_number = ++command_number_;
    c.tick = world.tick();
    usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    c.interp_ticks = 2;
    yaw_ = yaw;
    return c;
}

void BotBrain::track(const PlayerComponent& p) {
    const Vec3 pos = p.pm.origin;
    if (have_last_pos_) {
        const f32 d = dist2d(last_pos_, pos);
        if (d < 64.0f) stats_.distance += d;  // teleports do not count
    }
    last_pos_ = pos;
    have_last_pos_ = true;
    const f32 speed = grim::length2d(p.pm.velocity);
    if (speed > stats_.max_speed) stats_.max_speed = speed;
    if (pmove_on_ground(p.pm)) {
        ++stats_.ground_ticks;
    } else {
        ++stats_.air_ticks;
    }
}

UserCmd BotBrain::think(const GameWorld& world, u32 slot) {
    const PlayerComponent* p = world.player(slot);
    if (!p || !p->alive) {
        jump_was_held_ = false;
        return base_cmd(world, 0.0f, yaw_);
    }
    if (p->spawn_tick != seen_spawn_tick_) {
        // (Re)spawned: a route starts over from its first point (a looping
        // route joins at the nearest point the bot can see from its spawn).
        seen_spawn_tick_ = p->spawn_tick;
        if (behavior_ == BotBehavior::Route) {
            waypoint_ = 0;
            joining_ = false;
            from_previous_ = false;
            if (route_.loop) {
                const i32 j = join_waypoint(world, *p);
                if (j >= 0) {
                    waypoint_ = static_cast<u32>(j);
                    grim::log_debug("bot: slot %u joins route '%s' at waypoint %u", slot, route_.name.c_str(),
                                    waypoint_);
                } else {
                    // No route point in sight: wander until one is.
                    joining_ = true;
                    join_check_tick_ = world.tick() + kJoinRetryTicks;
                }
            }
            lap_start_ = waypoint_;
            finished_ = false;
            want_jump_ = false;
            run_until_tick_ = 0;
        }
    }
    if (p->forced_angles_seq != spawn_seq_ || restart_windows_) {
        // Spawned or teleported (face where the server put us), or a new route: restart the progress windows.
        if (p->forced_angles_seq != spawn_seq_) yaw_ = p->forced_angles.yaw;
        spawn_seq_ = p->forced_angles_seq;
        restart_windows_ = false;
        window_start_tick_ = world.tick();
        window_best_dist_ = 1e30f;
        waypoint_start_tick_ = world.tick();
        last_progress_tick_ = world.tick();
        have_last_pos_ = false;
    }
    track(*p);
    if (use_) return think_use(world, *p);
    switch (behavior_) {
        case BotBehavior::Route:
            if (joining_ && world.tick() >= join_check_tick_) {
                join_check_tick_ = world.tick() + kJoinRetryTicks;
                const i32 j = join_waypoint(world, *p);
                if (j >= 0) {
                    grim::log_debug("bot: slot %u found route '%s' at waypoint %d", slot, route_.name.c_str(), j);
                    joining_ = false;
                    waypoint_ = lap_start_ = static_cast<u32>(j);
                    waypoint_start_tick_ = last_progress_tick_ = window_start_tick_ = world.tick();
                    window_best_dist_ = 1e30f;
                    run_until_tick_ = 0;
                }
            }
            if (joining_) return think_wander(world, slot, *p);
            return think_route(world, slot, *p);
        case BotBehavior::Wander: return think_wander(world, slot, *p);
        case BotBehavior::Idle: break;
    }
    jump_was_held_ = false;
    return base_cmd(world, 0.0f, yaw_);
}

i32 BotBrain::join_waypoint(const GameWorld& world, const PlayerComponent& p) const {
    const Vec3 mins = pmove_hull_mins(p.pm);
    const Vec3 maxs = pmove_hull_maxs(p.pm);
    const f32 feet = pmove_feet_z(p.pm);
    i32 best = -1;
    f32 best_dist = 1e30f;
    for (u32 i = 0; i < route_.count; ++i) {
        const RoutePoint& rp = route_.points[i];
        const f32 dz = rp.pos.z - feet;
        if (dz > kJoinMaxRise || dz < -kJoinMaxDrop) continue;  // another floor
        const f32 d = grim::length(rp.pos - Vec3(p.pm.origin.x, p.pm.origin.y, feet));
        if (d >= best_dist) continue;
        const Vec3 target(rp.pos.x, rp.pos.y, rp.pos.z - mins.z + 1.0f);  // hull centre above the point
        const grim::TraceResult tr =
            world.collision().trace(p.pm.origin, target, mins, maxs, grim::gbsp::kMaskPlayerSolid);
        if (tr.start_solid || tr.hit()) continue;
        best = static_cast<i32>(i);
        best_dist = d;
    }
    return best;
}

UserCmd BotBrain::think_route(const GameWorld& world, u32 slot, const PlayerComponent& p) {
    const u32 tick = world.tick();
    if (finished_) {
        jump_was_held_ = false;
        return base_cmd(world, 0.0f, yaw_);
    }
    const Vec3 pos = p.pm.origin;
    const f32 feet = pmove_feet_z(p.pm);

    // Advance past every waypoint reached (or overshot along its segment).
    for (u32 guard = 0; guard < 4; ++guard) {
        const RoutePoint& target = route_.points[waypoint_];
        const f32 dist = dist2d(pos, target.pos);
        const f32 dz = feet - target.pos.z;
        bool reached = dist <= target.radius && dz > -48.0f && dz < 96.0f;
        if (!reached && waypoint_ > 0 && from_previous_ && dz > -48.0f && dz < 96.0f) {
            const RoutePoint& prev = route_.points[waypoint_ - 1];
            const f32 sx = target.pos.x - prev.pos.x;
            const f32 sy = target.pos.y - prev.pos.y;
            const f32 len2 = sx * sx + sy * sy;
            if (len2 > 1.0f) {
                const f32 t = ((pos.x - prev.pos.x) * sx + (pos.y - prev.pos.y) * sy) / len2;
                const f32 lateral =
                    grim::abs((pos.x - prev.pos.x) * sy - (pos.y - prev.pos.y) * sx) / grim::det_sqrt(len2);
                reached = t >= 1.0f && lateral <= target.radius * 1.5f;
            }
        }
        if (!reached && tick - last_progress_tick_ >= kSkipTicks) {
            ++stats_.skipped_waypoints;
            game_log(world, grim::LogLevel::Warn,
                     "bot: slot %u: no progress toward waypoint %u of route '%s' for %u "
                     "ticks, skipping it",
                     slot, waypoint_, route_.name.c_str(), kSkipTicks);
            reached = true;
        } else if (reached) {
            ++stats_.waypoints_reached;
            grim::log_debug("bot: tick %u reached waypoint %u of '%s' at %.0f %.0f %.0f (speed %.0f)", tick, waypoint_,
                            route_.name.c_str(), static_cast<double>(pos.x), static_cast<double>(pos.y),
                            static_cast<double>(feet), static_cast<double>(grim::length2d(p.pm.velocity)));
        }
        if (!reached) break;
        if (target.flags & kRouteJump) want_jump_ = true;
        waypoint_start_tick_ = tick;
        last_progress_tick_ = tick;
        window_start_tick_ = tick;
        window_best_dist_ = 1e30f;
        ++waypoint_;
        from_previous_ = true;
        if (waypoint_ >= route_.count) {
            if (!route_.loop) {
                finished_ = true;
                waypoint_ = route_.count - 1;
                jump_was_held_ = false;
                return base_cmd(world, 0.0f, yaw_);
            }
            waypoint_ = 0;
        }
        if (waypoint_ == lap_start_) ++stats_.laps;  // back where this pass of the loop began
    }

    const RoutePoint& target = route_.points[waypoint_];
    const f32 dist = dist2d(pos, target.pos);
    const f32 heading = yaw_to(pos, target.pos);

    // Progress tracking: no 24 units of progress within 1 s = stuck.
    if (dist < window_best_dist_ - kStuckProgress || window_best_dist_ >= 1e29f) {
        window_best_dist_ = dist;
        window_start_tick_ = tick;
        last_progress_tick_ = tick;
    } else if (tick - window_start_tick_ >= kStuckCheckTicks) {
        ++stats_.stuck_events;
        grim::log_debug("bot: tick %u stuck toward waypoint %u of '%s' at %.0f %.0f %.0f", tick, waypoint_,
                        route_.name.c_str(), static_cast<double>(pos.x), static_cast<double>(pos.y),
                        static_cast<double>(feet));
        run_until_tick_ = tick + kRunAfterStuckTicks;
        window_start_tick_ = tick;
        window_best_dist_ = dist;
        want_jump_ = true;  // try to hop over whatever blocks us
    }

    const bool point_runs = (target.flags & (kRouteRun | kRouteWalk | kRoutePrecise)) != 0;
    const bool hop_ok = !point_runs && tick >= run_until_tick_ && dist >= kMinHopDistance * 0.5f;
    const f32 speed = grim::length2d(p.pm.velocity);
    const f32 vel_yaw = speed > 1.0f ? yaw_to(Vec3(), p.pm.velocity) : heading;

    // Item: hold the route's item (default: the dagger, the fastest).
    const std::string_view want_item = route_.item.empty() ? std::string_view("dagger") : route_.item.view();
    u8 item_select = 0;
    for (u32 i = 0; i < p.inventory_count; ++i) {
        if (world.items().at(p.inventory[i]).name.view() == want_item) {
            if (p.held_index != i) item_select = static_cast<u8>(i + 1);
            break;
        }
    }

    f32 yaw = heading;
    f32 pitch = 0.0f;
    i8 forward = 127;
    i8 side = 0;
    i8 up = 0;
    u16 buttons = 0;
    bool jump = false;

    if (p.pm.flags & kPmOnLadder) {
        // Climb toward the point: look up when it is above, down when below.
        pitch = target.pos.z > feet + 8.0f ? -45.0f : (target.pos.z < feet - 8.0f ? 60.0f : 0.0f);
    } else if (p.pm.water_level >= 2) {
        pitch = target.pos.z > feet + 8.0f ? -30.0f : 0.0f;
        if (target.pos.z > feet + 8.0f) jump = true;
    } else if (pmove_on_ground(p.pm)) {
        const f32 err = grim::abs(grim::angle_normalize180(heading - vel_yaw));
        // A route jump, or a bunny-hop when fast and heading along the velocity.
        if (want_jump_ || (hop_ok && speed >= kMinHopSpeed && err < 30.0f)) jump = true;
        if (target.flags & kRouteWalk) buttons |= kButtonWalk;
    } else {
        // Airborne.
        if (hop_ok && speed > 30.0f) {
            const f32 delta = grim::angle_normalize180(heading - vel_yaw);
            if (grim::abs(delta) > 100.0f) {
                yaw = heading;  // heading away from the point: brake with forward air control
            } else {
                yaw = vel_yaw;
                forward = 0;
                side = delta >= 0.0f ? static_cast<i8>(-127) : static_cast<i8>(127);
            }
        }
        if (target.flags & kRouteCrouch) buttons |= kButtonDuck;
    }
    if (jump && jump_was_held_) jump = false;  // a new press needs a release first
    if (jump) {
        buttons |= kButtonJump;
        ++stats_.jumps;
        want_jump_ = false;
    }
    jump_was_held_ = jump;
    UserCmd c = base_cmd(world, pitch, yaw);
    c.forward = forward;
    c.side = side;
    c.up = up;
    c.buttons = buttons;
    c.item_select = item_select;
    return c;
}

UserCmd BotBrain::think_wander(const GameWorld& world, u32 slot, const PlayerComponent& p) {
    const u32 tick = world.tick();
    if (tick >= wander_next_tick_) {
        grim::Rng rng = grim::rng_stream(seed_, slot, wander_decisions_++);
        if (wander_decisions_ == 1) wander_yaw_ = yaw_;
        wander_yaw_ = grim::angle_normalize180(wander_yaw_ + rng.range_f32(-120.0f, 120.0f));
        wander_side_ = static_cast<i8>(rng.range_i32(-1, 1) * 127);
        wander_next_tick_ = tick + static_cast<u32>(rng.range_i32(32, 128));
        want_jump_ = rng.next_f32() < 0.25f;
    }
    const f32 speed = grim::length2d(p.pm.velocity);
    if (pmove_on_ground(p.pm) && speed < 40.0f) {
        if (++slow_ticks_ > 32) {
            wander_yaw_ = grim::angle_normalize180(wander_yaw_ + 180.0f);
            slow_ticks_ = 0;
            ++stats_.stuck_events;
        }
    } else {
        slow_ticks_ = 0;
    }
    bool jump = want_jump_ && pmove_on_ground(p.pm) && !jump_was_held_;
    if (jump) {
        want_jump_ = false;
        ++stats_.jumps;
    }
    jump_was_held_ = jump;
    UserCmd c = base_cmd(world, 0.0f, wander_yaw_);
    c.forward = 127;
    c.side = static_cast<i8>(wander_side_ / 2);
    c.buttons = jump ? static_cast<u16>(kButtonJump) : static_cast<u16>(0);
    return c;
}

}  // namespace game

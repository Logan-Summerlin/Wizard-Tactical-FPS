// Client-side player simulation for prediction (see cl_predict.h).
//
// predict_player_cmd mirrors the parts of GameWorld::run_player_cmd /
// run_movers that change the predicted PlayerState. Keep them in sync: the
// netsim test (tests/unit/netsim) fails with prediction errors when they
// diverge.
#include "game/client_net/cl_predict.h"

#include <cmath>

#include "engine/core/math.h"
#include "game/shared/entity.h"
#include "game/shared/mover_push.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kNoclipSpeed = 640.0f;  // GameWorld noclip_move
constexpr f32 kNoclipWalkSpeed = 200.0f;
constexpr f32 kItemDeploySeconds = 0.5f;  // GameWorld::select_item
constexpr f32 kCharacterMargin = 24.0f;   // proximity margin around other hulls
constexpr f32 kMoverMargin = 4.0f;

bool overlap(const grim::Bounds& a, const grim::Bounds& b) {
    return a.mins.x <= b.maxs.x && a.maxs.x >= b.mins.x && a.mins.y <= b.maxs.y && a.maxs.y >= b.mins.y &&
           a.mins.z <= b.maxs.z && a.maxs.z >= b.mins.z;
}

grim::Bounds hull_bounds(const PmoveState& pm) {
    return grim::Bounds(pm.origin + pmove_hull_mins(pm), pm.origin + pmove_hull_maxs(pm));
}

grim::Bounds merge(const grim::Bounds& a, const grim::Bounds& b) {
    return grim::Bounds(
        Vec3(grim::min(a.mins.x, b.mins.x), grim::min(a.mins.y, b.mins.y), grim::min(a.mins.z, b.mins.z)),
        Vec3(grim::max(a.maxs.x, b.maxs.x), grim::max(a.maxs.y, b.maxs.y), grim::max(a.maxs.z, b.maxs.z)));
}

// GameWorld::select_item for the predicted state. `last_held` is not
// replicated, so "last item" selections are not predicted.
bool predict_select_item(PlayerState& ps, u8 item_select, u32 tick, const PredictParams& params) {
    if (!ps.alive || ps.inventory_count == 0 || item_select == 0) return false;
    const u32 count = ps.inventory_count > kMaxInventory ? kMaxInventory : ps.inventory_count;
    const u32 held = ps.held_index < count ? ps.held_index : 0;
    u32 index = 0xFFu;
    if (item_select == 0xFF) {
        index = (held + 1) % count;
    } else if (item_select == 0xFE) {
        index = (held + count - 1) % count;
    } else if (item_select >= 1 && item_select <= kMaxInventory) {
        index = item_select - 1u;
    }
    if (index >= count || index == ps.held_index) return false;
    ps.held_index = static_cast<u8>(index);
    ps.item_switch_tick = tick + seconds_to_ticks(kItemDeploySeconds);
    const u32 id_plus_one = ps.inventory[index];
    if (id_plus_one >= 1 && id_plus_one - 1 < params.item_count && params.item_speeds) {
        ps.item_move_speed = params.item_speeds[id_plus_one - 1];
    }
    return true;
}

}  // namespace

// ---- PredictionWorld --------------------------------------------------------------------------------------

Vec3 PredictionWorld::mover_offset_at(const Mover& m, u32 tick) const {
    if (!m.moving) return m.tr.base;
    // GameWorld run_mover: during tick T the mover is at
    // from + (to - from) * k / n with k = T - start + 1, clamped to `to`.
    const u32 n = m.tr.duration > 0 ? m.tr.duration : 1u;
    const Vec3 span = m.tr.delta * (static_cast<f32>(n) / static_cast<f32>(grim::kTickRate));
    if (tick < m.tr.start_tick) return m.tr.base;
    const u32 k = tick - m.tr.start_tick + 1;
    if (k >= n) return m.tr.base + span;
    return m.tr.base + span * (static_cast<f32>(k) / static_cast<f32>(n));
}

void PredictionWorld::prepare(grim::Span<const SnapshotEntity> entities, u32 own_number, u32 snapshot_tick) {
    box_count_ = 0;
    active_box_count_ = 0;
    mover_count_ = 0;
    snapshot_tick_ = snapshot_tick;
    const u32 models = collision_ ? collision_->model_count() : 0;
    for (const SnapshotEntity& e : entities) {
        const EntityState& s = e.state;
        const EntityType type = static_cast<EntityType>(s.type);
        const bool boxed = type == EntityType::Player || type == EntityType::Dummy || type == EntityType::Minion ||
                           type == EntityType::Barrier;
        if (boxed && s.solid == static_cast<u8>(SolidKind::Box) && e.number != own_number &&
            !(s.effect_bits & (kEfDead | kEfNoclip)) && box_count_ < kMaxBoxes) {
            PmoveBox& b = boxes_[box_count_];
            b.mins = s.origin + Vec3(s.mins[0], s.mins[1], s.mins[2]);
            b.maxs = s.origin + Vec3(s.maxs[0], s.maxs[1], s.maxs[2]);
            b.contents = grim::gbsp::kContentsSolid;
            box_velocity_[box_count_] = s.velocity;
            box_base_[box_count_] = b;
            // run_tick moves dummies, then players in slot (= entity number)
            // order: a player after us is still where the previous tick left it.
            box_after_[box_count_] = type == EntityType::Player && e.number > own_number ? 1 : 0;
            ++box_count_;
            active_box_count_ = box_count_;
            continue;
        }
        if (s.brush_model < 1 || static_cast<u32>(s.brush_model) >= models) continue;
        const u32 model = static_cast<u32>(s.brush_model);
        const bool solid = s.solid == static_cast<u8>(SolidKind::BrushModel);
        collision_->set_model_solid(model, solid);
        if (!solid || mover_count_ >= kMaxMovers) continue;
        Mover& m = movers_[mover_count_++];
        m.model = s.brush_model;
        m.tr = s.pos;
        m.moving = s.pos.type == TrajectoryType::LinearStop;
        if (!m.moving) {
            m.tr.type = TrajectoryType::Stationary;
            m.tr.base = s.pos.base;  // exact (Float field) resting offset
        }
        // The snapshot shows the state after server tick snapshot_tick - 1.
        m.offset = snapshot_tick > 0 ? mover_offset_at(m, snapshot_tick - 1) : m.tr.base;
        if (type != EntityType::Mover) m.moving = false;
        collision_->set_model_origin(model, m.offset);
    }
}

bool PredictionWorld::advance_movers(u32 tick, PmoveState& pm) {
    // Other characters continue at their replicated velocity. The snapshot
    // shows them after tick snapshot_tick - 1; during tick `tick` a character
    // that moves before us is at its position after `tick`, one that moves
    // after us at its position after `tick - 1`.
    const u32 base_tick = snapshot_tick_ > 0 ? snapshot_tick_ - 1 : 0;
    const u32 ahead = tick > base_tick ? tick - base_tick : 0;
    for (u32 i = 0; i < box_count_; ++i) {
        u32 n = ahead > box_after_[i] ? ahead - box_after_[i] : 0;
        if (n > kMaxBoxExtrapolateTicks) n = kMaxBoxExtrapolateTicks;
        const f32 dt = static_cast<f32>(n) * grim::kTickSecondsF;
        const Vec3 d(box_velocity_[i].x * dt, box_velocity_[i].y * dt, 0.0f);
        boxes_[i] = box_base_[i];
        boxes_[i].mins = box_base_[i].mins + d;
        boxes_[i].maxs = box_base_[i].maxs + d;
    }
    active_box_count_ = box_count_;
    bool pushed = false;
    for (u32 i = 0; i < mover_count_; ++i) {
        Mover& m = movers_[i];
        if (!m.moving) continue;
        const Vec3 next = mover_offset_at(m, tick);
        const Vec3 d = next - m.offset;
        if (d.x == 0.0f && d.y == 0.0f && d.z == 0.0f) continue;
        const Vec3 rider_d = mover_rider_delta(m.offset, next);  // as push_mover (mover_push.h)
        collision_->set_model_origin(static_cast<u32>(m.model), next);
        m.offset = next;
        // push_mover: riders and overlapping players move with the mover.
        const Vec3 mins = pmove_hull_mins(pm);
        const Vec3 maxs = pmove_hull_maxs(pm);
        const bool rider = pmove_on_ground(pm) && pm.ground_model == m.model;
        bool hit = rider;
        if (!rider) {
            const grim::TraceResult t = collision_->trace_model(static_cast<u32>(m.model), pm.origin, pm.origin, mins,
                                                                maxs, grim::gbsp::kMaskPlayerSolid);
            hit = t.start_solid || t.all_solid;
        }
        if (hit) {
            pm.origin += rider ? rider_d : d;
            pushed = true;
        }
    }
    return pushed;
}

void PredictionWorld::fit_boxes(const PmoveState& pm) {
    const Vec3 hmins = pm.origin + pmove_hull_mins(pm);
    const Vec3 hmaxs = pm.origin + pmove_hull_maxs(pm);
    u32 n = 0;
    for (u32 i = 0; i < active_box_count_; ++i) {
        PmoveBox b = boxes_[i];
        const bool overlap = hmins.x < b.maxs.x && hmaxs.x > b.mins.x && hmins.y < b.maxs.y && hmaxs.y > b.mins.y &&
                             hmins.z < b.maxs.z && hmaxs.z > b.mins.z;
        if (overlap) {
            // Penetration if the box face on each side is moved back to the hull.
            f32 best = 1e30f;
            usize axis = 0;
            bool low_face = true;  // true: raise b.mins[axis] to hmaxs[axis]
            for (usize k = 0; k < 3; ++k) {
                const f32 into_low = hmaxs[k] - b.mins[k];
                const f32 into_high = b.maxs[k] - hmins[k];
                if (into_low < best) {
                    best = into_low;
                    axis = k;
                    low_face = true;
                }
                if (into_high < best) {
                    best = into_high;
                    axis = k;
                    low_face = false;
                }
            }
            if (low_face) {
                b.mins[axis] = hmaxs[axis];
            } else {
                b.maxs[axis] = hmins[axis];
            }
            if (!(b.maxs[axis] > b.mins[axis])) continue;  // nothing left
        }
        boxes_[n++] = b;
    }
    active_box_count_ = n;
}

u8 PredictionWorld::proximity_flags(const PmoveState& from, const PmoveState& to, u32 tick) const {
    u8 flags = 0;
    const grim::Bounds hull = merge(hull_bounds(from), hull_bounds(to));
    const f32 lead = static_cast<f32>(tick >= snapshot_tick_ ? tick - snapshot_tick_ + 1 : 1);
    for (u32 i = 0; i < box_count_; ++i) {
        const f32 margin = kCharacterMargin + grim::length(box_velocity_[i]) * lead * grim::kTickSecondsF;
        // The hull as of the snapshot, grown by how far it can have moved since.
        const grim::Bounds b(box_base_[i].mins - Vec3(margin), box_base_[i].maxs + Vec3(margin));
        if (overlap(hull, b)) {
            flags |= kPredNearCharacter;
            break;
        }
    }
    if (to.ground_model <= -2 || from.ground_model <= -2) flags |= kPredNearCharacter;
    if (collision_) {
        const grim::Bounds near(hull.mins - Vec3(kMoverMargin), hull.maxs + Vec3(kMoverMargin));
        for (u32 i = 0; i < mover_count_; ++i) {
            const Mover& m = movers_[i];
            if (to.ground_model == m.model || from.ground_model == m.model) {
                flags |= kPredNearMover;
                break;
            }
            const grim::Bounds mb = collision_->model_world_bounds(static_cast<u32>(m.model));
            if (overlap(near, mb)) {
                flags |= kPredNearMover;
                break;
            }
        }
    }
    return flags;
}

// ---- Player simulation ---------------------------------------------------------------------------------------

void predict_noclip_move(PmoveState& pm, const UserCmd& cmd) {
    Vec3 fwd, right;
    grim::angle_vectors(usercmd_angles(cmd), &fwd, &right, nullptr);
    const f32 fm = static_cast<f32>(cmd.forward) / 127.0f;
    const f32 sm = static_cast<f32>(cmd.side) / 127.0f;
    f32 um = static_cast<f32>(cmd.up) / 127.0f;
    if (cmd.buttons & kButtonJump) um = 1.0f;
    if (cmd.buttons & kButtonDuck) um = -1.0f;
    Vec3 wish = fwd * fm + right * sm + Vec3(0.0f, 0.0f, um);
    const f32 len = grim::length(wish);
    if (len > 1.0f) wish = wish / len;
    const f32 speed = (cmd.buttons & kButtonWalk) ? kNoclipWalkSpeed : kNoclipSpeed;
    pm.velocity = wish * speed;
    Vec3 o = pm.origin + pm.velocity * grim::kTickSecondsF;
    o.x = grim::clamp(o.x, -65536.0f, 65536.0f);
    o.y = grim::clamp(o.y, -65536.0f, 65536.0f);
    o.z = grim::clamp(o.z, -65536.0f, 65536.0f);
    pm.origin = o;
    pm.flags &= ~static_cast<u32>(kPmOnGround | kPmOnLadder | kPmWaterJump | kPmStuck);
    pm.ground_model = -1;
    pm.ground_brush = -1;
    pm.air_ticks = 0;
    pm.fall_speed = 0.0f;
}

u8 predict_player_cmd(PlayerState& ps, const UserCmd& cmd_in, u32 exec_tick, PredictionWorld& world,
                      const PredictParams& params, PmoveEvents* events) {
    if (events) events->clear();
    UserCmd cmd = cmd_in;
    usercmd_sanitize(cmd);
    usercmd_apply_mode_flags(cmd, ps.mode_flags);  // as GameWorld::run_player_cmd does
    u8 flags = 0;
    const bool noclip = (ps.flags & kEntNoclip) != 0;
    PmoveState scratch = ps.pm;
    // Movers run before players in the server tick; dead and noclip players are not pushed.
    if (ps.alive && !noclip) {
        if (world.advance_movers(exec_tick, ps.pm)) flags |= kPredNearMover;
    } else {
        world.advance_movers(exec_tick, scratch);
    }
    ps.command_number = cmd.command_number;
    if (!ps.alive) return static_cast<u8>(flags | kPredDead);
    const PmoveState before = ps.pm;
    if (cmd.item_select) {
        flags |= kPredItemSwitch;
        predict_select_item(ps, cmd.item_select, exec_tick, params);
    }
    if (noclip) {
        predict_noclip_move(ps.pm, cmd);
    } else if (world.collision()) {
        world.fit_boxes(ps.pm);
        CollisionPmoveWorld pw(world.collision());
        pw.set_boxes(world.boxes());
        PmoveInput in;
        in.cmd = &cmd;
        in.max_speed = ps.item_move_speed;
        in.speed_scale = ps.speed_scale;
        in.no_jump = status_active(ps.status_end_tick, kStatusGrounded, exec_tick);
        PmoveEvents ev;
        pmove_run(ps.pm, in, *params.move_vars, pw, &ev);
        if (ev.has(kPmEvFallDamage) && params.rules && params.rules->fall_damage && !(ps.flags & kEntGod)) {
            flags |= kPredFallDamage;
            if (ev.fall_lethal) {
                ps.alive = 0;
                ps.health = 0;
            } else {
                const f32 health = static_cast<f32>(ps.health) - ev.fall_damage;
                if (health <= 0.0f) {
                    ps.alive = 0;
                    ps.health = 0;
                } else {
                    ps.health = static_cast<i16>(std::ceil(health));
                    pmove_apply_tag(ps.pm, *params.move_vars);
                }
            }
        }
        if (events) *events = ev;
    }
    ps.view_height = ps.pm.view_offset;
    flags |= world.proximity_flags(before, ps.pm, exec_tick);
    return flags;
}

}  // namespace game

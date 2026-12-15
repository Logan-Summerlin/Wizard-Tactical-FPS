// Brush movers: func_door, func_plat, func_portcullis (docs/design/game.md 5.6).
//
// Movers translate their collision model (CollisionWorld::set_model_origin).
// Each move is a straight line from move_from to move_to over move_ticks
// whole ticks, evaluated from the tick count (no accumulation drift), which is
// also the LinearStop trajectory replicated to clients.
//
// Pushing (behaviour described in docs/design/game.md, implemented from that
// description): when a mover steps by `delta`, every alive player standing on
// it (pmove ground_model == the mover's model) or overlapping its new pose is
// moved by the same delta, in slot order. If any pushed player would end up
// inside solid, the step is undone for everyone and the mover is blocked:
// the blocker takes the mover's crush damage ("dmg" per tick), doors with
// wait >= 0 and plats reverse, doors with wait -1 and portcullises keep
// pushing until the way is clear.
#include "engine/core/log.h"
#include "game/server/gw_internal.h"
#include "game/shared/mover_push.h"

namespace game {

namespace {

constexpr u32 kPlatRiderHoldTicks = 64;  // a ridden plat stays up at least this long after the last touch

MoverComponent* mover_of(GameWorld& w, EntityHandle h) { return w.entity(h) ? w.movers().get(h.index()) : nullptr; }

// Moves the model to `new_offset`, pushing players. False (and nothing
// moved) when a player would be pushed into solid; *blocker names it.
bool push_mover(GameWorld& w, u32 index, MoverComponent& m, Vec3 new_offset, EntityHandle* blocker) {
    EntityCore& e = w.entities().at(index);
    const i32 model = e.brush_model;
    const Vec3 delta = new_offset - m.offset;
    if (model < 0 || (delta.x == 0.0f && delta.y == 0.0f && delta.z == 0.0f)) return true;
    const Vec3 rider_delta = mover_rider_delta(m.offset, new_offset);  // drift-free (mover_push.h)
    grim::CollisionWorld& col = w.collision();
    col.set_model_origin(static_cast<u32>(model), new_offset);

    struct Moved {
        u32 slot;
        Vec3 origin;
    };
    Moved moved[kMaxPlayers];
    u32 count = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p || !p->alive || (p->cheats & kEntNoclip)) continue;
        const Vec3 mins = pmove_hull_mins(p->pm);
        const Vec3 maxs = pmove_hull_maxs(p->pm);
        const bool rider = pmove_on_ground(p->pm) && p->pm.ground_model == model;
        bool overlap = false;
        if (!rider) {
            const grim::TraceResult t = col.trace_model(static_cast<u32>(model), p->pm.origin, p->pm.origin, mins, maxs,
                                                        grim::gbsp::kMaskPlayerSolid);
            overlap = t.start_solid || t.all_solid;
        }
        if (!rider && !overlap) continue;
        moved[count++] = Moved{slot, p->pm.origin};
        p->pm.origin += rider ? rider_delta : delta;
        const grim::TraceResult t = col.trace(p->pm.origin, p->pm.origin, mins, maxs, grim::gbsp::kMaskPlayerSolid);
        if (t.start_solid || t.all_solid) {
            *blocker = w.player_handle(slot);
            for (u32 k = 0; k < count; ++k) w.player(moved[k].slot)->pm.origin = moved[k].origin;
            col.set_model_origin(static_cast<u32>(model), m.offset);
            return false;
        }
    }
    for (u32 k = 0; k < count; ++k) {
        EntityCore& pe = w.entities().at(GameWorld::player_entity_index(moved[k].slot));
        pe.origin = w.player(moved[k].slot)->pm.origin;
    }
    WorldAccess::stats(w).pushes += count;
    return true;
}

void arrive(GameWorld& w, u32 index, MoverComponent& m) {
    EntityCore& e = w.entities().at(index);
    const EntityHandle h = w.entities().handle_of(index);
    const bool opened = m.state == MoverState::Opening;
    m.state = opened ? MoverState::Open : MoverState::Closed;
    m.offset = m.move_to;
    m.blocked_ticks = 0;
    e.velocity = Vec3();
    e.loop_sound = 0;
    e.effect_bits &= static_cast<u16>(~kEfMoving);
    if (GameEvent* ev = w.push_event(GameEventType::MoverStop, h)) {
        ev->id = m.stop_sound;
        ev->position = e.abs_bounds().center();
    }
    m.return_tick = 0;
    if (opened && m.wait >= 0.0f && !m.toggle) {
        const u32 wait = seconds_to_ticks(m.wait);
        m.return_tick = w.tick() + (wait > 0 ? wait : 1);
    }
}

// Applies `fn` to every door of the link ring of `h` (just `h` when unlinked).
template <typename Fn>
void for_ring(GameWorld& w, EntityHandle h, Fn&& fn) {
    EntityHandle cur = h;
    for (u32 guard = 0; guard < kMaxMovers; ++guard) {
        MoverComponent* m = mover_of(w, cur);
        if (!m) return;
        fn(cur.index(), *m);
        cur = m->link_next;
        if (!cur || cur == h) return;
    }
}

void door_fire(GameWorld& w, EntityHandle self, EntityHandle activator) {
    MoverComponent* m = mover_of(w, self);
    if (!m) return;
    const bool close = m->toggle && (m->state == MoverState::Open || m->state == MoverState::Opening);
    for_ring(w, self, [&](u32 index, MoverComponent& dm) {
        if (close) {
            if (dm.state == MoverState::Open || dm.state == MoverState::Opening) {
                WorldAccess::start_move(w, index, dm, MoverState::Closing, activator);
            }
        } else if (dm.state == MoverState::Closed || dm.state == MoverState::Closing) {
            WorldAccess::start_move(w, index, dm, MoverState::Opening, activator);
        } else if (dm.state == MoverState::Open && dm.return_tick != 0) {
            // Touched/used while open: stay open for another wait period.
            const u32 wait = seconds_to_ticks(dm.wait);
            const u32 hold = w.tick() + (wait > 0 ? wait : 1);
            if (hold > dm.return_tick) dm.return_tick = hold;
        }
    });
}

}  // namespace

void WorldAccess::start_move(GameWorld& w, u32 index, MoverComponent& m, MoverState state, EntityHandle activator) {
    EntityCore& e = w.entities().at(index);
    const bool was_moving = m.state == MoverState::Opening || m.state == MoverState::Closing;
    m.state = state;
    m.move_from = m.offset;
    m.move_to = state == MoverState::Opening ? m.pos2 : m.pos1;
    m.move_start_tick = w.tick();
    const f32 dist = grim::length(m.move_to - m.move_from);
    const f32 ticks = dist / m.speed * static_cast<f32>(grim::kTickRate);
    u32 n = 1;
    if (ticks > 1.0f)
        n = ticks >= 1.0e6f ? 1000000u
                            : static_cast<u32>(ticks) + ((ticks > static_cast<f32>(static_cast<u32>(ticks))) ? 1u : 0u);
    m.move_ticks = n;
    m.activator = activator;
    m.return_tick = 0;
    e.loop_sound = m.move_sound;
    e.effect_bits |= kEfMoving;
    if (!was_moving) {
        if (GameEvent* ev = w.push_event(GameEventType::MoverStart, w.entities().handle_of(index))) {
            ev->other = activator;
            ev->id = m.move_sound;
            ev->position = e.abs_bounds().center();
        }
    }
}

void WorldAccess::run_mover(GameWorld& w, u32 index) {
    MoverComponent& m = *w.movers().get(index);
    EntityCore& e = w.entities().at(index);
    const u32 tick = w.tick();
    if (m.state == MoverState::Open && m.return_tick != 0 && tick >= m.return_tick) {
        start_move(w, index, m, MoverState::Closing, kNullEntity);
    } else if (m.state == MoverState::Closed && m.open_tick != 0 && tick >= m.open_tick) {
        m.open_tick = 0;
        start_move(w, index, m, MoverState::Opening, kNullEntity);
    }
    if (m.state != MoverState::Opening && m.state != MoverState::Closing) return;

    const u32 k = tick - m.move_start_tick + 1;
    Vec3 target = m.move_to;
    if (k < m.move_ticks) {
        const f32 f = static_cast<f32>(k) / static_cast<f32>(m.move_ticks);
        target = m.move_from + (m.move_to - m.move_from) * f;
    }
    EntityHandle blocker;
    if (!push_mover(w, index, m, target, &blocker)) {
        ++m.blocked_ticks;
        const EntityHandle self = w.entities().handle_of(index);
        if (m.dmg > 0.0f) {
            DamageInfo info;
            info.amount = m.dmg;
            info.inflictor = self;
            info.type = DamageType::Crush;
            info.flags = kDamageNoWard | kDamageNoKnockback | kDamageNoTag;
            w.apply_damage(blocker, info);
        }
        const bool reverse = m.kind == MoverKind::Plat || (m.kind == MoverKind::Door && m.wait >= 0.0f);
        if (reverse) {
            start_move(w, index, m, m.state == MoverState::Opening ? MoverState::Closing : MoverState::Opening,
                       blocker);
        } else {
            // Keep trying from the current position next tick.
            m.move_from = m.offset;
            m.move_start_tick = tick + 1;
            const f32 dist = grim::length(m.move_to - m.move_from);
            const f32 ticks = dist / m.speed * static_cast<f32>(grim::kTickRate);
            m.move_ticks = ticks > 1.0f ? static_cast<u32>(ticks) + 1u : 1u;
        }
        e.velocity = Vec3();
        return;
    }
    m.offset = target;
    e.origin = target;
    e.velocity = (m.move_to - m.move_from) * (static_cast<f32>(grim::kTickRate) / static_cast<f32>(m.move_ticks));
    if (k >= m.move_ticks) arrive(w, index, m);
}

void WorldAccess::door_touch(GameWorld& w, EntityHandle self, EntityHandle other) {
    MoverComponent* m = mover_of(w, self);
    if (!m || m->use_only || w.player_slot(other) < 0) return;
    door_fire(w, self, other);
}

void WorldAccess::door_use(GameWorld& w, EntityHandle self, EntityHandle activator) { door_fire(w, self, activator); }

void WorldAccess::mover_damaged(GameWorld& w, EntityHandle self, EntityHandle attacker) {
    MoverComponent* m = mover_of(w, self);
    if (m && m->kind == MoverKind::Door) door_fire(w, self, attacker);
}

void WorldAccess::plat_rider(GameWorld& w, EntityHandle self, EntityHandle other) {
    MoverComponent* m = mover_of(w, self);
    if (!m || w.player_slot(other) < 0) return;
    switch (m->state) {
        case MoverState::Closed: start_move(w, self.index(), *m, MoverState::Opening, other); break;
        case MoverState::Open: {
            const u32 hold = w.tick() + kPlatRiderHoldTicks;
            if (m->return_tick != 0 && hold > m->return_tick) m->return_tick = hold;
            break;
        }
        case MoverState::Closing:
            if (!m->low_trigger) start_move(w, self.index(), *m, MoverState::Opening, other);
            break;
        case MoverState::Opening: break;
    }
}

void WorldAccess::plat_use(GameWorld& w, EntityHandle self, EntityHandle activator) {
    MoverComponent* m = mover_of(w, self);
    if (m && (m->state == MoverState::Closed || m->state == MoverState::Closing)) {
        start_move(w, self.index(), *m, MoverState::Opening, activator);
    }
}

void WorldAccess::portcullis_use(GameWorld& w, EntityHandle self, EntityHandle activator) {
    MoverComponent* m = mover_of(w, self);
    if (m && (m->state == MoverState::Closed || m->state == MoverState::Closing)) {
        m->open_tick = 0;
        start_move(w, self.index(), *m, MoverState::Opening, activator);
    }
}

void WorldAccess::link_doors(GameWorld& w) {
    // Touching func_doors without spawnflag 4 move together (one ring per group).
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        MoverComponent* m = w.movers().get(i);
        if (m) m->link_next = w.entities().handle_of(i);
    }
    for (u32 i = 0; i < hw; ++i) {
        MoverComponent* a = w.movers().get(i);
        if (!a || a->kind != MoverKind::Door || (a->spawnflags & 4u)) continue;
        const grim::Bounds ba = w.entities().at(i).abs_bounds();
        for (u32 j = i + 1; j < hw; ++j) {
            MoverComponent* b = w.movers().get(j);
            if (!b || b->kind != MoverKind::Door || (b->spawnflags & 4u)) continue;
            const grim::Bounds bb = w.entities().at(j).abs_bounds();
            const bool touch = ba.mins.x <= bb.maxs.x + 1.0f && ba.maxs.x >= bb.mins.x - 1.0f &&
                               ba.mins.y <= bb.maxs.y + 1.0f && ba.maxs.y >= bb.mins.y - 1.0f &&
                               ba.mins.z <= bb.maxs.z + 1.0f && ba.maxs.z >= bb.mins.z - 1.0f;
            if (!touch) continue;
            // Already in the same ring?
            bool same = false;
            const EntityHandle hi = w.entities().handle_of(i);
            const EntityHandle hj = w.entities().handle_of(j);
            for_ring(w, hi, [&](u32 index, MoverComponent&) { same |= index == j; });
            if (same) continue;
            const EntityHandle ni = a->link_next;
            a->link_next = b->link_next;
            b->link_next = ni;
            GRIM_UNUSED(hj);
        }
    }
}

// ---- Public mover commands ----------------------------------------------------------------------

void GameWorld::mover_open(EntityHandle h, EntityHandle activator) {
    MoverComponent* m = mover_of(*this, h);
    if (m && (m->state == MoverState::Closed || m->state == MoverState::Closing)) {
        m->open_tick = 0;
        WorldAccess::start_move(*this, h.index(), *m, MoverState::Opening, activator);
    }
}

void GameWorld::mover_close(EntityHandle h, EntityHandle activator) {
    MoverComponent* m = mover_of(*this, h);
    if (m && (m->state == MoverState::Open || m->state == MoverState::Opening)) {
        WorldAccess::start_move(*this, h.index(), *m, MoverState::Closing, activator);
    }
}

}  // namespace game

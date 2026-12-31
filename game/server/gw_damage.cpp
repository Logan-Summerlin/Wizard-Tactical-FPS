// Damage model, death, knockback and gameplay traces.
#include <limits>

#include "engine/core/log.h"
#include "game/server/gw_internal.h"
#include "game/shared/status.h"

namespace game {

namespace {

bool is_character(const EntityCore& e) {
    return e.type == EntityType::Player || e.type == EntityType::Dummy || e.type == EntityType::Minion;
}

f32 distance_to_bounds(Vec3 p, const grim::Bounds& b) {
    const Vec3 c(grim::clamp(p.x, b.mins.x, b.maxs.x), grim::clamp(p.y, b.mins.y, b.maxs.y),
                 grim::clamp(p.z, b.mins.z, b.maxs.z));
    return grim::length(p - c);
}

// A func_breakable: spawnflag 1 only fire hurts it, 2 martial damage does not.
DamageResult damage_breakable(GameWorld& w, EntityHandle target, BreakableComponent& b, const DamageInfo& info) {
    DamageResult r;
    if (b.broken) return r;
    if ((b.spawnflags & 1u) && info.type != DamageType::Fire) return r;
    if ((b.spawnflags & 2u) && info.type == DamageType::Martial) return r;
    r.scaled = info.amount;
    r.to_health = info.amount;
    b.health -= info.amount;
    r.applied = true;
    if (b.health <= 0.0f || (info.flags & kDamageInstantKill)) {
        r.killed = true;
        WorldAccess::breakable_break(w, target, info.attacker);
    }
    WorldAccess::systems_damage(w, target, info, r);
    return r;
}

}  // namespace

// ---- Damage ----

DamageResult GameWorld::apply_damage(EntityHandle target, const DamageInfo& info_in) {
    DamageResult r;
    EntityCore* e = entities_.core(target);
    if (!e || e->has(kEntDead)) return r;
    DamageInfo info = info_in;
    if (!grim::is_finite(info.amount) || info.amount < 0.0f) info.amount = 0.0f;
    if (!grim::is_finite(info.knockback)) info.knockback = 0.0f;
    if (!grim::is_finite(info.self_damage_scale)) info.self_damage_scale = 1.0f;
    if (!is_finite(info.direction)) info.direction = Vec3();
    const u32 index = target.index();

    // Brush entities: movers with health open, breakables lose health.
    if (MoverComponent* m = movers_.get(index)) {
        if (!e->has(kEntDamageable) || m->health <= 0.0f) return r;
        WorldAccess::mover_damaged(*this, target, info.attacker);
        r.applied = true;
        return r;
    }
    if (BreakableComponent* b = breakables_.get(index)) return damage_breakable(*this, target, *b, info);
    if (BarrierComponent* b = barriers_.get(index)) return WorldAccess::damage_barrier(*this, target, *b, info);
    if (!is_character(*e) || !e->has(kEntDamageable)) return r;

    PlayerComponent* p = players_.get(index);
    DummyComponent* d = dummies_.get(index);
    MinionComponent* mn = minions_.get(index);
    if (!p && !d && !mn) return r;  // a character always has one of the three; never trust it blindly
    if (p && (!p->alive || p->health <= 0.0f)) return r;  // dead, or killed by a cast of this tick
    if (d && d->dead) return r;
    if (mn && mn->dead) return r;
    if (p && (p->cheats & kEntGod) && !(info.flags & kDamageIgnoreGod)) return r;

    const bool area = (info.flags & kDamageArea) != 0;
    const u8 group = area ? static_cast<u8>(kHitGeneric) : info.hit_group;
    f32 dmg = info.amount * hit_group_multiplier(group, info.headshot_mult);
    const bool self_hit = info.attacker.valid() && info.attacker == target;
    if (self_hit && !(info.flags & kDamageNoSelfScale)) dmg *= info.self_damage_scale;
    // A Hex Mark: more damage from every source while it lasts.
    if (p && status_active(p->status_end_tick, kStatusMarked, tick_)) dmg *= p->marked_damage_mult;
    bool friendly = false;
    if (!self_hit && info.attacker.valid()) {
        const EntityCore* a = entities_.core(info.attacker);
        if (a && a->type == EntityType::Player && e->team != kTeamNone && a->team == e->team) {
            friendly = true;
            if (!(info.flags & kDamageNoFriendlyScale)) {
                dmg *= rules_.friendly_fire ? (area ? rules_.friendly_fire_area : rules_.friendly_fire_direct) : 0.0f;
            }
        }
    }
    // A huge (finite) amount times the multipliers can overflow: that is the largest finite damage (lethal), not "no
    // damage" (damage_apply_ward drops non-finite values) and not an infinite DamageResult.
    if (!(dmg >= 0.0f)) dmg = 0.0f;
    if (dmg > std::numeric_limits<f32>::max()) dmg = std::numeric_limits<f32>::max();

    f32 health = p ? p->health : (d ? d->health : mn->health);
    f32 ward = p ? p->ward : (d ? d->ward : 0.0f);
    const bool hood = p ? p->has_hood : (d ? d->hood : false);
    // Minions die to any headshot and wear no ward.
    const bool minion_head = mn && group == kHitHead && dmg > 0.0f;
    if ((info.flags & kDamageInstantKill) || minion_head) {
        r.scaled = dmg;
        r.to_health = health > 0.0f ? health : 0.0f;
        health = 0.0f;
        r.killed = true;
        r.applied = true;
    } else if ((info.flags & kDamageNoWard) || mn) {
        f32 no_ward = 0.0f;
        r = damage_apply_ward(dmg, group, 1.0f, false, &health, &no_ward);
    } else {
        r = damage_apply_ward(dmg, group, info.ward_penetration, hood, &health, &ward);
    }
    if (p) {
        p->health = health;
        p->ward = ward;
        p->damage_taken += r.to_health;
        p->last_attacker = info.attacker;
        if (!(info.flags & kDamageNoTag) && r.scaled > 0.0f) pmove_apply_tag(p->pm, move_vars_);
    } else if (mn) {
        mn->health = health;
    } else {
        d->health = health;
        d->ward = ward;
        ++d->hits;
        d->total_damage += r.to_health;
        d->last_damage = r.to_health;
        d->last_raw = r.scaled;
        d->last_group = group;
        d->last_hit_tick = tick_;
        d->last_attacker = info.attacker;
    }
    if (info.attacker.valid() && !self_hit) {
        const i32 attacker_slot = player_slot(info.attacker);
        if (attacker_slot >= 0) player(static_cast<u32>(attacker_slot))->damage_dealt += r.to_health;
    }
    if (p && !(info.flags & kDamageNoKnockback) && info.knockback > 0.0f && length_sq(info.direction) > 0.0f) {
        apply_knockback(target, normalize(info.direction), info.knockback);
    }
    e->effect_bits |= kEfHurt;

    if (GameEvent* ev = push_event(GameEventType::DamageTaken, target)) {
        ev->other = info.attacker;
        ev->position = info.point;
        ev->normal = info.direction;
        ev->id = info.item;
        ev->id2 = static_cast<u16>(info.inflictor.index());
        i32 flags = 0;
        if (group == kHitHead) flags |= kDmgEvHeadshot;
        if (r.ward_broke) flags |= kDmgEvWardBroke;
        if (r.ward_hit) flags |= kDmgEvWardHit;
        if (r.killed) flags |= kDmgEvKilled;
        if (self_hit) flags |= kDmgEvSelf;
        if (friendly) flags |= kDmgEvFriendly;
        ev->iparam = static_cast<i32>(group) | (flags << 8);
        ev->fparam = r.to_health;
        ev->fparam2 = r.to_ward;
    }
    if (r.killed && !WorldAccess::death_waits(*this, target, info)) WorldAccess::character_died(*this, target, info);
    WorldAccess::systems_damage(*this, target, info, r);
    return r;
}

DamageResult WorldAccess::damage_barrier(GameWorld& w, EntityHandle target, BarrierComponent& b,
                                         const DamageInfo& info) {
    DamageResult r;
    EntityCore* e = w.entity(target);
    if (!e || b.broken || !e->has(kEntDamageable)) return r;
    // An item barrier's weakness.
    const bool weak = b.weak_type != 0 && static_cast<u32>(info.type) + 1u == b.weak_type;
    const f32 dmg = (info.flags & kDamageInstantKill) ? b.health : info.amount * (weak ? b.weak_mult : 1.0f);
    r.scaled = dmg;
    r.to_health = grim::min(dmg, b.health);
    r.applied = true;
    b.health -= dmg;
    if (b.health <= 0.0f) {
        b.health = 0.0f;
        b.broken = true;
        r.killed = true;
        e->flags = static_cast<u16>((e->flags & ~(kEntSolid | kEntDamageable)) | kEntDead);
    }
    e->effect_bits |= kEfHurt;
    if (GameEvent* ev = w.push_event(GameEventType::DamageTaken, target)) {
        ev->other = info.attacker;
        ev->position = info.point;
        ev->normal = info.direction;
        ev->id = info.item;
        ev->iparam = static_cast<i32>(kHitGeneric) | ((r.killed ? kDmgEvKilled : 0) << 8);
        ev->fparam = r.to_health;
    }
    systems_damage(w, target, info, r);
    return r;
}

void GameWorld::kill(EntityHandle target, const DamageInfo& info) {
    DamageInfo k = info;
    k.flags |= kDamageInstantKill | kDamageIgnoreGod | kDamageNoKnockback;
    if (k.amount <= 0.0f) k.amount = 1000.0f;
    apply_damage(target, k);
}

bool WorldAccess::death_waits(GameWorld& w, EntityHandle victim, const DamageInfo& info) {
    if (w.casting_ == kNullEntity || w.casting_ == victim || w.player_slot(victim) < 0) return false;
    if (w.cast_death_count_ >= kMaxPlayers) return false;
    w.cast_deaths_[w.cast_death_count_++] = {victim, info};
    return true;
}

void WorldAccess::character_died(GameWorld& w, EntityHandle victim, const DamageInfo& info) {
    EntityCore* e = w.entity(victim);
    if (!e) return;
    const u32 tick = w.tick();
    e->flags = static_cast<u16>((e->flags & ~(kEntSolid | kEntDamageable)) | kEntDead);
    e->effect_bits |= kEfDead;
    e->velocity = Vec3();
    if (PlayerComponent* p = w.players().get(victim.index())) {
        p->alive = false;
        p->health = 0.0f;
        p->death_tick = tick;
        ++p->deaths;
        p->pm.velocity = Vec3();
        const f32 delay = w.rules().respawn_time;
        if (delay >= 0.0f) {
            const u32 ticks = seconds_to_ticks(delay);
            p->respawn_tick = tick + (ticks > 0 ? ticks : 1);
        } else {
            p->respawn_tick = 0;
        }
        p->queue_count = 0;  // pending input belongs to the old life
        p->queue_head = 0;
    } else if (MinionComponent* mn = w.minions().get(victim.index())) {
        mn->dead = true;
        mn->health = 0.0f;
        mn->death_tick = tick;
        mn->state = MinionState::Collapse;
    } else if (DummyComponent* d = w.dummies().get(victim.index())) {
        d->dead = true;
        d->health = 0.0f;
        const f32 delay = d->respawn_delay * w.rules().dummy_respawn_scale;
        if (d->respawn_delay >= 0.0f) {
            const u32 ticks = seconds_to_ticks(delay);
            d->respawn_tick = tick + (ticks > 0 ? ticks : 1);
        } else {
            d->respawn_tick = 0;
        }
    }
    if (info.attacker.valid() && info.attacker != victim) {
        const i32 slot = w.player_slot(info.attacker);
        if (slot >= 0 && w.players().get(victim.index())) ++w.player(static_cast<u32>(slot))->kills;
    }
    if (GameEvent* ev = w.push_event(GameEventType::Kill, victim)) {
        ev->other = info.attacker;
        ev->id = info.item;
        ev->id2 = static_cast<u16>(info.type);
        ev->iparam = info.hit_group;
        ev->position = e->origin;
        ev->normal = info.direction;
    }
    w.entity_event(victim, GameEventType::Kill, static_cast<u8>(info.type));
    WorldAccess::systems_player_death(w, victim, info);
}

void GameWorld::apply_knockback(EntityHandle target, Vec3 dir, f32 speed) {
    if (!grim::is_finite(speed) || !is_finite(dir)) return;
    const i32 slot = player_slot(target);
    if (slot < 0) return;
    PlayerComponent* p = player(static_cast<u32>(slot));
    if (!p->alive || (p->cheats & kEntNoclip)) return;
    p->pm.velocity += dir * speed;
    if (p->pm.velocity.z > move_vars_.ground_max_vz) {
        p->pm.flags &= ~static_cast<u32>(kPmOnGround);
        p->pm.ground_model = -1;
        p->pm.ground_brush = -1;
    }
    entities_.at(target.index()).velocity = p->pm.velocity;
}

u32 GameWorld::apply_radius_damage(const RadiusDamage& rd) {
    if (!(rd.radius > 0.0f) || !is_finite(rd.center)) return 0;
    EntityHandle targets[256];
    const u32 n = entities_in_radius(rd.center, rd.radius, targets, 256);
    u32 hit = 0;
    for (u32 k = 0; k < n; ++k) {
        const EntityHandle h = targets[k];
        if (h == rd.ignore) continue;
        const EntityCore* e = entities_.core(h);
        if (!e) continue;
        const grim::Bounds b = e->abs_bounds();
        const Vec3 centre = b.center();
        if (rd.require_line_of_sight && !path_clear(rd.center, centre, h)) continue;
        const f32 f = radius_damage_falloff(distance_to_bounds(rd.center, b), rd.radius);
        Vec3 dir = centre - rd.center;
        if (length_sq(dir) < 1e-6f) dir = Vec3(0.0f, 0.0f, 1.0f);
        dir = normalize(dir);
        const bool self = rd.attacker.valid() && h == rd.attacker;
        const f32 push = (self ? rd.self_knockback : rd.knockback) * f;
        // Knockback first and independently of damage (god mode still flies: fireball jumping practice).
        if (push > 0.0f && is_character(*e)) apply_knockback(h, dir, push);
        DamageInfo info;
        info.amount = rd.damage * f;
        info.attacker = rd.attacker;
        info.inflictor = rd.inflictor;
        info.hit_group = kHitGeneric;
        info.type = rd.type;
        info.item = rd.item;
        info.flags = rd.flags | kDamageArea | kDamageNoKnockback;
        info.ward_penetration = rd.ward_penetration;
        info.self_damage_scale = rd.self_damage_scale;
        info.point = centre;
        info.direction = dir;
        if (info.amount > 0.0f) apply_damage(h, info);
        ++hit;
    }
    return hit;
}

// ---- Traces and queries ----

u32 GameWorld::character_hitboxes(EntityHandle h, CharacterHitbox* out) const {
    const EntityCore* e = entities_.core(h);
    if (!e || e->has(kEntDead) || !is_character(*e)) return 0;
    if (const PlayerComponent* p = players_.get(h.index())) {
        if (!p->alive) return 0;
        return game::character_hitboxes(p->pm.origin, e->angles.yaw, pmove_hull_mins(p->pm), pmove_hull_maxs(p->pm),
                                        p->pm.duck_amount, out);
    }
    if (const DummyComponent* d = dummies_.get(h.index())) {
        if (d->dead) return 0;
        return game::character_hitboxes(e->origin, e->angles.yaw, e->mins, e->maxs, d->ducked ? 1.0f : 0.0f, out);
    }
    if (const MinionComponent* m = minions_.get(h.index())) {
        if (m->dead) return 0;
        return game::character_hitboxes(e->origin, e->angles.yaw, e->mins, e->maxs, 0.0f, out);
    }
    return 0;
}

u32 GameWorld::barrier_boxes(grim::Bounds* out, EntityHandle* owners, u32 capacity) const {
    u32 n = 0;
    if (barriers_.size() == 0) return 0;
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw && n < capacity; ++i) {
        const EntityCore& e = entities_.at(i);
        if (e.type != EntityType::Barrier || !e.has(kEntSolid) || e.has(kEntDead) || !barriers_.has(i)) continue;
        if (!(e.maxs.z > e.mins.z)) continue;  // not risen yet
        out[n] = e.abs_bounds();
        if (owners) owners[n] = entities_.handle_of(i);
        ++n;
    }
    return n;
}

EntityHandle GameWorld::barrier_at(Vec3 p, f32 tolerance) const {
    grim::Bounds walls[kMaxBarriers];
    EntityHandle owners[kMaxBarriers];
    const u32 n = barrier_boxes(walls, owners, kMaxBarriers);
    for (u32 k = 0; k < n; ++k) {
        const Vec3 lo = walls[k].mins - Vec3(tolerance);
        const Vec3 hi = walls[k].maxs + Vec3(tolerance);
        if (p.x >= lo.x && p.y >= lo.y && p.z >= lo.z && p.x <= hi.x && p.y <= hi.y && p.z <= hi.z) return owners[k];
    }
    return kNullEntity;
}

f32 GameWorld::trace_barriers(Vec3 start, Vec3 end, f32 radius, EntityHandle* hit, Vec3* normal) const {
    grim::Bounds walls[kMaxBarriers];
    EntityHandle owners[kMaxBarriers];
    const u32 n = barrier_boxes(walls, owners, kMaxBarriers);
    f32 best = 1.0f;
    const Vec3 r(radius);
    for (u32 k = 0; k < n; ++k) {
        const grim::TraceResult tr = grim::trace_box_vs_aabb(start, end, -r, r, walls[k].mins, walls[k].maxs);
        if (!(tr.fraction < best)) continue;
        best = tr.fraction;
        if (hit) *hit = owners[k];
        if (normal) *normal = tr.normal;
    }
    return best;
}

bool GameWorld::path_clear(Vec3 from, Vec3 to, EntityHandle target) const {
    const grim::TraceResult tr = collision_.trace(from, to, Vec3(), Vec3(), grim::gbsp::kMaskShot);
    if (tr.hit() && !(target && entity_for_model(tr.model) == target)) return false;
    EntityHandle wall;
    return trace_barriers(from, to, 0.0f, &wall, nullptr) >= 1.0f || (target && wall == target);
}

namespace {

// A Barrier nearer than the trace's hit becomes the hit (a solid box with no brush).
void clip_to_barriers(const GameWorld& w, Vec3 start, Vec3 end, f32 radius, WorldTrace& out) {
    EntityHandle wall;
    Vec3 n;
    const f32 f = w.trace_barriers(start, end, radius, &wall, &n);
    if (!(f < out.tr.fraction)) return;
    out.tr = grim::TraceResult{};
    out.tr.fraction = f;
    out.tr.end_pos = start + (end - start) * f;
    out.tr.normal = n;
    out.tr.plane_dist = dot(n, out.tr.end_pos);
    out.tr.contents = grim::gbsp::kContentsSolid;
    out.tr.model = -1;
    out.tr.brush = -1;
    out.entity = wall;
}

}  // namespace

WorldTrace GameWorld::trace_shot(Vec3 start, Vec3 end, EntityHandle ignore, u32 mask) const {
    WorldTrace out;
    out.tr = collision_.trace(start, end, Vec3(), Vec3(), mask);
    clip_to_barriers(*this, start, end, 0.0f, out);
    f32 best = out.tr.fraction;
    const Vec3 delta = end - start;
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = entities_.at(i);
        if (!is_character(e) || e.has(kEntDead) || i == ignore.index()) continue;
        if (e.type == EntityType::Player && (!players_.get(i) || !players_.get(i)->alive)) continue;
        // Broad phase: the hull grown by 1 unit.
        f32 t = 0.0f;
        Vec3 n;
        if (!grim::ray_vs_aabb(start, delta, 1.0f, e.origin + e.mins - Vec3(1.0f), e.origin + e.maxs + Vec3(1.0f), &t,
                               &n) ||
            t > best) {
            continue;
        }
        CharacterHitbox boxes[kMaxCharacterHitboxes];
        const u32 nb = character_hitboxes(entities_.handle_of(i), boxes);
        HitboxHit hit;
        if (!trace_hitboxes(start, end, boxes, nb, &hit) || !(hit.fraction < best)) continue;
        best = hit.fraction;
        out.entity = entities_.handle_of(i);
        out.hit_group = hit.group;
        out.hit_character = true;
        out.tr.fraction = hit.fraction;
        out.tr.end_pos = start + delta * hit.fraction;
        out.tr.normal = hit.normal;
        out.tr.plane_dist = dot(hit.normal, out.tr.end_pos);
        out.tr.contents = grim::gbsp::kContentsSolid;
        out.tr.model = -1;
        out.tr.brush = -1;
        out.tr.start_solid = false;
        out.tr.all_solid = false;
    }
    if (!out.hit_character && out.tr.hit() && out.tr.model >= 1) out.entity = entity_for_model(out.tr.model);
    return out;
}

WorldTrace GameWorld::trace_hull(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, EntityHandle ignore, u32 mask) const {
    WorldTrace out;
    out.tr = collision_.trace(start, end, mins, maxs, mask);
    clip_to_barriers(*this, start, end, grim::max(grim::max(maxs.x, maxs.y), maxs.z), out);
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = entities_.at(i);
        if (!is_character(e) || e.has(kEntDead) || i == ignore.index()) continue;
        if (e.type == EntityType::Player && (!players_.get(i) || !players_.get(i)->alive)) continue;
        const grim::TraceResult tr =
            grim::trace_box_vs_aabb(start, end, mins, maxs, e.origin + e.mins, e.origin + e.maxs);
        if (!(tr.fraction < out.tr.fraction)) continue;
        out.tr = tr;
        out.tr.model = -1;
        out.tr.brush = -1;
        out.entity = entities_.handle_of(i);
        out.hit_character = true;
        out.hit_group = kHitGeneric;
    }
    if (!out.hit_character && out.tr.hit() && out.tr.model >= 1) out.entity = entity_for_model(out.tr.model);
    return out;
}

u32 GameWorld::entities_in_radius(Vec3 center, f32 radius, EntityHandle* out, u32 capacity) const {
    u32 n = 0;
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw && n < capacity; ++i) {
        const EntityCore& e = entities_.at(i);
        if (e.type == EntityType::None || !e.has(kEntDamageable) || e.has(kEntDead)) continue;
        if (distance_to_bounds(center, e.abs_bounds()) > radius) continue;
        out[n++] = entities_.handle_of(i);
    }
    return n;
}

}  // namespace game

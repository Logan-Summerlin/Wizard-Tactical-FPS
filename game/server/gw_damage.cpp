// Damage model, death, knockback and gameplay traces (PROJECT_PLAN 9.6;
// docs/design/game.md 7).
#include <limits>

#include "engine/core/log.h"
#include "game/server/gw_internal.h"

namespace game {

namespace {

bool is_character(const EntityCore& e) { return e.type == EntityType::Player || e.type == EntityType::Dummy; }

f32 distance_to_bounds(Vec3 p, const grim::Bounds& b) {
    const Vec3 c(grim::clamp(p.x, b.mins.x, b.maxs.x), grim::clamp(p.y, b.mins.y, b.maxs.y),
                 grim::clamp(p.z, b.mins.z, b.maxs.z));
    return grim::length(p - c);
}

}  // namespace

// ---- Damage -----------------------------------------------------------------------------------------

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
    if (BreakableComponent* b = breakables_.get(index)) {
        if (b->broken) return r;
        if ((b->spawnflags & 1u) && info.type != DamageType::Fire) return r;
        if ((b->spawnflags & 2u) && info.type == DamageType::Martial) return r;
        r.scaled = info.amount;
        r.to_health = info.amount;
        b->health -= info.amount;
        r.applied = true;
        if (b->health <= 0.0f || (info.flags & kDamageInstantKill)) {
            r.killed = true;
            WorldAccess::breakable_break(*this, target, info.attacker);
        }
        WorldAccess::systems_damage(*this, target, info, r);
        return r;
    }
    if (!is_character(*e) || !e->has(kEntDamageable)) return r;

    PlayerComponent* p = players_.get(index);
    DummyComponent* d = dummies_.get(index);
    if (!p && !d) return r;  // a character always has one of the two; never trust it blindly
    if (p && !p->alive) return r;
    if (d && d->dead) return r;
    if (p && (p->cheats & kEntGod) && !(info.flags & kDamageIgnoreGod)) return r;

    const bool area = (info.flags & kDamageArea) != 0;
    const u8 group = area ? static_cast<u8>(kHitGeneric) : info.hit_group;
    f32 dmg = info.amount * hit_group_multiplier(group, info.headshot_mult);
    const bool self_hit = info.attacker.valid() && info.attacker == target;
    if (self_hit && !(info.flags & kDamageNoSelfScale)) dmg *= info.self_damage_scale;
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
    // A huge (finite) amount times the multipliers can overflow: that is the
    // largest finite damage (lethal), not "no damage" (damage_apply_ward drops
    // non-finite values) and not an infinite DamageResult. NaN only comes
    // from an infinite multiplier times a zero scale: no damage.
    if (!(dmg >= 0.0f)) dmg = 0.0f;
    if (dmg > std::numeric_limits<f32>::max()) dmg = std::numeric_limits<f32>::max();

    f32 health = p ? p->health : d->health;
    f32 ward = p ? p->ward : d->ward;
    const bool hood = p ? p->has_hood : d->hood;
    if (info.flags & kDamageInstantKill) {
        r.scaled = dmg;
        r.to_health = health > 0.0f ? health : 0.0f;
        health = 0.0f;
        r.killed = true;
        r.applied = true;
    } else if (info.flags & kDamageNoWard) {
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
    if (r.killed) WorldAccess::character_died(*this, target, info);
    WorldAccess::systems_damage(*this, target, info, r);
    return r;
}

void GameWorld::kill(EntityHandle target, const DamageInfo& info) {
    DamageInfo k = info;
    k.flags |= kDamageInstantKill | kDamageIgnoreGod | kDamageNoKnockback;
    if (k.amount <= 0.0f) k.amount = 1000.0f;
    apply_damage(target, k);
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
        if (rd.require_line_of_sight) {
            const grim::TraceResult tr = collision_.trace(rd.center, centre, Vec3(), Vec3(), grim::gbsp::kMaskShot);
            const bool reached = !tr.hit() || (e->brush_model >= 0 && tr.model == e->brush_model);
            if (!reached) continue;
        }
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

// ---- Traces and queries -----------------------------------------------------------------------------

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
    return 0;
}

WorldTrace GameWorld::trace_shot(Vec3 start, Vec3 end, EntityHandle ignore, u32 mask) const {
    WorldTrace out;
    out.tr = collision_.trace(start, end, Vec3(), Vec3(), mask);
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

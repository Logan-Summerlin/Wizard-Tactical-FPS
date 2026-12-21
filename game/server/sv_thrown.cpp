// Thrown items, area fields, the flash and fog's sight blocking (MVP M6;
// PROJECT_PLAN 9.8 scrolls and runes, 9.10 interactions, 10.3 Thrown,
// AreaField, ApplyStatus flash; docs/design/utilities.md).
//
// A Thrown shot becomes a projectile entity flagged kProjectileThrown. Each
// tick it flies with thrown_advance (game/shared/thrown.h): bounces, sticks
// or comes to rest. It goes off when its fuse says so (a timer, the rest,
// the first impact or an airburst) with what its definition lists, in this
// order: a field (fog, fire), a flash (Blind), a blast (the splash, parting
// fog), then the explosion event, breakables and sounds (combat_explode).
//
// Interactions are tag rules between fields (one place, PROJECT_PLAN 10.3):
// a field whose `extinguishes` mask names another field's tag puts out such
// fields under it, and a field of that tag landing under it goes out at
// once; a blast with `parts_fog` parts the fog fields it reaches.
#include "game/server/sv_combat.h"

#include <cstring>

#include "engine/core/log.h"
#include "game/server/sv_minions.h"
#include "game/shared/effect_events.h"
#include "game/shared/projectile.h"
#include "game/shared/status.h"
#include "game/shared/thrown.h"

namespace game {

namespace {

constexpr f32 kFogLift = 48.0f;            // a fog cloud's centre above the point it bloomed at
constexpr f32 kFirePoolHeight = 72.0f;     // characters this far above or below the pool burn
constexpr f32 kBlastUp = 8.0f;             // a blast goes off this far off the surface
constexpr f32 kPoolDrop = 1024.0f;         // a pool spills at most this far down to a floor
constexpr f32 kFieldHealCap = 100.0f;      // a heal field heals up to this much health
constexpr f32 kFieldStatusSeconds = 0.5f;  // a slow or no-jump field's status lasts this long after a field tick

// Length of the segment a-b inside the sphere (center, radius).
f32 chord_length(Vec3 a, Vec3 b, Vec3 center, f32 radius) {
    const Vec3 d = b - a;
    const f32 len = grim::length(d);
    if (len < 1e-3f) return 0.0f;
    const Vec3 u = d * (1.0f / len);
    const Vec3 m = a - center;
    const f32 bq = grim::dot(m, u);
    const f32 c = grim::dot(m, m) - radius * radius;
    const f32 disc = bq * bq - c;
    if (disc <= 0.0f) return 0.0f;
    const f32 root = grim::det_sqrt(disc);
    const f32 t0 = grim::clamp(-bq - root, 0.0f, len);
    const f32 t1 = grim::clamp(-bq + root, 0.0f, len);
    return t1 - t0;
}

bool field_active(const FieldState& f, u32 tick) { return f.entity.valid() && tick < f.end_tick; }

bool fog_blocking(const FieldState& f, u32 tick) {
    return field_active(f, tick) && f.blocks_vision && tick >= f.parted_until;
}

void free_field(SpellWorld& sw, FieldState& f) {
    if (sw.world->entity(f.entity)) sw.world->free_entity(f.entity);
    f = FieldState{};
}

// The fields under `f` whose tag `f` extinguishes go out.
void extinguish_under(SpellWorld& sw, const FieldState& f) {
    for (FieldState& o : sw.fields) {
        if (&o == &f || !o.entity.valid() || !(o.tag & f.extinguishes)) continue;
        if (grim::length2d(o.center - f.center) < f.radius) free_field(sw, o);
    }
}

// Whether a field of `tag` landing at `p` goes out at once (a field there extinguishes it).
bool extinguished_at(const SpellWorld& sw, u8 tag, Vec3 p) {
    const u32 tick = sw.world->tick();
    for (const FieldState& o : sw.fields) {
        if (field_active(o, tick) && (o.extinguishes & tag) && grim::length2d(p - o.center) < o.radius) return true;
    }
    return false;
}

// A pool (a field that is not fog) lies on the floor under the point it burst at: a flask that
// shatters on a wall or bursts in the air spills down.
Vec3 pool_point(const GameWorld& w, Vec3 at) {
    const grim::TraceResult tr =
        w.collision().trace(at, at - Vec3(0.0f, 0.0f, kPoolDrop), Vec3(), Vec3(), grim::gbsp::kMaskShot);
    return tr.hit() ? tr.end_pos : at;
}

// Whether a field does something to those inside (damage, a status, healing).
bool field_acts(const FieldState& f) {
    return f.dps > 0.0f || f.touch_seconds > 0.0f || f.heal > 0.0f || f.slow || f.no_jump;
}

// Whether a heal field heals `slot`: the owner and the owner's team-mates (a teamless owner only itself).
bool field_heals(const GameWorld& w, const FieldState& f, u32 slot) {
    const EntityHandle target = w.player_handle(slot);
    if (target == f.owner) return true;
    const EntityCore* owner = w.entity(f.owner);
    const PlayerComponent* p = w.player(slot);
    return owner && p && owner->team != kTeamNone && p->team == owner->team;
}

// A field tick's heal (arsenal-v2 2.8): health up to kFieldHealCap, and the Burn ends.
void field_heal(SpellWorld& sw, FieldState& f, const ItemSpellDef& def, u32 slot) {
    GameWorld& w = *sw.world;
    PlayerComponent* p = w.player(slot);
    if (!p || !field_heals(w, f, slot)) return;
    const EntityHandle target = w.player_handle(slot);
    const u32 index = target.index();
    if (index < kMaxEntities) sw.burns[index] = BurnState{};
    p->status_end_tick[kStatusBurn] = 0;
    if (p->health >= kFieldHealCap) return;
    const f32 amount = f.heal * static_cast<f32>(kFieldDamageInterval) * grim::kTickSecondsF;
    const f32 before = p->health;
    p->health = grim::min(p->health + amount, kFieldHealCap);
    combat_sound_event(w, target, def.cast[0].hit_sound.id, p->pm.origin);
    const u32 bit = 1u << slot;
    if (f.healed & bit) return;
    f.healed |= bit;
    if (GameEvent* ev = combat_spell_event(w, kSpellEvHeal, false, target, def.item_id)) {
        ev->other = f.owner;
        ev->position = p->pm.origin;
        ev->fparam = p->health - before;
    }
}

// A slow or no-jump field refreshes its status; the event goes out only when it starts.
void field_status(SpellWorld& sw, const FieldState& f, const ItemSpellDef& def, u32 slot, u8 status) {
    GameWorld& w = *sw.world;
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    if (status_active(p->status_end_tick, status, w.tick())) {
        status_apply(p->status_end_tick, status, w.tick(), kFieldStatusSeconds);
        return;
    }
    combat_apply_status(sw, w.player_handle(slot), f.owner, def, status, kFieldStatusSeconds, 0.0f);
}

// One field tick on the player in `slot`, who is inside: damage, statuses, healing.
void field_touch(SpellWorld& sw, FieldState& f, const ItemSpellDef& def, u32 slot) {
    GameWorld& w = *sw.world;
    const EntityHandle target = w.player_handle(slot);
    if (f.dps > 0.0f) {
        DamageInfo info;
        info.amount = f.dps * static_cast<f32>(kFieldDamageInterval) * grim::kTickSecondsF;
        info.attacker = f.owner;
        info.type = def.damage_type;
        info.item = f.item;
        info.flags = kDamageArea | kDamageNoKnockback;
        info.point = w.player(slot)->pm.origin;
        w.apply_damage(target, info);
    }
    if (!w.player(slot) || !w.player(slot)->alive) return;
    if (f.touch_seconds > 0.0f) combat_apply_status(sw, target, f.owner, def, f.touch_status, f.touch_seconds, 0.0f);
    if (f.slow) field_status(sw, f, def, slot, kStatusRime);
    if (f.no_jump) field_status(sw, f, def, slot, kStatusGrounded);
    if (f.heal > 0.0f) field_heal(sw, f, def, slot);
}

}  // namespace

void combat_spawn_field(SpellWorld& sw, EntityHandle owner, const ItemSpellDef& def, const CastDef& cd, Vec3 burst) {
    GameWorld& w = *sw.world;
    const FieldDef& fd = cd.thrown.field;
    const Vec3 at = (fd.tag & kFieldTagFog) ? burst : pool_point(w, burst);
    if (extinguished_at(sw, fd.tag, at)) {
        if (GameEvent* ev = combat_spell_event(w, kSpellEvFizzle, false, owner, def.item_id)) ev->position = at;
        return;
    }
    FieldState* slot = nullptr;
    for (FieldState& f : sw.fields) {
        if (!f.entity.valid()) {
            slot = &f;
            break;
        }
    }
    const EntityHandle eh = slot ? w.spawn_entity(EntityType::AreaField, "spell_field") : kNullEntity;
    if (!eh) {
        game_log(w, grim::LogLevel::Warn, "spells: no room for a field (%u), %s fizzles", kMaxFields, def.name.c_str());
        return;
    }
    FieldState& f = *slot;
    f = FieldState{};
    f.entity = eh;
    f.owner = owner;
    f.center = (fd.tag & kFieldTagFog) ? at + Vec3(0.0f, 0.0f, kFogLift) : at;
    f.radius = fd.radius;
    f.dps = fd.dps;
    f.touch_status = fd.touch_status;
    f.touch_seconds = fd.touch_seconds;
    f.end_tick = w.tick() + seconds_to_ticks(fd.duration);
    f.next_damage_tick = w.tick();
    f.item = static_cast<u16>(def.item_id + 1u);
    f.tag = fd.tag;
    f.extinguishes = cd.thrown.extinguishes;
    f.blocks_vision = fd.blocks_vision;
    f.slow = fd.slow;
    f.no_jump = fd.no_jump;
    f.heal = fd.heal;
    // Replicated: the centre, the radius as bounds, the look (anim_seq = fx id), fog and parted bits.
    EntityCore& e = *w.entity(eh);
    const EntityCore* oe = w.entity(owner);
    e.origin = f.center;
    e.owner = owner;
    e.team = oe ? oe->team : static_cast<u8>(kTeamNone);
    e.mins = Vec3(-f.radius, -f.radius, -f.radius);
    e.maxs = Vec3(f.radius, f.radius, f.radius);
    e.anim_seq = fd.fx.id;
    if (cd.delivery == CastDelivery::Thrown)
        e.loop_sound = cd.loop_sound.id;  // a rune's field hums (the Rime, the Sanctuary)
    if (f.blocks_vision) e.effect_bits = static_cast<u16>(e.effect_bits | kEfFieldFog);
    if (f.extinguishes) extinguish_under(sw, f);
}

namespace {

// Every player with a line of sight to the burst is blinded by angle and distance (D-20). A
// burst inside fog lights the cloud up: only players inside that cloud see it.
void flash(SpellWorld& sw, EntityHandle owner, const ItemSpellDef& def, const BlindDef& b, Vec3 at) {
    GameWorld& w = *sw.world;
    const FieldState* cloud = combat_fog_at(sw, at);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p || !p->alive) continue;
        const Vec3 eye = spell_eye(p->pm);
        if (cloud ? grim::length(eye - cloud->center) >= cloud->radius : combat_vision_blocked(sw, at, eye)) continue;
        if (w.collision().trace(at, eye, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) continue;
        const Vec3 to = at - eye;
        const f32 dist = grim::length(to);
        const f32 dot =
            dist > 1.0f ? grim::dot(grim::angles_forward(usercmd_angles(p->last_cmd)), to * (1.0f / dist)) : 1.0f;
        const f32 seconds = spell_flash_duration(b, dist, dot);
        if (seconds > 0.0f) combat_apply_status(sw, w.player_handle(slot), owner, def, kStatusBlind, seconds, 0.0f);
    }
}

// The blast parts every fog field it reaches for `seconds`.
void part_fog(SpellWorld& sw, Vec3 at, f32 radius, f32 seconds) {
    const u32 tick = sw.world->tick();
    for (FieldState& f : sw.fields) {
        if (!field_active(f, tick) || !f.blocks_vision) continue;
        if (grim::length(f.center - at) < f.radius + radius) f.parted_until = tick + seconds_to_ticks(seconds);
    }
}

// The horizontal direction a thrown item was thrown in (user[3], user[4]: its x and y bits), else
// the owner's view: minions advance along it.
Vec3 throw_direction(const GameWorld& w, EntityHandle owner, EntityHandle inflictor) {
    if (const ProjectileComponent* pc = w.projectiles().get(inflictor.index()); pc && w.entity(inflictor)) {
        f32 x = 0.0f;
        f32 y = 0.0f;
        std::memcpy(&x, &pc->user[3], 4);
        std::memcpy(&y, &pc->user[4], 4);
        const Vec3 d(x, y, 0.0f);
        if (grim::length_sq(d) > 1e-6f) return grim::normalize(d);
    }
    if (const EntityCore* o = w.entity(owner)) {
        const Vec3 f = grim::angles_forward(Angles(0.0f, o->angles.yaw, 0.0f));
        return Vec3(f.x, f.y, 0.0f);
    }
    return Vec3(1.0f, 0.0f, 0.0f);
}

}  // namespace

void combat_go_off(SpellWorld& sw, EntityHandle owner, EntityHandle inflictor, const ItemSpellDef& def, Vec3 at,
                   Vec3 normal) {
    const CastDef& cd = def.cast[0];
    const ThrownDef& t = cd.thrown;
    if (t.summon.enabled) {
        sv_minions_summon(*sw.world, owner, static_cast<u16>(def.item_id + 1u), t.summon, at,
                          throw_direction(*sw.world, owner, inflictor));
    }
    if (t.field.enabled) combat_spawn_field(sw, owner, def, cd, at);
    if (t.blind.enabled) flash(sw, owner, def, t.blind, at + normal * kBlastUp);
    if (t.parts_fog > 0.0f && cd.splash.enabled) part_fog(sw, at, cd.splash.radius, t.parts_fog);
    combat_explode(sw, owner, inflictor, def, cd, at + normal * kBlastUp, normal, true);
    combat_on_blast(sw, owner, def, cd, at + normal * kBlastUp);
    sw.live_dirty = true;
}

void combat_spawn_thrown(SpellWorld& sw, EntityHandle caster, const ItemSpellDef& def, const SpellShot& shot) {
    GameWorld& w = *sw.world;
    const CastDef& cd = def.cast[0];
    const EntityHandle ph = w.spawn_entity(EntityType::Projectile, "spell_thrown");
    if (!ph) return;
    ProjectileComponent* pc = w.projectiles().add(ph.index());
    if (!pc) {
        game_log(w, grim::LogLevel::Warn, "spells: projectile pool full (%u), throw dropped", kMaxProjectiles);
        w.free_entity(ph);
        return;
    }
    const i32 slot = w.player_slot(caster);
    const PlayerComponent* thrower = slot >= 0 ? w.player(static_cast<u32>(slot)) : nullptr;
    const Vec3 carrier = thrower ? thrower->pm.velocity : Vec3();
    const ThrownBody body = thrown_launch(shot.origin, shot.dir, cd.speed * shot.power, carrier,
                                          projectile_gravity(cd, w.move_vars().gravity), shot.time);
    const u32 start = shot.time / kSubTicks;
    const ThrownDef& t = cd.thrown;
    u32 fuse = seconds_to_ticks(kThrownMaxSeconds);
    if (t.fuse == FuseKind::Timer) fuse = seconds_to_ticks(t.fuse_time);
    if (t.fuse == FuseKind::Impact && t.airburst > 0.0f) fuse = seconds_to_ticks(t.airburst);
    if (t.fuse == FuseKind::Proximity) fuse = seconds_to_ticks(cd.lifetime);
    *pc = ProjectileComponent{};
    pc->traj = body.traj;
    pc->owner = caster;
    pc->item = static_cast<u16>(def.item_id + 1u);
    pc->spell = static_cast<u16>(def.item_id * 2u);
    pc->user[0] = start + (fuse > 0 ? fuse : 1u);
    // The throw's horizontal direction (minions advance along it).
    const Vec3 flat = grim::normalize_or(Vec3(shot.dir.x, shot.dir.y, 0.0f), Vec3(1.0f, 0.0f, 0.0f));
    std::memcpy(&pc->user[3], &flat.x, 4);
    std::memcpy(&pc->user[4], &flat.y, 4);
    pc->expire_tick = pc->user[0] + 1u;
    pc->predict_id = shot.predict_id;
    pc->flags = kProjectileThrown;
    pc->radius = kThrownRadius;
    EntityCore& e = *w.entity(ph);
    const EntityCore* owner = w.entity(caster);
    e.origin = shot.origin;
    e.velocity = trajectory_velocity(body.traj, start);
    e.owner = caster;
    e.team = owner ? owner->team : static_cast<u8>(kTeamNone);
    e.angles = grim::vec_to_angles(shot.dir);
    e.mins = Vec3(-kThrownRadius);
    e.maxs = Vec3(kThrownRadius);
    e.anim_seq = cd.projectile_fx.flight_fx();
    w.entity_event(ph, GameEventType::Spell, static_cast<u8>(pc->spell < 256 ? pc->spell : 0));
    if (GameEvent* ev = combat_spell_event(w, kSpellEvProjectile, false, caster, def.item_id)) {
        ev->other = ph;
        ev->position = shot.origin;
        ev->normal = shot.dir;
        ev->id = cd.projectile_fx.flight_fx();
        ev->iparam = static_cast<i32>(shot.predict_id);
        ev->fparam = cd.speed * shot.power;
        ev->fparam2 = cd.projectile_fx.scale;
    }
    ++sw.stats.projectiles;
}

void combat_run_thrown(SpellWorld& sw, u32 index) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    ProjectileComponent& pc = *w.projectiles().get(index);
    const EntityHandle ph = w.entities().handle_of(index);
    EntityCore& e = w.entities().at(index);
    const ItemSpellDef* def = pc.item ? sw.spells.item(pc.item - 1u) : nullptr;
    if (!def || def->cast[0].delivery != CastDelivery::Thrown) {
        w.free_entity(ph);
        return;
    }
    const EntityHandle owner = w.entity(pc.owner) ? pc.owner : kNullEntity;
    const bool glyph = def->cast[0].thrown.fuse == FuseKind::Proximity;
    if (tick + 1 >= pc.user[0] && glyph) {
        combat_fizzle_thrown(sw, index);  // its lifetime is over
        return;
    }
    if (tick + 1 >= pc.user[0]) {
        combat_go_off(sw, owner, ph, *def, e.origin, Vec3(0.0f, 0.0f, 1.0f));
        w.free_entity(ph);
        return;
    }
    if (sw.live_dirty) {
        sw.trace.use_live();
        sw.live_dirty = false;
    }
    ThrownBody body{pc.traj, e.origin, pc.user[1], pc.user[2] != 0};
    SpellHit hit;
    const ThrownEvent ev =
        thrown_advance(sw.trace, def->cast[0].thrown, projectile_gravity(def->cast[0], w.move_vars().gravity), body,
                       tick, pc.owner.index(), &hit);
    pc.traj = body.traj;
    pc.user[1] = body.bounces;
    pc.user[2] = body.resting ? 1u : 0u;
    e.origin = body.origin;
    e.velocity = body.resting ? Vec3() : trajectory_velocity(body.traj, tick + 1);
    if (ev == ThrownEvent::Sky) {
        w.free_entity(ph);
    } else if (ev == ThrownEvent::Impact || (ev == ThrownEvent::Rest && def->cast[0].thrown.fuse == FuseKind::Rest)) {
        combat_go_off(sw, owner, ph, *def, body.origin, hit.normal);
        w.free_entity(ph);
    } else if (glyph) {
        combat_run_glyph(sw, index, *def, ev == ThrownEvent::Rest);
    }
}

void combat_run_fields(SpellWorld& sw) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    for (FieldState& f : sw.fields) {
        if (!f.entity.valid()) continue;
        EntityCore* e = w.entity(f.entity);
        if (!e || tick >= f.end_tick) {
            free_field(sw, f);
            continue;
        }
        const bool parted = tick < f.parted_until;
        e->effect_bits =
            static_cast<u16>(parted ? (e->effect_bits | kEfFieldParted) : (e->effect_bits & ~kEfFieldParted));
        if (!field_acts(f) || tick < f.next_damage_tick) continue;
        f.next_damage_tick = tick + kFieldDamageInterval;
        const ItemSpellDef* def = sw.spells.item(f.item - 1u);
        if (!def) continue;
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = w.player(slot);
            if (!p || !p->alive) continue;
            if (grim::length2d(p->pm.origin - f.center) > f.radius ||
                grim::abs(p->pm.origin.z - f.center.z) > kFirePoolHeight) {
                continue;
            }
            field_touch(sw, f, *def, slot);
        }
    }
}

bool combat_vision_blocked(const SpellWorld& sw, Vec3 a, Vec3 b) {
    // An Arcane Barrier is opaque (archetypes.md 2).
    if (sw.world->trace_barriers(a, b, 0.0f, nullptr, nullptr) < 1.0f) return true;
    const u32 tick = sw.world->tick();
    for (const FieldState& f : sw.fields) {
        if (fog_blocking(f, tick) && chord_length(a, b, f.center, f.radius) >= kFogBlockLength) return true;
    }
    return false;
}

const FieldState* combat_fog_at(const SpellWorld& sw, Vec3 p) {
    const u32 tick = sw.world->tick();
    for (const FieldState& f : sw.fields) {
        if (fog_blocking(f, tick) && grim::length(p - f.center) < f.radius) return &f;
    }
    return nullptr;
}

}  // namespace game

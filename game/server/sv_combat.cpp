// Server execution of spell shots (docs/design/spells.md 5).
#include "game/server/sv_combat.h"

#include "engine/core/log.h"
#include "game/shared/effect_events.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kMeleeHull = 4.0f;  // half size of the melee sweep (an 8-unit hull, spell-list-v1 2)
constexpr u32 kMaxRadiusTargets = 256;

const char* group_name(u8 g) { return hit_group_name(g); }

u16 first_on_hit_id(const CastDef& c, OnHitKind kind) {
    for (u32 i = 0; i < c.on_hit_count; ++i) {
        if (c.on_hit[i].kind == kind) return c.on_hit[i].id;
    }
    return 0;
}

bool is_dummy(const GameWorld& w, u32 index) { return w.dummies().get(index) != nullptr; }

const char* ward_label(const GameWorld& w, u32 index) {
    if (const DummyComponent* d = w.dummies().get(index))
        return d->max_ward <= 0.0f ? "none" : (d->hood ? "ward+hood" : "ward");
    if (const PlayerComponent* p = w.players().get(index))
        return p->ward <= 0.0f ? "none" : (p->has_hood ? "ward+hood" : "ward");
    return "-";
}

void log_hit(const SpellWorld& sw, EntityHandle attacker, const ItemSpellDef& def, EntityHandle target, u8 group,
             f32 distance, f32 raw, const DamageResult& r, const char* how) {
    if (!sw.settings.log_hits) return;
    const GameWorld& w = *sw.world;
    const u32 index = target.index();
    f32 health = 0.0f, ward = 0.0f;
    if (const DummyComponent* d = w.dummies().get(index)) {
        health = d->health;
        ward = d->ward;
    } else if (const PlayerComponent* p = w.players().get(index)) {
        health = p->health;
        ward = p->ward;
    }
    grim::log_info(
        "spell: tick %u %s %s -> %s %u (%s) %s at %.0f u: raw %.2f, scaled %.2f -> health -%.2f, ward -%.2f "
        "(now %.2f / %.2f)%s",
        w.tick(), w.entity(attacker) ? "player" : "?", def.name.c_str(), is_dummy(w, index) ? "dummy" : "player", index,
        ward_label(w, index), group_name(group), static_cast<double>(distance), static_cast<double>(raw),
        static_cast<double>(r.scaled), static_cast<double>(r.to_health), static_cast<double>(r.to_ward),
        static_cast<double>(health), static_cast<double>(ward), r.killed ? " KILLED" : how);
}

f32 yaw_of(const GameWorld& w, u32 index) {
    if (const DummyComponent* d = w.dummies().get(index)) return d->yaw;
    return w.entities().at(index).angles.yaw;
}

// The centre of the first box of `group` (the bounds' centre when there is none).
Vec3 group_point(const CharacterHitboxSet& set, u8 group) {
    for (u32 i = 0; i < set.count; ++i) {
        if (set.groups[i] == group) return set.boxes[i].center;
    }
    return (set.mins + set.maxs) * 0.5f;
}

// Three points of a character a stream or an arc can reach: head, chest and the lowest leg box.
void character_points(const CharacterHitboxSet& set, Vec3 out[3]) {
    out[0] = group_point(set, kHitHead);
    out[1] = group_point(set, kHitChest);
    out[2] = (set.mins + set.maxs) * 0.5f;
    f32 low = 1e30f;
    for (u32 i = 0; i < set.count; ++i) {
        if (set.groups[i] == kHitLeg && set.boxes[i].center.z < low) {
            low = set.boxes[i].center.z;
            out[2] = set.boxes[i].center;
        }
    }
}

// Nothing solid (a brush or a Barrier) lies between a and b.
bool clear_line(const SpellWorld& sw, Vec3 a, Vec3 b) {
    return !sw.trace.trace_brushes(a, b, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
}

// Whether `target` is on the attacker's team (an attacker without a team has none).
bool same_team(const GameWorld& w, EntityHandle attacker, u32 target) {
    const EntityCore* a = w.entity(attacker);
    return a && a->team != kTeamNone && w.entities().at(target).team == a->team;
}

}  // namespace

GameEvent* combat_spell_event(GameWorld& w, u8 kind, bool alt, EntityHandle entity, u16 item_id) {
    GameEvent* ev = w.push_event(GameEventType::Spell, entity);
    if (!ev) return nullptr;
    ev->flags = static_cast<u8>(kind | (alt ? kSpellEvAltFlag : 0));
    ev->id2 = static_cast<u16>(item_id + 1u);
    return ev;
}

void combat_fx_event(GameWorld& w, EntityHandle source, u16 fx, Vec3 pos, Vec3 dir, f32 scale) {
    if (!fx) return;
    if (GameEvent* ev = w.push_event(GameEventType::Fx, source)) {
        ev->id = fx;
        ev->position = pos;
        ev->normal = dir;
        ev->fparam = scale;
    }
}

void combat_sound_event(GameWorld& w, EntityHandle source, u16 sound, Vec3 pos, u8 flags) {
    if (!sound) return;
    if (GameEvent* ev = w.push_event(GameEventType::Sound, source)) {
        ev->id = sound;
        ev->position = pos;
        ev->fparam = 1.0f;
        ev->flags = flags;  // 1 = distant layer (play beyond the near sound's audible range)
    }
}

// ---- ServerSpellTraceWorld ------------------------------------------------------------------------

bool ServerSpellTraceWorld::live_boxes(const GameWorld& w, const CharacterHitboxModel& model, u32 entity,
                                       CharacterHitboxSet& out, LagCompRecord* record) {
    if (entity >= kMaxEntities || !w.entities().live(entity)) return false;
    const EntityCore& e = w.entities().at(entity);
    Vec3 feet;
    f32 yaw = 0.0f;
    HitboxPose pose = HitboxPose::Idle;
    bool alive = false;
    if (const PlayerComponent* p = w.players().get(entity)) {
        alive = p->alive && !e.has(kEntDead);
        feet = p->pm.origin + Vec3(0.0f, 0.0f, pmove_hull_mins(p->pm).z);
        yaw = e.angles.yaw;
        pose = hitbox_pose_for_pmove(p->pm);
    } else if (const DummyComponent* d = w.dummies().get(entity)) {
        alive = !d->dead && !e.has(kEntDead);
        feet = e.origin + Vec3(0.0f, 0.0f, e.mins.z);
        yaw = d->yaw;
        pose = d->ducked ? HitboxPose::Crouch
                         : (grim::length2d(e.velocity) > kHitboxRunSpeed ? HitboxPose::Run : HitboxPose::Idle);
    } else if (const MinionComponent* m = w.minions().get(entity)) {
        alive = !m->dead && !e.has(kEntDead);
        feet = e.origin + Vec3(0.0f, 0.0f, e.mins.z);
        yaw = e.angles.yaw;
        pose = grim::length2d(e.velocity) > kHitboxRunSpeed ? HitboxPose::Run : HitboxPose::Idle;
    } else {
        return false;
    }
    if (record) {
        record->handle = w.entities().handle_of(entity).value;
        record->feet = feet;
        record->yaw = yaw;
        record->entity = static_cast<u16>(entity);
        record->pose = static_cast<u8>(pose);
        record->alive = alive ? 1 : 0;
    }
    if (!alive) return false;
    model.place(pose, feet, yaw, out);
    return true;
}

void ServerSpellTraceWorld::use_live() {
    rewound_ = nullptr;
    count_ = 0;
    if (!world_ || !model_) return;
    const u32 hw = world_->entities().high_water();
    for (u32 i = 1; i < hw && count_ < kLagCompMaxCharacters; ++i) {
        if (!world_->players().has(i) && !world_->dummies().has(i) && !world_->minions().has(i)) continue;
        if (live_boxes(*world_, *model_, i, sets_[count_])) entities_[count_++] = i;
    }
}

grim::TraceResult ServerSpellTraceWorld::trace_brushes(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const {
    grim::TraceResult tr = world_->collision().trace(start, end, mins, maxs, mask);
    if (!(mask & grim::gbsp::kContentsSolid)) return tr;
    // Arcane Barriers stop spells like a wall that is not a brush (kTraceModelBarrier).
    Vec3 n;
    const f32 f = world_->trace_barriers(start, end, grim::max(grim::max(maxs.x, maxs.y), maxs.z), nullptr, &n);
    if (!(f < tr.fraction)) return tr;
    tr = grim::TraceResult{};
    tr.fraction = f;
    tr.end_pos = start + (end - start) * f;
    tr.normal = n;
    tr.plane_dist = grim::dot(n, tr.end_pos);
    tr.contents = grim::gbsp::kContentsSolid;
    tr.model = kTraceModelBarrier;
    tr.brush = -1;
    return tr;
}

u32 ServerSpellTraceWorld::point_contents(Vec3 p) const { return world_->collision().point_contents(p); }

u8 ServerSpellTraceWorld::brush_surface(i32 brush) const {
    const grim::Span<const u8> s = world_->brush_surfaces();
    return brush >= 0 && static_cast<usize>(brush) < s.size() ? s[static_cast<usize>(brush)] : 0;
}

u32 ServerSpellTraceWorld::character_count() const { return rewound_ ? rewound_->count() : count_; }

const CharacterHitboxSet& ServerSpellTraceWorld::character_boxes(u32 i) const {
    return rewound_ ? rewound_->boxes(i) : sets_[i < count_ ? i : 0];
}

u32 ServerSpellTraceWorld::character_entity(u32 i) const {
    return rewound_ ? rewound_->entity(i) : entities_[i < count_ ? i : 0];
}

// ---- Statuses ----------------------------------------------------------------------------------------

void combat_apply_status(SpellWorld& sw, EntityHandle target, EntityHandle attacker, const ItemSpellDef& def, u8 status,
                         f32 seconds, f32 ward_pen) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    const u32 index = target.index();
    PlayerComponent* p = w.players().get(index);
    const u32 ticks = seconds_to_ticks(seconds);
    if (ticks == 0) return;
    u32 end = tick + ticks;
    if (status == kStatusBurn && index < kMaxEntities) {
        BurnState& b = sw.burns[index];
        if (b.end_tick == 0 || b.next_tick > b.end_tick) b.next_tick = tick + kBurnTickInterval;
        if (end > b.end_tick) b.end_tick = end;
        end = b.end_tick;
        b.attacker = attacker;
        b.item = static_cast<u16>(def.item_id + 1u);
        b.ward_pen = ward_pen;
    }
    const bool deepens = p && status_deepens(p->status_end_tick, status, tick);
    if (p) end = status_apply(p->status_end_tick, status, tick, seconds);
    if (deepens) {
        // A Chill on a Chilled character also Rimes it (arsenal-v2 2.12).
        if (GameEvent* ev = combat_spell_event(w, kSpellEvStatus, false, target, def.item_id)) {
            ev->other = attacker;
            ev->position = w.entities().at(index).origin;
            ev->id = kStatusRime;
            ev->iparam = static_cast<i32>(p->status_end_tick[kStatusRime]);
            ev->fparam = kChillDeepenSeconds;
        }
    }
    if (GameEvent* ev = combat_spell_event(w, kSpellEvStatus, false, target, def.item_id)) {
        ev->other = attacker;
        ev->position = w.entities().at(index).origin;
        ev->id = status;
        ev->iparam = static_cast<i32>(end);
        ev->fparam = seconds;
    }
}

void combat_apply_statuses(SpellWorld& sw, EntityHandle target, EntityHandle attacker, const ItemSpellDef& def,
                           const CastDef& cast) {
    for (u32 i = 0; i < cast.on_hit_count; ++i) {
        const OnHitEffect& e = cast.on_hit[i];
        if (e.kind == OnHitKind::Status)
            combat_apply_status(sw, target, attacker, def, e.status, e.seconds, cast.ward_pen);
    }
}

void combat_run_statuses(SpellWorld& sw) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw && i < kMaxEntities; ++i) {
        BurnState& b = sw.burns[i];
        if (b.end_tick == 0) continue;
        const EntityCore& e = w.entities().at(i);
        if (e.type == EntityType::None || e.has(kEntDead) || !e.has(kEntDamageable)) {
            b = BurnState{};
            continue;
        }
        if (tick >= b.next_tick && b.next_tick <= b.end_tick) {
            DamageInfo info;
            info.amount = kBurnDamagePerTick;
            info.attacker = w.entity(b.attacker) ? b.attacker : kNullEntity;
            info.inflictor = info.attacker;
            info.type = DamageType::Fire;
            info.item = b.item;
            info.flags = kDamageNoKnockback | kDamageNoTag;
            info.ward_penetration = b.ward_pen;
            info.point = e.origin;
            b.next_tick += kBurnTickInterval;
            w.apply_damage(w.entities().handle_of(i), info);
        }
        if (b.next_tick > b.end_tick) b = BurnState{};
    }
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p || !p->alive) continue;
        p->speed_scale = status_speed_scale(p->status_end_tick, tick);
    }
}

// ---- Hitscan, cone pellets, melee -------------------------------------------------------------------------

namespace {

void damage_brush_entity(SpellWorld& sw, EntityHandle attacker, const ItemSpellDef& def, const CastDef& cast, i32 model,
                         f32 amount, Vec3 point, Vec3 dir) {
    GameWorld& w = *sw.world;
    const EntityHandle ent = model == kTraceModelBarrier ? w.barrier_at(point, 2.0f) : w.entity_for_model(model);
    if (!ent) return;
    DamageInfo info;
    info.amount = amount;
    info.attacker = attacker;
    info.inflictor = attacker;
    info.type = def.damage_type;
    info.item = static_cast<u16>(def.item_id + 1u);
    info.ward_penetration = cast.ward_pen;
    info.point = point;
    info.direction = dir;
    if (const BreakableComponent* b = w.breakables().get(ent.index())) {
        if (b->material < 8 && (cast.breaks & (1u << b->material))) info.flags |= kDamageInstantKill;
    }
    w.apply_damage(ent, info);
}

// The characters a shot's traces see: where its human caster saw them (lag compensation) or live.
void begin_shot_trace(SpellWorld& sw, EntityHandle caster, bool lag_compensate, const SpellShot& shot,
                      const UserCmd& cmd) {
    bool rewound = false;
    if (lag_compensate) {
        const f32 t = LagCompensator::target_time(cmd, sw.world->tick(), sw.settings.max_unlag, shot.time);
        rewound = sw.lagcomp.rewind(sw.history, *sw.hitboxes, t, caster.index());
    }
    if (rewound) {
        sw.trace.use_rewound(&sw.lagcomp);
        ++sw.stats.rewinds;
    } else {
        sw.trace.use_live();
    }
}

void end_shot_trace(SpellWorld& sw) {
    sw.trace.stop_rewound();
    sw.lagcomp.restore();
    sw.live_dirty = true;
}

void spell_tracer_event(GameWorld& w, EntityHandle caster, EntityHandle hit, const ItemSpellDef& def, const CastDef& cd,
                        bool alt, Vec3 from, Vec3 to, i32 flags) {
    if (GameEvent* ev = combat_spell_event(w, kSpellEvTracer, alt, caster, def.item_id)) {
        ev->other = hit;
        ev->position = from;
        ev->normal = to;
        ev->id = cd.tracer.beam.id;
        ev->iparam = static_cast<i32>(cd.tracer.segments) | (flags << 8);
        ev->fparam = cd.tracer.noise;
        ev->fparam2 = grim::length(to - from);
    }
}

// Area damage of a spell (no hit group, no knockback) and its on_hit statuses: chain jumps, auras
// and streams. Returns what apply_damage did.
DamageResult area_hit(SpellWorld& sw, EntityHandle attacker, EntityHandle inflictor, const ItemSpellDef& def,
                      const CastDef& cd, EntityHandle target, f32 amount, Vec3 point, Vec3 dir) {
    GameWorld& w = *sw.world;
    DamageInfo info;
    info.amount = amount;
    info.attacker = attacker;
    info.inflictor = inflictor;
    info.type = def.damage_type;
    info.item = static_cast<u16>(def.item_id + 1u);
    info.flags = kDamageArea | kDamageNoKnockback;
    info.ward_penetration = cd.ward_pen;
    info.point = point;
    info.direction = dir;
    const DamageResult res = w.apply_damage(target, info);
    if (res.applied) combat_apply_statuses(sw, target, attacker, def, cd);
    combat_sound_event(w, target, cd.hit_sound.id, point);
    if (GameEvent* ev = w.push_event(GameEventType::Impact, target)) {
        ev->other = attacker;
        ev->position = point;
        ev->normal = -dir;
        ev->id = cd.impact_fx.id;
        ev->iparam = kHitGeneric;
        ev->fparam = res.to_health;
    }
    ++sw.stats.character_hits;
    return res;
}

// The nearest living character to `from` within `radius` with a clear line, that is not the
// attacker, not on its team and not in `skip` (chain jumps, auras). Its chest in `*point`.
EntityHandle nearest_enemy(const SpellWorld& sw, EntityHandle attacker, Vec3 from, f32 radius, const u32* skip,
                           u32 skip_count, Vec3* point) {
    const GameWorld& w = *sw.world;
    EntityHandle best;
    f32 best_d = radius;
    for (u32 i = 0; i < sw.trace.character_count(); ++i) {
        const u32 e = sw.trace.character_entity(i);
        bool skipped = e == attacker.index() || same_team(w, attacker, e);
        for (u32 k = 0; k < skip_count && !skipped; ++k) skipped = skip[k] == e;
        if (skipped) continue;
        const Vec3 chest = group_point(sw.trace.character_boxes(i), kHitChest);
        const f32 d = grim::length(chest - from);
        if (d > best_d || !clear_line(sw, from, chest)) continue;
        best_d = d;
        best = w.entities().handle_of(e);
        *point = chest;
    }
    return best;
}

// Chain (arsenal-v2 2.4): from `first`, hit for `damage`, the bolt jumps to up to chain.count
// other enemies, each for the previous damage x damage_mult.
void chain_from(SpellWorld& sw, EntityHandle caster, const ItemSpellDef& def, const CastDef& cd, bool alt,
                EntityHandle first, Vec3 first_point, f32 damage) {
    constexpr u32 kMaxChainHits = 9;  // the first target and up to 8 jumps (ChainDef::count <= 8)
    u32 hit[kMaxChainHits] = {first.index()};
    u32 hits = 1;
    sw.trace.use_live();
    Vec3 from = first_point;
    for (u32 j = 0; j < cd.chain.count && hits < kMaxChainHits; ++j) {
        Vec3 to;
        const EntityHandle next = nearest_enemy(sw, caster, from, cd.chain.radius, hit, hits, &to);
        if (!next) break;
        damage *= cd.chain.damage_mult;
        hit[hits++] = next.index();
        spell_tracer_event(*sw.world, caster, next, def, cd, alt, from, to, kTracerHitCharacter);
        area_hit(sw, caster, caster, def, cd, next, damage, to, grim::normalize_or(to - from, Vec3(1, 0, 0)));
        from = to;
    }
    sw.live_dirty = true;
}

void hitscan_shot(SpellWorld& sw, EntityHandle caster, bool lag_compensate, const ItemSpellDef& def,
                  const SpellShot& shot, const UserCmd& cmd) {
    GameWorld& w = *sw.world;
    const CastDef& cd = def.cast[shot.cast];
    begin_shot_trace(sw, caster, lag_compensate, shot, cmd);
    HitscanResult r;
    hitscan_resolve(sw.trace, cd, shot.origin, shot.dir, caster.index(), sw.penetration, cd.electrify.enabled, &r);
    end_shot_trace(sw);
    f32 chain_damage = 0.0f;
    Vec3 chain_point;

    const u16 impact_fx = first_on_hit_id(cd, OnHitKind::Fx) ? first_on_hit_id(cd, OnHitKind::Fx) : cd.impact_fx.id;
    const u16 decal_fx = first_on_hit_id(cd, OnHitKind::Decal) ? first_on_hit_id(cd, OnHitKind::Decal) : cd.decal.id;
    EntityHandle hit_entity;
    i32 tracer_flags = 0;
    for (u32 k = 0; k < r.count; ++k) {
        const HitscanImpact& imp = r.impacts[k];
        if (imp.character) {
            const EntityHandle target = w.entities().handle_of(imp.entity);
            const f32 raw = spell_hit_damage(cd, imp.distance, imp.damage_scale);
            DamageInfo info;
            info.amount = raw;
            info.attacker = caster;
            info.inflictor = caster;
            info.hit_group = cd.hit_groups ? imp.hit_group : static_cast<u8>(kHitGeneric);
            info.type = def.damage_type;
            info.item = static_cast<u16>(def.item_id + 1u);
            info.ward_penetration = cd.ward_pen;
            info.headshot_mult = cd.headshot_mult;
            info.point = imp.point;
            info.direction = shot.dir;
            // A cone's knockback is per cast: each pellet that hits pushes its share (Gale Staff).
            info.knockback = cd.delivery == CastDelivery::Cone && cd.pellets > 1
                                 ? cd.knockback / static_cast<f32>(cd.pellets)
                                 : cd.knockback;
            const DamageResult res = w.apply_damage(target, info);
            if (res.applied) combat_apply_statuses(sw, target, caster, def, cd);
            if (GameEvent* ev = w.push_event(GameEventType::Impact, target)) {
                ev->other = caster;
                ev->position = imp.point;
                ev->normal = imp.normal;
                ev->id = impact_fx;
                ev->iparam = info.hit_group;
                ev->fparam = res.to_health;
            }
            combat_sound_event(w, target, cd.hit_sound.id, imp.point);
            log_hit(sw, caster, def, target, info.hit_group, imp.distance, raw, res,
                    imp.damage_scale < 1.0f ? " (through a wall)" : "");
            ++sw.stats.character_hits;
            hit_entity = target;
            tracer_flags |= kTracerHitCharacter;
            chain_damage = raw;
            chain_point = imp.point;
        } else {
            damage_brush_entity(sw, caster, def, cd, imp.model, spell_hit_damage(cd, imp.distance, imp.damage_scale),
                                imp.point, shot.dir);
            if (GameEvent* ev =
                    w.push_event(GameEventType::Impact, imp.model >= 1 ? w.entity_for_model(imp.model) : kNullEntity)) {
                ev->other = caster;
                ev->position = imp.point;
                ev->normal = imp.normal;
                ev->id = impact_fx;
                ev->id2 = imp.surface;
            }
            combat_fx_event(w, kNullEntity, decal_fx, imp.point, imp.normal, 1.0f);
            if (imp.penetrated) {
                ++sw.stats.penetrations;
                tracer_flags |= kTracerPenetrated;
            }
            ++sw.stats.world_hits;
            tracer_flags |= kTracerHitWorld;
        }
    }
    // A channelled beam is drawn by the clients from the caster's view (no tracer per tick).
    if (!cd.channel) {
        spell_tracer_event(w, caster, hit_entity, def, cd, shot.cast != 0, shot.origin, r.end, tracer_flags);
    }
    if (cd.chain.count && hit_entity && w.entity(hit_entity)) {
        chain_from(sw, caster, def, cd, shot.cast != 0, hit_entity, chain_point, chain_damage);
    }
    // Storm meets water (PROJECT_PLAN 9.10): damage + Shock to characters in the water near the crossing point.
    if (r.water && cd.electrify.enabled && cd.electrify.radius > 0.0f) {
        EntityHandle targets[kMaxRadiusTargets];
        const u32 n = w.entities_in_radius(r.water_point, cd.electrify.radius, targets, kMaxRadiusTargets);
        u32 hits = 0;
        for (u32 i = 0; i < n; ++i) {
            const EntityCore* e = w.entity(targets[i]);
            if (!e || (e->type != EntityType::Player && e->type != EntityType::Dummy)) continue;
            const grim::Bounds b = e->abs_bounds();
            if (!(w.collision().box_contents(b.mins, b.maxs, grim::gbsp::kMaskLiquid))) continue;
            DamageInfo info;
            info.amount = cd.electrify.damage;
            info.attacker = caster;
            info.inflictor = caster;
            info.type = DamageType::Storm;
            info.item = static_cast<u16>(def.item_id + 1u);
            info.flags = kDamageNoKnockback | kDamageArea;
            info.ward_penetration = cd.ward_pen;
            info.point = r.water_point;
            if (w.apply_damage(targets[i], info).applied) {
                if (PlayerComponent* p = w.players().get(targets[i].index())) {
                    status_apply(p->status_end_tick, kStatusShock, w.tick(), 0.25f);
                }
                ++hits;
            }
        }
        if (GameEvent* ev = combat_spell_event(w, kSpellEvElectrify, shot.cast != 0, caster, def.item_id)) {
            ev->position = r.water_point;
            ev->iparam = static_cast<i32>(hits);
            ev->fparam = cd.electrify.radius;
            ev->fparam2 = cd.electrify.damage;
        }
    }
}

void melee_shot(SpellWorld& sw, EntityHandle caster, bool lag_compensate, const ItemSpellDef& def,
                const SpellShot& shot, const UserCmd& cmd) {
    GameWorld& w = *sw.world;
    const CastDef& cd = def.cast[shot.cast];
    begin_shot_trace(sw, caster, lag_compensate, shot, cmd);
    const Vec3 end = shot.origin + shot.dir * cd.range;
    const SpellHit h = spell_trace(sw.trace, shot.origin, end, kMeleeHull, grim::gbsp::kMaskShot, caster.index());
    end_shot_trace(sw);
    bool backstab = false;
    f32 dealt = 0.0f;
    EntityHandle target;
    if (h.hit && h.character) {
        target = w.entities().handle_of(h.entity);
        // Backstab: the attack direction is within 90 degrees of the victim's facing.
        f32 s = 0.0f, c = 1.0f;
        grim::det_sincos(grim::deg_to_rad(yaw_of(w, h.entity)), &s, &c);
        backstab = shot.dir.x * c + shot.dir.y * s > 0.0f;
        const f32 raw =
            backstab ? (cd.backstab_damage > 0.0f ? cd.backstab_damage : cd.damage * cd.backstab_mult) : cd.damage;
        DamageInfo info;
        info.amount = raw;
        info.attacker = caster;
        info.inflictor = caster;
        info.hit_group = cd.hit_groups ? h.hit_group : static_cast<u8>(kHitGeneric);
        info.type = def.damage_type;
        info.item = static_cast<u16>(def.item_id + 1u);
        info.ward_penetration = cd.ward_pen;
        info.headshot_mult = cd.headshot_mult;
        info.point = h.end;
        info.direction = shot.dir;
        info.knockback = cd.knockback;
        const DamageResult res = w.apply_damage(target, info);
        dealt = res.to_health;
        if (res.applied) combat_apply_statuses(sw, target, caster, def, cd);
        combat_sound_event(w, target, cd.hit_sound.id, h.end);
        log_hit(sw, caster, def, target, info.hit_group, grim::length(h.end - shot.origin), raw, res,
                backstab ? " (backstab)" : "");
        ++sw.stats.character_hits;
    } else if (h.hit) {
        damage_brush_entity(sw, caster, def, cd, h.model, cd.damage, h.end, shot.dir);
        ++sw.stats.world_hits;
    }
    if (GameEvent* ev = combat_spell_event(w, kSpellEvMelee, shot.cast != 0, caster, def.item_id)) {
        ev->other = target;
        ev->position = shot.origin;
        ev->normal = shot.dir;
        ev->iparam = (h.hit ? 1 : 0) | (backstab ? 2 : 0);
        ev->fparam = cd.range;
        ev->fparam2 = dealt;
    }
}

// One character reached by a stream tick: its entity and the distance to the nearest point reached.
struct StreamHit {
    u32 entity = 0;
    f32 distance = 0.0f;
    Vec3 point;
};

// Whether a stream from `eye` along unit `aim` reaches point `p` (in range, inside the cone, a
// clear line); its distance in `*distance`.
bool stream_reaches(const SpellWorld& sw, const CastDef& cd, Vec3 eye, Vec3 aim, f32 cos_cone, Vec3 p, f32* distance) {
    const Vec3 d = p - eye;
    const f32 len = grim::length(d);
    if (len > cd.range) return false;
    if (len > 1.0f && grim::dot(d, aim) < cos_cone * len) return false;
    *distance = len;
    return clear_line(sw, eye, p);
}

// The breakables of the stream's `breaks` materials it reaches break (fire breaks wood).
void stream_breaks(SpellWorld& sw, EntityHandle caster, const ItemSpellDef& def, const CastDef& cd, Vec3 eye, Vec3 aim,
                   f32 cos_cone) {
    GameWorld& w = *sw.world;
    EntityHandle targets[kMaxRadiusTargets];
    const u32 n = w.entities_in_radius(eye, cd.range, targets, kMaxRadiusTargets);
    for (u32 i = 0; i < n; ++i) {
        const BreakableComponent* b = w.breakables().get(targets[i].index());
        const EntityCore* e = w.entity(targets[i]);
        if (!b || !e || b->broken || b->material >= 8 || !(cd.breaks & (1u << b->material))) continue;
        const grim::Bounds bounds = e->abs_bounds();
        const Vec3 c = (bounds.mins + bounds.maxs) * 0.5f;
        const Vec3 d = c - eye;
        const f32 len = grim::length(d);
        if (len > cd.range || (len > 1.0f && grim::dot(d, aim) < cos_cone * len)) continue;
        const grim::TraceResult tr = sw.trace.trace_brushes(eye, c, Vec3(), Vec3(), grim::gbsp::kMaskShot);
        if (tr.hit() && w.entity_for_model(tr.model) != targets[i]) continue;
        DamageInfo info;
        info.amount = cd.damage;
        info.attacker = caster;
        info.inflictor = caster;
        info.type = def.damage_type;
        info.item = static_cast<u16>(def.item_id + 1u);
        info.flags = kDamageInstantKill;
        info.point = c;
        w.apply_damage(targets[i], info);
    }
}

// Stream delivery (arsenal-v2 2.2): every living character but the caster with a point inside the
// cone, in range and in clear sight takes the tick's damage once, linear falloff with distance.
void stream_shot(SpellWorld& sw, EntityHandle caster, bool lag_compensate, const ItemSpellDef& def,
                 const SpellShot& shot, const UserCmd& cmd) {
    const CastDef& cd = def.cast[shot.cast];
    f32 sin_cone = 0.0f, cos_cone = 1.0f;
    grim::det_sincos(grim::deg_to_rad(cd.cone_angle), &sin_cone, &cos_cone);
    StreamHit hits[kLagCompMaxCharacters];
    u32 count = 0;
    begin_shot_trace(sw, caster, lag_compensate, shot, cmd);
    for (u32 i = 0; i < sw.trace.character_count() && count < kLagCompMaxCharacters; ++i) {
        const u32 entity = sw.trace.character_entity(i);
        if (entity == caster.index()) continue;
        Vec3 points[3];
        character_points(sw.trace.character_boxes(i), points);
        for (const Vec3& p : points) {
            f32 distance = 0.0f;
            if (!stream_reaches(sw, cd, shot.origin, shot.dir, cos_cone, p, &distance)) continue;
            hits[count++] = StreamHit{entity, distance, p};
            break;
        }
    }
    end_shot_trace(sw);
    GameWorld& w = *sw.world;
    for (u32 i = 0; i < count; ++i) {
        const EntityHandle target = w.entities().handle_of(hits[i].entity);
        const f32 raw = spell_stream_damage(cd, hits[i].distance);
        const DamageResult res = area_hit(sw, caster, caster, def, cd, target, raw, hits[i].point, shot.dir);
        log_hit(sw, caster, def, target, kHitGeneric, hits[i].distance, raw, res, " (stream)");
    }
    if (cd.breaks) stream_breaks(sw, caster, def, cd, shot.origin, shot.dir, cos_cone);
}

void spawn_projectile(SpellWorld& sw, EntityHandle caster, const ItemSpellDef& def, const SpellShot& shot) {
    GameWorld& w = *sw.world;
    const CastDef& cd = def.cast[shot.cast];
    const EntityHandle ph = w.spawn_entity(EntityType::Projectile, "spell_projectile");
    if (!ph) return;
    ProjectileComponent* pc = w.projectiles().add(ph.index());
    if (!pc) {
        game_log(w, grim::LogLevel::Warn, "spells: projectile pool full (%u), cast dropped", kMaxProjectiles);
        w.free_entity(ph);
        return;
    }
    const f32 gravity = projectile_gravity(cd, w.move_vars().gravity);
    // Draw casts (Longbow): speed and damage from the minimum to the full draw.
    const bool draw = cd.draw.time > 0.0f;
    const f32 power = grim::clamp(shot.power, 0.0f, 1.0f);
    const f32 speed = draw ? grim::lerp(cd.draw.speed_min, cd.speed, power) : cd.speed;
    const f32 damage = draw ? grim::lerp(cd.draw.damage_min, cd.damage, power) : cd.damage;
    *pc = ProjectileComponent{};
    pc->traj = projectile_trajectory(shot.origin, shot.dir, speed, gravity, shot.time);
    pc->owner = caster;
    pc->item = static_cast<u16>(def.item_id + 1u);
    pc->spell = static_cast<u16>(def.item_id * 2u + shot.cast);
    const u32 life = seconds_to_ticks(cd.lifetime);
    pc->expire_tick = w.tick() + (life > 0 ? life : 1u);
    pc->predict_id = shot.predict_id;
    pc->flags = shot.cast;
    pc->radius = cd.radius;
    pc->direct_damage = damage;
    pc->splash_damage = cd.splash.enabled ? cd.splash.damage : 0.0f;
    pc->splash_radius = cd.splash.enabled ? cd.splash.radius : 0.0f;
    pc->ward_penetration = cd.ward_pen;
    pc->user[0] = shot.index;
    pc->user[1] = shot.time;
    pc->user[kProjectileBounces] = 0;
    pc->user[kProjectileNextAura] = w.tick() + grim::max(seconds_to_ticks(cd.aura.interval), 1u);
    EntityCore& e = *w.entity(ph);
    const EntityCore* owner = w.entity(caster);
    e.origin = shot.origin;
    e.velocity = shot.dir * speed;
    e.owner = caster;
    e.team = owner ? owner->team : static_cast<u8>(kTeamNone);
    e.angles = grim::vec_to_angles(shot.dir);
    e.mins = Vec3(-cd.radius);
    e.maxs = Vec3(cd.radius);
    // Replicated presentation (EntityState): anim_seq = flight fx, anim_cycle = trail fx (fx ids < 128),
    // loop_sound, and the entity event Spell with parm = spell id (item id * 2 + cast) naming the definition.
    e.anim_seq = cd.projectile_fx.flight_fx();
    e.anim_cycle = static_cast<u8>(cd.projectile_fx.trail.id < 256 ? cd.projectile_fx.trail.id : 0);
    e.loop_sound = cd.loop_sound.id;
    w.entity_event(ph, GameEventType::Spell, static_cast<u8>(pc->spell < 256 ? pc->spell : 0));
    if (GameEvent* ev = combat_spell_event(w, kSpellEvProjectile, shot.cast != 0, caster, def.item_id)) {
        ev->other = ph;
        ev->position = shot.origin;
        ev->normal = shot.dir;
        ev->id = cd.projectile_fx.flight_fx();
        ev->iparam = static_cast<i32>(shot.predict_id);
        ev->fparam = speed;
        ev->fparam2 = cd.projectile_fx.scale;
    }
    ++sw.stats.projectiles;
}

// A new cast's flash, sounds and dynamic light (a Cast event).
void cast_event(SpellWorld& sw, EntityHandle caster, const ItemSpellDef& def, const SpellShot& shot) {
    GameWorld& w = *sw.world;
    const CastDef& cd = def.cast[shot.cast];
    ++sw.stats.casts;
    if (GameEvent* ev = combat_spell_event(w, kSpellEvCast, shot.cast != 0, caster, def.item_id)) {
        ev->position = shot.origin;
        ev->normal = shot.aim;
        ev->id = cd.cast_fx.id;
        ev->iparam = cd.dlight.enabled ? pack_rgb8(cd.dlight.color) : 0;
        ev->fparam = cd.dlight.enabled ? cd.dlight.radius : 0.0f;
        ev->fparam2 = cd.dlight.time;
    }
    combat_fx_event(w, caster, cd.cast_fx.id, shot.origin, shot.aim, 1.0f);
    combat_sound_event(w, caster, cd.cast_sound.id, shot.origin);
    combat_sound_event(w, caster, cd.cast_sound.far_id, shot.origin, 1);
}

}  // namespace

void combat_execute_cast(SpellWorld& sw, u32 slot, const UserCmd& cmd, const SpellStepResult& step) {
    GameWorld& w = *sw.world;
    const PlayerComponent* p = w.player(slot);
    const EntityHandle caster = w.player_handle(slot);
    if (!p || !caster) return;
    const bool lag_compensate = sw.settings.unlag && !p->bot;
    u32 last_time = 0xFFFFFFFFu;
    u8 last_cast = 0xFF;
    for (u32 i = 0; i < step.shot_count; ++i) {
        const SpellShot& shot = step.shots[i];
        const ItemSpellDef* def = sw.spells.item(shot.item_id);
        if (!def) continue;
        const CastDef& cd = def->cast[shot.cast];
        // A barrier with no room is refused before anything is seen or heard: the charges come back.
        if (shot.delivery == CastDelivery::Barrier && !combat_cast_barrier(sw, slot, *def, shot)) {
            combat_refuse_cast(sw, slot, *def, shot);
            continue;
        }
        // A channel's ticks send no Cast event: its ChannelStart did (sv_spell).
        if (!cd.channel && (shot.time != last_time || shot.cast != last_cast)) {
            last_time = shot.time;
            last_cast = shot.cast;
            cast_event(sw, caster, *def, shot);
        }
        ++sw.stats.shots;
        switch (shot.delivery) {
            case CastDelivery::Hitscan:
            case CastDelivery::Beam:
            case CastDelivery::Cone: hitscan_shot(sw, caster, lag_compensate, *def, shot, cmd); break;
            case CastDelivery::Stream: stream_shot(sw, caster, lag_compensate, *def, shot, cmd); break;
            case CastDelivery::Melee: melee_shot(sw, caster, lag_compensate, *def, shot, cmd); break;
            case CastDelivery::Projectile: spawn_projectile(sw, caster, *def, shot); break;
            case CastDelivery::Leap: combat_cast_leap(sw, slot, cd, shot); break;
            case CastDelivery::Barrier:
                // A utility (the Stone Bulwark) is used up when its wall rises; a focus keeps its charges.
                if (w.items().at(def->item_id).slot == ItemSlot::Utility)
                    w.remove_inventory_item(slot, shot.inventory_index);
                break;
            case CastDelivery::Thrown:
                // The thrown item leaves the hand (and the inventory).
                combat_spawn_thrown(sw, caster, *def, shot);
                w.remove_inventory_item(slot, shot.inventory_index);
                break;
            default: break;
        }
        if (!w.player(slot) || !w.player(slot)->alive) break;  // e.g. killed by electrifying the water it stands in
    }
}

// ---- Projectiles and explosions -----------------------------------------------------------------------------

void combat_explode(SpellWorld& sw, EntityHandle attacker, EntityHandle inflictor, const ItemSpellDef& def,
                    const CastDef& cast, Vec3 center, Vec3 normal, bool hit_world) {
    GameWorld& w = *sw.world;
    const SplashDef& s = cast.splash;
    if (s.enabled) {
        GameWorld::RadiusDamage rd;
        rd.center = center;
        rd.radius = s.radius;
        rd.damage = s.damage;
        rd.knockback = s.knockback;
        rd.self_knockback = s.self_knockback;
        rd.self_damage_scale = s.self_damage_scale;
        rd.ward_penetration = cast.ward_pen;
        rd.attacker = attacker;
        rd.inflictor = inflictor;
        rd.type = def.damage_type;
        rd.item = static_cast<u16>(def.item_id + 1u);
        rd.require_line_of_sight = true;
        w.apply_radius_damage(rd);
        combat_clear_glyphs(sw, inflictor, center, s.radius);  // blasts clear glyphs (arsenal-v2 2.9)
    }
    // Materials the cast breaks (Fireball vs wood, PROJECT_PLAN 9.10).
    if (cast.breaks) {
        EntityHandle targets[kMaxRadiusTargets];
        const f32 radius = grim::max(grim::max(s.enabled ? s.radius : 0.0f, cast.radius + 8.0f),
                                     cast.thrown.field.enabled ? cast.thrown.field.radius : 0.0f);
        const u32 n = w.entities_in_radius(center, radius, targets, kMaxRadiusTargets);
        for (u32 i = 0; i < n; ++i) {
            const BreakableComponent* b = w.breakables().get(targets[i].index());
            if (!b || b->broken || b->material >= 8 || !(cast.breaks & (1u << b->material))) continue;
            DamageInfo info;
            info.amount = s.enabled ? s.damage : cast.damage;
            info.attacker = attacker;
            info.inflictor = inflictor;
            info.type = def.damage_type;
            info.item = static_cast<u16>(def.item_id + 1u);
            info.flags = kDamageInstantKill;
            info.point = center;
            w.apply_damage(targets[i], info);
        }
    }
    if (GameEvent* ev = combat_spell_event(w, kSpellEvExplosion, false, attacker, def.item_id)) {
        ev->other = inflictor;
        ev->position = center;
        ev->normal = normal;
        ev->id = cast.impact_fx.id;
        ev->iparam = cast.dlight.enabled ? pack_rgb8(cast.dlight.color) : 0;
        ev->fparam = s.enabled ? s.radius : 0.0f;
        ev->fparam2 = cast.dlight.enabled ? cast.dlight.radius : 0.0f;
    }
    combat_fx_event(w, kNullEntity, cast.impact_fx.id, center, normal, 1.0f);
    if (hit_world) combat_fx_event(w, kNullEntity, cast.decal.id, center - normal * cast.radius, normal, 1.0f);
    combat_sound_event(w, kNullEntity, cast.impact_sound.id, center);
    ++sw.stats.explosions;
}

namespace {

// Aura (arsenal-v2 2.5): every enemy within the radius of the projectile with a clear line takes
// the aura's damage and the on_hit statuses; a Tracer event draws each arc.
void aura_pulse(SpellWorld& sw, EntityHandle owner, EntityHandle ph, const ItemSpellDef& def, const CastDef& cd,
                Vec3 at) {
    GameWorld& w = *sw.world;
    if (sw.live_dirty) {
        sw.trace.use_live();
        sw.live_dirty = false;
    }
    EntityHandle targets[kLagCompMaxCharacters];
    Vec3 points[kLagCompMaxCharacters];
    u32 n = 0;
    for (u32 i = 0; i < sw.trace.character_count() && n < kLagCompMaxCharacters; ++i) {
        const u32 e = sw.trace.character_entity(i);
        // Never the caster's team (friendly fire off for auras), never the caster.
        if (e == owner.index() || same_team(w, owner, e)) continue;
        const Vec3 chest = group_point(sw.trace.character_boxes(i), kHitChest);
        if (grim::length(chest - at) > cd.aura.radius || !clear_line(sw, at, chest)) continue;
        targets[n] = w.entities().handle_of(e);
        points[n++] = chest;
    }
    for (u32 i = 0; i < n; ++i) {
        spell_tracer_event(w, owner, targets[i], def, cd, false, at, points[i], kTracerHitCharacter);
        area_hit(sw, owner, ph, def, cd, targets[i], cd.aura.damage, points[i],
                 grim::normalize_or(points[i] - at, Vec3(1.0f, 0.0f, 0.0f)));
    }
    if (n) sw.live_dirty = true;
}

// Ricochet (arsenal-v2 2.6): the projectile reflects off the world at `hit` (velocity mirrored
// about the normal) and leaves the hit point on the next tick with its damage x bounce_mult.
void ricochet(SpellWorld& sw, ProjectileComponent& pc, EntityCore& e, const CastDef& cd, const SpellHit& hit) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    const Vec3 v0 = trajectory_velocity(pc.traj, tick);
    const Vec3 v = v0 + (trajectory_velocity(pc.traj, tick + 1) - v0) * hit.fraction;
    const Vec3 r = v - hit.normal * (2.0f * grim::dot(v, hit.normal));
    const f32 speed = grim::length(r);
    const Vec3 from = hit.end + hit.normal * 0.25f;
    pc.traj =
        projectile_trajectory(from, grim::normalize_or(r, hit.normal), speed, pc.traj.gravity, (tick + 1) * kSubTicks);
    pc.direct_damage *= cd.bounce_mult;
    ++pc.user[kProjectileBounces];
    e.origin = from;
    e.velocity = r;
    e.angles = grim::vec_to_angles(grim::normalize_or(r, hit.normal));
    combat_fx_event(w, kNullEntity, cd.impact_fx.id, hit.end, hit.normal, 0.5f);
    combat_sound_event(w, kNullEntity, cd.impact_sound.id, hit.end);
    ++sw.stats.world_hits;
}

// A projectile's direct hit on a character: damage (hit groups when the cast has them), statuses,
// the Impact event.
void projectile_direct_hit(SpellWorld& sw, const ProjectileComponent& pc, EntityHandle owner, EntityHandle ph,
                           const ItemSpellDef& def, const CastDef& cd, const SpellHit& hit, Vec3 dir) {
    GameWorld& w = *sw.world;
    const EntityHandle target = w.entities().handle_of(hit.entity);
    DamageInfo info;
    info.amount = pc.direct_damage;
    info.attacker = owner;
    info.inflictor = ph;
    info.hit_group = cd.hit_groups ? hit.hit_group : static_cast<u8>(kHitGeneric);
    info.type = def.damage_type;
    info.item = pc.item;
    info.ward_penetration = pc.ward_penetration;
    info.headshot_mult = cd.headshot_mult;
    info.point = hit.end;
    info.direction = dir;
    info.knockback = cd.knockback;
    const DamageResult res = w.apply_damage(target, info);
    if (res.applied) combat_apply_statuses(sw, target, owner, def, cd);
    if (GameEvent* ev = w.push_event(GameEventType::Impact, target)) {
        ev->other = owner;
        ev->position = hit.end;
        ev->normal = hit.normal;
        ev->id = cd.impact_fx.id;
        ev->iparam = info.hit_group;
        ev->fparam = res.to_health;
    }
    log_hit(sw, owner, def, target, info.hit_group, grim::length(hit.end - pc.traj.base), pc.direct_damage, res,
            " (direct)");
    ++sw.stats.character_hits;
}

// One tick of one projectile (entity index `i`): expiry, its aura, the sweep, a ricochet or the impact.
void run_projectile(SpellWorld& sw, u32 i, ProjectileComponent& pc) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    const EntityHandle ph = w.entities().handle_of(i);
    EntityCore& e = w.entities().at(i);
    const ItemSpellDef* def = pc.item ? sw.spells.item(pc.item - 1u) : nullptr;
    const u32 cast_index = pc.flags & 1u;
    if (!def || !def->cast[cast_index].defined) {
        w.free_entity(ph);
        return;
    }
    const CastDef& cd = def->cast[cast_index];
    const EntityHandle owner = w.entity(pc.owner) ? pc.owner : kNullEntity;
    if (tick + 1 >= pc.expire_tick) {
        if (GameEvent* ev = combat_spell_event(w, kSpellEvFizzle, cast_index != 0, pc.owner, def->item_id)) {
            ev->other = ph;
            ev->position = e.origin;
            ev->iparam = static_cast<i32>(pc.predict_id);
        }
        w.free_entity(ph);
        return;
    }
    if (cd.aura.enabled && tick >= pc.user[kProjectileNextAura]) {
        pc.user[kProjectileNextAura] = tick + grim::max(seconds_to_ticks(cd.aura.interval), 1u);
        aura_pulse(sw, owner, ph, *def, cd, e.origin);
    }
    if (sw.live_dirty) {
        sw.trace.use_live();
        sw.live_dirty = false;
    }
    Vec3 to;
    const SpellHit hit =
        projectile_sweep(sw.trace, pc.traj, tick, e.origin, pc.radius, pc.owner.index(), &to, !cd.pass_through);
    if (!hit.hit) {
        e.origin = to;
        e.velocity = trajectory_velocity(pc.traj, tick + 1);
        return;
    }
    e.origin = hit.end;
    if (hit.sky) {
        w.free_entity(ph);
        return;
    }
    if (!hit.character && pc.user[kProjectileBounces] < cd.bounces) {
        ricochet(sw, pc, e, cd, hit);
        return;
    }
    const Vec3 dir = grim::normalize_or(trajectory_velocity(pc.traj, tick), Vec3(1.0f, 0.0f, 0.0f));
    if (hit.character) {
        projectile_direct_hit(sw, pc, owner, ph, *def, cd, hit, dir);
    } else {
        damage_brush_entity(sw, owner, *def, cd, hit.model, pc.direct_damage, hit.end, dir);
        ++sw.stats.world_hits;
    }
    // A field where it lands (the Flame Carpet; arsenal-v2 2.7), then the blast.
    if (cd.thrown.field.enabled) combat_spawn_field(sw, owner, *def, cd, hit.end);
    combat_explode(sw, owner, ph, *def, cd, hit.end, hit.normal, !hit.character);
    sw.live_dirty = true;
    w.free_entity(ph);
}

}  // namespace

void combat_run_projectiles(SpellWorld& sw) {
    GameWorld& w = *sw.world;
    sw.live_dirty = true;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        ProjectileComponent* pc = w.projectiles().get(i);
        if (!pc || !w.entities().live(i)) continue;
        if (pc->flags & kProjectileThrown) {
            combat_run_thrown(sw, i);
            continue;
        }
        if (pc->flags & kProjectileSignature) continue;  // sv_archetypes moves its bolts
        run_projectile(sw, i, *pc);
    }
}

void combat_record_history(SpellWorld& sw) {
    GameWorld& w = *sw.world;
    LagCompRecord recs[kLagCompMaxCharacters];
    u32 n = 0;
    CharacterHitboxSet scratch;
    const u32 hw = w.entities().high_water();
    for (u32 i = 1; i < hw && n < kLagCompMaxCharacters; ++i) {
        if (!w.players().has(i) && !w.dummies().has(i) && !w.minions().has(i)) continue;
        LagCompRecord rec;
        ServerSpellTraceWorld::live_boxes(w, *sw.hitboxes, i, scratch, &rec);
        if (rec.handle == 0) continue;
        recs[n++] = rec;
    }
    sw.history.record(w.tick() + 1, recs, n);
}

}  // namespace game

// Triggers, targets, lights, toggles, breakables and zones.
#include "engine/core/log.h"
#include "game/server/gw_internal.h"

namespace game {

namespace {

constexpr u32 kHurtIntervalTicks = 16;  // trigger_hurt / lava apply damage every 0.25 s
constexpr u32 kMaxFireDepth = 8;        // target chains deeper than this are cut (loops)
constexpr f32 kBreakTouchSpeed = 200.0f;

DamageType hurt_type(u8 damagetype) {
    switch (damagetype) {
        case 1: return DamageType::Fire;
        case 2: return DamageType::Frost;
        case 3: return DamageType::Crush;
        case 4: return DamageType::Drown;
        case 5: return DamageType::OutOfBounds;
        default: return DamageType::Hazard;
    }
}

// The destination entity of a teleporter: the first entity (index order)
// with that targetname, preferring info_teleport_destination.
const EntityCore* find_destination(const GameWorld& w, u16 name) {
    const EntityCore* fallback = nullptr;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = w.entities().at(i);
        if (e.type == EntityType::None || e.targetname != name) continue;
        if (e.type == EntityType::Info) return &e;
        if (!fallback) fallback = &e;
    }
    return fallback;
}

}  // namespace

void WorldAccess::trigger_touch(GameWorld& w, EntityHandle self, EntityHandle other) {
    TriggerComponent* t = w.triggers().get(self.index());
    if (!t || !t->enabled) return;
    const i32 slot = w.player_slot(other);
    if (slot < 0) return;  // only players touch triggers
    PlayerComponent* p = w.player(static_cast<u32>(slot));
    if (!p || !p->alive) return;
    const u32 tick = w.tick();
    switch (t->kind) {
        case TriggerKind::Hurt: {
            DamageInfo info;
            info.inflictor = self;
            info.type = hurt_type(t->damage_type);
            info.flags = kDamageNoWard | kDamageNoKnockback;
            if (t->damage_type == 5) {
                info.amount = 1000.0f;
                info.flags |= kDamageInstantKill | kDamageIgnoreGod;
                ++t->fired;
                w.apply_damage(other, info);
                break;
            }
            if (tick < t->next_hurt_tick[slot] || !(t->dmg > 0.0f)) break;
            info.amount = t->dmg * (static_cast<f32>(kHurtIntervalTicks) / static_cast<f32>(grim::kTickRate));
            t->next_hurt_tick[slot] = tick + kHurtIntervalTicks;
            ++t->fired;
            w.apply_damage(other, info);
            break;
        }
        case TriggerKind::Push: {
            p->pm.velocity = t->push_dir * t->speed;
            if (t->push_dir.z > 0.0f) {
                p->pm.flags &= ~static_cast<u32>(kPmOnGround);
                p->pm.ground_model = -1;
                p->pm.ground_brush = -1;
            }
            w.entities().at(other.index()).velocity = p->pm.velocity;
            ++t->fired;
            if (t->once) t->enabled = false;
            break;
        }
        case TriggerKind::Teleport: {
            const EntityCore* dest = find_destination(w, t->target);
            if (!dest) {
                if (t->fired == 0) {
                    game_log(w, grim::LogLevel::Warn, "game: trigger_teleport target '%.*s' not found",
                             static_cast<int>(w.name_text(t->target).size()), w.name_text(t->target).data());
                }
                ++t->fired;
                break;
            }
            ++t->fired;
            teleport_player(w, static_cast<u32>(slot), self, dest->origin, dest->angles.yaw, t->keep_momentum,
                            t->silent);
            break;
        }
        case TriggerKind::Water: {
            if (t->liquid != 2 || p->pm.water_level < 1 || tick < p->next_lava_tick) break;
            DamageInfo info;
            info.inflictor = self;
            info.type = DamageType::Fire;
            info.flags = kDamageNoWard | kDamageNoKnockback;
            info.amount = t->dmg * static_cast<f32>(p->pm.water_level) / 3.0f *
                          (static_cast<f32>(kHurtIntervalTicks) / static_cast<f32>(grim::kTickRate));
            p->next_lava_tick = tick + kHurtIntervalTicks;
            w.apply_damage(other, info);
            break;
        }
        case TriggerKind::BuyZone:
        case TriggerKind::Nexus: break;
    }
}

void WorldAccess::trigger_use(GameWorld& w, EntityHandle self, EntityHandle activator) {
    GRIM_UNUSED(activator);
    TriggerComponent* t = w.triggers().get(self.index());
    if (t && (t->kind == TriggerKind::Hurt || t->kind == TriggerKind::Push || t->kind == TriggerKind::Teleport)) {
        t->enabled = !t->enabled;
    }
}

void WorldAccess::teleport_player(GameWorld& w, u32 slot, EntityHandle trigger, Vec3 dest_origin, f32 dest_yaw,
                                  bool keep_momentum, bool silent) {
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    const EntityHandle self = w.player_handle(slot);
    const Vec3 old_origin = p->pm.origin;

    // Telefrag anyone standing on the destination.
    const grim::Bounds dest_box(dest_origin + kHullStandMins, dest_origin + kHullStandMaxs);
    for (u32 other = 0; other < kMaxPlayers; ++other) {
        PlayerComponent* q = w.player(other);
        if (other == slot || !q || !q->alive) continue;
        const grim::Bounds qb(q->pm.origin + pmove_hull_mins(q->pm), q->pm.origin + pmove_hull_maxs(q->pm));
        if (qb.mins.x < dest_box.maxs.x && qb.maxs.x > dest_box.mins.x && qb.mins.y < dest_box.maxs.y &&
            qb.maxs.y > dest_box.mins.y && qb.mins.z < dest_box.maxs.z && qb.maxs.z > dest_box.mins.z) {
            DamageInfo info;
            info.amount = 10000.0f;
            info.attacker = self;
            info.inflictor = trigger;
            info.type = DamageType::Telefrag;
            info.flags = kDamageInstantKill | kDamageIgnoreGod | kDamageNoKnockback;
            w.kill(w.player_handle(other), info);
        }
    }

    const f32 speed = keep_momentum ? grim::length2d(p->pm.velocity) : 0.0f;
    f32 s = 0.0f, c = 1.0f;
    grim::det_sincos(grim::deg_to_rad(dest_yaw), &s, &c);
    const u32 ducked = p->pm.flags & static_cast<u32>(kPmDucked);
    PmoveState st = pmove_spawn_state(dest_origin);
    st.flags |= ducked;
    if (ducked) st.view_offset = kEyeOffsetDuck;
    CollisionPmoveWorld pw(&w.collision());
    pmove_drop_to_floor(st, w.move_vars(), pw, GameWorld::kTeleportDropMax);
    st.velocity = Vec3(c * speed, s * speed, 0.0f);
    if (speed > 0.0f) st.flags &= ~static_cast<u32>(kPmOnGround);  // keep the momentum this tick
    st.flags |= p->pm.flags & static_cast<u32>(kPmJumpHeld | kPmDuckHeld);
    p->pm = st;
    p->forced_angles = Angles(0.0f, dest_yaw, 0.0f);
    ++p->forced_angles_seq;
    EntityCore& e = w.entities().at(self.index());
    e.origin = p->pm.origin;
    e.velocity = p->pm.velocity;
    e.angles = p->forced_angles;
    e.flags |= kEntTeleported;
    e.effect_bits ^= kEfTeleport;
    if (GameEvent* ev = w.push_event(GameEventType::Teleport, self)) {
        ev->other = trigger;
        ev->position = p->pm.origin;
        ev->normal = old_origin;
        ev->iparam = silent ? 1 : 0;
    }
}

void WorldAccess::light_use(GameWorld& w, EntityHandle self, EntityHandle activator) {
    LightComponent* l = w.lights().get(self.index());
    if (!l) return;
    l->on = !l->on;
    if (l->controller) {
        w.set_light_style(l->style, l->on ? l->pattern.view() : std::string_view("a"));
    } else {
        w.set_light_style(l->style, l->on ? "m" : "a");
    }
    if (GameEvent* ev = w.push_event(GameEventType::LightStyle, self)) {
        ev->other = activator;
        ev->id = l->style;
        ev->iparam = l->on ? 1 : 0;
    }
}

void WorldAccess::toggle_use(GameWorld& w, EntityHandle self, EntityHandle activator) {
    GRIM_UNUSED(activator);
    EntityCore* e = w.entity(self);
    if (!e) return;
    switch (e->type) {
        case EntityType::Brush: {
            // func_wall with a targetname: toggles between solid/visible and gone.
            if (e->brush_model < 0) return;
            const bool visible = (e->effect_bits & kEfHidden) == 0;
            w.collision().set_model_solid(static_cast<u32>(e->brush_model), !visible);
            if (visible) {
                e->effect_bits |= kEfHidden;
                e->flags &= static_cast<u16>(~kEntSolid);
            } else {
                e->effect_bits &= static_cast<u16>(~kEfHidden);
                e->flags |= kEntSolid;
            }
            break;
        }
        case EntityType::Effect: {
            e->flags ^= kEntDisabled;
            e->effect_bits ^= kEfHidden;
            break;
        }
        case EntityType::Sound: {
            const u16 id = e->anim_seq;  // ambient_sound keeps its sound id here
            const bool looping =
                (w.map_entities().value_i32(static_cast<u32>(e->map_entity), "spawnflags", 0) & 2) == 0;
            if (!looping) {
                if (GameEvent* ev = w.push_event(GameEventType::Sound, self)) {
                    ev->id = id;
                    ev->position = e->origin;
                    ev->fparam = w.map_entities().value_f32(static_cast<u32>(e->map_entity), "volume", 1.0f);
                }
                break;
            }
            e->flags ^= kEntDisabled;
            e->effect_bits ^= kEfStartOff;
            e->loop_sound = (e->flags & kEntDisabled) ? 0 : id;
            break;
        }
        default: break;
    }
}

void WorldAccess::breakable_touch(GameWorld& w, EntityHandle self, EntityHandle other) {
    const BreakableComponent* b = w.breakables().get(self.index());
    const i32 slot = w.player_slot(other);
    if (!b || b->broken || slot < 0) return;
    if (grim::length(w.player(static_cast<u32>(slot))->pm.velocity) >= kBreakTouchSpeed) {
        breakable_break(w, self, other);
    }
}

void WorldAccess::breakable_break(GameWorld& w, EntityHandle self, EntityHandle attacker) {
    BreakableComponent* b = w.breakables().get(self.index());
    EntityCore* e = w.entity(self);
    if (!b || !e || b->broken) return;
    b->broken = true;
    b->health = 0.0f;
    if (e->brush_model >= 0) w.collision().set_model_solid(static_cast<u32>(e->brush_model), false);
    e->flags = static_cast<u16>((e->flags & ~(kEntSolid | kEntDamageable)) | kEntDead);
    e->effect_bits |= kEfHidden;
    if (GameEvent* ev = w.push_event(GameEventType::Break, self)) {
        ev->other = attacker;
        ev->id = b->material;
        ev->position = e->abs_bounds().center();
    }
    if (e->target) w.fire_targets(e->target, attacker);
}

void GameWorld::restore_breakables() {
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        BreakableComponent* b = breakables_.get(i);
        if (!b || !entities_.live(i)) continue;
        b->health = b->max_health;
        if (!b->broken) continue;
        b->broken = false;
        EntityCore& e = entities_.at(i);
        if (e.brush_model >= 0) collision_.set_model_solid(static_cast<u32>(e.brush_model), true);
        e.flags = static_cast<u16>((e.flags & ~kEntDead) | kEntSolid | kEntDamageable);
        e.effect_bits = static_cast<u16>(e.effect_bits & ~kEfHidden);
    }
}

// ---- Targets, use, lights, zones ----

u32 GameWorld::fire_targets(u16 name, EntityHandle activator) {
    if (name == 0) return 0;
    if (fire_depth_ >= kMaxFireDepth) {
        game_log(*this, grim::LogLevel::Warn, "game: target chain for '%.*s' too deep (loop?), cut",
                 static_cast<int>(name_text(name).size()), name_text(name).data());
        return 0;
    }
    ++fire_depth_;
    u32 fired = 0;
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = entities_.at(i);
        if (e.type == EntityType::None || e.targetname != name || !funcs_[i].use) continue;
        funcs_[i].use(*this, entities_.handle_of(i), activator);
        ++fired;
    }
    --fire_depth_;
    return fired;
}

void GameWorld::use_entity(EntityHandle target, EntityHandle activator) {
    EntityCore* e = entities_.core(target);
    if (!e || !funcs_[target.index()].use) return;
    if (GameEvent* ev = push_event(GameEventType::Use, target)) ev->other = activator;
    funcs_[target.index()].use(*this, target, activator);
}

void GameWorld::set_light_style(u32 style, std::string_view pattern) {
    if (style >= kCsMaxLightStyles) return;
    config_strings_.set(kCsLightStyles + style, pattern);
}

bool GameWorld::in_buy_zone(const grim::Bounds& box, u8 team) const {
    bool inside = false;
    collision_.models_touching_box(box, grim::gbsp::kContentsBuyZone, [&](u32 model) {
        const EntityHandle h = entity_for_model(static_cast<i32>(model));
        const TriggerComponent* t = h ? triggers_.get(h.index()) : nullptr;
        if (t && t->kind == TriggerKind::BuyZone && (team == kTeamNone || t->team == kTeamNone || t->team == team)) {
            inside = true;
        }
    });
    return inside;
}

char GameWorld::nexus_site_at(const grim::Bounds& box) const {
    char site = 0;
    collision_.models_touching_box(box, grim::gbsp::kContentsNexus, [&](u32 model) {
        const EntityHandle h = entity_for_model(static_cast<i32>(model));
        const TriggerComponent* t = h ? triggers_.get(h.index()) : nullptr;
        if (t && t->kind == TriggerKind::Nexus && site == 0) site = t->site;
    });
    return site;
}

}  // namespace game

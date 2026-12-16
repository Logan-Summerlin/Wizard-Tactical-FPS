// Map entity spawning from the .gbsp entity lump, per the FGD
// (editor/trenchbroom/spellstrike.fgd; docs/design/game.md 5.3).
//
// Coordinates: player-sized point entities (info_player_*, info_teleport_
// destination, info_target_dummy) are authored with their origin at the
// HULL CENTRE, 40 units above the floor (hull half height 36 + 4, see
// content/maps/README.md and tools/content_gen/mapgen SPAWN_Z). Players and
// dummies are created with pmove_spawn_state(origin) and dropped to the floor
// (pmove_drop_to_floor), so they rest at floor + 36 + 1/32.
#include <cstring>
#include <iterator>

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/server/gw_internal.h"

namespace game {

namespace {

constexpr f32 kMaxCoord = 65536.0f;

f32 key_f32(const grim::EntityList& ents, u32 i, std::string_view key, f32 fallback, f32 lo, f32 hi) {
    const f32 v = ents.value_f32(i, key, fallback);
    if (!grim::is_finite(v)) return fallback;
    return grim::clamp(v, lo, hi);
}

Vec3 key_origin(const grim::EntityList& ents, u32 i) {
    Vec3 o = ents.origin(i);
    o.x = grim::clamp(o.x, -kMaxCoord, kMaxCoord);
    o.y = grim::clamp(o.y, -kMaxCoord, kMaxCoord);
    o.z = grim::clamp(o.z, -kMaxCoord, kMaxCoord);
    return o;
}

f32 key_yaw(const grim::EntityList& ents, u32 i) {
    const f32 yaw = ents.value_angles(i).yaw;
    return grim::is_finite(yaw) ? grim::clamp(yaw, -36000.0f, 36000.0f) : 0.0f;
}

u32 key_flags(const grim::EntityList& ents, u32 i) {
    const i32 v = ents.value_i32(i, "spawnflags", 0);
    return v > 0 ? static_cast<u32>(v) : 0u;
}

bool starts_with(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(0, p.size()) == p; }

// Mover sounds per FGD "sounds" choice (0 silent, 1 stone, 2 chains, 3 wood, 4 arcane).
void mover_sounds(GameWorld& w, MoverComponent& m, bool plat) {
    if (m.sounds == 0) return;
    ConfigStrings& cs = w.config_strings();
    m.move_sound = cs.sound_index(plat ? "world/plat_move" : "world/door_move");
    m.stop_sound = cs.sound_index("world/door_stop");
}

struct Spawner {
    GameWorld& w;
    const grim::EntityList& ents;
    grim::FixedArray<grim::FixedString<48>, 32> warned;
    i16 light_styles_by_name[kMaxNames + 1];
    u32 next_switchable_style = 32;

    explicit Spawner(GameWorld& world) : w(world), ents(world.map_entities()) {
        for (i16& s : light_styles_by_name) s = -1;
    }

    void warn_once(std::string_view cls, u32 i) {
        for (const auto& s : warned) {
            if (s.view() == cls) return;
        }
        grim::log_warn("game: unknown entity class '%.*s' (entity %u) ignored", static_cast<int>(cls.size()),
                       cls.data(), i);
        warned.push_back(grim::FixedString<48>(cls));
    }

    // Creates the entity of map entity `i` with the common keys.
    EntityHandle make(u32 i, EntityType type, const char* cls, bool use_origin) {
        const EntityHandle h = w.spawn_entity(type, cls);
        if (!h) return h;
        EntityCore& e = *w.entity(h);
        e.map_entity = static_cast<i32>(i);
        e.spawn_tick = 0;
        if (use_origin) e.origin = key_origin(ents, i);
        e.angles = Angles(0.0f, key_yaw(ents, i), 0.0f);
        e.targetname = WorldAccess::intern(w, ents.value(i, "targetname"));
        e.target = WorldAccess::intern(w, ents.value(i, "target"));
        return h;
    }

    // Binds brush model "*N" of map entity `i` to entity `h`. Returns N or -1.
    i32 bind_model(u32 i, EntityHandle h) {
        const i32 model = ents.model_index(i);
        EntityCore& e = *w.entity(h);
        if (model < 1 || static_cast<u32>(model) >= w.collision().model_count()) {
            grim::log_warn("game: %s (entity %u) has no valid brush model", e.classname, i);
            return -1;
        }
        grim::Array<i16>& map = WorldAccess::model_entity(w);
        if (map[static_cast<usize>(model)] >= 0) {
            grim::log_warn("game: brush model *%d used by two entities (entity %u ignored)", model, i);
            return -1;
        }
        map[static_cast<usize>(model)] = static_cast<i16>(h.index());
        e.brush_model = model;
        char name[16];
        grim::str_format(name, sizeof(name), "*%d", model);
        e.model_id = w.config_strings().model_index(name);
        const grim::Bounds b = w.collision().model_world_bounds(static_cast<u32>(model));
        e.origin = Vec3();
        if (!b.empty()) {
            e.mins = b.mins;
            e.maxs = b.maxs;
        }
        return model;
    }

    void spawn_point(u32 i, u8 team, const char* cls) {
        const EntityHandle h = make(i, EntityType::Info, cls, true);
        if (!h) return;
        w.entity(h)->flags |= kEntStatic | kEntHidden;
        SpawnPoint sp;
        sp.origin = w.entity(h)->origin;
        sp.yaw = w.entity(h)->angles.yaw;
        sp.team = team;
        sp.entity = h;
        if (!WorldAccess::spawn_points(w).push_back(sp)) {
            grim::log_warn("game: more than %u spawn points, entity %u ignored", kMaxSpawnPoints, i);
        }
    }

    void dummy(u32 i) {
        const EntityHandle h = make(i, EntityType::Dummy, "info_target_dummy", true);
        if (!h) return;
        DummyComponent* d = w.dummies().add(h.index());
        if (!d) {
            grim::log_warn("game: more than %u dummies, entity %u ignored", kMaxDummies, i);
            w.free_entity(h);
            return;
        }
        EntityCore& e = *w.entity(h);
        d->max_health = key_f32(ents, i, "health", 100.0f, 1.0f, 100000.0f);
        d->health = d->max_health;
        const i32 ward = ents.value_i32(i, "ward", 0);
        d->max_ward = ward >= 1 ? kMaxWard : 0.0f;
        d->ward = d->max_ward;
        d->hood = ward >= 2;
        d->respawn_delay = key_f32(ents, i, "respawn", 3.0f, -1.0f, 3600.0f);
        d->spawnflags = key_flags(ents, i);
        d->yaw = e.angles.yaw;
        // Drop onto the floor like a player.
        CollisionPmoveWorld pw(&w.collision());
        PmoveState st = pmove_spawn_state(e.origin);
        pmove_drop_to_floor(st, w.move_vars(), pw);
        d->home = st.origin;
        e.origin = st.origin;
        e.mins = kHullStandMins;
        e.maxs = kHullStandMaxs;
        e.flags |= kEntSolid | kEntDamageable;
        e.model_id = w.config_strings().model_index("models/characters/dummy");
    }

    void door(u32 i, MoverKind kind) {
        const char* cls = kind == MoverKind::Door ? "func_door" : "func_portcullis";
        const EntityHandle h = make(i, EntityType::Mover, cls, false);
        if (!h) return;
        const i32 model = bind_model(i, h);
        MoverComponent* m = model >= 0 ? w.movers().add(h.index()) : nullptr;
        if (!m) {
            if (model >= 0) grim::log_warn("game: more than %u movers, entity %u ignored", kMaxMovers, i);
            w.free_entity(h);
            return;
        }
        EntityCore& e = *w.entity(h);
        const grim::Bounds b = w.collision().model_world_bounds(static_cast<u32>(model));
        const Vec3 size = b.empty() ? Vec3() : b.size();
        m->kind = kind;
        m->spawnflags = key_flags(ents, i);
        m->sounds = static_cast<u8>(grim::clamp(ents.value_i32(i, "sounds", 0), 0, 4));
        m->lip = key_f32(ents, i, "lip", 8.0f, -4096.0f, 4096.0f);
        e.flags |= kEntSolid;
        if (kind == MoverKind::Door) {
            const Vec3 dir = movedir_from_angle(ents.value_angles(i).yaw);
            f32 dist = grim::abs(dir.x) * size.x + grim::abs(dir.y) * size.y + grim::abs(dir.z) * size.z - m->lip;
            if (!(dist > 0.0f)) dist = 0.0f;
            m->speed = key_f32(ents, i, "speed", 100.0f, 1.0f, 10000.0f);
            m->wait = key_f32(ents, i, "wait", 3.0f, -1.0f, 3600.0f);
            m->dmg = key_f32(ents, i, "dmg", 2.0f, 0.0f, 10000.0f);
            m->health = key_f32(ents, i, "health", 0.0f, 0.0f, 100000.0f);
            m->pos1 = Vec3();
            m->pos2 = dir * dist;
            m->toggle = (m->spawnflags & 32u) != 0;
            m->use_only = (m->spawnflags & 256u) != 0;
            m->use_opens = e.targetname == 0;
            if (m->spawnflags & 1u) {
                // Starts open: rests at pos2 and "opens" back to the editor position.
                const Vec3 open = m->pos2;
                m->pos2 = m->pos1;
                m->pos1 = open;
            }
            if (m->health > 0.0f) e.flags |= kEntDamageable;
            w.funcs(h.index()).use = WorldAccess::door_use;
            if (!m->use_only && e.targetname == 0) w.funcs(h.index()).touch = WorldAccess::door_touch;
            mover_sounds(w, *m, false);
        } else {
            m->speed = key_f32(ents, i, "speed", 48.0f, 1.0f, 10000.0f);
            f32 height = key_f32(ents, i, "height", 0.0f, 0.0f, 65536.0f);
            if (!(height > 0.0f)) height = size.z - m->lip;
            if (!(height > 0.0f)) height = 0.0f;
            m->wait = -1.0f;
            m->dmg = 2.0f;
            m->pos1 = Vec3();
            m->pos2 = Vec3(0.0f, 0.0f, height);
            m->use_opens = (m->spawnflags & 2u) != 0;
            if (!(m->spawnflags & 1u)) {
                // Sandbox: the buy freeze "ends" when the map starts.
                const f32 delay = key_f32(ents, i, "open_delay", 20.0f, 0.0f, 3600.0f);
                m->open_delay = delay;
                m->open_tick = seconds_to_ticks(delay);
                if (m->open_tick == 0) m->open_tick = 1;
            }
            w.funcs(h.index()).use = WorldAccess::portcullis_use;
            mover_sounds(w, *m, false);
        }
        m->offset = m->pos1;
        m->state = MoverState::Closed;
        if (kind == MoverKind::Portcullis && (m->spawnflags & 1u)) {
            m->offset = m->pos2;
            m->state = MoverState::Open;
        }
        m->move_from = m->move_to = m->offset;
        w.collision().set_model_origin(static_cast<u32>(model), m->offset);
        e.origin = m->offset;
        e.mins = b.empty() ? Vec3() : b.mins;
        e.maxs = b.empty() ? Vec3() : b.maxs;
    }

    void plat(u32 i) {
        const EntityHandle h = make(i, EntityType::Mover, "func_plat", false);
        if (!h) return;
        const i32 model = bind_model(i, h);
        MoverComponent* m = model >= 0 ? w.movers().add(h.index()) : nullptr;
        if (!m) {
            w.free_entity(h);
            return;
        }
        EntityCore& e = *w.entity(h);
        const grim::Bounds b = w.collision().model_world_bounds(static_cast<u32>(model));
        const Vec3 size = b.empty() ? Vec3() : b.size();
        m->kind = MoverKind::Plat;
        m->spawnflags = key_flags(ents, i);
        m->sounds = static_cast<u8>(grim::clamp(ents.value_i32(i, "sounds", 0), 0, 4));
        m->speed = key_f32(ents, i, "speed", 150.0f, 1.0f, 10000.0f);
        m->wait = key_f32(ents, i, "wait", 3.0f, 0.0f, 3600.0f);
        m->dmg = 2.0f;
        f32 height = key_f32(ents, i, "height", 0.0f, 0.0f, 65536.0f);
        if (!(height > 0.0f)) height = size.z - 8.0f;
        if (!(height > 0.0f)) height = 0.0f;
        // Drawn raised; starts lowered. "Closed" = down (pos1), "Open" = up (pos2).
        m->pos1 = Vec3(0.0f, 0.0f, -height);
        m->pos2 = Vec3();
        m->low_trigger = (m->spawnflags & 1u) != 0;
        m->offset = m->pos1;
        m->move_from = m->move_to = m->offset;
        m->state = MoverState::Closed;
        mover_sounds(w, *m, true);
        w.collision().set_model_origin(static_cast<u32>(model), m->offset);
        e.origin = m->offset;
        e.mins = b.empty() ? Vec3() : b.mins;
        e.maxs = b.empty() ? Vec3() : b.maxs;
        e.flags |= kEntSolid;
        w.funcs(h.index()).touch = WorldAccess::plat_rider;
        w.funcs(h.index()).use = WorldAccess::plat_use;
    }

    void brush(u32 i, const char* cls, bool solid, bool hidden) {
        const EntityHandle h = make(i, EntityType::Brush, cls, false);
        if (!h) return;
        const i32 model = bind_model(i, h);
        EntityCore& e = *w.entity(h);
        e.flags |= kEntStatic;
        if (hidden) e.flags |= kEntHidden;
        if (model >= 0 && solid) e.flags |= kEntSolid;
        if (model >= 0 && !solid) w.collision().set_model_solid(static_cast<u32>(model), false);
        if (model >= 0 && e.targetname != 0) w.funcs(h.index()).use = WorldAccess::toggle_use;
    }

    void breakable(u32 i) {
        const EntityHandle h = make(i, EntityType::Brush, "func_breakable", false);
        if (!h) return;
        const i32 model = bind_model(i, h);
        BreakableComponent* b = model >= 0 ? w.breakables().add(h.index()) : nullptr;
        if (!b) {
            w.free_entity(h);
            return;
        }
        b->health = key_f32(ents, i, "health", 100.0f, 1.0f, 1000000.0f);
        b->material = static_cast<u8>(grim::clamp(ents.value_i32(i, "material", 0), 0, 4));
        b->spawnflags = key_flags(ents, i);
        EntityCore& e = *w.entity(h);
        e.flags |= kEntSolid | kEntDamageable;
        w.funcs(h.index()).use = [](GameWorld& world, EntityHandle self, EntityHandle activator) {
            WorldAccess::breakable_break(world, self, activator);
        };
        if (b->spawnflags & 4u) w.funcs(h.index()).touch = WorldAccess::breakable_touch;
    }

    TriggerComponent* trigger(u32 i, TriggerKind kind, const char* cls, EntityHandle* out) {
        const EntityHandle h = make(i, EntityType::Trigger, cls, false);
        *out = h;
        if (!h) return nullptr;
        const i32 model = bind_model(i, h);
        TriggerComponent* t = model >= 0 ? w.triggers().add(h.index()) : nullptr;
        if (!t) {
            if (model >= 0) grim::log_warn("game: more than %u triggers, entity %u ignored", kMaxTriggers, i);
            w.free_entity(h);
            *out = kNullEntity;
            return nullptr;
        }
        t->kind = kind;
        t->spawnflags = key_flags(ents, i);
        EntityCore& e = *w.entity(h);
        e.flags |= kEntHidden | kEntStatic;
        w.funcs(h.index()).touch = WorldAccess::trigger_touch;
        w.funcs(h.index()).use = WorldAccess::trigger_use;
        return t;
    }

    void trigger_hurt(u32 i) {
        EntityHandle h;
        TriggerComponent* t = trigger(i, TriggerKind::Hurt, "trigger_hurt", &h);
        if (!t) return;
        t->dmg = key_f32(ents, i, "dmg", 10.0f, 0.0f, 100000.0f);
        t->damage_type = static_cast<u8>(grim::clamp(ents.value_i32(i, "damagetype", 0), 0, 5));
        t->enabled = (t->spawnflags & 1u) == 0;
        t->players_only = (t->spawnflags & 2u) != 0;
    }

    void trigger_push(u32 i) {
        EntityHandle h;
        TriggerComponent* t = trigger(i, TriggerKind::Push, "trigger_push", &h);
        if (!t) return;
        t->push_dir = movedir_from_angle(ents.value_angles(i).yaw);
        t->speed = key_f32(ents, i, "speed", 1000.0f, 0.0f, 10000.0f);
        t->once = (t->spawnflags & 1u) != 0;
        t->players_only = (t->spawnflags & 2u) != 0;
    }

    void trigger_teleport(u32 i) {
        EntityHandle h;
        TriggerComponent* t = trigger(i, TriggerKind::Teleport, "trigger_teleport", &h);
        if (!t) return;
        t->target = w.entity(h)->target;
        // FGD default spawnflags 1 (players only) applies when the key is absent.
        if (!ents.has(i, "spawnflags")) t->spawnflags = 1u;
        t->players_only = (t->spawnflags & 1u) != 0;
        t->silent = (t->spawnflags & 2u) != 0;
        t->keep_momentum = (t->spawnflags & 4u) != 0;
        if (t->target == 0) grim::log_warn("game: trigger_teleport (entity %u) has no target", i);
    }

    void zone(u32 i, TriggerKind kind) {
        EntityHandle h;
        TriggerComponent* t = trigger(i, kind, kind == TriggerKind::BuyZone ? "func_buyzone" : "func_nexus", &h);
        if (!t) return;
        w.funcs(h.index()).touch = nullptr;
        if (kind == TriggerKind::BuyZone) {
            t->team = static_cast<u8>(grim::clamp(ents.value_i32(i, "team", 0), 0, 2));
            w.entity(h)->team = t->team;
        } else {
            const std::string_view site = ents.value(i, "site");
            t->site = (!site.empty() && (site[0] == 'B' || site[0] == 'b')) ? 'B' : 'A';
        }
    }

    void water(u32 i) {
        EntityHandle h;
        TriggerComponent* t = trigger(i, TriggerKind::Water, "func_water", &h);
        if (!t) return;
        t->liquid = static_cast<u8>(grim::clamp(ents.value_i32(i, "liquid", 0), 0, 2));
        t->dmg = t->liquid == 2 ? 30.0f : 0.0f;
        w.funcs(h.index()).use = nullptr;
    }

    u8 switchable_style(u16 name) {
        if (light_styles_by_name[name] >= 0) return static_cast<u8>(light_styles_by_name[name]);
        if (next_switchable_style > 63) {
            grim::log_warn("game: more than 32 switchable light names; '%.*s' shares style 63",
                           static_cast<int>(w.name_text(name).size()), w.name_text(name).data());
            return 63;
        }
        light_styles_by_name[name] = static_cast<i16>(next_switchable_style);
        return static_cast<u8>(next_switchable_style++);
    }

    void light(u32 i, const char* cls) {
        const std::string_view tn = ents.value(i, "targetname");
        if (tn.empty()) return;  // baked, static: nothing at run time
        const EntityHandle h = make(i, EntityType::Light, cls, true);
        if (!h) return;
        LightComponent* l = w.lights().add(h.index());
        if (!l) {
            w.free_entity(h);
            return;
        }
        const u16 name = w.entity(h)->targetname;
        // The light compiler gives every targetname its own switchable style
        // (32, 33, ... in first-seen entity order); see docs/design/game.md 5.4.
        l->style = name ? switchable_style(name) : 0;
        l->on = (key_flags(ents, i) & 1u) == 0;
        w.entity(h)->flags |= kEntStatic | kEntHidden;
        w.funcs(h.index()).use = WorldAccess::light_use;
        if (!l->on) w.set_light_style(l->style, "a");
    }

    void light_controller(u32 i) {
        const EntityHandle h = make(i, EntityType::Light, "light_style_controller", true);
        if (!h) return;
        LightComponent* l = w.lights().add(h.index());
        if (!l) {
            w.free_entity(h);
            return;
        }
        l->controller = true;
        l->style = static_cast<u8>(grim::clamp(ents.value_i32(i, "style", 32), 0, 63));
        l->pattern.assign(ents.value(i, "pattern"));
        for (usize k = 0; k < l->pattern.size(); ++k) {
            const char c = l->pattern[k];
            if (c < 'a' || c > 'z') {
                grim::log_warn("game: light_style_controller (entity %u) pattern has '%c'; using the default", i, c);
                l->pattern.clear();
                break;
            }
        }
        l->on = (key_flags(ents, i) & 1u) == 0;
        w.entity(h)->flags |= kEntStatic | kEntHidden;
        w.funcs(h.index()).use = WorldAccess::light_use;
        w.set_light_style(l->style, l->on ? l->pattern.view() : std::string_view("a"));
    }

    void effect(u32 i, const char* cls, bool brush_model) {
        const EntityHandle h = make(i, EntityType::Effect, cls, !brush_model);
        if (!h) return;
        EntityCore& e = *w.entity(h);
        e.flags |= kEntStatic;
        if (brush_model) {
            const i32 model = bind_model(i, h);
            if (model >= 0) w.collision().set_model_solid(static_cast<u32>(model), false);
        } else {
            e.model_id = w.config_strings().model_index(ents.value(i, "model"));
        }
        if (std::strcmp(cls, "env_sprite") == 0 && (key_flags(ents, i) & 1u)) {
            e.flags |= kEntDisabled | kEntStartOff;
            e.effect_bits |= kEfHidden;
        }
        if (e.targetname) w.funcs(h.index()).use = WorldAccess::toggle_use;
    }

    void sound(u32 i) {
        const EntityHandle h = make(i, EntityType::Sound, "ambient_sound", true);
        if (!h) return;
        EntityCore& e = *w.entity(h);
        e.flags |= kEntStatic;
        const u16 id = w.config_strings().sound_index(ents.value(i, "noise"));
        const u32 flags = key_flags(ents, i);
        e.loop_sound = (flags & 2u) ? 0 : id;  // play-once sounds are events on use
        e.model_id = 0;
        if (flags & 1u) {
            e.flags |= kEntDisabled | kEntStartOff;
            e.effect_bits |= kEfStartOff;
        }
        e.anim_seq = id;  // the sound id, for toggling and play-once events
        if (e.targetname) w.funcs(h.index()).use = WorldAccess::toggle_use;
    }

    void prop(u32 i) {
        const EntityHandle h = make(i, EntityType::Prop, "prop_static", true);
        if (!h) return;
        EntityCore& e = *w.entity(h);
        e.flags |= kEntStatic;
        Vec3 angles;
        if (ents.try_value_vec3(i, "angles", &angles)) e.angles = Angles(angles.x, angles.y, angles.z);
        e.model_id = w.config_strings().model_index(ents.value(i, "model"));
    }

    void map_params(u32 i) {
        const EntityHandle h = make(i, EntityType::Info, "info_map_params", true);
        if (h) w.entity(h)->flags |= kEntStatic | kEntHidden;
        ConfigStrings& cs = w.config_strings();
        cs.set(kCsSky, ents.value(i, "skyname"));
        cs.set(kCsPalette, ents.value(i, "palette"));
        cs.set(kCsRoundTime, ents.value(i, "roundtime"));
        const Vec3 color = ents.value_vec3(i, "fog_color", Vec3(48.0f, 52.0f, 72.0f));
        char fog[kConfigStringLength];
        grim::str_format(fog, sizeof(fog), "%g %g %g %g %g", static_cast<double>(color.x), static_cast<double>(color.y),
                         static_cast<double>(color.z),
                         static_cast<double>(key_f32(ents, i, "fog_start", 1536.0f, 0.0f, 1e6f)),
                         static_cast<double>(key_f32(ents, i, "fog_end", 6000.0f, 0.0f, 1e6f)));
        cs.set(kCsFog, fog);
    }

    void info(u32 i, const char* cls) {
        const EntityHandle h = make(i, EntityType::Info, cls, true);
        if (h) w.entity(h)->flags |= kEntStatic | kEntHidden;
    }

    void spawn(u32 i);
};

// ---- The spawn table ----------------------------------------------------------------------
// Every map entity class the game spawns, by exact classname. This table is
// the game's side of the entity schema (content/defs/entities.gdf): unit_game
// checks that the schema declares exactly these classes (plus any class
// starting with kSpawnWorldPrefix).
using SpawnFn = void (*)(Spawner& s, u32 i);
struct SpawnClass {
    std::string_view classname;
    SpawnFn fn;
};

void spawn_nothing(Spawner&, u32) {}  // part of the world model or baked by the compiler

constexpr SpawnClass kSpawnClasses[] = {
    {"worldspawn", [](Spawner& s, u32 i) { s.w.config_strings().set(kCsMapTitle, s.ents.value(i, "message")); }},
    {"info_player_start", [](Spawner& s, u32 i) { s.spawn_point(i, kTeamNone, "info_player_start"); }},
    {"info_player_deathmatch", [](Spawner& s, u32 i) { s.spawn_point(i, kTeamNone, "info_player_start"); }},
    {"info_player_covenant", [](Spawner& s, u32 i) { s.spawn_point(i, kTeamCovenant, "info_player_covenant"); }},
    {"info_player_warden", [](Spawner& s, u32 i) { s.spawn_point(i, kTeamWardens, "info_player_warden"); }},
    {"info_teleport_destination", [](Spawner& s, u32 i) { s.info(i, "info_teleport_destination"); }},
    {"info_target_dummy", [](Spawner& s, u32 i) { s.dummy(i); }},
    {"info_map_params", [](Spawner& s, u32 i) { s.map_params(i); }},
    {"info_nav_hint", [](Spawner& s, u32 i) { s.info(i, "info_nav_hint"); }},
    {"func_door", [](Spawner& s, u32 i) { s.door(i, MoverKind::Door); }},
    {"func_portcullis", [](Spawner& s, u32 i) { s.door(i, MoverKind::Portcullis); }},
    {"func_plat", [](Spawner& s, u32 i) { s.plat(i); }},
    {"func_wall", [](Spawner& s, u32 i) { s.brush(i, "func_wall", true, false); }},
    {"func_illusionary", [](Spawner& s, u32 i) { s.brush(i, "func_illusionary", false, false); }},
    {"func_breakable", [](Spawner& s, u32 i) { s.breakable(i); }},
    {"func_ladder", [](Spawner& s, u32 i) { s.brush(i, "func_ladder", true, true); }},
    {"func_ivy", [](Spawner& s, u32 i) { s.brush(i, "func_ivy", true, true); }},
    {"func_water", [](Spawner& s, u32 i) { s.water(i); }},
    {"func_buyzone", [](Spawner& s, u32 i) { s.zone(i, TriggerKind::BuyZone); }},
    {"func_nexus", [](Spawner& s, u32 i) { s.zone(i, TriggerKind::Nexus); }},
    {"func_detail", spawn_nothing},
    {"func_group", spawn_nothing},
    {"light_environment", spawn_nothing},  // baked sun and sky dome
    {"trigger_hurt", [](Spawner& s, u32 i) { s.trigger_hurt(i); }},
    {"trigger_push", [](Spawner& s, u32 i) { s.trigger_push(i); }},
    {"trigger_teleport", [](Spawner& s, u32 i) { s.trigger_teleport(i); }},
    {"light", [](Spawner& s, u32 i) { s.light(i, "light"); }},
    {"light_spot", [](Spawner& s, u32 i) { s.light(i, "light_spot"); }},
    {"light_style_controller", [](Spawner& s, u32 i) { s.light_controller(i); }},
    {"env_glow", [](Spawner& s, u32 i) { s.effect(i, "env_glow", false); }},
    {"env_sprite", [](Spawner& s, u32 i) { s.effect(i, "env_sprite", false); }},
    {"env_fog_volume", [](Spawner& s, u32 i) { s.effect(i, "env_fog_volume", true); }},
    {"env_fog_plane", [](Spawner& s, u32 i) { s.effect(i, "env_fog_plane", false); }},
    {"env_cubemap", [](Spawner& s, u32 i) { s.effect(i, "env_cubemap", false); }},
    {"env_3dsky_camera", [](Spawner& s, u32 i) { s.effect(i, "env_3dsky_camera", false); }},
    {"ambient_sound", [](Spawner& s, u32 i) { s.sound(i); }},
    {"prop_static", [](Spawner& s, u32 i) { s.prop(i); }},
};

void Spawner::spawn(u32 i) {
    const std::string_view cls = ents.classname(i);
    for (const SpawnClass& c : kSpawnClasses) {
        if (c.classname == cls) {
            c.fn(*this, i);
            return;
        }
    }
    if (starts_with(cls, kSpawnWorldPrefix)) return;  // ericw-tools detail variants: part of the world model
    if (cls.empty()) {
        grim::log_warn("game: entity %u has no classname", i);
    } else {
        warn_once(cls, i);
    }
}

}  // namespace

u32 spawn_class_count() { return static_cast<u32>(std::size(kSpawnClasses)); }

std::string_view spawn_class_name(u32 index) {
    return index < spawn_class_count() ? kSpawnClasses[index].classname : std::string_view();
}

void WorldAccess::spawn_map(GameWorld& w) {
    Spawner s(w);
    for (u32 i = 0; i < s.ents.count(); ++i) s.spawn(i);
    WorldAccess::link_doors(w);
    if (w.spawn_point_count() == 0) grim::log_warn("game: map '%s' has no spawn points", w.map_name().data());
}

}  // namespace game

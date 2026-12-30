// The spell system's GameSystem, per-world state, cvars and commands.
#include "game/server/sv_spell.h"

#include "engine/anim/model.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "game/server/game_system.h"
#include "game/server/sv_archetypes.h"
#include "game/shared/effect_events.h"
#include "game/shared/status.h"

namespace game {

namespace {

// Cvars (internal linkage: only this file reads them).
grim::Cvar sv_unlag("sv_unlag", "1", grim::CVAR_SERVER, "Lag-compensate hitscan and melee casts", 0.0f, 1.0f);
grim::Cvar sv_maxunlag("sv_maxunlag", "0.2", grim::CVAR_SERVER, "Maximum lag compensation rewind in seconds", 0.0f,
                       1.0f);
grim::Cvar sv_spell_log("sv_spell_log", "0", grim::CVAR_SERVER,
                        "Logs every spell hit: item, target, hit group, distance, raw/health/ward damage", 0.0f, 1.0f);
grim::Cvar sv_hitbox_model_cvar("sv_hitbox_model", "models/characters/blockout.gmdl", grim::CVAR_SERVER,
                                "Character model whose hit boxes the spell system traces (\"\" = built-in table)");

constexpr u32 kMaxSpellWorlds = 8;

struct Registry {
    GameWorld* worlds[kMaxSpellWorlds] = {};
    SpellWorld* states[kMaxSpellWorlds] = {};
    bool registered = false;
    CharacterHitboxModel hitboxes;
    bool hitboxes_loaded = false;
    grim::FixedString<128> hitbox_source;
    std::string_view override_text;
};

Registry& registry() {
    static Registry r;
    return r;
}

i32 find_slot(const GameWorld& w) {
    Registry& r = registry();
    for (u32 i = 0; i < kMaxSpellWorlds; ++i) {
        if (r.worlds[i] == &w) return static_cast<i32>(i);
    }
    return -1;
}

void load_hitbox_model() {
    Registry& r = registry();
    const std::string_view path = sv_hitbox_model_cvar.view();
    if (r.hitboxes_loaded && r.hitbox_source.view() == path) return;
    r.hitboxes_loaded = true;
    r.hitbox_source.assign(path);
    if (!path.empty() && grim::fs_initialized() && grim::fs_exists(path)) {
        grim::Model model;
        grim::Status st = model.load_file(path, grim::MemTag::Temp);
        if (st) st = r.hitboxes.load_from_model(model);
        if (st) {
            grim::log_info("spells: %u hit boxes from %.*s", r.hitboxes.count(), static_cast<int>(path.size()),
                           path.data());
            return;
        }
        grim::log_warn("spells: %s; using the built-in hit boxes", st.error().message);
    }
    r.hitboxes.load_builtin();
    grim::log_info("spells: %u built-in hit boxes (blockout)", r.hitboxes.count());
}

void refresh_settings(SpellWorld& sw) {
    sw.settings.unlag = sv_unlag.b();
    sw.settings.max_unlag = sv_maxunlag.f();
    sw.settings.log_hits = sv_spell_log.b();
}

void build_state(SpellWorld& sw, GameWorld& w) {
    Registry& r = registry();
    sw.world = &w;
    bool loaded = false;
    if (!r.override_text.empty()) {
        loaded = sw.spells.load_gdf(r.override_text, "items.gdf (override)", w.items()).ok();
    } else if (grim::fs_initialized() && grim::fs_exists("defs/items.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/items.gdf", grim::MemTag::Temp);
        if (text) {
            const grim::Status st = sw.spells.load_gdf(text->text(), "defs/items.gdf", w.items());
            if (!st) grim::log_error("spells: %s; using the built-in definitions", st.error().message);
            loaded = st.ok();
        }
    }
    if (!loaded) sw.spells.load_builtin(w.items());
    sw.spells.register_ids(w.config_strings());
    bool pen = false;
    if (grim::fs_initialized() && grim::fs_exists("defs/surfaces.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/surfaces.gdf", grim::MemTag::Temp);
        pen = text && sw.penetration.load_gdf(text->text(), "defs/surfaces.gdf").ok();
    }
    if (!pen) sw.penetration.load_builtin();
    load_hitbox_model();
    sw.hitboxes = &r.hitboxes;
    sw.trace.bind(&w, sw.hitboxes);
    sw.history.clear();
    sw.shots.clear();
    sw.lagcomp.restore();
    for (BurnState& b : sw.burns) b = BurnState{};
    sw.stats = CombatStats{};
    sw.live_dirty = true;
    refresh_settings(sw);
}

SpellWorld* create_state(GameWorld& w) {
    Registry& r = registry();
    for (u32 i = 0; i < kMaxSpellWorlds; ++i) {
        if (r.worlds[i]) continue;
        SpellWorld* sw = grim::mem_new<SpellWorld>(grim::MemTag::Game);
        r.worlds[i] = &w;
        r.states[i] = sw;
        build_state(*sw, w);
        return sw;
    }
    grim::log_error("spells: more than %u worlds; no spells in this one", kMaxSpellWorlds);
    return nullptr;
}

void destroy_state(const GameWorld& w) {
    Registry& r = registry();
    const i32 i = find_slot(w);
    if (i < 0) return;
    grim::mem_delete(r.states[i]);
    r.states[i] = nullptr;
    r.worlds[i] = nullptr;
}

constexpr u16 kCasterSpellBits = kEfSpellCharging | kEfSpellRecharging | kEfSpellChanneling;

void clear_spell_bits(GameWorld& w, EntityHandle h) {
    if (EntityCore* e = w.entity(h)) e->effect_bits &= static_cast<u16>(~kCasterSpellBits);
}

// A channel that was running ends (death, a new life): its ChannelStop.
void stop_channel(GameWorld& w, EntityHandle h) {
    const EntityCore* e = w.entity(h);
    if (!e || !(e->effect_bits & kEfSpellChanneling)) return;
    if (GameEvent* ev = w.push_event(GameEventType::Spell, h)) {
        ev->flags = kSpellEvChannelStop;
        ev->position = e->origin;
    }
}

// ---- Hooks ----

void hook_map_load(GameWorld& w, void*) {
    SpellWorld* sw = sv_spell_world(w);
    if (sw) {
        build_state(*sw, w);
    } else {
        create_state(w);
    }
}

void hook_map_unload(GameWorld& w, void*) { destroy_state(w); }

void hook_tick_begin(GameWorld& w, void*) {
    SpellWorld* sw = sv_spell_world(w);
    if (!sw) return;
    refresh_settings(*sw);
    combat_run_statuses(*sw);
    combat_run_fields(*sw);
}

void hook_player_spawn(GameWorld& w, EntityHandle h, void*) {
    SpellWorld* sw = sv_spell_world(w);
    PlayerComponent* p = w.players().get(h.index());
    if (!sw || !p) return;
    spell_state_reset(sw->spells, p->inventory, p->inventory_count, p->held_index, p->spell);
    if (h.index() < kMaxEntities) sw->burns[h.index()] = BurnState{};
    p->punch_angles = Vec3();
    stop_channel(w, h);
    clear_spell_bits(w, h);
}

void push_step_event(GameWorld& w, EntityHandle h, u8 kind, const SpellStepResult& r, i32 iparam) {
    GameEvent* ev = w.push_event(GameEventType::Spell, h);
    if (!ev) return;
    ev->flags = static_cast<u8>(kind | (r.cast ? kSpellEvAltFlag : 0));
    ev->id2 = r.held_valid ? static_cast<u16>(r.item_id + 1u) : 0;
    ev->iparam = iparam;
    if (const EntityCore* e = w.entity(h)) ev->position = e->origin;
}

// The first tick of a channel: its ChannelStart (with the cast's flash, sounds and light, which a
// channel's ticks do not repeat).
void channel_start_event(SpellWorld& sw, EntityHandle h, const SpellStepResult& r) {
    GameWorld& w = *sw.world;
    const ItemSpellDef* def = sw.spells.item(r.item_id);
    if (!def || r.shot_count == 0) return;
    const CastDef& cd = def->cast[r.channel_cast];
    const SpellShot& shot = r.shots[0];
    if (GameEvent* ev = combat_spell_event(w, kSpellEvChannelStart, r.channel_cast != 0, h, def->item_id)) {
        ev->position = shot.origin;
        ev->normal = shot.aim;
        ev->id = cd.cast_fx.id;
    }
    combat_sound_event(w, h, cd.cast_sound.id, shot.origin);
    combat_sound_event(w, h, cd.cast_sound.far_id, shot.origin, 1);
}

void hook_player_cmd(GameWorld& w, EntityHandle h, const UserCmd& cmd, void*) {
    SpellWorld* sw = sv_spell_world(w);
    const i32 slot = w.player_slot(h);
    if (!sw || slot < 0) return;
    PlayerComponent* p = w.player(static_cast<u32>(slot));
    if (!p || !p->alive) return;
    if (!(p->spell.flags & kSpellFlagReady)) {
        spell_state_reset(sw->spells, p->inventory, p->inventory_count, p->held_index, p->spell);
    }
    SpellCaster c;
    c.slot = static_cast<u32>(slot);
    c.alive = p->alive;
    c.pm = p->pm;
    c.inventory_count = p->inventory_count;
    c.held_index = p->held_index;
    for (u32 i = 0; i < kMaxInventory; ++i) c.inventory[i] = p->inventory[i];
    c.item_switch_tick = p->item_switch_tick;
    c.item_speed = w.player_max_speed(*p);
    for (u32 i = 0; i < kStatusCount; ++i) c.status_end_tick[i] = p->status_end_tick[i];
    c.recharge_scale = sv_archetype_recharge_scale(w, *p);
    SpellStepParams params;
    params.spells = &sw->spells;
    params.move_vars = &w.move_vars();
    params.seed = w.rng_seed();
    params.tick = w.tick();
    SpellStepResult r;
    spell_step(params, c, cmd, p->spell, &r);
    p->punch_angles = r.punch;
    bool channel_start = false, channel_stop = false;
    if (EntityCore* e = w.entity(h)) {
        const bool was_channeling = (e->effect_bits & kEfSpellChanneling) != 0;
        const bool channeling = (r.events & kStepChanneling) != 0;
        channel_start = channeling && !was_channeling;
        channel_stop = was_channeling && !channeling;
        u16 bits = static_cast<u16>(e->effect_bits & ~kCasterSpellBits);
        if (r.events & kStepCharging) bits |= kEfSpellCharging;
        if (r.events & kStepRecharging) bits |= kEfSpellRecharging;
        if (channeling) bits |= kEfSpellChanneling;
        e->effect_bits = bits;
        // A zoomed scope that glints (Void Lance) is visible to everyone who can see the holder.
        const ItemSpellDef* held = r.held_valid ? sw->spells.item(r.item_id) : nullptr;
        const bool glint = held && p->spell.zoom > 0 && held->cast[1].zoom.glint;
        e->mode_bits = static_cast<u16>(glint ? (e->mode_bits | kMbZoomGlint) : (e->mode_bits & ~kMbZoomGlint));
    }
    if (r.events & kStepDryFire) push_step_event(w, h, kSpellEvDryFire, r, r.charges);
    if (r.events & kStepRechargeStart)
        push_step_event(w, h, kSpellEvRechargeStart, r, static_cast<i32>(r.recharge_ticks));
    if (r.events & kStepRechargeDone) push_step_event(w, h, kSpellEvRechargeDone, r, r.charges);
    if (r.events & kStepChargeStart) push_step_event(w, h, kSpellEvChargeStart, r, static_cast<i32>(r.charge_ticks));
    if (r.events & kStepChargeCancel) push_step_event(w, h, kSpellEvChargeCancel, r, 0);
    if (channel_start) channel_start_event(*sw, h, r);
    if (r.shot_count) combat_execute_cast(*sw, static_cast<u32>(slot), cmd, r);
    if (channel_stop) {
        if (GameEvent* ev = w.push_event(GameEventType::Spell, h)) {
            ev->flags = kSpellEvChannelStop;
            ev->id2 = r.held_valid ? static_cast<u16>(r.item_id + 1u) : 0;
            if (const EntityCore* e = w.entity(h)) ev->position = e->origin;
        }
    }
}

void hook_player_death(GameWorld& w, EntityHandle victim, const DamageInfo&, void*) {
    SpellWorld* sw = sv_spell_world(w);
    if (sw && victim.index() < kMaxEntities) sw->burns[victim.index()] = BurnState{};
    stop_channel(w, victim);
    clear_spell_bits(w, victim);
}

void hook_tick_end(GameWorld& w, void*) {
    SpellWorld* sw = sv_spell_world(w);
    if (!sw) return;
    combat_run_projectiles(*sw);
    combat_record_history(*sw);
}

// An item entered a player's inventory: a fresh one (bought, given) gets its full charges.
void hook_item_added(GameWorld& w, EntityHandle h, u32 index, bool fresh, void*) {
    SpellWorld* sw = sv_spell_world(w);
    PlayerComponent* p = w.players().get(h.index());
    if (!sw || !p || !fresh || index >= p->inventory_count) return;
    const ItemSpellDef* def = sw->spells.item(p->inventory[index]);
    if (!def) return;
    const ResourceDef& r = def->resource;
    if (r.type == ResourceType::Charges || r.type == ResourceType::PerCharge || r.type == ResourceType::Round) {
        p->spell.charges[index] = r.charges;
        p->spell.reserve[index] = r.reserve;
    }
}

void hook_entity_free(GameWorld& w, EntityHandle h, void*) {
    SpellWorld* sw = sv_spell_world(w);
    if (!sw) return;
    if (h.index() < kMaxEntities) sw->burns[h.index()] = BurnState{};
    for (FieldState& f : sw->fields) {
        if (f.entity == h) f = FieldState{};
    }
}

// Burns and the fields on the ground (the rest follows from the world).
void hook_state_hash(const GameWorld& w, grim::Hasher64& hash, void*) {
    const SpellWorld* sw = sv_spell_world(w);
    if (!sw) return;
    const auto add = [&hash](const auto&... v) { (hash.update(&v, sizeof(v)), ...); };
    for (const BurnState& b : sw->burns) {
        if (b.end_tick) add(b.end_tick, b.next_tick, b.attacker.value, b.item, b.ward_pen);
    }
    for (const FieldState& f : sw->fields) {
        if (!f.entity.valid()) continue;
        add(f.entity.value, f.owner.value, f.center.x, f.center.y, f.center.z, f.radius, f.dps, f.end_tick,
            f.parted_until, f.next_damage_tick, f.item, f.healed);
    }
}

// ---- Commands ----

void print_cast(const char* label, const CastDef& c, const SpellTable& t) {
    if (!c.defined) return;
    grim::log_info(
        "  %s: %s, interval %.3f s%s, damage %.1f, head x%.2f%s, ward_pen %.3f, falloff %.3f per %.0f, "
        "range %.0f, penetration %u, charges_used %u%s",
        label, cast_delivery_name(c.delivery), static_cast<double>(c.interval), c.automatic ? " (automatic)" : "",
        static_cast<double>(c.damage), static_cast<double>(c.headshot_mult), c.hit_groups ? "" : " (no hit groups)",
        static_cast<double>(c.ward_pen), static_cast<double>(c.falloff_base), static_cast<double>(c.falloff_range),
        static_cast<double>(c.range), c.penetration, c.charges_used, c.charge_time > 0.0f ? " (charge-up)" : "");
    if (c.delivery == CastDelivery::Hitscan || c.delivery == CastDelivery::Cone) {
        grim::log_info(
            "    spread stand %.2f crouch %.2f walk %.2f run %.2f air %.2f; first cast %.2f after %.2f s; drift %s",
            static_cast<double>(c.spread.deg[0]), static_cast<double>(c.spread.deg[1]),
            static_cast<double>(c.spread.deg[2]), static_cast<double>(c.spread.deg[3]),
            static_cast<double>(c.spread.deg[4]), static_cast<double>(c.first_cast_spread),
            static_cast<double>(c.first_cast_idle), t.drift(c.drift) ? t.drift(c.drift)->name.c_str() : "none");
    }
    if (c.delivery == CastDelivery::Projectile) {
        grim::log_info(
            "    speed %.0f, gravity x%.2f, radius %.1f, lifetime %.1f s; splash r %.0f dmg %.0f self x%.2f "
            "knockback %.0f self %.0f",
            static_cast<double>(c.speed), static_cast<double>(c.gravity), static_cast<double>(c.radius),
            static_cast<double>(c.lifetime), static_cast<double>(c.splash.radius), static_cast<double>(c.splash.damage),
            static_cast<double>(c.splash.self_damage_scale), static_cast<double>(c.splash.knockback),
            static_cast<double>(c.splash.self_knockback));
    }
}

void cmd_spell_info(const grim::CmdArgs& args) {
    GameWorld* w = nullptr;
    Registry& r = registry();
    for (u32 i = 0; i < kMaxSpellWorlds && !w; ++i) w = r.worlds[i];
    SpellWorld* sw = w ? sv_spell_world(*w) : nullptr;
    if (!sw) {
        grim::log_info("spell_info: no map with spells loaded");
        return;
    }
    const std::string_view filter = args.argv(1);
    grim::log_info("spell definitions: %u item(s), %u drift pattern(s), hash %016llx, hit boxes %s (%u)",
                   sw->spells.item_count(), sw->spells.drift_count(),
                   static_cast<unsigned long long>(sw->spells.sim_hash()),
                   sw->hitboxes && sw->hitboxes->from_model() ? "from the model" : "built-in",
                   sw->hitboxes ? sw->hitboxes->count() : 0u);
    for (u32 id = 0; id < w->items().count(); ++id) {
        const ItemSpellDef* d = sw->spells.item(id);
        if (!d || (!filter.empty() && d->name.view() != filter)) continue;
        grim::log_info("%s (%s): resource %s %u/%u, recharge %.2f s", d->name.c_str(), spell_school_name(d->school),
                       resource_type_name(d->resource.type), d->resource.charges, d->resource.reserve,
                       static_cast<double>(d->resource.recharge_time));
        print_cast("primary", d->cast[0], sw->spells);
        print_cast("alt", d->cast[1], sw->spells);
    }
    grim::log_info(
        "stats: %u casts, %u shots, %u character hits, %u world hits, %u projectiles, %u explosions, %u rewinds, "
        "%u penetrations",
        sw->stats.casts, sw->stats.shots, sw->stats.character_hits, sw->stats.world_hits, sw->stats.projectiles,
        sw->stats.explosions, sw->stats.rewinds, sw->stats.penetrations);
}

void cmd_spike_d_range(const grim::CmdArgs& args) {
    const std::string_view what = args.argc() > 1 ? std::string_view(args.argv(1)) : std::string_view("all");
    sv_spike_d_range(what);
}

grim::ConCommand g_spell_info("spell_info", cmd_spell_info, "Prints the loaded spell definitions: spell_info [item]");
grim::ConCommand g_spike_d_range(
    "spike_d_range", cmd_spike_d_range,
    "Damage model acceptance run on the loaded map: spike_d_range [all|storm|fireball|jump]");

}  // namespace

// ---- API ----

SpellWorld* sv_spell_world(const GameWorld& world) {
    const i32 i = find_slot(world);
    return i >= 0 ? registry().states[i] : nullptr;
}

bool sv_vision_blocked(const GameWorld& world, Vec3 from, Vec3 to) {
    const SpellWorld* sw = sv_spell_world(world);
    return sw && combat_vision_blocked(*sw, from, to);
}

bool sv_sees(const GameWorld& world, Vec3 from, Vec3 to) {
    return !world.collision().trace(from, to, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit() &&
           !sv_vision_blocked(world, from, to);
}

const CharacterHitboxModel& sv_hitbox_model() {
    load_hitbox_model();
    return registry().hitboxes;
}

void sv_spells_set_definitions_override(std::string_view gdf_text) { registry().override_text = gdf_text; }

bool sv_spells_reload(GameWorld& world, std::string_view gdf_text, const char* source) {
    SpellWorld* sw = sv_spell_world(world);
    if (!sw) return false;
    if (grim::Status st = sw->spells.load_gdf(gdf_text, source, world.items()); !st) {
        grim::log_error("spells: %s; keeping the built-in definitions", st.error().message);
        sw->spells.load_builtin(world.items());
        sw->spells.register_ids(world.config_strings());
        return false;
    }
    sw->spells.register_ids(world.config_strings());
    return true;
}

void sv_spells_init() {
    Registry& r = registry();
    GameSystem s;
    s.name = "spells";
    s.order = 100;
    s.on_state_hash = hook_state_hash;
    s.on_map_load = hook_map_load;
    s.on_map_unload = hook_map_unload;
    s.on_tick_begin = hook_tick_begin;
    s.on_player_spawn = hook_player_spawn;
    s.on_player_cmd = hook_player_cmd;
    s.on_player_death = hook_player_death;
    s.on_tick_end = hook_tick_end;
    s.on_entity_free = hook_entity_free;
    s.on_item_added = hook_item_added;
    r.registered = register_game_system(s);
    // Reference the command objects so static linking keeps them.
    GRIM_UNUSED(g_spell_info);
    GRIM_UNUSED(g_spike_d_range);
}

void sv_spells_shutdown() {
    Registry& r = registry();
    unregister_game_system("spells");
    r.registered = false;
    for (u32 i = 0; i < kMaxSpellWorlds; ++i) {
        if (r.states[i]) grim::mem_delete(r.states[i]);
        r.states[i] = nullptr;
        r.worlds[i] = nullptr;
    }
}

}  // namespace game

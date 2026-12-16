// The archetypes GameSystem: picks, passives, the Arcane Barrier and the Hex Mark (see
// sv_archetypes.h; docs/design/archetypes.md).
#include "game/server/sv_archetypes.h"

#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "game/server/game_system.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_spell.h"
#include "game/shared/effect_events.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kRiftClearance = 64.0f;    // a Barrier keeps this far from the planted Rift (its Seal range)
constexpr f32 kSeedClearance = 16.0f;    // and this far from a dropped seed
constexpr u8 kSignatureDown = 1u << 0;   // PlayerComponent::signature_flags: the button was down last command

struct Registry {
    ArchetypeTable table;
    bool loaded = false;
    bool registered = false;
    std::string_view override_text;
};

Registry& registry() {
    static Registry r;
    return r;
}

void load_table() {
    Registry& r = registry();
    r.loaded = true;
    if (!r.override_text.empty() && r.table.load_gdf(r.override_text, "archetypes.gdf (override)").ok()) return;
    if (grim::fs_initialized() && grim::fs_exists("defs/archetypes.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/archetypes.gdf", grim::MemTag::Temp);
        if (text && r.table.load_gdf(text->text(), "defs/archetypes.gdf").ok()) return;
        grim::log_warn("archetypes: defs/archetypes.gdf unreadable, using the built-in definitions");
    }
    r.table.load_builtin();
}

bool on(const GameWorld& w) { return game_rules_archetypes(w.rules()); }

const SignatureDef* signature_of(const PlayerComponent& p) {
    const ArchetypeTable& t = sv_archetypes();
    const ArchetypeDef* a = t.from_player(p.archetype);
    if (!a || !a->playable) return nullptr;
    return t.signature_of(static_cast<i32>(p.archetype - 1u));
}

// Signatures are cast in Live and RiftPlanted (and in warmup, which is practice); a sandbox always.
bool signature_phase(const GameWorld& w) {
    if (!game_rules_sunder(w.rules())) return true;
    const MatchPhase ph = w.sunder().phase;
    return ph == MatchPhase::Live || ph == MatchPhase::RiftPlanted || ph == MatchPhase::Warmup;
}

GameEvent* signature_event(GameWorld& w, EntityHandle player, u8 result, i32 signature) {
    GameEvent* ev = w.push_event(GameEventType::Spell, player);
    if (!ev) return nullptr;
    ev->flags = kSpellEvSignature;
    ev->id = static_cast<u16>(signature + 1);
    ev->iparam = result;
    if (const EntityCore* e = w.entity(player)) ev->position = e->origin;
    return ev;
}

void play_sound(GameWorld& w, EntityHandle source, std::string_view name, Vec3 at) {
    if (name.empty()) return;
    combat_sound_event(w, source, w.config_strings().sound_index(name), at);
}

bool boxes_overlap(const grim::Bounds& a, Vec3 mins, Vec3 maxs) {
    return a.mins.x < maxs.x && a.maxs.x > mins.x && a.mins.y < maxs.y && a.maxs.y > mins.y && a.mins.z < maxs.z &&
           a.maxs.z > mins.z;
}

// A Barrier must not cover a living character, the dropped seed or the planted Rift's Seal range.
bool barrier_clear(const GameWorld& w, const grim::Bounds& box) {
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = w.entities().at(i);
        const bool character = e.type == EntityType::Player || e.type == EntityType::Minion;
        if (!character || e.has(kEntDead) || !e.has(kEntSolid)) continue;
        if (e.type == EntityType::Player && (!w.players().get(i) || !w.players().get(i)->alive)) continue;
        if (boxes_overlap(box, e.origin + e.mins, e.origin + e.maxs)) return false;
    }
    const EntityCore* seed = w.entity(w.sunder().seed);
    if (!seed) return true;
    const bool rift = (seed->mode_bits & kMbRiftPlanted) != 0;
    const f32 m = rift ? kRiftClearance : kSeedClearance;
    return !boxes_overlap(box, seed->origin - Vec3(m, m, m), seed->origin + Vec3(m, m, rift ? 128.0f : m));
}

// ---- Picks --------------------------------------------------------------------------------------------

bool limit_allows(const GameWorld& w, u8 team, i32 id, i32 slot) {
    return sv_archetype_team_count(w, team, id, slot) < w.rules().archetype_limit;
}

// A random playable archetype that the team's limit allows (-1 when none does).
i32 random_archetype(const GameWorld& w, u32 slot, u8 team) {
    const ArchetypeTable& t = sv_archetypes();
    i32 allowed[kMaxArchetypes];
    u32 n = 0;
    for (u32 k = 0; k < t.playable_count(); ++k) {
        const i32 id = t.playable_id(k);
        if (limit_allows(w, team, id, static_cast<i32>(slot))) allowed[n++] = id;
    }
    if (n == 0) return -1;
    grim::Rng rng = w.rng(0x4152434850494B31ull, (static_cast<u64>(slot) << 32) | w.tick());  // "ARCHPIK1"
    return allowed[rng.next_below(n)];
}

void set_archetype(GameWorld& w, u32 slot, i32 id) {
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    p->archetype = static_cast<u8>(id + 1);
    const SignatureDef* sig = signature_of(*p);
    p->signature_charges = sig ? sig->charges : 0;
    const ArchetypeDef& a = sv_archetypes().at(static_cast<u32>(id));
    game_log(w, grim::LogLevel::Info, "archetypes: %s plays the %s", p->name.c_str(), a.display_name.c_str());
}

void pick(GameWorld& w, u32 slot, u16 arg) {
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    const EntityHandle h = w.player_handle(slot);
    const ArchetypeTable& t = sv_archetypes();
    const bool valid = arg == 0 || (arg <= t.count() && t.at(arg - 1u).playable);
    if (!valid || !sv_archetype_pick_open(w)) {
        signature_event(w, h, kSignatureEvPickRefused, -1);
        return;
    }
    if (arg == 0) {
        const i32 id = random_archetype(w, slot, p->team);
        if (id >= 0) set_archetype(w, slot, id);
        return;
    }
    const i32 id = static_cast<i32>(arg - 1u);
    if (!limit_allows(w, p->team, id, static_cast<i32>(slot))) {
        signature_event(w, h, kSignatureEvPickRefused, id);
        return;
    }
    set_archetype(w, slot, id);
}

// ---- The Arcane Barrier ----------------------------------------------------------------------------------

void cast_barrier(GameWorld& w, u32 slot, const SignatureDef& sig, const UserCmd& cmd) {
    PlayerComponent& p = *w.player(slot);
    const EntityHandle h = w.player_handle(slot);
    const i32 sig_index = sv_archetypes().find_signature(sig.name.view());
    BarrierPlacement place;
    const Vec3 eye = spell_eye(p.pm);
    if (!sv_barrier_placement(w, sig, eye, grim::angles_forward(usercmd_angles(cmd)), &place)) {
        signature_event(w, h, kSignatureEvRefused, sig_index);  // a refused cast keeps the charge
        return;
    }
    const EntityHandle eh = w.barriers().size() < kMaxBarriers ? w.spawn_entity(EntityType::Barrier, "arcane_barrier")
                                                               : kNullEntity;
    BarrierComponent* b = eh ? w.barriers().add(eh.index()) : nullptr;
    if (!b) {
        if (eh) w.free_entity(eh);
        signature_event(w, h, kSignatureEvRefused, sig_index);
        return;
    }
    *b = BarrierComponent{};
    b->base = place.base;
    b->half = place.half;
    b->health = sig.health;
    b->max_health = sig.health;
    b->start_tick = w.tick();
    b->rise_ticks = seconds_to_ticks(sig.rise_time);
    b->end_tick = w.tick() + seconds_to_ticks(sig.duration);
    b->free_tick = b->end_tick + seconds_to_ticks(sig.dissolve_time) + 1u;
    b->signature = static_cast<u16>(sig_index + 1);
    EntityCore& e = *w.entity(eh);
    e.flags = static_cast<u16>(e.flags | kEntSolid | kEntDamageable);
    e.team = p.team;
    e.owner = h;
    e.angles = Angles(0.0f, place.yaw, 0.0f);
    if (!sig.model.empty()) e.model_id = w.config_strings().model_index(sig.model.view());
    --p.signature_charges;
    play_sound(w, eh, sig.cast_sound.view(), place.base);
    if (GameEvent* ev = signature_event(w, h, kSignatureEvCast, sig_index)) {
        ev->other = eh;
        ev->position = place.base;
    }
}

// The Barrier's height `ticks` after its cast: it rises over rise_ticks, then stands.
f32 barrier_height(const BarrierComponent& b, u32 tick) {
    const f32 full = b.half.z * 2.0f;
    if (b.rise_ticks == 0 || tick >= b.start_tick + b.rise_ticks) return full;
    return full * static_cast<f32>(tick - b.start_tick + 1u) / static_cast<f32>(b.rise_ticks);
}

// A Barrier goes down (broken, or its time is over): it stops blocking and sinks away.
void barrier_down(GameWorld& w, EntityHandle eh, BarrierComponent& b, const SignatureDef& sig) {
    EntityCore& e = *w.entity(eh);
    e.flags = static_cast<u16>((e.flags & ~(kEntSolid | kEntDamageable)) | kEntDead);
    e.effect_bits |= kEfDead;
    b.end_tick = w.tick();
    b.free_tick = w.tick() + seconds_to_ticks(sig.dissolve_time) + 1u;
    play_sound(w, eh, sig.end_sound.view(), b.base);
}

// Rise, break, end and removal of every Barrier (on_tick_begin).
void run_barriers(GameWorld& w) {
    const u32 tick = w.tick();
    const ArchetypeTable& t = sv_archetypes();
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        BarrierComponent* b = w.barriers().get(i);
        if (!b || !w.entities().live(i)) continue;
        const EntityHandle eh = w.entities().handle_of(i);
        EntityCore& e = w.entities().at(i);
        if (tick >= b->free_tick) {
            w.free_entity(eh);
            continue;
        }
        const SignatureDef& sig = t.signature(b->signature > 0 ? b->signature - 1u : 0u);
        if (!(e.effect_bits & kEfDead) && (b->broken || tick >= b->end_tick)) barrier_down(w, eh, *b, sig);
        const f32 full = b->half.z * 2.0f;
        f32 height = barrier_height(*b, tick);
        if (e.effect_bits & kEfDead) {
            const u32 sink = b->free_tick - b->end_tick;
            height = full * (1.0f - static_cast<f32>(tick - b->end_tick) / static_cast<f32>(sink > 0 ? sink : 1u));
        }
        // The model's base sinks below the floor; the solid box is the part above it.
        e.origin = b->base + Vec3(0.0f, 0.0f, height - full);
        e.mins = Vec3(-b->half.x, -b->half.y, full - height);
        e.maxs = Vec3(b->half.x, b->half.y, full);
    }
}

// ---- The Hex Mark ---------------------------------------------------------------------------------------------

void cast_bolt(GameWorld& w, u32 slot, const SignatureDef& sig, const UserCmd& cmd) {
    PlayerComponent& p = *w.player(slot);
    const EntityHandle h = w.player_handle(slot);
    const i32 sig_index = sv_archetypes().find_signature(sig.name.view());
    const EntityHandle ph = w.spawn_entity(EntityType::Projectile, "signature_bolt");
    ProjectileComponent* pc = ph ? w.projectiles().add(ph.index()) : nullptr;
    if (!pc) {
        if (ph) w.free_entity(ph);
        signature_event(w, h, kSignatureEvRefused, sig_index);
        return;
    }
    const Vec3 eye = spell_eye(p.pm);
    const Vec3 dir = grim::angles_forward(usercmd_angles(cmd));
    *pc = ProjectileComponent{};
    pc->traj = projectile_trajectory(eye, dir, sig.speed, 0.0f, w.tick() * kSubTicks);
    pc->owner = h;
    pc->flags = kProjectileSignature;
    pc->radius = sig.radius;
    const u32 life = seconds_to_ticks(sig.lifetime);
    pc->expire_tick = w.tick() + (life > 0 ? life : 1u);
    pc->user[0] = static_cast<u32>(sig_index + 1);
    EntityCore& e = *w.entity(ph);
    e.origin = eye;
    e.velocity = dir * sig.speed;
    e.owner = h;
    e.team = p.team;
    e.angles = grim::vec_to_angles(dir);
    e.mins = Vec3(-sig.radius);
    e.maxs = Vec3(sig.radius);
    if (!sig.flight_fx.empty()) e.anim_seq = w.config_strings().fx_index(sig.flight_fx.view());
    --p.signature_charges;
    play_sound(w, h, sig.cast_sound.view(), eye);
    if (GameEvent* ev = signature_event(w, h, kSignatureEvCast, sig_index)) {
        ev->other = ph;
        ev->position = eye;
        ev->normal = dir;
    }
}

// The first enemy player the bolt hits is Marked (archetypes.md 3).
void mark(GameWorld& w, EntityHandle caster, const SignatureDef& sig, u32 victim_slot, Vec3 from) {
    PlayerComponent& v = *w.player(victim_slot);
    const u32 end = status_apply(v.status_end_tick, sig.status, w.tick(), sig.status_duration);
    v.marked_by = caster;
    v.marked_damage_mult = sig.damage_taken_mult;
    v.marked_from = from;
    if (GameEvent* ev = w.push_event(GameEventType::Spell, w.player_handle(victim_slot))) {
        ev->flags = kSpellEvStatus;
        ev->other = caster;
        ev->position = v.pm.origin;
        ev->normal = from;  // the tether: where the bolt was cast
        ev->id = sig.status;
        ev->iparam = static_cast<i32>(end);
        ev->fparam = sig.status_duration;
    }
}

void bolt_impact(GameWorld& w, u32 index, const SignatureDef& sig, const SpellHit& hit) {
    const ProjectileComponent& pc = *w.projectiles().get(index);
    const EntityHandle caster = w.entity(pc.owner) ? pc.owner : kNullEntity;
    const EntityCore* ce = w.entity(caster);
    if (hit.character) {
        const i32 slot = w.player_slot(w.entities().handle_of(hit.entity));
        const PlayerComponent* v = slot >= 0 ? w.player(static_cast<u32>(slot)) : nullptr;
        if (v && v->alive && ce && v->team != ce->team) {
            mark(w, caster, sig, static_cast<u32>(slot), pc.traj.base);
        }
    }
    if (!sig.impact_fx.empty()) {
        combat_fx_event(w, kNullEntity, w.config_strings().fx_index(sig.impact_fx.view()), hit.end, hit.normal, 1.0f);
    }
    play_sound(w, kNullEntity, sig.end_sound.view(), hit.end);
}

// Moves every Hex Mark bolt one tick (on_tick_end, after the spells moved theirs).
void run_bolts(GameWorld& w) {
    SpellWorld* sw = sv_spell_world(w);
    if (!sw) return;
    const u32 tick = w.tick();
    const ArchetypeTable& t = sv_archetypes();
    sw->trace.use_live();
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        ProjectileComponent* pc = w.projectiles().get(i);
        if (!pc || !(pc->flags & kProjectileSignature) || !w.entities().live(i)) continue;
        const EntityHandle ph = w.entities().handle_of(i);
        if (pc->user[0] == 0 || pc->user[0] > t.signature_count() || tick + 1 >= pc->expire_tick) {
            w.free_entity(ph);
            continue;
        }
        const SignatureDef& sig = t.signature(pc->user[0] - 1u);
        EntityCore& e = w.entities().at(i);
        Vec3 to;
        const SpellHit hit = projectile_sweep(sw->trace, pc->traj, tick, e.origin, pc->radius, pc->owner.index(), &to);
        if (!hit.hit) {
            e.origin = to;
            continue;
        }
        e.origin = hit.end;
        if (!hit.sky) bolt_impact(w, i, sig, hit);
        w.free_entity(ph);
    }
    sw->live_dirty = true;
}

// ---- Hooks -----------------------------------------------------------------------------------------------------

void hook_map_load(GameWorld& w, void*) {
    if (!registry().loaded) load_table();
    GRIM_UNUSED(w);
}

void hook_tick_begin(GameWorld& w, void*) {
    if (w.barriers().size() > 0) run_barriers(w);
}

void hook_player_spawn(GameWorld& w, EntityHandle h, void*) {
    PlayerComponent* p = w.players().get(h.index());
    if (!p) return;
    p->signature_flags = 0;
    p->marked_by = kNullEntity;
    p->marked_damage_mult = 1.0f;
    if (!on(w)) {
        p->archetype = 0;
        p->signature_charges = 0;
        return;
    }
    const u32 slot = static_cast<u32>(w.player_slot(h));
    if (p->archetype == 0 && (p->team == kTeamCovenant || p->team == kTeamWardens || !game_rules_sunder(w.rules()))) {
        const i32 id = random_archetype(w, slot, p->team);
        if (id >= 0) set_archetype(w, slot, id);
    }
    const SignatureDef* sig = signature_of(*p);
    p->signature_charges = sig ? sig->charges : 0;  // one per round: unused charges do not stack
}

void hook_player_cmd(GameWorld& w, EntityHandle h, const UserCmd& cmd, void*) {
    const i32 slot = w.player_slot(h);
    if (slot < 0 || !on(w)) return;
    PlayerComponent& p = *w.player(static_cast<u32>(slot));
    const bool down = (cmd.buttons & kButtonSpell) != 0;
    const bool was = (p.signature_flags & kSignatureDown) != 0;
    p.signature_flags = static_cast<u8>(down ? (p.signature_flags | kSignatureDown) : (p.signature_flags & ~kSignatureDown));
    const SignatureDef* sig = signature_of(p);
    if (!sig || !p.alive || down == was) return;
    // The Barrier is placed when the key is let go (a held key shows its ghost); the bolt flies at the press.
    const bool barrier = sig->delivery == SignatureDelivery::Barrier;
    if (barrier == down) return;
    const i32 sig_index = sv_archetypes().find_signature(sig->name.view());
    const bool channelling = (p.mode_flags & (kModePlanting | kModeSealing)) != 0;
    if (p.signature_charges == 0 || !signature_phase(w) || channelling) {
        signature_event(w, h, kSignatureEvRefused, sig_index);
        return;
    }
    if (barrier) {
        cast_barrier(w, static_cast<u32>(slot), *sig, cmd);
    } else {
        cast_bolt(w, static_cast<u32>(slot), *sig, cmd);
    }
}

// Soul Siphon (+health for a kill) and the Hex Mark refund (a Marked enemy dies to the caster's team).
void hook_player_death(GameWorld& w, EntityHandle victim, const DamageInfo& info, void*) {
    if (!on(w)) return;
    const i32 vslot = w.player_slot(victim);
    if (vslot < 0) return;
    PlayerComponent& v = *w.player(static_cast<u32>(vslot));
    const i32 kslot = w.player_slot(info.attacker);
    PlayerComponent* k = kslot >= 0 && kslot != vslot ? w.player(static_cast<u32>(kslot)) : nullptr;
    const ArchetypeTable& t = sv_archetypes();
    if (k && k->alive && k->team != v.team) {
        const ArchetypeDef* a = t.from_player(k->archetype);
        if (a && a->passive.heal_on_kill > 0.0f && k->health < a->passive.heal_max_health) {
            k->health = grim::min(a->passive.heal_max_health, k->health + a->passive.heal_on_kill);
            if (GameEvent* ev = signature_event(w, info.attacker, kSignatureEvHeal, -1)) {
                ev->fparam = a->passive.heal_on_kill;
            }
        }
    }
    const i32 cslot = w.player_slot(v.marked_by);
    PlayerComponent* c = cslot >= 0 ? w.player(static_cast<u32>(cslot)) : nullptr;
    const bool marked = status_active(v.status_end_tick, kStatusMarked, w.tick());
    if (c && marked && k && k->team == c->team) {
        const SignatureDef* sig = signature_of(*c);
        if (sig && sig->refund_on_kill && c->signature_charges < sig->max_charges) {
            ++c->signature_charges;
            signature_event(w, v.marked_by, kSignatureEvRefund, t.find_signature(sig->name.view()));
        }
    }
    v.marked_by = kNullEntity;
    v.status_end_tick[kStatusMarked] = 0;
}

// The Mark bits (who sees whom through walls) and the HUD string.
void write_state(GameWorld& w) {
    char text[kMaxPlayers * 2 + 1];
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        text[slot * 2] = p ? static_cast<char>('0' + (p->archetype < 10 ? p->archetype : 0)) : '0';
        text[slot * 2 + 1] = p ? static_cast<char>('0' + (p->signature_charges < 10 ? p->signature_charges : 9)) : '0';
        if (!p) continue;
        EntityCore& e = w.entities().at(GameWorld::player_entity_index(slot));
        u16 bits = static_cast<u16>(e.mode_bits & ~(kMbMarkedByCovenant | kMbMarkedByWardens));
        const EntityCore* caster = w.entity(p->marked_by);
        if (p->alive && caster && status_active(p->status_end_tick, kStatusMarked, w.tick())) {
            bits |= mode_bit_marked_by(caster->team);
        }
        e.mode_bits = bits;
    }
    text[kMaxPlayers * 2] = 0;
    w.config_strings().set(kCsArchetypes, text);
}

void hook_tick_end(GameWorld& w, void*) {
    run_bolts(w);
    if (on(w)) {
        write_state(w);
    } else if (!w.config_strings().get(kCsArchetypes).empty()) {
        w.config_strings().set(kCsArchetypes, "");
    }
}

void hook_player_action(GameWorld& w, EntityHandle h, PlayerAction action, u16 arg, void*) {
    if (action != PlayerAction::Archetype) return;
    const i32 slot = w.player_slot(h);
    if (slot >= 0) pick(w, static_cast<u32>(slot), arg);
}

}  // namespace

// ---- API -------------------------------------------------------------------------------------------------------

const ArchetypeTable& sv_archetypes() {
    if (!registry().loaded) load_table();
    return registry().table;
}

void sv_archetypes_set_definitions_override(std::string_view gdf_text) {
    Registry& r = registry();
    r.override_text = gdf_text;
    r.loaded = false;
}

i32 sv_archetype_find(std::string_view name) {
    const ArchetypeTable& t = sv_archetypes();
    for (u32 i = 0; i < t.count(); ++i) {
        const ArchetypeDef& a = t.at(i);
        if (a.playable && (grim::str_iequal(a.name.view(), name) || grim::str_iequal(a.display_name.view(), name))) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

f32 sv_archetype_recharge_scale(const GameWorld& world, const PlayerComponent& player) {
    if (!on(world)) return 1.0f;
    const ArchetypeDef* a = sv_archetypes().from_player(player.archetype);
    return a ? a->passive.recharge_time_mult : 1.0f;
}

bool sv_archetype_pick_open(const GameWorld& world) {
    if (!on(world)) return false;
    if (!game_rules_sunder(world.rules())) return true;
    const SunderState& s = world.sunder();
    switch (s.phase) {
        case MatchPhase::Warmup:
        case MatchPhase::Countdown:
        case MatchPhase::Halftime:
        case MatchPhase::OvertimeIntro: return true;
        case MatchPhase::FreezeTime: break;
        default: return false;
    }
    // The freeze time of a half's first round (regulation or overtime).
    const SunderRules& r = world.rules().sunder;
    const u32 half = sunder_half_rounds(r);
    const u32 n = s.round_number;
    if (n == 1 || n == half + 1) return true;
    const u32 ot = sunder_overtime_half_rounds(r);
    return n > 2 * half && ot > 0 && (n - 2 * half - 1) % ot == 0;
}

u32 sv_archetype_team_count(const GameWorld& world, u8 team, i32 id, i32 except) {
    u32 n = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = world.player(s);
        if (p && static_cast<i32>(s) != except && p->team == team && p->archetype == static_cast<u32>(id + 1)) ++n;
    }
    return n;
}

bool sv_barrier_placement(const GameWorld& world, const SignatureDef& sig, Vec3 eye, Vec3 forward,
                          BarrierPlacement* out) {
    if (!barrier_placement(world.collision(), sig, world.move_vars().standable_normal, eye, forward, out)) return false;
    const f32 height = out->half.z * 2.0f;
    const grim::Bounds box(out->base - Vec3(out->half.x, out->half.y, 0.0f),
                           out->base + Vec3(out->half.x, out->half.y, height));
    return barrier_clear(world, box);
}

void sv_archetypes_init() {
    Registry& r = registry();
    GameSystem s;
    s.name = "archetypes";
    s.order = 110;
    s.on_map_load = hook_map_load;
    s.on_tick_begin = hook_tick_begin;
    s.on_player_spawn = hook_player_spawn;
    s.on_player_cmd = hook_player_cmd;
    s.on_player_death = hook_player_death;
    s.on_tick_end = hook_tick_end;
    s.on_player_action = hook_player_action;
    r.registered = register_game_system(s);
}

void sv_archetypes_shutdown() {
    unregister_game_system("archetypes");
    registry().registered = false;
}

}  // namespace game

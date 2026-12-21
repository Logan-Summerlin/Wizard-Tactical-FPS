// The proximity fuse and what blasts do to it (arsenal-v2 2.9; docs/design/spells.md 5.4.1): a
// thrown item with `fuse proximity` (the Snare Glyph) settles, arms `arm_time` seconds later,
// and goes off when a living enemy of the thrower comes within `trigger_radius` of it with a clear
// line. It fizzles when its `lifetime` is over, when a blast or splash reaches it, or when its team
// arms a fourth glyph (the oldest goes). Also the `on_blast` statuses of a thrown item's blast.
//
// A glyph's ProjectileComponent::user[] words: [0] the tick its lifetime ends, [1] bounces,
// [2] 1 while at rest, [3] and [4] the throw direction, [5] the tick it arms (0: not settled),
// [6] 1 once armed.
#include "game/server/sv_combat.h"

#include "game/shared/effect_events.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr u32 kGlyphArmTick = 5;    // user[] word: the tick it arms
constexpr u32 kGlyphArmed = 6;      // user[] word: 1 once armed
constexpr u32 kMaxArmedGlyphs = 3;  // per team; the oldest fizzles

bool is_glyph(const SpellWorld& sw, const ProjectileComponent& pc) {
    if (!(pc.flags & kProjectileThrown) || !pc.item) return false;
    const ItemSpellDef* def = sw.spells.item(pc.item - 1u);
    return def && def->cast[0].thrown.fuse == FuseKind::Proximity;
}

// The distance from `p` to the nearest point of the box (mins, maxs).
f32 distance_to_box(Vec3 p, Vec3 mins, Vec3 maxs) {
    const Vec3 q(grim::clamp(p.x, mins.x, maxs.x), grim::clamp(p.y, mins.y, maxs.y), grim::clamp(p.z, mins.z, maxs.z));
    return grim::length(p - q);
}

// Whether the player in `slot` is an enemy of the glyph's thrower (a teamless thrower: anyone else).
bool glyph_enemy(const GameWorld& w, const EntityCore& glyph, EntityHandle owner, u32 slot) {
    const PlayerComponent* p = w.player(slot);
    if (!p || !p->alive || w.player_handle(slot) == owner) return false;
    return glyph.team == kTeamNone || p->team != glyph.team;
}

// A living enemy within the trigger radius with a clear line (eye or body centre).
bool enemy_near(const SpellWorld& sw, const EntityCore& glyph, EntityHandle owner, f32 radius) {
    const GameWorld& w = *sw.world;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!glyph_enemy(w, glyph, owner, slot)) continue;
        const EntityCore* e = w.entity(w.player_handle(slot));
        if (!e || distance_to_box(glyph.origin, e->origin + e->mins, e->origin + e->maxs) > radius) continue;
        const Vec3 eye = spell_eye(w.player(slot)->pm);
        for (const Vec3 to : {eye, e->origin}) {
            if (!w.collision().trace(glyph.origin, to, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) return true;
        }
    }
    return false;
}

void fizzle(SpellWorld& sw, u32 index) {
    GameWorld& w = *sw.world;
    const ProjectileComponent* pc = w.projectiles().get(index);
    if (!pc) return;
    const EntityHandle ph = w.entities().handle_of(index);
    const u16 item = pc->item ? static_cast<u16>(pc->item - 1u) : u16{0};
    if (GameEvent* ev = combat_spell_event(w, kSpellEvFizzle, false, pc->owner, item)) {
        ev->other = ph;
        ev->position = w.entities().at(index).origin;
    }
    w.free_entity(ph);
}

// Before glyph `index` arms: when its team already has kMaxArmedGlyphs armed, the oldest fizzles.
void cap_armed(SpellWorld& sw, u32 index) {
    GameWorld& w = *sw.world;
    const u8 team = w.entities().at(index).team;
    const EntityHandle owner = w.projectiles().get(index)->owner;
    u32 count = 0;
    u32 oldest = 0xFFFFFFFFu;
    u32 oldest_tick = 0xFFFFFFFFu;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const ProjectileComponent* pc = w.projectiles().get(i);
        if (i == index || !pc || !w.entities().live(i) || !pc->user[kGlyphArmed] || !is_glyph(sw, *pc)) continue;
        const bool mine = team != kTeamNone ? w.entities().at(i).team == team : pc->owner == owner;
        if (!mine) continue;
        ++count;
        if (pc->user[kGlyphArmTick] < oldest_tick) {
            oldest_tick = pc->user[kGlyphArmTick];
            oldest = i;
        }
    }
    if (count >= kMaxArmedGlyphs && oldest != 0xFFFFFFFFu) fizzle(sw, oldest);
}

void arm(SpellWorld& sw, u32 index, const CastDef& cd) {
    GameWorld& w = *sw.world;
    cap_armed(sw, index);
    ProjectileComponent& pc = *w.projectiles().get(index);
    pc.user[kGlyphArmed] = 1;
    EntityCore& e = w.entities().at(index);
    if (cd.projectile_fx.rest.id) e.anim_seq = cd.projectile_fx.rest.id;  // the client draws its armed look
    combat_sound_event(w, w.entities().handle_of(index), cd.hit_sound.id, e.origin);
}

}  // namespace

void combat_run_glyph(SpellWorld& sw, u32 index, const ItemSpellDef& def, bool settled) {
    GameWorld& w = *sw.world;
    const u32 tick = w.tick();
    ProjectileComponent& pc = *w.projectiles().get(index);
    const CastDef& cd = def.cast[0];
    if (settled && pc.user[kGlyphArmTick] == 0) {
        pc.user[kGlyphArmTick] = tick + grim::max(seconds_to_ticks(cd.thrown.arm_time), 1u);
    }
    if (pc.user[kGlyphArmTick] == 0 || tick < pc.user[kGlyphArmTick]) return;
    if (!pc.user[kGlyphArmed]) arm(sw, index, cd);
    const EntityCore& e = w.entities().at(index);
    const EntityHandle owner = w.entity(pc.owner) ? pc.owner : kNullEntity;
    if (!enemy_near(sw, e, owner, cd.thrown.trigger_radius)) return;
    const EntityHandle ph = w.entities().handle_of(index);
    combat_go_off(sw, owner, ph, def, e.origin, Vec3(0.0f, 0.0f, 1.0f));
    w.free_entity(ph);
}

void combat_fizzle_thrown(SpellWorld& sw, u32 index) { fizzle(sw, index); }

void combat_clear_glyphs(SpellWorld& sw, EntityHandle inflictor, Vec3 center, f32 radius) {
    GameWorld& w = *sw.world;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const ProjectileComponent* pc = w.projectiles().get(i);
        if (!pc || !w.entities().live(i) || w.entities().handle_of(i) == inflictor) continue;
        if (!pc->user[kGlyphArmTick] || !is_glyph(sw, *pc)) continue;
        const Vec3 at = w.entities().at(i).origin;
        if (grim::length(at - center) > radius) continue;
        if (w.collision().trace(center, at, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) continue;
        fizzle(sw, i);
    }
}

void combat_on_blast(SpellWorld& sw, EntityHandle owner, const ItemSpellDef& def, const CastDef& cd, Vec3 center) {
    const ThrownDef& t = cd.thrown;
    if (t.on_blast_count == 0 || !cd.splash.enabled) return;
    GameWorld& w = *sw.world;
    const EntityCore* oe = w.entity(owner);
    const u8 team = oe ? oe->team : static_cast<u8>(kTeamNone);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        const EntityHandle h = w.player_handle(slot);
        if (!p || !p->alive || h == owner || (team != kTeamNone && p->team == team)) continue;
        const EntityCore* e = w.entity(h);
        if (!e || distance_to_box(center, e->origin + e->mins, e->origin + e->maxs) > cd.splash.radius) continue;
        if (w.collision().trace(center, e->origin, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) continue;
        for (u32 k = 0; k < t.on_blast_count; ++k) {
            combat_apply_status(sw, h, owner, def, t.on_blast_status[k], t.on_blast_seconds[k], cd.ward_pen);
        }
    }
}

}  // namespace game

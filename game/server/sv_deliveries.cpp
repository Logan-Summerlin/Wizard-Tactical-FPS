// The barrier and leap deliveries of item casts (arsenal-v2 2.10, 2.11): an item's `delivery
// barrier` raises a wall through the shared barrier code (sv_barrier.h) with the item's size,
// health, weakness and walkability, one per item and caster; `delivery leap` adds `self_impulse`
// to the caster, opposite to the aim, and takes it off the ground.
#include "game/server/sv_barrier.h"
#include "game/server/sv_combat.h"
#include "game/shared/effect_events.h"

namespace game {

bool combat_cast_barrier(SpellWorld& sw, u32 slot, const ItemSpellDef& def, const SpellShot& shot) {
    GameWorld& w = *sw.world;
    const PlayerComponent* p = w.player(slot);
    const CastDef& cd = def.cast[shot.cast];
    const BarrierDef& bd = cd.barrier;
    if (!p) return false;
    BarrierPlacement place;
    if (!sv_barrier_placement(w, bd.range, Vec3(bd.width, bd.height, bd.thickness), shot.origin, shot.aim, &place)) {
        return false;
    }
    const EntityHandle caster = w.player_handle(slot);
    const u16 item = static_cast<u16>(def.item_id + 1u);
    // One barrier per item: the new one dissolves the old.
    if (const EntityHandle old = sv_barrier_of(w, caster, item)) sv_barrier_down(w, old);
    BarrierSpawn spawn;
    spawn.place = place;
    spawn.owner = caster;
    spawn.team = p->team;
    spawn.health = bd.health;
    spawn.rise_time = bd.rise_time;
    spawn.duration = bd.duration;
    spawn.item = item;
    spawn.end_sound = cd.impact_sound.id;
    spawn.walkable = bd.walkable;
    spawn.classname = "item_barrier";
    if (bd.weak_school != SpellSchool::None) {
        spawn.weak_type = static_cast<u8>(static_cast<u32>(spell_school_damage_type(bd.weak_school)) + 1u);
        spawn.weak_mult = bd.weak_mult;
    }
    if (!bd.model.empty()) spawn.model_id = w.config_strings().model_index(bd.model.view());
    if (!sv_barrier_spawn(w, spawn).valid()) return false;
    combat_fx_event(w, kNullEntity, cd.impact_fx.id, place.base, Vec3(0.0f, 0.0f, 1.0f), 1.0f);  // it rises here
    return true;
}

void combat_refuse_cast(SpellWorld& sw, u32 slot, const ItemSpellDef& def, const SpellShot& shot) {
    GameWorld& w = *sw.world;
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    const CastDef& cd = def.cast[shot.cast];
    const u32 idx = shot.inventory_index;
    // The charges come back (a cast without charges, a utility, stays in the hand).
    if (idx < kMaxInventory && def.resource.type != ResourceType::None) {
        const u32 back = static_cast<u32>(p->spell.charges[idx]) + cd.charges_used;
        p->spell.charges[idx] = static_cast<u16>(back < 65535u ? back : 65535u);
    }
    if (GameEvent* ev = combat_spell_event(w, kSpellEvDryFire, shot.cast != 0, w.player_handle(slot), def.item_id)) {
        ev->position = shot.origin;
        ev->iparam = idx < kMaxInventory ? static_cast<i32>(p->spell.charges[idx]) : 0;
    }
}

void combat_cast_leap(SpellWorld& sw, u32 slot, const CastDef& cd, const SpellShot& shot) {
    GameWorld& w = *sw.world;
    w.apply_knockback(w.player_handle(slot), shot.aim * -1.0f, cd.self_impulse);
    PlayerComponent* p = w.player(slot);
    if (!p || !p->alive) return;
    // Off the ground even when the impulse is level (a dash): it lands again through pmove.
    p->pm.flags &= ~static_cast<u32>(kPmOnGround);
    p->pm.ground_model = -1;
    p->pm.ground_brush = -1;
}

}  // namespace game

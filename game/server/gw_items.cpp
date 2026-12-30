// Inventories, dropped items and pick-ups. A player's inventory is kept in slot order (primary, secondary, melee,
// utility, objective) with the spell system's per-item charges in the same order. Ties go to the closest player, then
// the lower slot.
#include "engine/core/log.h"
#include "game/server/gw_internal.h"
#include "game/shared/spell_cast.h"

namespace game {

namespace {

constexpr f32 kDropTossSpeed = 250.0f;  // u/s forward
constexpr f32 kDropTossUp = 50.0f;
constexpr f32 kDeathTossUp = 100.0f;
constexpr f32 kDropRestitution = 0.3f;
constexpr f32 kDropFriction = 0.6f;      // tangential speed kept per bounce
constexpr f32 kDropRestSpeed = 40.0f;    // slower than this on a floor: at rest
constexpr f32 kDropHalfSize = 6.0f;      // the dropped item's box (12 x 12 x 8)
constexpr f32 kPickupReach = 8.0f;       // bounds grown by this for touching
constexpr f32 kDropPickupDelay = 0.25f;  // nobody picks a fresh drop up for this long
constexpr f32 kDropperLockWeapon = 0.75f;
constexpr f32 kWorldLimit = 32768.0f;

Vec3 drop_mins() { return Vec3(-kDropHalfSize, -kDropHalfSize, 0.0f); }
Vec3 drop_maxs() { return Vec3(kDropHalfSize, kDropHalfSize, kDropHalfSize + 2.0f); }

bool boxes_touch(const grim::Bounds& a, const grim::Bounds& b) {
    return a.mins.x <= b.maxs.x && a.maxs.x >= b.mins.x && a.mins.y <= b.maxs.y && a.maxs.y >= b.mins.y &&
           a.mins.z <= b.maxs.z && a.maxs.z >= b.mins.z;
}

// The spell system's held-item code (spell_cast.h kSpellFlagHeldMask).
u8 held_code(const PlayerComponent& p) {
    return p.held_index < p.inventory_count ? static_cast<u8>(p.held_index + 1u) : u8{0};
}

// The same item is held, its index moved.
void sync_spell_held(PlayerComponent& p) {
    p.spell.flags = static_cast<u8>((p.spell.flags & ~kSpellFlagHeldMask) | held_code(p));
}

}  // namespace

i32 GameWorld::find_inventory(u32 slot, ItemSlot item_slot) const {
    const PlayerComponent* p = player(slot);
    if (!p) return -1;
    for (u32 i = 0; i < p->inventory_count; ++i) {
        if (items_->at(p->inventory[i]).slot == item_slot) return static_cast<i32>(i);
    }
    return -1;
}

i32 GameWorld::find_inventory_item(u32 slot, u16 item_id) const {
    const PlayerComponent* p = player(slot);
    if (!p) return -1;
    for (u32 i = 0; i < p->inventory_count; ++i) {
        if (p->inventory[i] == item_id) return static_cast<i32>(i);
    }
    return -1;
}

i32 GameWorld::add_inventory_item(u32 slot, u16 item_id, i32 charges, i32 reserve) {
    PlayerComponent* p = player(slot);
    if (!p || !p->alive || item_id >= items_->count() || p->inventory_count >= kMaxInventory) return -1;
    const ItemDef& def = items_->at(item_id);
    if (def.slot == ItemSlot::Equipment || def.slot == ItemSlot::None) return -1;
    const u32 order = item_slot_order(def.slot);
    u32 pos = p->inventory_count;
    for (u32 i = 0; i < p->inventory_count; ++i) {
        if (item_slot_order(items_->at(p->inventory[i]).slot) > order) {
            pos = i;
            break;
        }
    }
    for (u32 i = p->inventory_count; i > pos; --i) {
        p->inventory[i] = p->inventory[i - 1];
        p->spell.charges[i] = p->spell.charges[i - 1];
        p->spell.reserve[i] = p->spell.reserve[i - 1];
    }
    p->inventory[pos] = item_id;
    const bool fresh = charges < 0 || reserve < 0;
    p->spell.charges[pos] = fresh ? u16{0} : static_cast<u16>(charges > 65535 ? 65535 : charges);
    p->spell.reserve[pos] = fresh ? u16{0} : static_cast<u16>(reserve > 65535 ? 65535 : reserve);
    ++p->inventory_count;
    if (p->held_index != kNoHeldItem && p->held_index >= pos) ++p->held_index;
    if (p->last_held_index != kNoHeldItem && p->last_held_index >= pos) ++p->last_held_index;
    if (p->held_index == kNoHeldItem) {
        p->held_index = static_cast<u8>(pos);
        p->item_switch_tick = tick_;
    }
    sync_spell_held(*p);
    const EntityHandle h = player_handle(slot);
    for (u32 i = 0; i < game_system_count(); ++i) {
        const GameSystem& s = game_system(i);
        if (s.on_item_added) s.on_item_added(*this, h, pos, fresh, s.user);
    }
    return static_cast<i32>(pos);
}

bool GameWorld::remove_inventory_item(u32 slot, u32 index) {
    PlayerComponent* p = player(slot);
    if (!p || index >= p->inventory_count) return false;
    const bool was_held = p->held_index == index;
    for (u32 i = index; i + 1 < p->inventory_count; ++i) {
        p->inventory[i] = p->inventory[i + 1];
        p->spell.charges[i] = p->spell.charges[i + 1];
        p->spell.reserve[i] = p->spell.reserve[i + 1];
    }
    --p->inventory_count;
    p->inventory[p->inventory_count] = 0;
    p->spell.charges[p->inventory_count] = 0;
    p->spell.reserve[p->inventory_count] = 0;
    if (p->last_held_index == index) {
        p->last_held_index = kNoHeldItem;
    } else if (p->last_held_index != kNoHeldItem && p->last_held_index > index) {
        --p->last_held_index;
    }
    if (!was_held) {
        if (p->held_index != kNoHeldItem && p->held_index > index) --p->held_index;
        sync_spell_held(*p);
        return true;
    }
    // The held item went away: hold the best remaining one (inventory order is best first).
    p->held_index = p->inventory_count > 0 ? u8{0} : kNoHeldItem;
    spell_state_switch(p->spell, held_code(*p));
    if (p->held_index != kNoHeldItem) {
        p->item_switch_tick = tick_ + seconds_to_ticks(0.5f);
        if (GameEvent* ev = push_event(GameEventType::ItemSwitch, player_handle(slot))) {
            ev->id = static_cast<u32>(p->inventory[0]) + 1u;
            ev->iparam = 0;
        }
    }
    return true;
}

void GameWorld::clear_inventory(u32 slot) {
    PlayerComponent* p = player(slot);
    if (!p) return;
    p->inventory_count = 0;
    for (u16& v : p->inventory) v = 0;
    for (u16& v : p->spell.charges) v = 0;
    for (u16& v : p->spell.reserve) v = 0;
    p->held_index = kNoHeldItem;
    p->last_held_index = kNoHeldItem;
    spell_state_switch(p->spell, 0);
    p->ward = 0.0f;
    p->has_hood = false;
    p->mode_flags = static_cast<u16>(p->mode_flags & ~kModeHasSigil);
}

// A full pool gives up its oldest item, never an objective: without the Rift Seed nobody could plant.
void GameWorld::make_room_for_drop() {
    if (dropped_items_.size() < kMaxDroppedItems) return;
    i32 oldest = -1;
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        const DroppedItemComponent* d = dropped_items_.get(i);
        if (!d || d->item == 0 || items_->at(d->item - 1u).slot == ItemSlot::Objective) continue;
        if (oldest < 0 || d->spawn_tick < dropped_items_.get(static_cast<u32>(oldest))->spawn_tick)
            oldest = static_cast<i32>(i);
    }
    if (oldest >= 0) free_entity(entities_.handle_of(static_cast<u32>(oldest)));
}

EntityHandle GameWorld::spawn_dropped_item(u16 item_id, Vec3 origin, Vec3 velocity, u16 charges, u16 reserve,
                                           bool fresh, EntityHandle dropper) {
    if (item_id >= items_->count()) return kNullEntity;
    make_room_for_drop();
    const EntityHandle h = spawn_entity(EntityType::DroppedItem, "dropped_item");
    if (!h) return kNullEntity;
    DroppedItemComponent* d = dropped_items_.add(h.index());
    if (!d) {
        game_log(*this, grim::LogLevel::Warn, "game: dropped item pool full (%u); item removed", kMaxDroppedItems);
        free_entity(h);
        return kNullEntity;
    }
    const ItemDef& def = items_->at(item_id);
    *d = DroppedItemComponent{};
    d->item = static_cast<u16>(item_id + 1u);
    d->charges = charges;
    d->reserve = reserve;
    d->fresh = fresh;
    d->dropper = dropper;
    d->spawn_tick = tick_;
    d->pickup_tick = tick_ + seconds_to_ticks(kDropPickupDelay);
    const f32 lock = def.slot == ItemSlot::Objective ? rules_.sunder.seed_pickup_delay : kDropperLockWeapon;
    d->dropper_lock_until = dropper.valid() ? tick_ + seconds_to_ticks(lock) : 0u;
    EntityCore& e = entities_.at(h.index());
    e.origin = origin;
    e.velocity = velocity;
    e.mins = drop_mins();
    e.maxs = drop_maxs();
    e.angles = Angles(0.0f, grim::vec_to_angles(Vec3(velocity.x, velocity.y, 0.0f)).yaw, 0.0f);
    e.flags = static_cast<u16>(e.flags & ~kEntSolid);
    e.team = def.slot == ItemSlot::Objective ? static_cast<u8>(kTeamCovenant) : static_cast<u8>(kTeamNone);
    return h;
}

EntityHandle GameWorld::drop_inventory_item(u32 slot, u32 index, bool toss) {
    PlayerComponent* p = player(slot);
    if (!p || index >= p->inventory_count) return kNullEntity;
    const u16 item = p->inventory[index];
    const ItemDef& def = items_->at(item);
    if (!def.droppable ||
        !(def.slot == ItemSlot::Primary || def.slot == ItemSlot::Secondary || def.slot == ItemSlot::Objective)) {
        return kNullEntity;
    }
    const EntityHandle h = player_handle(slot);
    const Vec3 hull_mid = p->pm.origin;
    Vec3 origin = hull_mid;
    Vec3 velocity(0.0f, 0.0f, kDeathTossUp);
    if (toss) {
        const Vec3 eye = p->pm.origin + Vec3(0.0f, 0.0f, pmove_hull_eye_offset(p->pm) - 8.0f);
        Vec3 fwd = grim::angles_forward(Angles(0.0f, usercmd_yaw(p->last_cmd), 0.0f));
        origin = eye;
        velocity = fwd * kDropTossSpeed + Vec3(0.0f, 0.0f, kDropTossUp) + p->pm.velocity * 0.5f;
    } else {
        velocity += Vec3(p->pm.velocity.x, p->pm.velocity.y, 0.0f) * 0.25f;
    }
    // Start inside the world's open space: from the hull centre towards the eye.
    const grim::TraceResult tr =
        collision_.trace(hull_mid, origin, drop_mins(), drop_maxs(), grim::gbsp::kMaskPlayerSolid);
    origin = tr.end_pos;
    const EntityHandle dropped = spawn_dropped_item(item, origin, velocity, p->spell.charges[index],
                                                    p->spell.reserve[index], false, toss ? h : kNullEntity);
    if (!dropped) return kNullEntity;
    remove_inventory_item(slot, index);
    if (GameEvent* ev = push_event(GameEventType::ItemDrop, h)) {
        ev->other = dropped;
        ev->id = static_cast<u32>(item) + 1u;
        ev->position = origin;
    }
    return dropped;
}

// ---- Per tick: physics and pick-ups ----

namespace {

// One tick of falling, bouncing and sliding.
void move_dropped(GameWorld& w, EntityCore& e, DroppedItemComponent& d) {
    if (d.resting) return;
    const f32 dt = grim::kTickSecondsF;
    const bool in_water = (w.collision().point_contents(e.origin) & grim::gbsp::kMaskLiquid) != 0;
    if (in_water) {
        e.velocity = e.velocity * 0.85f;  // sinks slowly to the bottom
        e.velocity.z -= w.move_vars().gravity * 0.1f * dt;
    } else {
        e.velocity.z -= w.move_vars().gravity * dt;
    }
    Vec3 move = e.velocity * dt;
    for (int bump = 0; bump < 3; ++bump) {
        const grim::TraceResult tr =
            w.collision().trace(e.origin, e.origin + move, drop_mins(), drop_maxs(), grim::gbsp::kMaskPlayerSolid);
        if (tr.all_solid) {
            e.velocity = Vec3();
            break;
        }
        e.origin = tr.end_pos;
        if (!tr.hit()) break;
        const Vec3 n = tr.normal;
        const f32 into = grim::dot(e.velocity, n);
        Vec3 tangential = e.velocity - n * into;
        e.velocity = tangential * kDropFriction - n * (into * kDropRestitution);
        if (n.z > 0.7f && grim::length(e.velocity) < kDropRestSpeed) {
            e.velocity = Vec3();
            d.resting = true;
            d.rest_tick = w.tick();
            break;
        }
        move = e.velocity * (dt * (1.0f - tr.fraction));
    }
    if (e.origin.z < -kWorldLimit || std::abs(e.origin.x) > kWorldLimit || std::abs(e.origin.y) > kWorldLimit) {
        e.velocity = Vec3();
        d.resting = true;
        d.rest_tick = w.tick();
    }
}

bool may_pick_up(const GameWorld& w, const PlayerComponent& p, const ItemDef& def) {
    if (!p.alive || (p.cheats & kEntNoclip)) return false;
    switch (def.slot) {
        case ItemSlot::Objective:
            // The Rift Seed: living Covenant players in Sunder only.
            return game_rules_sunder(w.rules()) && p.team == kTeamCovenant;
        case ItemSlot::Primary:
        case ItemSlot::Secondary: return w.find_inventory(p.slot, def.slot) < 0;
        default: return false;
    }
}

}  // namespace

void GameWorld::run_dropped_items() {
    const u32 hw = entities_.high_water();
    for (u32 i = 0; i < hw; ++i) {
        DroppedItemComponent* d = dropped_items_.get(i);
        if (!d || !entities_.live(i)) continue;
        EntityCore& e = entities_.at(i);
        move_dropped(*this, e, *d);
        if (tick_ < d->pickup_tick || d->item == 0) continue;
        const ItemDef& def = items_->at(d->item - 1u);
        const grim::Bounds item_box(e.origin + e.mins - Vec3(kPickupReach), e.origin + e.maxs + Vec3(kPickupReach));
        i32 best = -1;
        f32 best_dist = 0.0f;
        for (u32 s = 0; s < kMaxPlayers; ++s) {
            const PlayerComponent* p = player(s);
            if (!p || !may_pick_up(*this, *p, def)) continue;
            if (d->dropper == player_handle(s) && tick_ < d->dropper_lock_until) continue;
            const grim::Bounds hull(p->pm.origin + pmove_hull_mins(p->pm), p->pm.origin + pmove_hull_maxs(p->pm));
            if (!boxes_touch(hull, item_box)) continue;
            const f32 dist = grim::length_sq(p->pm.origin - e.origin);
            if (best < 0 || dist < best_dist) {  // ties keep the lower slot
                best = static_cast<i32>(s);
                best_dist = dist;
            }
        }
        if (best < 0) continue;
        const u32 s = static_cast<u32>(best);
        const u16 item = static_cast<u16>(d->item - 1u);
        const i32 index = d->fresh ? add_inventory_item(s, item) : add_inventory_item(s, item, d->charges, d->reserve);
        if (index < 0) continue;
        if (GameEvent* ev = push_event(GameEventType::ItemPickup, player_handle(s))) {
            ev->id = static_cast<u32>(d->item);
            ev->position = e.origin;
        }
        free_entity(entities_.handle_of(i));
    }
}

}  // namespace game

// Sunder buying and selling. The server validates every purchase: phase and buy time, the team's buy zone, gold, the
// side, carry limits and what the build can use; the client never predicts gold.
#include "game/server/sv_spell.h"
#include "game/server/sv_sunder_internal.h"

namespace game {

namespace {

constexpr u32 kMaxUtilities = 4;
constexpr f32 kFullWard = 100.0f;

void refuse(GameWorld& w, u32 slot, u16 item_plus_one, BuyRefusal why) {
    if (GameEvent* ev = sunder_event(w, ModeEventKind::BuyRefused, w.player_handle(slot))) {
        ev->id = item_plus_one;
        ev->iparam = static_cast<i32>(why);
    }
}

u8 side_mask(u8 team) {
    return team == kTeamCovenant ? static_cast<u8>(kItemSideCovenant)
                                 : (team == kTeamWardens ? static_cast<u8>(kItemSideWardens) : u8{0});
}

// The item's casts can run in this build.
bool usable(const GameWorld& w, u16 id) {
    const SpellWorld* sw = sv_spell_world(w);
    const ItemSpellDef* def = sw ? sw->spells.item(id) : nullptr;
    if (!def) return w.items().at(id).slot == ItemSlot::Equipment || w.items().at(id).slot == ItemSlot::Melee;
    return cast_executable(def->cast[0]);
}

u32 count_of(const PlayerComponent& p, u16 id) {
    u32 n = 0;
    for (u32 i = 0; i < p.inventory_count; ++i) n += p.inventory[i] == id ? 1u : 0u;
    return n;
}

u32 utilities_of(const GameWorld& w, const PlayerComponent& p) {
    u32 n = 0;
    for (u32 i = 0; i < p.inventory_count; ++i) n += w.items().at(p.inventory[i]).slot == ItemSlot::Utility ? 1u : 0u;
    return n;
}

void remember(GameWorld& w, u32 slot, const SunderPurchase& purchase) {
    SunderScratch& sc = sunder_scratch(w);
    if (sc.purchase_count[slot] >= kMaxPurchases) return;
    sc.purchases[slot][sc.purchase_count[slot]++] = purchase;
}

bool is_ward(const ItemDef& def) { return def.slot == ItemSlot::Equipment && !(def.seal_time > 0.0f); }

// Takes purchase `index` off the list of the round; returns its price.
u32 forget(SunderScratch& sc, u32 slot, u32 index) {
    const u32 cost = sc.purchases[slot][index].cost;
    for (u32 i = index; i + 1 < sc.purchase_count[slot]; ++i) sc.purchases[slot][i] = sc.purchases[slot][i + 1];
    --sc.purchase_count[slot];
    return cost;
}

// Gives purchase `index`, a ward, back with every ward bought on top of it: the player wears what they wore before.
// Returns the gold to refund.
u32 undo_wards(const GameWorld& w, SunderScratch& sc, PlayerComponent& p, u32 slot, u32 index) {
    p.ward = sc.purchases[slot][index].old_ward;
    p.has_hood = sc.purchases[slot][index].old_hood;
    u32 refund = 0;
    for (u32 i = sc.purchase_count[slot]; i-- > index;) {
        if (is_ward(w.items().at(sc.purchases[slot][i].item - 1u))) refund += forget(sc, slot, i);
    }
    return refund;
}

// The price of equipment for this player (0 with `why` set when it cannot be bought).
u32 equipment_price(const PlayerComponent& p, const ItemDef& def, BuyRefusal* why) {
    if (def.seal_time > 0.0f) {  // Sealing Sigil
        if (p.mode_flags & kModeHasSigil) *why = BuyRefusal::AlreadyOwned;
        return def.cost;
    }
    if (def.ward_hood) {  // Ward + Hood: the upgrade price over a full ward
        if (p.has_hood && p.ward >= kFullWard) *why = BuyRefusal::AlreadyOwned;
        return p.ward >= kFullWard && !p.has_hood && def.upgrade_cost ? def.upgrade_cost : def.cost;
    }
    if (def.ward_points > 0.0f) {
        if (p.ward >= kFullWard) *why = BuyRefusal::AlreadyOwned;
        return def.cost;
    }
    *why = BuyRefusal::NotForSale;
    return 0;
}

void apply_equipment(PlayerComponent& p, const ItemDef& def) {
    if (def.seal_time > 0.0f) {
        p.mode_flags |= kModeHasSigil;
        return;
    }
    p.ward = def.ward_points > 0.0f ? def.ward_points : kFullWard;
    if (def.ward_hood) p.has_hood = true;
}

// The held item's resource is untouched (a refund needs an unused item).
bool unused(const GameWorld& w, const PlayerComponent& p, u32 index) {
    const SpellWorld* sw = sv_spell_world(w);
    const ItemSpellDef* def = sw ? sw->spells.item(p.inventory[index]) : nullptr;
    if (!def) return true;
    const ResourceDef& r = def->resource;
    if (r.type != ResourceType::Charges && r.type != ResourceType::PerCharge) return true;
    return p.spell.charges[index] >= r.charges && p.spell.reserve[index] >= r.reserve;
}

}  // namespace

bool sunder_can_buy(const GameWorld& w, u32 slot, BuyRefusal* why) {
    BuyRefusal dummy = BuyRefusal::None;
    BuyRefusal& r = why ? *why : dummy;
    const PlayerComponent* p = w.player(slot);
    if (!p || !p->alive || (p->team != kTeamCovenant && p->team != kTeamWardens)) {
        r = BuyRefusal::Dead;
        return false;
    }
    if (!sunder_is_buy_phase(w)) {
        r = BuyRefusal::NotBuyTime;
        return false;
    }
    if (w.sunder().phase == MatchPhase::Warmup) return true;  // warmup: anywhere
    const grim::Bounds hull(p->pm.origin + pmove_hull_mins(p->pm), p->pm.origin + pmove_hull_maxs(p->pm));
    if (!w.in_buy_zone(hull, p->team)) {
        r = BuyRefusal::NotInZone;
        return false;
    }
    return true;
}

void sunder_buy(GameWorld& w, u32 slot, u16 item_plus_one) {
    PlayerComponent* p = w.player(slot);
    if (!p) return;
    if (item_plus_one == 0 || item_plus_one > w.items().count())
        return refuse(w, slot, item_plus_one, BuyRefusal::NotForSale);
    BuyRefusal why = BuyRefusal::None;
    if (!sunder_can_buy(w, slot, &why)) return refuse(w, slot, item_plus_one, why);
    const u16 id = static_cast<u16>(item_plus_one - 1u);
    const ItemDef& def = w.items().at(id);
    if (!(def.sides & side_mask(p->team))) return refuse(w, slot, item_plus_one, BuyRefusal::WrongSide);
    if (def.slot == ItemSlot::None || def.slot == ItemSlot::Objective || def.slot == ItemSlot::Melee ||
        !usable(w, id)) {
        return refuse(w, slot, item_plus_one, BuyRefusal::NotForSale);
    }
    u32 cost = def.cost;
    if (def.slot == ItemSlot::Equipment) {
        cost = equipment_price(*p, def, &why);
    } else if (def.slot == ItemSlot::Utility) {
        if (count_of(*p, id) >= def.max_carry || utilities_of(w, *p) >= kMaxUtilities ||
            p->inventory_count >= kMaxInventory) {
            why = BuyRefusal::Full;
        }
    } else if (w.find_inventory_item(slot, id) >= 0) {
        why = BuyRefusal::AlreadyOwned;
    }
    if (why != BuyRefusal::None) return refuse(w, slot, item_plus_one, why);
    if (p->gold < cost) return refuse(w, slot, item_plus_one, BuyRefusal::NoGold);
    const SunderPurchase purchase{.item = item_plus_one, .cost = cost, .old_ward = p->ward, .old_hood = p->has_hood};
    if (def.slot == ItemSlot::Equipment) {
        apply_equipment(*p, def);
    } else {
        // A new focus or wand replaces the one carried, which drops at the buyer's feet.
        if (def.slot == ItemSlot::Primary || def.slot == ItemSlot::Secondary) {
            const i32 old = w.find_inventory(slot, def.slot);
            if (old >= 0) w.drop_inventory_item(slot, static_cast<u32>(old), true);
        }
        const i32 index = w.add_inventory_item(slot, id);
        if (index < 0) return refuse(w, slot, item_plus_one, BuyRefusal::Full);
        if (def.slot != ItemSlot::Utility) w.select_item(slot, static_cast<u8>(index + 1));
    }
    p->gold -= cost;
    remember(w, slot, purchase);
    if (GameEvent* ev = sunder_event(w, ModeEventKind::Bought, w.player_handle(slot))) {
        ev->id = item_plus_one;
        ev->iparam = static_cast<i32>(cost);
    }
}

void sunder_sell(GameWorld& w, u32 slot, u16 item_plus_one) {
    PlayerComponent* p = w.player(slot);
    if (!p || item_plus_one == 0 || item_plus_one > w.items().count()) return;
    BuyRefusal why = BuyRefusal::None;
    if (!w.rules().sunder.buy_refund || w.sunder().phase != MatchPhase::FreezeTime) why = BuyRefusal::NotBuyTime;
    if (why == BuyRefusal::None) sunder_can_buy(w, slot, &why);  // alive, in the buy zone
    SunderScratch& sc = sunder_scratch(w);
    i32 found = -1;
    for (u32 i = 0; i < sc.purchase_count[slot]; ++i) {
        if (sc.purchases[slot][i].item == item_plus_one) found = static_cast<i32>(i);  // the latest purchase
    }
    if (why == BuyRefusal::None && found < 0) why = BuyRefusal::NotForSale;
    const u16 id = static_cast<u16>(item_plus_one - 1u);
    const ItemDef& def = w.items().at(id);
    i32 index = -1;
    if (why == BuyRefusal::None && def.slot != ItemSlot::Equipment) {
        index = w.find_inventory_item(slot, id);
        if (index < 0 || !unused(w, *p, static_cast<u32>(index))) why = BuyRefusal::NotForSale;
    }
    if (why != BuyRefusal::None) return refuse(w, slot, item_plus_one, why);
    u32 refund = 0;
    if (is_ward(def)) {
        refund = undo_wards(w, sc, *p, slot, static_cast<u32>(found));
    } else {
        if (def.slot == ItemSlot::Equipment) {
            p->mode_flags = static_cast<u16>(p->mode_flags & ~kModeHasSigil);
        } else {
            w.remove_inventory_item(slot, static_cast<u32>(index));
        }
        refund = forget(sc, slot, static_cast<u32>(found));
    }
    p->gold += refund;
    if (GameEvent* ev = sunder_event(w, ModeEventKind::Sold, w.player_handle(slot))) {
        ev->id = item_plus_one;
        ev->iparam = static_cast<i32>(refund);
    }
}

}  // namespace game

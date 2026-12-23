// The character whose eyes the first-person view shows (cl_viewed.h).
#include "game/client/cl_viewed.h"

#include "game/client/cl_local.h"
#include "game/shared/effect_events.h"
#include "game/shared/spell_cast.h"

namespace game {
namespace {

// The own player: everything is known from the predicted PlayerState.
ViewedCharacter own_character(const ClientFrame& f) {
    ViewedCharacter v;
    const PlayerState& ps = f.player;
    if (!ps.alive) return v;
    v.entity = f.own_entity;
    v.velocity = f.player_velocity;
    v.on_ground = ps.pm.ground_model != -1;
    if (ps.held_index >= ps.inventory_count || ps.held_index >= kMaxInventory) return v;
    v.item = ps.inventory[ps.held_index];
    const ItemSpellDef* def = spell_def_of(f, v.item);
    const i32 cast = def ? spell_channel_cast(*def, ps.spell, f.server_tick * kSubTicks) : -1;
    if (cast >= 0) v.channel = &def->cast[cast];
    if (def && spell_item_has_channel(*def)) return v;  // fuel refills without a recharge
    if (ps.spell.recharge_end_tick > f.server_tick) {
        v.recharge_seconds =
            static_cast<f32>(ps.spell.recharge_end_tick - f.server_tick) / static_cast<f32>(grim::kTickRate);
    } else {
        v.recharge_due = ps.spell.charges[ps.held_index] == 0 && ps.spell.reserve[ps.held_index] > 0;
    }
    return v;
}

ViewedCharacter spectated_character(const ClientFrame& f) {
    ViewedCharacter v;
    for (const EntityState& es : f.entities) {
        if (es.number != f.spectated) continue;
        if (es.effect_bits & (kEfDead | kEfHidden)) return v;
        v.entity = es.number;
        v.item = es.held_item;
        v.velocity = es.velocity;
        v.on_ground = (es.effect_bits & kEfOnGround) != 0;
        if (es.effect_bits & kEfSpellChanneling) v.channel = channel_cast_of(spell_def_of(f, es.held_item));
        return v;
    }
    return v;
}

}  // namespace

const CastDef* channel_cast_of(const ItemSpellDef* def) {
    if (!def) return nullptr;
    for (const CastDef& c : def->cast) {
        if (c.defined && c.channel) return &c;
    }
    return nullptr;
}

const ItemSpellDef* spell_def_of(const ClientFrame& f, u32 item_plus_one) {
    if (!f.items || !item_plus_one || item_plus_one - 1u >= f.items->count()) return nullptr;
    return cl_spells(*f.items).item(item_plus_one - 1u);
}

ViewedCharacter viewed_character(const ClientFrame& frame) {
    if (!frame.first_person || !frame.has_player) return {};
    return frame.spectated ? spectated_character(frame) : own_character(frame);
}

}  // namespace game

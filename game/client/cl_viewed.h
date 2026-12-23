// The character whose eyes the first-person view shows: the own player, or
// the teammate a dead player spectates (ClientFrame::spectated). The
// first-person hands, the held item's running channel and the clips that
// events start read this instead of the own PlayerState, so a spectated
// teammate's item is drawn and animated like the own one.
//
// Of another character the client knows only its replicated EntityState: the
// held item, the movement and the effect bits (kEfSpellRecharging,
// kEfSpellChanneling); not its charges, nor when its recharge ends.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "game/shared/spell_defs.h"

namespace game {

struct ClientFrame;

struct ViewedCharacter {
    grim::u32 entity = 0;  // entity index (0: nobody to show, or dead)
    grim::u16 item = 0;    // the held item (ItemTable id + 1; 0 none)
    grim::Vec3 velocity;
    bool on_ground = false;
    const CastDef* channel = nullptr;   // the held item's cast that is channelling now
    grim::f32 recharge_seconds = 0.0f;  // until the running recharge completes (0: none, or not known)
    bool recharge_due = false;          // the item is empty and has a reserve (own player only)
};

// The first channelled cast of an item (nullptr: none).
const CastDef* channel_cast_of(const ItemSpellDef* def);

// The spell definition of an item of the frame's table (id + 1; nullptr: none or not a spell item).
const ItemSpellDef* spell_def_of(const ClientFrame& frame, grim::u32 item_plus_one);

// The viewed character of the frame; entity 0 in the free camera, without a player, and while the
// own player is dead and spectates nobody.
ViewedCharacter viewed_character(const ClientFrame& frame);

}  // namespace game

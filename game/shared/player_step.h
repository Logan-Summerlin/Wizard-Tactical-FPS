// The rules of one player command that the server (GameWorld::run_player_cmd) and the client's prediction
// (predict_player_cmd) must apply alike: how fast the player is, the move itself and the zoom.
#pragma once

#include "game/shared/entity_state.h"
#include "game/shared/items.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "game/shared/usercmd.h"

namespace game {

inline constexpr f32 kNoItemMoveSpeed = 250.0f;  // u/s with empty hands

// What the prediction needs to know about an item (the gamestate carries one per item id).
struct PlayerItem {
    f32 move_speed = kNoItemMoveSpeed;  // ItemDef::move_speed
    f32 move_speed_zoomed = 0.0f;       // ItemDef::move_speed_zoomed
    ItemSlot slot = ItemSlot::None;
    u8 zoom_levels = 0;  // of the alt cast; 0: the item does not zoom
};

// The held item's speed at `zoom` (PlayerSpellState::zoom).
f32 player_item_speed(f32 move_speed, f32 move_speed_zoomed, u8 zoom);

// The movement of one command on server tick `tick`: slows and Grounded follow from the status end ticks.
void player_move(PmoveState& pm, const UserCmd& cmd, f32 item_speed, const u32* status_end_tick, u32 tick,
                 const MoveVars& vars, const PmoveWorld& world, PmoveEvents* events);

// The Leap delivery: `speed` u/s away from `aim`, off the ground even when that is level (a dash): it lands again
// through pmove.
void player_leap(PmoveState& pm, Vec3 aim, f32 speed);

// The zoom after a press of the alt cast: the next level, then out again.
u8 player_zoom_press(u8 zoom, u8 levels);

// What a command does to the zoom and to the held keys and item the spell state remembers. `held_code` is the
// inventory index of the held item + 1 (0: none), `deployed` whether it can be used on this tick.
void player_predict_zoom(PlayerSpellState& state, const UserCmd& cmd, u8 held_code, bool deployed, u8 levels);

}  // namespace game

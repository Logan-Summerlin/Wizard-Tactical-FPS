// The player step both sides run (see player_step.h).
#include "game/shared/player_step.h"

#include "game/shared/spell_cast.h"
#include "game/shared/status.h"

namespace game {

f32 player_item_speed(f32 move_speed, f32 move_speed_zoomed, u8 zoom) {
    return zoom > 0 && move_speed_zoomed > 0.0f ? move_speed_zoomed : move_speed;
}

void player_move(PmoveState& pm, const UserCmd& cmd, f32 item_speed, const u32* status_end_tick, u32 tick,
                 const MoveVars& vars, const PmoveWorld& world, PmoveEvents* events) {
    PmoveInput in;
    in.cmd = &cmd;
    in.max_speed = item_speed;
    in.speed_scale = status_speed_scale(status_end_tick, tick);
    in.no_jump = status_active(status_end_tick, kStatusGrounded, tick);
    pmove_run(pm, in, vars, world, events);
}

void player_leap(PmoveState& pm, Vec3 aim, f32 speed) {
    pm.velocity += aim * -speed;
    pm.flags &= ~static_cast<u32>(kPmOnGround);
    pm.ground_model = -1;
    pm.ground_brush = -1;
}

u8 player_zoom_press(u8 zoom, u8 levels) { return zoom >= levels ? u8{0} : static_cast<u8>(zoom + 1u); }

void player_predict_zoom(PlayerSpellState& state, const UserCmd& cmd, u8 held_code, bool deployed, u8 levels) {
    const bool primary = (cmd.buttons & kButtonCast) != 0;
    const bool alt = (cmd.buttons & kButtonAlt) != 0;
    if ((state.flags & kSpellFlagHeldMask) != held_code) state.zoom = 0;
    if (deployed && levels > 0 && alt && !(state.flags & kSpellFlagAltDown)) {
        state.zoom = player_zoom_press(state.zoom, levels);
    }
    state.flags = static_cast<u8>((state.flags & ~(kSpellFlagHeldMask | kSpellFlagPrimaryDown | kSpellFlagAltDown)) |
                                  held_code | (primary ? kSpellFlagPrimaryDown : 0) | (alt ? kSpellFlagAltDown : 0));
}

}  // namespace game

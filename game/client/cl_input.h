// Player input of the game client (PROJECT_PLAN 5.4, 8.3; docs/design/client.md 3).
//
// Held actions are console commands bound to keys (default.cfg): `+forward`
// on press, `-forward` on release. Several keys may hold the same action (a
// counted button, Quake's kbutton_t), so releasing one of two keys bound to
// +forward keeps moving. Item selection is momentary: `slot1`..`slot5`,
// `invnext`, `invprev`, `lastinv` request a switch in the next user command.
//
// Mouse look accumulates into the client's view angles every frame (never
// quantised here); the command builder quantises them once per command tick
// (usercmd_set_angles), so client and server see the same angles.
//
//   cl_input_init();                          // registers the commands and cvars (once)
//   per event:  cl_input_mouse(dx, dy);       // relative motion, console closed
//   per command tick (NetClient):  ClientInput::build_cmd fills the UserCmd
//   focus loss / console:  cl_input_release_all();
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "game/client_net/cl_net.h"

namespace game {

enum ClientButton : u32 {
    kClForward = 0,
    kClBack,
    kClMoveLeft,
    kClMoveRight,
    kClMoveUp,    // +moveup (swim up; also jump)
    kClMoveDown,  // +movedown (swim down)
    kClJump,
    kClDuck,
    kClWalk,
    kClAttack,
    kClAttack2,
    kClReload,
    kClUse,
    kClShowScores,
    kClInspect,
    kClSpell,
    kClButtonCount
};

// Registers the button and item commands and the input cvars. Idempotent.
void cl_input_init();
// Releases every held button (focus loss, console opened, map change).
void cl_input_release_all();
bool cl_button_down(ClientButton button);
// Presses since the previous call (edge triggered; the call resets the count).
u32 cl_button_pressed_count(ClientButton button);

// Relative mouse motion in raw counts: turns the view (sensitivity, m_yaw,
// m_pitch; a negative m_pitch inverts). Pitch is clamped to +-kMaxPitch.
void cl_input_mouse(f32 dx, f32 dy);
grim::Angles cl_view_angles();
// The view change (yaw, pitch) that cl_input_mouse would apply for this motion
// (free camera: same sensitivity, without touching the player's angles).
grim::Angles cl_mouse_delta(f32 dx, f32 dy);
// While disabled (free camera, demo playback, menus) commands carry no
// movement, buttons or item selection; the angles still follow the view.
void cl_input_set_enabled(bool enabled);
void cl_set_view_angles(const grim::Angles& angles);

// Pending item selection (0 = none): taken by the next command.
u8 cl_take_item_select();

// The CmdSource of the local player (NetClient::update calls build_cmd once
// per command tick). Fills angles, movement, buttons and item selection.
class ClientInput final : public CmdSource {
public:
    void build_cmd(const NetClient& client, UserCmd& cmd) override;
    // Applies the server's forced view angles (spawn, teleport) once per change.
    void apply_forced_angles(const PlayerState& ps);
    void reset() {
        forced_seq_ = 0;
        forced_valid_ = false;
    }

private:
    u32 forced_seq_ = 0;
    bool forced_valid_ = false;
};

// Movement intent of the held buttons on one axis (-127..127), shared by the
// command builder and the free camera.
i8 cl_axis(ClientButton positive, ClientButton negative);

}  // namespace game

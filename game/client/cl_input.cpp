// Player input of the game client (see cl_input.h).
#include "game/client/cl_input.h"

#include <cmath>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/platform/platform.h"
#include "game/server/game_world.h"

namespace game {
namespace {

grim::Cvar sensitivity("sensitivity", "2", grim::CVAR_ARCHIVE, "Mouse sensitivity", 0.01f, 100.0f);
grim::Cvar m_yaw("m_yaw", "0.022", grim::CVAR_ARCHIVE, "Degrees of yaw per mouse count and sensitivity unit");
grim::Cvar m_pitch("m_pitch", "0.022", grim::CVAR_ARCHIVE,
                   "Degrees of pitch per mouse count and sensitivity unit (negative inverts)");
grim::Cvar m_rawinput("m_rawinput", "1", grim::CVAR_ARCHIVE,
                      "Raw mouse input: 1 device counts, 0 with the system's pointer speed and acceleration", 0.0f,
                      1.0f);

struct Button {
    u8 held = 0;      // keys holding it down (a key's press and release come in pairs)
    u32 pressed = 0;  // presses since the last edge query
};

struct InputState {
    Button buttons[kClButtonCount];
    grim::Angles view;
    u8 item_select = 0;
    bool enabled = true;
    bool initialized = false;
};

InputState& in() {
    static InputState s;
    return s;
}

void press(ClientButton b) {
    Button& x = in().buttons[b];
    if (x.held < 8) ++x.held;  // more keys than fingers: a stuck count cannot grow without bound
    ++x.pressed;
}

void release(ClientButton b) {
    Button& x = in().buttons[b];
    if (x.held > 0) --x.held;
}

struct ButtonCommand {
    const char* name;
    ClientButton button;
    const char* help;
};

constexpr ButtonCommand kButtonCommands[] = {
    {"forward", kClForward, "move forward"},
    {"back", kClBack, "move back"},
    {"moveleft", kClMoveLeft, "strafe left"},
    {"moveright", kClMoveRight, "strafe right"},
    {"moveup", kClMoveUp, "swim up"},
    {"movedown", kClMoveDown, "swim down"},
    {"jump", kClJump, "jump"},
    {"duck", kClDuck, "crouch"},
    {"walk", kClWalk, "walk silently"},
    {"attack", kClAttack, "primary cast"},
    {"attack2", kClAttack2, "alt cast / zoom / charge"},
    {"reload", kClReload, "recharge from reserve"},
    {"use", kClUse, "use (doors, plant, seal)"},
    {"showscores", kClShowScores, "show the scoreboard"},
    {"inspect", kClInspect, "inspect the held item"},
    {"spell", kClSpell, "signature spell (archetypes)"},
};

// One down/up handler pair per button: a CmdFn cannot carry user data, so the
// button index is a template argument.
template <ClientButton B>
void button_down(const grim::CmdArgs&) {
    press(B);
}
template <ClientButton B>
void button_up(const grim::CmdArgs&) {
    release(B);
}

template <u32... I>
struct ButtonFns {
    static constexpr grim::CmdFn kDown[] = {&button_down<static_cast<ClientButton>(I)>...};
    static constexpr grim::CmdFn kUp[] = {&button_up<static_cast<ClientButton>(I)>...};
};
using AllButtonFns = ButtonFns<0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15>;
static_assert(sizeof(AllButtonFns::kDown) / sizeof(AllButtonFns::kDown[0]) == kClButtonCount,
              "one handler per ClientButton");

void request_item(u8 select) { in().item_select = select; }

// Keys 1..5 choose an item class (the 1.6 layout: focus, wand, melee,
// scrolls and runes (pressing again cycles), the Rift Seed); 6..8 choose an
// inventory index.
constexpr ItemSlot kSlotKeys[5] = {ItemSlot::Primary, ItemSlot::Secondary, ItemSlot::Melee, ItemSlot::Utility,
                                   ItemSlot::Objective};

void cmd_slot(const grim::CmdArgs& args) {
    // "slot1".."slot8": the digit after "slot".
    const char* name = args.argv(0);
    const char digit = name[4];
    if (digit >= '1' && digit <= '5') request_item(item_select_for_slot(kSlotKeys[digit - '1']));
    if (digit >= '6' && digit <= '8') request_item(static_cast<u8>(digit - '0'));
}
void cmd_invnext(const grim::CmdArgs&) { request_item(kItemSelectNext); }
void cmd_invprev(const grim::CmdArgs&) { request_item(kItemSelectPrev); }
void cmd_lastinv(const grim::CmdArgs&) { request_item(kItemSelectLast); }

f32 wrap_yaw(f32 yaw) {
    yaw = std::fmod(yaw, 360.0f);
    return yaw < 0.0f ? yaw + 360.0f : yaw;
}

}  // namespace

void cl_input_init() {
    InputState& s = in();
    if (s.initialized) return;
    s.initialized = true;
    for (const ButtonCommand& b : kButtonCommands) {
        char name[32];
        grim::str_format(name, sizeof(name), "+%s", b.name);
        grim::cmd_register(name, AllButtonFns::kDown[b.button], b.help);
        grim::str_format(name, sizeof(name), "-%s", b.name);
        grim::cmd_register(name, AllButtonFns::kUp[b.button], b.help);
    }
    for (const char* slot : {"slot1", "slot2", "slot3", "slot4", "slot5", "slot6", "slot7", "slot8"}) {
        grim::cmd_register(slot, cmd_slot,
                           "selects an item: 1 focus, 2 wand, 3 melee, 4 utility, 5 seed, 6-8 by index");
    }
    grim::cmd_register("invnext", cmd_invnext, "selects the next item");
    grim::cmd_register("invprev", cmd_invprev, "selects the previous item");
    grim::cmd_register("lastinv", cmd_lastinv, "selects the previously held item");
    m_rawinput.set_on_change([](grim::Cvar& cvar) { grim::set_relative_mouse_raw(cvar.b()); });
    grim::set_relative_mouse_raw(m_rawinput.b());
}

void cl_input_release_all() {
    InputState& s = in();
    for (Button& b : s.buttons) b.held = 0;
}

bool cl_button_down(ClientButton button) { return in().buttons[button].held > 0; }

u32 cl_button_pressed_count(ClientButton button) {
    Button& b = in().buttons[button];
    const u32 n = b.pressed;
    b.pressed = 0;
    return n;
}

grim::Angles cl_mouse_delta(f32 dx, f32 dy) {
    const f32 sens = sensitivity.f();
    return grim::Angles(dy * sens * m_pitch.f(), -dx * sens * m_yaw.f(), 0.0f);
}

void cl_input_mouse(f32 dx, f32 dy) {
    InputState& s = in();
    const grim::Angles d = cl_mouse_delta(dx, dy);
    s.view.yaw = wrap_yaw(s.view.yaw + d.yaw);
    s.view.pitch = grim::clamp(s.view.pitch + d.pitch, -kMaxPitch, kMaxPitch);
    s.view.roll = 0.0f;
}

void cl_input_set_enabled(bool enabled) { in().enabled = enabled; }

grim::Angles cl_view_angles() { return in().view; }

void cl_set_view_angles(const grim::Angles& angles) {
    InputState& s = in();
    s.view = grim::Angles(grim::clamp(angles.pitch, -kMaxPitch, kMaxPitch), wrap_yaw(angles.yaw), 0.0f);
}

u8 cl_take_item_select() {
    InputState& s = in();
    const u8 v = s.item_select;
    s.item_select = 0;
    return v;
}

i8 cl_axis(ClientButton positive, ClientButton negative) {
    const i32 v = (cl_button_down(positive) ? kMoveAxisMax : 0) - (cl_button_down(negative) ? kMoveAxisMax : 0);
    return static_cast<i8>(v);
}

void ClientInput::apply_forced_angles(const PlayerState& ps) {
    if (forced_valid_ && ps.forced_angles_seq == forced_seq_) return;
    const bool first = !forced_valid_;
    forced_valid_ = true;
    forced_seq_ = ps.forced_angles_seq;
    // The first state seen after connecting carries the spawn angles.
    if (first || ps.forced_angles_seq != 0) {
        cl_set_view_angles(grim::Angles(ps.forced_angles[0], ps.forced_angles[1], 0.0f));
    }
}

void ClientInput::build_cmd(const NetClient& client, UserCmd& cmd) {
    if (client.has_server_player()) apply_forced_angles(client.server_player());
    usercmd_set_angles(cmd, in().view);
    if (!in().enabled) {
        cmd.forward = cmd.side = cmd.up = 0;
        cmd.buttons = 0;
        cmd.fire_fraction = 0;
        cmd.item_select = 0;
        // Requests and taps made meanwhile are dropped, not delivered when input comes back.
        cl_take_item_select();
        for (Button& b : in().buttons) b.pressed = 0;
        return;
    }
    cmd.forward = cl_axis(kClForward, kClBack);
    cmd.side = cl_axis(kClMoveRight, kClMoveLeft);
    cmd.up = cl_axis(kClMoveUp, kClMoveDown);
    u16 buttons = 0;
    // Edge-triggered presses count too: a tap shorter than one command tick still jumps / casts.
    const auto held = [](ClientButton b) {
        const bool pressed = cl_button_pressed_count(b) > 0;  // always consumed: one tap, one command
        return cl_button_down(b) || pressed;
    };
    if (held(kClJump) || cl_button_down(kClMoveUp)) buttons |= kButtonJump;
    if (held(kClDuck)) buttons |= kButtonDuck;
    if (cl_button_down(kClWalk)) buttons |= kButtonWalk;
    if (held(kClAttack)) buttons |= kButtonCast;
    if (held(kClAttack2)) buttons |= kButtonAlt;
    if (held(kClReload)) buttons |= kButtonRecharge;
    if (held(kClUse)) buttons |= kButtonUse;
    if (cl_button_down(kClShowScores)) buttons |= kButtonScore;
    if (held(kClInspect)) buttons |= kButtonInspect;
    if (held(kClSpell)) buttons |= kButtonSpell;
    cmd.buttons = buttons;
    cmd.fire_fraction = 0;
    cmd.item_select = cl_take_item_select();
}

}  // namespace game

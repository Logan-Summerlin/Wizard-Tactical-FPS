// Game client input -> user commands (game/client/cl_input.h) and the
// playdemo viewer hook of game/server (sv_set_demo_viewer). No window: the
// commands run through the console like key binds do.
#include "doctest.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/server/game_world.h"
#include "game/server/sv_main.h"

namespace {

using namespace game;

void run(const char* text) {
    grim::cbuf_add_text(text);
    grim::cbuf_execute();
}

UserCmd build(ClientInput& input, const NetClient& client) {
    UserCmd c{};
    input.build_cmd(client, c);
    return c;
}

struct InputFixture {
    InputFixture() {
        cl_input_init();
        cl_input_release_all();
        cl_input_set_enabled(true);
        cl_set_view_angles(grim::Angles());
        // Drain edge counters and item requests of earlier tests.
        ClientInput tmp;
        UserCmd c{};
        tmp.build_cmd(client, c);
    }
    ~InputFixture() {
        cl_input_release_all();
        cl_input_set_enabled(true);
    }
    InputFixture(const InputFixture&) = delete;
    InputFixture& operator=(const InputFixture&) = delete;
    NetClient client;
    ClientInput input;
};

}  // namespace

TEST_CASE_FIXTURE(InputFixture, "cl_input: held buttons become movement axes and button bits") {
    run("+forward; +moveright; +duck; +walk");
    UserCmd c = build(input, client);
    CHECK(c.forward == kMoveAxisMax);
    CHECK(c.side == kMoveAxisMax);
    CHECK(c.up == 0);
    CHECK((c.buttons & kButtonDuck) != 0);
    CHECK((c.buttons & kButtonWalk) != 0);
    CHECK((c.buttons & kButtonJump) == 0);
    run("+back");  // opposite keys cancel
    c = build(input, client);
    CHECK(c.forward == 0);
    run("-forward; -back; -moveright; +moveleft; -duck; -walk");
    c = build(input, client);
    CHECK(c.forward == 0);
    CHECK(c.side == -kMoveAxisMax);
    CHECK(c.buttons == 0);
}

TEST_CASE_FIXTURE(InputFixture, "cl_input: two keys on one action keep it held until both release") {
    run("+forward; +forward; -forward");
    CHECK(cl_button_down(kClForward));
    CHECK(build(input, client).forward == kMoveAxisMax);
    run("-forward");
    CHECK_FALSE(cl_button_down(kClForward));
    run("-forward");  // an unmatched release never goes negative
    run("+forward");
    CHECK(cl_button_down(kClForward));
}

TEST_CASE_FIXTURE(InputFixture, "cl_input: a tap shorter than a command tick still reaches one command") {
    run("+jump; -jump; +attack; -attack");
    UserCmd c = build(input, client);
    CHECK((c.buttons & kButtonJump) != 0);
    CHECK((c.buttons & kButtonCast) != 0);
    c = build(input, client);  // consumed: the next command is clean
    CHECK((c.buttons & (kButtonJump | kButtonCast)) == 0);
}

TEST_CASE_FIXTURE(InputFixture, "cl_input: item selection is momentary; keys 1-5 choose an item class") {
    run("slot2");
    CHECK(build(input, client).item_select == item_select_for_slot(ItemSlot::Secondary));
    CHECK(build(input, client).item_select == 0);
    run("invnext");
    CHECK(build(input, client).item_select == kItemSelectNext);
    run("invprev");
    CHECK(build(input, client).item_select == kItemSelectPrev);
    run("lastinv");
    CHECK(build(input, client).item_select == kItemSelectLast);
    run("slot1; slot4");  // the newest request wins
    CHECK(build(input, client).item_select == item_select_for_slot(ItemSlot::Utility));
    run("slot5");
    CHECK(build(input, client).item_select == item_select_for_slot(ItemSlot::Objective));
    run("slot7");  // 6-8: an inventory index
    CHECK(build(input, client).item_select == 7);
}

TEST_CASE_FIXTURE(InputFixture, "cl_input: disabled input sends only the view angles") {
    cl_set_view_angles(grim::Angles(10.0f, 45.0f, 0.0f));
    run("+forward; +attack; slot3");
    cl_input_set_enabled(false);
    UserCmd c = build(input, client);
    CHECK(c.forward == 0);
    CHECK(c.buttons == 0);
    CHECK(c.item_select == 0);
    CHECK(usercmd_yaw(c) == doctest::Approx(45.0f).epsilon(1e-3));
    CHECK(usercmd_pitch(c) == doctest::Approx(10.0f).epsilon(1e-3));
    cl_input_set_enabled(true);
    c = build(input, client);
    CHECK(c.forward == kMoveAxisMax);  // still held
    CHECK(c.item_select == 0);         // the request was dropped while disabled
    CHECK((c.buttons & kButtonCast) != 0);
}

TEST_CASE_FIXTURE(InputFixture, "cl_input: mouse look follows sensitivity, wraps yaw and clamps pitch") {
    run("sensitivity 1; m_yaw 0.1; m_pitch 0.1");
    cl_input_mouse(100.0f, 0.0f);  // right: yaw decreases (counter-clockwise positive)
    CHECK(cl_view_angles().yaw == doctest::Approx(350.0f));
    cl_input_mouse(0.0f, 10000.0f);  // far down
    CHECK(cl_view_angles().pitch == doctest::Approx(kMaxPitch));
    cl_input_mouse(0.0f, -20000.0f);
    CHECK(cl_view_angles().pitch == doctest::Approx(-kMaxPitch));
    const grim::Angles d = cl_mouse_delta(10.0f, 20.0f);
    CHECK(d.yaw == doctest::Approx(-1.0f));
    CHECK(d.pitch == doctest::Approx(2.0f));
    run("sensitivity 2; m_yaw 0.022; m_pitch 0.022");
}

TEST_CASE_FIXTURE(InputFixture, "cl_input: forced view angles apply once per server change") {
    PlayerState ps;
    ps.forced_angles[0] = 5.0f;
    ps.forced_angles[1] = 90.0f;
    ps.forced_angles_seq = 0;
    input.apply_forced_angles(ps);  // first state after connecting: the spawn angles
    CHECK(cl_view_angles().yaw == doctest::Approx(90.0f));
    cl_input_mouse(-50.0f, 0.0f);  // the player turns
    const f32 turned = cl_view_angles().yaw;
    input.apply_forced_angles(ps);  // same sequence: not re-applied
    CHECK(cl_view_angles().yaw == doctest::Approx(turned));
    ps.forced_angles[1] = 180.0f;
    ps.forced_angles_seq = 1;  // teleport
    input.apply_forced_angles(ps);
    CHECK(cl_view_angles().yaw == doctest::Approx(180.0f));
}

TEST_CASE("cl_player_name: the name part of a player config string") {
    ConfigStrings strings;
    strings.set(kCsPlayers + 3, "Morgana\\1\\0");
    strings.set(kCsPlayers + 4, "plain");
    CHECK(cl_player_name(strings, 3) == "Morgana");
    CHECK(cl_player_name(strings, 4) == "plain");
    CHECK(cl_player_name(strings, 5).empty());
    CHECK(cl_player_name(strings, kMaxPlayers).empty());
}

namespace {
int g_viewer_calls = 0;
bool g_viewer_cmdline = false;
bool fake_viewer(std::string_view name, bool from_command_line) {
    ++g_viewer_calls;
    g_viewer_cmdline = from_command_line;
    return name == "somedemo";
}
}  // namespace

TEST_CASE("sv_set_demo_viewer: playdemo plays through the client's viewer, demo_verify never does") {
    sv_set_demo_viewer(&fake_viewer);
    g_viewer_calls = 0;
    run("playdemo somedemo");
    CHECK(g_viewer_calls == 1);
    CHECK_FALSE(g_viewer_cmdline);
    grim::cbuf_add_text("playdemo other\n", grim::CmdSource::CommandLine);
    grim::cbuf_execute();
    CHECK(g_viewer_calls == 2);
    CHECK(g_viewer_cmdline);
    run("demo_verify missing_demo_file");  // headless verification: the viewer is not called
    CHECK(g_viewer_calls == 2);
    sv_set_demo_viewer(nullptr);
    CHECK(sv_demo_viewer() == nullptr);
}

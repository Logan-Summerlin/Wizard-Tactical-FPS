// Game client input -> user commands (game/client/cl_input.h) and the playdemo viewer hook of game/server
// (sv_set_demo_viewer). No window: the commands run through the console like key binds do.
#include "game/client/cl_input.h"

#include "doctest.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "game/client/cl_local.h"
#include "game/server/game_world.h"
#include "game/server/sv_main.h"

namespace {

using namespace game;
using doctest::Approx;

void run(const char* text, grim::CmdSource source = grim::CmdSource::Console) {
    grim::cbuf_add_text(text, source);
    grim::cbuf_execute();
}

struct Input {
    NetClient client;
    ClientInput input;

    Input() {
        cl_input_init();
        reset();
        cl_set_view_angles(grim::Angles());
        build();  // drains edge counters and item requests of earlier tests
    }
    ~Input() { reset(); }
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    static void reset() {
        cl_input_release_all();
        cl_input_set_enabled(true);
    }
    // The next command, after running console text.
    UserCmd build(const char* text = "") {
        run(text);
        UserCmd c{};
        input.build_cmd(client, c);
        return c;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Input, "cl_input: held buttons become movement axes and button bits") {
    UserCmd c = build("+forward; +moveright; +duck; +walk");
    CHECK((c.forward == kMoveAxisMax && c.side == kMoveAxisMax && c.up == 0));
    CHECK(c.buttons == (kButtonDuck | kButtonWalk));
    CHECK(build("+back").forward == 0);  // opposite keys cancel
    c = build("-forward; -back; -moveright; +moveleft; -duck; -walk");
    CHECK((c.forward == 0 && c.side == -kMoveAxisMax && c.buttons == 0));

    // Two keys on one action keep it held until both release; an unmatched release never goes negative.
    CHECK(build("+forward; +forward; -forward").forward == kMoveAxisMax);
    CHECK(build("-forward").forward == 0);
    CHECK(build("-forward; +forward").forward == kMoveAxisMax);

    // A tap shorter than a command tick still reaches one command.
    CHECK((build("+jump; -jump; +attack; -attack").buttons & (kButtonJump | kButtonCast)) ==
          (kButtonJump | kButtonCast));
    CHECK((build().buttons & (kButtonJump | kButtonCast)) == 0);
}

TEST_CASE_FIXTURE(Input, "cl_input: item selection is momentary; keys 1-5 choose an item class") {
    CHECK(build("slot2").item_select == item_select_for_slot(ItemSlot::Secondary));
    CHECK(build().item_select == 0);
    CHECK(build("invnext").item_select == kItemSelectNext);
    CHECK(build("invprev").item_select == kItemSelectPrev);
    CHECK(build("lastinv").item_select == kItemSelectLast);
    CHECK(build("slot1; slot4").item_select == item_select_for_slot(ItemSlot::Utility));  // the newest wins
    CHECK(build("slot5").item_select == item_select_for_slot(ItemSlot::Objective));
    CHECK(build("slot7").item_select == 7);  // 6-8: an inventory index
}

TEST_CASE_FIXTURE(Input, "cl_input: disabled input sends only the view angles") {
    cl_set_view_angles(grim::Angles(10.0f, 45.0f, 0.0f));
    run("+forward; +attack; slot3");
    cl_input_set_enabled(false);
    UserCmd c = build();
    CHECK((c.forward == 0 && c.buttons == 0 && c.item_select == 0));
    CHECK(usercmd_yaw(c) == Approx(45.0f).epsilon(1e-3));
    CHECK(usercmd_pitch(c) == Approx(10.0f).epsilon(1e-3));
    cl_input_set_enabled(true);
    c = build();
    CHECK((c.forward == kMoveAxisMax && c.buttons == kButtonCast));  // still held
    CHECK(c.item_select == 0);                                       // the request was dropped while disabled
}

TEST_CASE_FIXTURE(Input, "cl_input: mouse look follows sensitivity, wraps yaw and clamps pitch") {
    run("sensitivity 1; m_yaw 0.1; m_pitch 0.1");
    cl_input_mouse(100.0f, 0.0f);  // right: yaw decreases
    CHECK(cl_view_angles().yaw == Approx(350.0f));
    cl_input_mouse(0.0f, 10000.0f);
    CHECK(cl_view_angles().pitch == Approx(kMaxPitch));
    cl_input_mouse(0.0f, -20000.0f);
    CHECK(cl_view_angles().pitch == Approx(-kMaxPitch));
    run("sensitivity 2; m_yaw 0.022; m_pitch 0.022");

    // Forced view angles apply once per server change.
    PlayerState ps;
    ps.forced_angles[1] = 90.0f;
    input.apply_forced_angles(ps);  // the first state after connecting: the spawn angles
    CHECK(cl_view_angles().yaw == Approx(90.0f));
    cl_input_mouse(-50.0f, 0.0f);
    const f32 turned = cl_view_angles().yaw;
    input.apply_forced_angles(ps);
    CHECK(cl_view_angles().yaw == turned);
    ps.forced_angles[1] = 180.0f;
    ps.forced_angles_seq = 1;  // a teleport
    input.apply_forced_angles(ps);
    CHECK(cl_view_angles().yaw == Approx(180.0f));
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

TEST_CASE("sv_set_demo_viewer: playdemo plays through the client's viewer, demo_verify never does") {
    static std::string calls;
    calls.clear();
    sv_set_demo_viewer([](std::string_view name, bool from_command_line) {
        calls.append(name).append(from_command_line ? "! " : " ");
        return name == "somedemo";
    });
    run("playdemo somedemo");
    run("playdemo other", grim::CmdSource::CommandLine);
    run("demo_verify missing_demo_file");
    CHECK(calls == "somedemo other! ");
    sv_set_demo_viewer(nullptr);
    CHECK(sv_demo_viewer() == nullptr);
}

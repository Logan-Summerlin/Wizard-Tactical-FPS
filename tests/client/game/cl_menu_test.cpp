// The game's menus without a window (game/client/cl_menu.h): navigation and
// Esc, Play Offline's commands, the settings rows over their cvars, key
// rebinding, the match-end table, the crosshair cvars and the HUD scale.
#include <string>

#include "doctest.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/client/cl_menu.h"
#include "game/shared/game_rules.h"

namespace {

using namespace game;

void run(const char* text) {
    grim::cbuf_add_text(text);
    grim::cbuf_execute();
}

std::string cvar(const char* name) {
    const grim::Cvar* c = grim::cvar_find(name);
    REQUIRE(c != nullptr);
    return std::string(c->view());
}

void press(grim::Key key) {
    CHECK(menu_key(key, true, 0.0f, 0.0f));
    menu_key(key, false, 0.0f, 0.0f);
}

MenuRow row_at(u32 index) {
    MenuRows rows;
    menu_rows(&rows);
    REQUIRE(index < rows.count);
    return rows.rows[index];
}

// Every test starts with no menu, no world and an empty command buffer.
struct MenuFixture {
    MenuFixture() {
        menu_init(MenuConfig{});
        binds_init();
        cl_input_init();
        menu_frame(false);
        menu_close();
        grim::cbuf_clear();
    }
    ~MenuFixture() {
        menu_close();
        grim::cbuf_clear();
    }
    MenuFixture(const MenuFixture&) = delete;
    MenuFixture& operator=(const MenuFixture&) = delete;
};

}  // namespace

TEST_CASE_FIXTURE(MenuFixture, "menu: Esc opens the main menu without a game and the pause menu in one") {
    CHECK_FALSE(menu_key(grim::KEY_ESCAPE, false, 0.0f, 0.0f));  // a release alone does nothing
    press(grim::KEY_ESCAPE);
    CHECK(menu_screen() == MenuScreen::Main);
    press(grim::KEY_ESCAPE);  // the main menu is the root: it stays
    CHECK(menu_screen() == MenuScreen::Main);

    menu_frame(true);  // a map appeared (Start, or `map` in the console): the menu gives way
    CHECK_FALSE(menu_is_open());
    CHECK_FALSE(menu_key(grim::key_from_char('w'), true, 0.0f, 0.0f));  // the game's keys go to the binds
    press(grim::KEY_ESCAPE);
    CHECK(menu_screen() == MenuScreen::Pause);
    press(grim::KEY_ESCAPE);
    CHECK_FALSE(menu_is_open());

    // The game ended (disconnect, lost connection): back to the main menu.
    menu_frame(false);
    CHECK(menu_screen() == MenuScreen::Main);
}

TEST_CASE("client: numeric and resolved endpoints retain the original address only") {
    grim::NetAddress address;
    CHECK(cl_resolve_server("127.0.0.1:27502", address) == nullptr);
    CHECK(address.port == 27502);
    CHECK(cvar("ui_last_server") == "127.0.0.1:27502");
    CHECK(cl_resolve_server("localhost:27503", address) == nullptr);
    CHECK(address.port == 27503);
    CHECK(cl_resolve_server("localhost:27503 secret", address) != nullptr);
    CHECK(cvar("ui_last_server") == "localhost:27503");
    grim::cvar_find("ui_last_server")->reset();
}

TEST_CASE_FIXTURE(MenuFixture, "menu: join address edit, accept, cancel and password masking") {
    menu_open(MenuScreen::Online);
    press(grim::KEY_DOWNARROW);
    REQUIRE(row_at(1).kind == MenuRowKind::Edit);
    press(grim::KEY_ENTER);
    menu_text("hostx");
    press(grim::KEY_BACKSPACE);
    press(grim::KEY_ENTER);
    CHECK(row_at(1).value == "host");
    press(grim::KEY_ENTER);
    menu_text("other");
    menu_text(std::string(150, 'a'));
    for (int i = 0; i < 118; ++i) press(grim::KEY_BACKSPACE);
    CHECK(row_at(1).value == "hostother_");  // 127 bytes before backspacing
    press(grim::KEY_ESCAPE);
    CHECK(row_at(1).value == "host");
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_ENTER);
    menu_text("secret");
    CHECK(row_at(2).value == "******_");
    press(grim::KEY_ESCAPE);
}

TEST_CASE_FIXTURE(MenuFixture, "menu: arrows move over selectable rows, Enter opens, Esc goes back") {
    menu_open(MenuScreen::Main);
    CHECK(menu_cursor() == 0);
    CHECK(row_at(0).label == "Play Offline");
    press(grim::KEY_DOWNARROW);
    CHECK(row_at(menu_cursor()).label == "Play Online");
    press(grim::KEY_DOWNARROW);
    CHECK(row_at(menu_cursor()).label == "Settings");
    press(grim::KEY_UPARROW);
    press(grim::KEY_UPARROW);
    press(grim::KEY_UPARROW);  // wraps to the last row
    CHECK(row_at(menu_cursor()).label == "Quit");
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_ENTER);
    CHECK(menu_screen() == MenuScreen::Settings);
    press(grim::KEY_ENTER);  // Video
    CHECK(menu_screen() == MenuScreen::Video);
    press(grim::KEY_ESCAPE);
    CHECK(menu_screen() == MenuScreen::Settings);
    press(grim::KEY_ESCAPE);
    CHECK(menu_screen() == MenuScreen::Main);
    // Leaving the settings saves them.
    grim::cbuf_execute();  // `writeconfig` has no handler in the tests; it only must have been queued
}

TEST_CASE_FIXTURE(MenuFixture, "menu: screens open by name; unknown names are refused") {
    MenuScreen s = MenuScreen::None;
    CHECK(menu_screen_from_name("crosshair", &s));
    CHECK(s == MenuScreen::Crosshair);
    CHECK(menu_screen_from_name("NONE", &s));
    CHECK(s == MenuScreen::None);
    CHECK_FALSE(menu_screen_from_name("options", &s));
    for (u32 i = 1; i < static_cast<u32>(MenuScreen::Count); ++i) {
        CHECK(menu_screen_from_name(menu_screen_name(static_cast<MenuScreen>(i)), &s));
        CHECK(s == static_cast<MenuScreen>(i));
    }
    run("menu_open keys");
    CHECK(menu_screen() == MenuScreen::Keys);
}

TEST_CASE_FIXTURE(MenuFixture, "menu: Play Offline changes the side, difficulty, length and archetype cvars") {
    run("mp_humanteam auto; bot_difficulty 1; ui_offline_rounds 16; ui_offline_archetypes 1; cl_archetype auto");
    menu_open(MenuScreen::PlayOffline);
    CHECK(row_at(0).value == "Auto");
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("mp_humanteam") == "covenant");
    press(grim::KEY_LEFTARROW);
    press(grim::KEY_LEFTARROW);
    CHECK(cvar("mp_humanteam") == "wardens");
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("bot_difficulty") == "2");
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_ENTER);
    CHECK(cvar("ui_offline_rounds") == "24");
    // Archetypes (MVP M8): on, the player's pick cycles auto, wizard, warlock; off, the pick is disabled.
    CHECK(row_at(3).value == "On");
    press(grim::KEY_DOWNARROW);
    CHECK(row_at(4).enabled);
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("cl_archetype") == "wizard");
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("cl_archetype") == "warlock");
    press(grim::KEY_UPARROW);
    press(grim::KEY_ENTER);
    CHECK(cvar("ui_offline_archetypes") == "0");
    CHECK_FALSE(row_at(4).enabled);
    press(grim::KEY_DOWNARROW);  // skips the disabled pick
    CHECK(row_at(menu_cursor()).label == "Start");
    run("ui_offline_map \"\"");  // default.cfg names the map; without it Start refuses
    press(grim::KEY_ENTER);
    CHECK_FALSE(menu_loading());
    run("ui_offline_map ashford_gb");
    press(grim::KEY_ENTER);
    CHECK(menu_loading());
    grim::cbuf_clear();  // "wait", then the match (offline_start_commands, below); no server here
    menu_frame(true);    // the map is up
    CHECK_FALSE(menu_is_open());
    CHECK_FALSE(menu_loading());
    run("mp_humanteam auto; bot_difficulty 1; ui_offline_rounds 16; ui_offline_archetypes 1; cl_archetype auto");
}

TEST_CASE("menu: Start runs a Sunder match with bots on the offline map") {
    char text[256];
    OfflineOptions o;
    REQUIRE(offline_start_commands(o, "ashford_gb", text, sizeof(text)));
    CHECK(std::string(text) ==
          "mp_mode sunder\nmp_maxrounds 24\nmp_humanteam auto\nbot_difficulty 1\nmp_archetypes 1\nmp_bots 1\n"
          "map ashford_gb\n");
    o.side = kTeamWardens;
    o.difficulty = 7;  // clamped to hard
    o.max_rounds = 16;
    o.archetypes = false;  // the Classic rule set
    REQUIRE(offline_start_commands(o, "ashford_keep", text, sizeof(text)));
    CHECK(std::string(text) ==
          "mp_mode sunder\nmp_maxrounds 16\nmp_humanteam wardens\nbot_difficulty 2\nmp_archetypes 0\nmp_bots 1\n"
          "map ashford_keep\n");
    CHECK_FALSE(offline_start_commands(o, "", text, sizeof(text)));
    CHECK_FALSE(offline_start_commands(o, "ashford_gb", text, 32));  // does not fit
}

TEST_CASE_FIXTURE(MenuFixture, "menu: Leave match goes back to the main menu and stops the bots") {
    menu_frame(true);
    menu_open(MenuScreen::Pause);
    for (u32 i = 0; i < 3; ++i) press(grim::KEY_DOWNARROW);
    CHECK(row_at(menu_cursor()).label == "Leave match");
    press(grim::KEY_ENTER);
    CHECK(menu_screen() == MenuScreen::Main);
    grim::cbuf_clear();  // "mp_bots 0; disconnect" (no client to disconnect here)
}

TEST_CASE_FIXTURE(MenuFixture, "menu: settings rows change their cvars like the console") {
    run("cl_crosshair_size 4; cl_crosshair_color \"120 255 140\"; cl_hud_scale 0; m_pitch 0.022");
    menu_open(MenuScreen::Crosshair);
    press(grim::KEY_DOWNARROW);  // Size
    CHECK(row_at(menu_cursor()).kind == MenuRowKind::Slider);
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("cl_crosshair_size") == "5");
    for (u32 i = 0; i < 20; ++i) press(grim::KEY_RIGHTARROW);
    CHECK(cvar("cl_crosshair_size") == "16");  // the slider stops at its maximum
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_DOWNARROW);  // Colour
    CHECK(row_at(menu_cursor()).value == "Green");
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("cl_crosshair_color") == "255 230 80");
    press(grim::KEY_LEFTARROW);
    press(grim::KEY_LEFTARROW);  // wraps to the last colour
    CHECK(cvar("cl_crosshair_color") == "255 255 255");
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_DOWNARROW);  // HUD scale
    CHECK(row_at(menu_cursor()).value == "Auto");
    press(grim::KEY_RIGHTARROW);
    CHECK(cvar("cl_hud_scale") == "1");

    menu_open(MenuScreen::Mouse);
    press(grim::KEY_DOWNARROW);  // Invert mouse: the sign of m_pitch
    CHECK(row_at(menu_cursor()).value == "Off");
    press(grim::KEY_ENTER);
    CHECK(cvar("m_pitch") == "-0.022");
    CHECK(row_at(menu_cursor()).value == "On");
    press(grim::KEY_ENTER);
    CHECK(cvar("m_pitch") == "0.022");
    run("cl_crosshair_size 4; cl_crosshair_color \"120 255 140\"; cl_hud_scale 0");
}

TEST_CASE_FIXTURE(MenuFixture, "menu: the video page applies window mode and resolution together") {
    run("vid_mode 0; vid_width 1280; vid_height 720");
    menu_open(MenuScreen::Video);
    CHECK(row_at(1).value == "Windowed");
    CHECK_FALSE(row_at(3).enabled);  // Apply: nothing changed yet
    press(grim::KEY_DOWNARROW);
    press(grim::KEY_RIGHTARROW);
    CHECK(row_at(1).value == "Borderless");
    CHECK(row_at(2).value == "Desktop");
    CHECK_FALSE(row_at(2).enabled);
    CHECK(cvar("vid_mode") == "0");  // not before Apply
    CHECK(row_at(3).enabled);
    press(grim::KEY_DOWNARROW);  // skips the disabled resolution row
    CHECK(menu_cursor() == 3);
    press(grim::KEY_ENTER);
    grim::cbuf_execute();  // vid_apply has no window here and only logs
    CHECK(cvar("vid_mode") == "2");
    run("vid_mode 0");
}

TEST_CASE_FIXTURE(MenuFixture, "menu: keys page binds, refuses Esc, keeps two keys and clears") {
    run("unbind k; unbind l; unbind j; bind w +forward; unbind UPARROW");
    menu_open(MenuScreen::Keys);
    CHECK(row_at(0).label == "Move forward");
    CHECK(row_at(0).value == "W");
    press(grim::KEY_ENTER);
    CHECK(menu_capturing_key());
    press(grim::KEY_ESCAPE);  // cancels, binds nothing, stays on the page
    CHECK_FALSE(menu_capturing_key());
    CHECK(menu_screen() == MenuScreen::Keys);

    press(grim::KEY_ENTER);
    press(grim::key_from_char('k'));
    grim::Key keys[4];
    REQUIRE(binds_find("+forward", keys, 4) == 2);
    CHECK(row_at(0).value == "K, W");
    // A third key replaces the two.
    press(grim::KEY_ENTER);
    press(grim::key_from_char('l'));
    REQUIRE(binds_find("+forward", keys, 4) == 1);
    CHECK(keys[0] == grim::key_from_char('l'));
    press(grim::KEY_BACKSPACE);
    CHECK(binds_find("+forward", keys, 4) == 0);
    CHECK(row_at(0).value == "---");
    run("bind w +forward");
}

TEST_CASE_FIXTURE(MenuFixture, "menu: screenshot and console keys still work in a menu") {
    run("bind F12 screenshot; bind j +jump");
    menu_open(MenuScreen::Main);
    CHECK_FALSE(menu_key(grim::KEY_F12, true, 0.0f, 0.0f));
    CHECK(menu_key(grim::key_from_char('j'), true, 0.0f, 0.0f));
    run("unbind j");
}

TEST_CASE_FIXTURE(MenuFixture, "menu: the controls help lists every action with its keys") {
    run("bind w +forward; bind s +back");
    menu_open(MenuScreen::Help);
    MenuRows rows;
    menu_rows(&rows);
    REQUIRE(rows.count > 3);
    CHECK(rows.rows[0].kind == MenuRowKind::Text);
    CHECK(std::string(rows.rows[0].label.view()).find("Move forward") == 0);
    CHECK(std::string(rows.rows[0].label.view()).find(" W") != std::string::npos);
    CHECK(std::string(rows.rows[0].value.view()).find("Move back") == 0);
    CHECK(rows.rows[rows.count - 1].label == "Back");
    CHECK(menu_cursor() == rows.count - 1);  // only Back is selectable
}

namespace {

void set_player(ConfigStrings& cs, u32 slot, const char* text) { cs.set(kCsPlayers + slot, text); }

}  // namespace

TEST_CASE("menu: the match-end table orders the teams and reads the player strings") {
    ConfigStrings cs;
    set_player(cs, 0, "player\\wardens\\0\\3\\1\\2\\800\\1\\1");
    set_player(cs, 1, "Ash\\covenant\\1\\1\\4\\0\\0\\0\\0");
    set_player(cs, 2, "Briar\\covenant\\1\\5\\2\\1\\0\\2\\1");
    set_player(cs, 3, "Ember\\wardens\\1\\7\\0\\0\\0\\0\\1");
    SunderHud hud;
    hud.phase = MatchPhase::MatchEnd;
    hud.match_winner = kTeamWardens;
    hud.score[kTeamCovenant] = 4;
    hud.score[kTeamWardens] = 9;
    hud.round_number = 13;
    MatchEndTable t;
    match_end_build(cs, hud, 0, &t);
    CHECK(t.winner == kTeamWardens);
    CHECK(t.score[kTeamWardens] == 9);
    CHECK(t.rounds == 13);
    REQUIRE(t.count == 4);
    CHECK(t.players[0].name == "Briar");  // Covenant first, most kills first
    CHECK(t.players[1].name == "Ash");
    CHECK(t.players[2].name == "Ember");
    CHECK(t.players[3].name == "player");
    const MatchEndPlayer& me = t.players[3];
    CHECK(me.local);
    CHECK_FALSE(me.bot);
    CHECK(me.kills == 3);
    CHECK(me.deaths == 1);
    CHECK(me.assists == 2);
    CHECK(me.mvps == 1);
    CHECK(t.players[0].bot);
    CHECK(t.players[0].mvps == 2);
}

TEST_CASE_FIXTURE(MenuFixture, "menu: the end of a Sunder match opens the match-end screen once") {
    ConfigStrings cs;
    cs.set(kCsMode, "sunder");
    set_player(cs, 0, "player\\covenant\\0\\2\\0\\0\\0\\1\\1");
    SunderState state;
    state.phase = MatchPhase::Live;
    SunderRules rules;
    char text[256];
    REQUIRE(sunder_hud_encode(state, rules, kTeamNone, text, sizeof(text)));
    cs.set(kCsModeState, text);
    ClientFrame frame;
    frame.cs = &cs;
    menu_frame(true);
    menu_observe(frame);
    CHECK_FALSE(menu_is_open());

    state.phase = MatchPhase::MatchEnd;
    state.score[kTeamCovenant] = 13;
    REQUIRE(sunder_hud_encode(state, rules, kTeamCovenant, text, sizeof(text)));
    cs.set(kCsModeState, text);
    menu_observe(frame);
    CHECK(menu_screen() == MenuScreen::MatchEnd);
    CHECK(menu_match_end_table().winner == kTeamCovenant);
    CHECK(menu_match_end_table().count == 1);
    press(grim::KEY_ESCAPE);  // stay in the game
    CHECK_FALSE(menu_is_open());
    menu_observe(frame);  // still MatchEnd: not again
    CHECK_FALSE(menu_is_open());
}

TEST_CASE("crosshair: colours parse as r g b [a], the cvars describe the crosshair") {
    grim::Rgba8 c;
    REQUIRE(crosshair_parse_color("120 255 140", &c));
    CHECK(c == grim::rgba8(120, 255, 140, 230));
    REQUIRE(crosshair_parse_color("  1 2 3 4 ", &c));
    CHECK(c == grim::rgba8(1, 2, 3, 4));
    CHECK_FALSE(crosshair_parse_color("1 2", &c));
    CHECK_FALSE(crosshair_parse_color("300 0 0", &c));
    CHECK_FALSE(crosshair_parse_color("1 2 3 4 5", &c));
    CHECK_FALSE(crosshair_parse_color("red", &c));

    run("cl_crosshair_style 1; cl_crosshair_size 6; cl_crosshair_gap 0; cl_crosshair_thickness 2; "
        "cl_crosshair_color \"255 0 0\"; cl_crosshair_outline 1");
    Crosshair x = crosshair_from_cvars();
    CHECK(x.style == kCrosshairCrossDot);
    CHECK(x.size == doctest::Approx(6.0));
    CHECK(x.gap == doctest::Approx(0.0));
    CHECK(x.thickness == doctest::Approx(2.0));
    CHECK(x.color == grim::rgba8(255, 0, 0, 230));
    CHECK(x.outline);
    run("cl_crosshair_color nonsense");
    CHECK(crosshair_from_cvars().color == Crosshair{}.color);  // falls back to the default
    run("cl_crosshair_style 0; cl_crosshair_size 4; cl_crosshair_gap 2; cl_crosshair_thickness 1; "
        "cl_crosshair_color \"120 255 140\"; cl_crosshair_outline 0");
    const Crosshair d = crosshair_from_cvars();
    const Crosshair hud_v0;  // the defaults are the crosshair HUD v0 always drew
    CHECK(d.style == hud_v0.style);
    CHECK(d.size == doctest::Approx(hud_v0.size));
    CHECK(d.gap == doctest::Approx(hud_v0.gap));
    CHECK(d.color == hud_v0.color);
}

TEST_CASE("hud: the canvas scale is the largest that fits, or less when asked") {
    CHECK(hud_canvas_scale(1280, 720, 0) == 2);
    CHECK(hud_canvas_scale(1920, 1080, 0) == 3);
    CHECK(hud_canvas_scale(1920, 1200, 0) == 3);
    CHECK(hud_canvas_scale(1920, 1080, 1) == 1);
    CHECK(hud_canvas_scale(1920, 1080, 2) == 2);
    CHECK(hud_canvas_scale(1920, 1080, 8) == 3);  // never larger than fits
    CHECK(hud_canvas_scale(320, 180, 0) == 1);    // small windows keep scale 1
    CHECK(hud_canvas_scale(320, 180, 4) == 1);
}

TEST_CASE("binds: binds_find lists the keys of one command") {
    run("unbindall; bind k +forward; bind w +forward; bind e +use");
    grim::Key keys[4];
    REQUIRE(binds_find("+FORWARD", keys, 4) == 2);
    CHECK(keys[0] == grim::key_from_char('k'));
    CHECK(keys[1] == grim::key_from_char('w'));
    CHECK(binds_find("+forward", keys, 1) == 2);  // counts past the capacity
    CHECK(binds_find("+back", keys, 4) == 0);
    run("unbindall; bind w +forward");
}

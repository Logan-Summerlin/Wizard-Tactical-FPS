// The game's menus without a window (game/client/cl_menu.h): navigation and Esc, Play Offline, the settings rows over
// their cvars, key rebinding, the match-end table; the crosshair cvars and the HUD scale.
#include "game/client/cl_menu.h"

#include <string>

#include "doctest.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/shared/game_rules.h"

namespace {

using namespace game;
using grim::key_from_char;

void run(const char* text) {
    grim::cbuf_add_text(text);
    grim::cbuf_execute();
}

std::string cvar(const char* name) {
    const grim::Cvar* c = grim::cvar_find(name);
    REQUIRE(c != nullptr);
    return std::string(c->view());
}

// Every test starts with no menu, no world, an empty command buffer and the default settings.
struct Menu {
    Menu() {
        menu_init(MenuConfig{});
        binds_init();
        cl_input_init();
        grim::cvar_reset_all();
        run("unbindall; bind w +forward; bind s +back; bind F12 screenshot; bind j +jump");
        menu_frame(false);
        reset();
    }
    ~Menu() {
        reset();
        grim::cvar_reset_all();
    }
    Menu(const Menu&) = delete;
    Menu& operator=(const Menu&) = delete;
    static void reset() {
        menu_close();
        grim::cbuf_clear();
    }

    static void press(grim::Key key, u32 times = 1) {
        for (u32 i = 0; i < times; ++i) {
            CHECK(menu_key(key, true, 0.0f, 0.0f));
            menu_key(key, false, 0.0f, 0.0f);
        }
    }
    static void down(u32 rows = 1) { press(grim::KEY_DOWNARROW, rows); }
    static void up(u32 rows = 1) { press(grim::KEY_UPARROW, rows); }
    static void left(u32 times = 1) { press(grim::KEY_LEFTARROW, times); }
    static void right(u32 times = 1) { press(grim::KEY_RIGHTARROW, times); }
    static void enter() { press(grim::KEY_ENTER); }
    static void escape() { press(grim::KEY_ESCAPE); }

    static MenuRow row(u32 index) {
        MenuRows rows;
        menu_rows(&rows);
        REQUIRE(index < rows.count);
        return rows.rows[index];
    }
    static MenuRow current() { return row(menu_cursor()); }
};

}  // namespace

TEST_CASE_FIXTURE(Menu, "menu: Esc opens the main menu without a game and the pause menu in one") {
    CHECK_FALSE(menu_key(grim::KEY_ESCAPE, false, 0.0f, 0.0f));  // a release alone does nothing
    escape();
    CHECK(menu_screen() == MenuScreen::Main);
    escape();  // the root stays
    CHECK(menu_screen() == MenuScreen::Main);
    menu_frame(true);  // a map appeared: the menu gives way
    CHECK_FALSE(menu_is_open());
    CHECK_FALSE(menu_key(key_from_char('w'), true, 0.0f, 0.0f));  // the game's keys go to the binds
    escape();
    CHECK(menu_screen() == MenuScreen::Pause);
    escape();
    CHECK_FALSE(menu_is_open());
    menu_frame(false);  // the game ended (disconnect, lost connection)
    CHECK(menu_screen() == MenuScreen::Main);

    menu_frame(true);
    menu_open(MenuScreen::Pause);
    down(3);
    CHECK(current().label == "Leave match");
    enter();
    CHECK(menu_screen() == MenuScreen::Main);
}

TEST_CASE_FIXTURE(Menu, "menu: arrows move over selectable rows, Enter opens, Esc goes back; screens open by name") {
    menu_open(MenuScreen::Main);
    CHECK((menu_cursor() == 0 && current().label == "Play Offline"));
    down();
    CHECK(current().label == "Play Online");
    up(2);  // wraps to the last row
    CHECK(current().label == "Quit");
    down(3);
    CHECK(current().label == "Settings");
    enter();
    CHECK(menu_screen() == MenuScreen::Settings);
    enter();
    CHECK(menu_screen() == MenuScreen::Video);
    escape();
    CHECK(menu_screen() == MenuScreen::Settings);
    escape();
    CHECK(menu_screen() == MenuScreen::Main);
    CHECK_FALSE(grim::cbuf_empty());  // leaving the settings saves them

    MenuScreen s = MenuScreen::None;
    for (u32 i = 1; i < static_cast<u32>(MenuScreen::Count); ++i) {
        CHECK(menu_screen_from_name(menu_screen_name(static_cast<MenuScreen>(i)), &s));
        CHECK(s == static_cast<MenuScreen>(i));
    }
    CHECK((menu_screen_from_name("CROSSHAIR", &s) && s == MenuScreen::Crosshair));
    CHECK((menu_screen_from_name("NONE", &s) && s == MenuScreen::None));
    CHECK_FALSE(menu_screen_from_name("options", &s));
    run("menu_open keys");
    CHECK(menu_screen() == MenuScreen::Keys);
}

TEST_CASE_FIXTURE(Menu, "menu: join address: edit, accept, cancel, password masking; only valid addresses are kept") {
    menu_open(MenuScreen::Online);
    down();
    REQUIRE(current().kind == MenuRowKind::Edit);
    enter();
    menu_text("hostx");
    press(grim::KEY_BACKSPACE);
    enter();
    CHECK(current().value == "host");
    enter();
    menu_text("other");
    menu_text(std::string(150, 'a'));  // cut at 127 bytes
    press(grim::KEY_BACKSPACE, 118);
    CHECK(current().value == "hostother_");
    escape();
    CHECK(current().value == "host");
    down();
    enter();
    menu_text("secret");
    CHECK(current().value == "******_");
    escape();

    grim::NetAddress address;
    CHECK(cl_resolve_server("127.0.0.1:27502", address) == nullptr);
    CHECK((address.port == 27502 && cvar("ui_last_server") == "127.0.0.1:27502"));
    CHECK(cl_resolve_server("localhost:27503", address) == nullptr);
    CHECK(address.port == 27503);
    CHECK(cl_resolve_server("localhost:27503 secret", address) != nullptr);
    CHECK(cvar("ui_last_server") == "localhost:27503");
}

TEST_CASE_FIXTURE(Menu, "menu: Play Offline changes the match cvars and starts the map") {
    run("mp_humanteam auto; bot_difficulty 1; ui_offline_rounds 16; ui_offline_archetypes 1; cl_archetype auto");
    menu_open(MenuScreen::PlayOffline);
    CHECK(row(0).value == "Auto");
    right();
    CHECK(cvar("mp_humanteam") == "covenant");
    left(2);
    CHECK(cvar("mp_humanteam") == "wardens");
    down();
    right();
    CHECK(cvar("bot_difficulty") == "2");
    down();
    enter();
    CHECK(cvar("ui_offline_rounds") == "24");
    // With archetypes on the player's pick cycles; off, the pick is disabled and skipped.
    CHECK((row(3).value == "On" && row(4).enabled));
    down(2);
    right();
    CHECK(cvar("cl_archetype") == "wizard");
    right();
    CHECK(cvar("cl_archetype") == "warlock");
    up();
    enter();
    CHECK((cvar("ui_offline_archetypes") == "0" && !row(4).enabled));
    down();
    CHECK(current().label == "Start");
    run("ui_offline_map \"\"");  // default.cfg names the map; without it Start refuses
    enter();
    CHECK_FALSE(menu_loading());
    run("ui_offline_map ashford_gb");
    enter();
    CHECK(menu_loading());
    grim::cbuf_clear();  // the match (offline_start_commands, below); no server here
    menu_frame(true);
    CHECK_FALSE((menu_is_open() || menu_loading()));
}

TEST_CASE("menu: Start runs a Sunder match with bots on the offline map") {
    char text[256];
    OfflineOptions o;
    REQUIRE(offline_start_commands(o, "ashford_gb", text, sizeof(text)));
    CHECK(std::string(text) ==
          "mp_mode sunder\nmp_maxrounds 24\nmp_humanteam auto\nbot_difficulty 1\nmp_archetypes 1\nmp_bots "
          "1\nsv_autorecord 3\n"
          "map ashford_gb\n");
    o.side = kTeamWardens;
    o.difficulty = 7;  // clamped to hard
    o.max_rounds = 16;
    o.archetypes = false;
    REQUIRE(offline_start_commands(o, "ashford_keep", text, sizeof(text)));
    CHECK(std::string(text) ==
          "mp_mode sunder\nmp_maxrounds 16\nmp_humanteam wardens\nbot_difficulty 2\nmp_archetypes 0\nmp_bots "
          "1\nsv_autorecord 3\n"
          "map ashford_keep\n");
    CHECK_FALSE(offline_start_commands(o, "", text, sizeof(text)));
    CHECK_FALSE(offline_start_commands(o, "ashford_gb", text, 32));  // does not fit
}

TEST_CASE_FIXTURE(Menu, "menu: settings rows change their cvars like the console") {
    run("cl_crosshair_size 4; cl_crosshair_color \"120 255 140\"; cl_hud_scale 0; m_pitch 0.022");
    menu_open(MenuScreen::Crosshair);
    down();
    CHECK(current().kind == MenuRowKind::Slider);
    right();
    CHECK(cvar("cl_crosshair_size") == "5");
    right(20);  // stops at the maximum
    CHECK(cvar("cl_crosshair_size") == "16");
    down(3);
    CHECK(current().value == "Green");
    right();
    CHECK(cvar("cl_crosshair_color") == "255 230 80");
    left(2);  // wraps to the last colour
    CHECK(cvar("cl_crosshair_color") == "255 255 255");
    down(2);
    CHECK(current().value == "Auto");
    right();
    CHECK(cvar("cl_hud_scale") == "1");

    menu_open(MenuScreen::Mouse);
    down();  // Invert mouse: the sign of m_pitch
    CHECK(current().value == "Off");
    enter();
    CHECK((cvar("m_pitch") == "-0.022" && current().value == "On"));
    enter();
    CHECK(cvar("m_pitch") == "0.022");
}

TEST_CASE_FIXTURE(Menu, "menu: the video page applies window mode and resolution together") {
    run("vid_mode 0; vid_width 1280; vid_height 720");
    menu_open(MenuScreen::Video);
    CHECK((row(1).value == "Windowed" && !row(3).enabled));  // Apply: nothing changed yet
    down();
    right();
    CHECK((row(1).value == "Borderless" && row(2).value == "Desktop" && !row(2).enabled && row(3).enabled));
    CHECK(cvar("vid_mode") == "0");  // not before Apply
    down();                          // skips the disabled resolution row
    CHECK(menu_cursor() == 3);
    enter();
    grim::cbuf_execute();  // vid_apply has no window here and only logs
    CHECK(cvar("vid_mode") == "2");
}

TEST_CASE_FIXTURE(Menu, "menu: keys page binds, refuses Esc, keeps two keys and clears") {
    menu_open(MenuScreen::Keys);
    CHECK((row(0).label == "Move forward" && row(0).value == "W"));
    enter();
    CHECK(menu_capturing_key());
    escape();  // cancels, binds nothing, stays on the page
    CHECK((!menu_capturing_key() && menu_screen() == MenuScreen::Keys));
    enter();
    press(key_from_char('k'));
    CHECK(row(0).value == "K, W");
    grim::Key keys[4];
    REQUIRE(binds_find("+FORWARD", keys, 4) == 2);
    CHECK((keys[0] == key_from_char('k') && keys[1] == key_from_char('w')));
    CHECK(binds_find("+forward", keys, 1) == 2);  // counts past the capacity
    enter();
    press(key_from_char('l'));  // a third key replaces the two
    CHECK(row(0).value == "L");
    press(grim::KEY_BACKSPACE);
    CHECK((binds_find("+forward", keys, 4) == 0 && row(0).value == "---"));
    run("unbind s");
    CHECK(binds_find("+back", keys, 4) == 0);

    menu_open(MenuScreen::Main);  // screenshot and console keys still work in a menu
    CHECK_FALSE(menu_key(grim::KEY_F12, true, 0.0f, 0.0f));
    CHECK(menu_key(key_from_char('j'), true, 0.0f, 0.0f));
}

TEST_CASE_FIXTURE(Menu, "menu: the controls help lists every action with its keys") {
    menu_open(MenuScreen::Help);
    const std::string first(row(0).label.view());
    CHECK((row(0).kind == MenuRowKind::Text && first.starts_with("Move forward") && first.ends_with(" W")));
    CHECK(row(0).value.view().starts_with("Move back"));
    CHECK(current().label == "Back");  // the only selectable row
}

TEST_CASE("menu: the match-end table orders the teams and reads the player strings") {
    ConfigStrings cs;
    cs.set(kCsPlayers + 0, "player\\wardens\\0\\3\\1\\2\\1\\1");
    cs.set(kCsPlayers + 1, "Ash\\covenant\\1\\1\\4\\0\\0\\0");
    cs.set(kCsPlayers + 2, "Briar\\covenant\\1\\5\\2\\1\\2\\1");
    cs.set(kCsPlayers + 3, "Ember\\wardens\\1\\7\\0\\0\\0\\1");
    SunderHud hud;
    hud.phase = MatchPhase::MatchEnd;
    hud.match_winner = kTeamWardens;
    hud.score[kTeamWardens] = 9;
    hud.round_number = 13;
    MatchEndTable t;
    match_end_build(cs, hud, 0, &t);
    CHECK((t.winner == kTeamWardens && t.score[kTeamWardens] == 9 && t.rounds == 13));
    REQUIRE(t.count == 4);  // Covenant first, most kills first
    const char* const order[] = {"Briar", "Ash", "Ember", "player"};
    for (u32 i = 0; i < 4; ++i) CHECK(t.players[i].name == order[i]);
    const MatchEndPlayer& me = t.players[3];
    CHECK((me.local && !me.bot && me.kills == 3 && me.deaths == 1 && me.assists == 2 && me.mvps == 1));
    CHECK((t.players[0].bot && t.players[0].mvps == 2));
}

TEST_CASE_FIXTURE(Menu, "menu: the end of a Sunder match opens the match-end screen once") {
    ConfigStrings cs;
    cs.set(kCsMode, "sunder");
    cs.set(kCsPlayers, "player\\covenant\\0\\2\\0\\0\\1\\1");
    ClientFrame frame;
    frame.cs = &cs;
    const auto observe = [&](MatchPhase phase, u8 winner) {
        SunderState state;
        state.phase = phase;
        char text[256];
        REQUIRE(sunder_hud_encode(state, SunderRules{}, winner, text, sizeof(text)));
        cs.set(kCsModeState, text);
        menu_observe(frame);
        return menu_screen();
    };
    menu_frame(true);
    CHECK(observe(MatchPhase::Live, kTeamNone) == MenuScreen::None);
    CHECK(observe(MatchPhase::MatchEnd, kTeamCovenant) == MenuScreen::MatchEnd);
    CHECK((menu_match_end_table().winner == kTeamCovenant && menu_match_end_table().count == 1));
    escape();
    CHECK(observe(MatchPhase::MatchEnd, kTeamCovenant) == MenuScreen::None);  // still MatchEnd: not again
}

TEST_CASE_FIXTURE(Menu, "crosshair: colours parse as r g b [a], the cvars describe the crosshair") {
    grim::Rgba8 c;
    CHECK((crosshair_parse_color("120 255 140", &c) && c == grim::rgba8(120, 255, 140, 230)));
    CHECK((crosshair_parse_color("  1 2 3 4 ", &c) && c == grim::rgba8(1, 2, 3, 4)));
    for (const char* bad : {"1 2", "300 0 0", "1 2 3 4 5", "red"}) CHECK_FALSE(crosshair_parse_color(bad, &c));

    const Crosshair defaults = crosshair_from_cvars();
    CHECK((defaults.style == Crosshair{}.style && defaults.color == Crosshair{}.color));
    CHECK((defaults.size == Crosshair{}.size && defaults.gap == Crosshair{}.gap));
    run("cl_crosshair_style 1; cl_crosshair_size 6; cl_crosshair_gap 0; cl_crosshair_thickness 2; "
        "cl_crosshair_color \"255 0 0\"; cl_crosshair_outline 1");
    const Crosshair x = crosshair_from_cvars();
    CHECK((x.style == kCrosshairCrossDot && x.size == 6 && x.gap == 0 && x.thickness == 2 && x.outline));
    CHECK(x.color == grim::rgba8(255, 0, 0, 230));
    run("cl_crosshair_color nonsense");
    CHECK(crosshair_from_cvars().color == Crosshair{}.color);
}

TEST_CASE("hud: the canvas scale is the largest that fits, or less when asked") {
    CHECK(hud_canvas_scale(1280, 720, 0) == 2);
    CHECK(hud_canvas_scale(1920, 1200, 0) == 3);
    CHECK(hud_canvas_scale(1920, 1080, 2) == 2);
    CHECK(hud_canvas_scale(1920, 1080, 8) == 3);  // never larger than fits
    CHECK(hud_canvas_scale(320, 180, 4) == 1);    // small windows keep scale 1
}

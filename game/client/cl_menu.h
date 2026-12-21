// The game's menus (MVP_PLAN M4; docs/design/client.md 8): the main menu,
// Play Offline, the pause menu, the settings pages (video, audio, mouse,
// keys, crosshair and HUD), controls help, credits and the match-end screen.
//
// A screen is a list of rows (MenuRow) built from the cvars and the binds
// each frame (menu_rows), so what the menu shows is always what the game
// uses and nothing is cached. Keyboard (arrows, Enter, Esc, Backspace) and
// mouse (hover, click, wheel) work on the same rows; the drawing
// (cl_menu_draw.cpp) lays them out on the HUD's anchored, integer-scaled
// canvas (D-31: no UI library) and shares its row rectangles with the mouse.
// Every action is a console command or a cvar change, so a menu choice is
// the same thing as typing it.
//
//   start-up without +commands or -benchmap: menu_open(MenuScreen::Main)
//   per key (before the binds): menu_key(key, down, x, y) -> consumed?
//   per frame: menu_frame(has_world) (cl_update), menu_observe(frame) (cl_draw),
//              menu_draw(width, height) on top of the game or the title scene
//
// Esc always reaches the menu (it is not rebindable): in a game it opens the
// pause menu, without one the main menu; inside a menu it goes back. While a
// menu is open the local game is paused (cl_main.cpp: no sv_frame ticks, no
// user commands), a remote one is not. The console (`) stays on top.
//
// Nothing here allocates: rows and tables are fixed arrays.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/types.h"
#include "engine/platform/keys.h"
#include "engine/render/font.h"
#include "game/shared/config_strings.h"
#include "game/shared/entity.h"
#include "game/shared/sunder.h"

namespace game {

using grim::f32;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u8;
using grim::usize;

struct ClientFrame;

enum class MenuScreen : u8 {
    None = 0,  // no menu: the game (or the title scene) has the input
    Main,
    PlayOffline,
    Online,
    Pause,
    Settings,
    Video,
    Audio,
    Mouse,
    Keys,
    Crosshair,  // crosshair and HUD scale
    Help,       // controls help
    Credits,
    MatchEnd,
    Count,
};
const char* menu_screen_name(MenuScreen screen);  // "main", "video", ... ("" for None)
// The screen named `name` (menu_screen_name); false when there is none.
bool menu_screen_from_name(std::string_view name, MenuScreen* out);

// ---- Lifetime and routing (cl_menu.cpp) ---------------------------------------------------------

struct MenuConfig {
    grim::FontHandle ui_font;        // menu text
    grim::FontHandle big_font;       // titles (the Classic HUD font)
    grim::FixedString<64> title;     // the game's name (game.gdf)
    grim::FixedString<128> version;  // "Spellstrike 0.1.0 (build ...)" for the corner
};
// Registers the menu commands (togglemenu, menu_open). The cvars: ui_map (archived: the
// map picker's choice, a map of defs/maps.gdf or "random"; cl_maps.h), ui_offline_map (the
// default map of Play Offline when there is no choice, set by default.cfg),
// ui_offline_rounds (16 or 24).
void menu_init(const MenuConfig& config);

void menu_open(MenuScreen screen);
void menu_close();
MenuScreen menu_screen();
bool menu_is_open();
// A key transition before the binds (console closed). Consumes every press
// while a menu is open (releases pass, so held +commands still end), and Esc
// when none is (opens the pause or main menu). `x`, `y`: cursor in drawable
// pixels (mouse buttons).
bool menu_key(grim::Key key, bool down, f32 x, f32 y);
void menu_text(std::string_view text);
void menu_network(std::string_view message, bool pending);
void cl_join(std::string_view address, const char* side);
bool cl_remote();
const char* cl_remote_name();
void menu_mouse(f32 x, f32 y);
// Once per frame. Without a world (left the game, lost the connection) the
// main menu comes back, unless the session is scripted (+commands, demos and
// tests drive the client without menus).
void menu_frame(bool has_world);
// The frame being drawn: opens the match-end screen when a Sunder match ends
// (the table is kept until the screen closes, whatever the server does next).
void menu_observe(const ClientFrame& frame);
// Draws the open menu over whatever was drawn (between render_begin_frame
// and render_end_frame).
void menu_draw(i32 width, i32 height);

// ---- Rows (cl_menu.cpp builds them, cl_menu_settings.cpp the settings pages) ------------------------

enum class MenuRowKind : u8 {
    Edit,
    Button,  // Enter / click runs it
    Value,   // left / right (click: left or right half) change it
    Slider,  // like Value, with a bar (click: sets the position)
    Bind,    // Enter / click waits for a key; Backspace clears
    Text,    // a line of text (help, credits), never selected
};

inline constexpr u32 kMenuMaxRows = 40;

struct MenuRow {
    MenuRowKind kind = MenuRowKind::Button;
    u8 id = 0;  // what the row does, per screen
    bool enabled = true;
    grim::FixedString<64> label;
    grim::FixedString<48> value;  // Value, Slider, Bind: shown on the right
    f32 fraction = 0.0f;          // Slider: 0..1
};

struct MenuRows {
    MenuRow rows[kMenuMaxRows];
    u32 count = 0;
    MenuRow& add(MenuRowKind kind, u8 id, std::string_view label);
};

// The rows of the current screen.
void menu_rows(MenuRows* out);
u32 menu_cursor();
// Keyboard actions on the cursor row (what Enter and left / right do).
void menu_activate();
void menu_adjust(i32 direction);
// Waiting for a key to bind (Keys page).
bool menu_capturing_key();

// ---- Play Offline -----------------------------------------------------------------------------------

struct OfflineOptions {
    u8 side = kTeamNone;     // kTeamNone = auto (the smaller team)
    i32 difficulty = 1;      // 0 easy, 1 normal, 2 hard
    i32 max_rounds = 24;     // 16 = short (MR8), 24 = full (MR12)
    bool archetypes = true;  // mp_archetypes (MVP M8); off = the Classic rule set
};
// The console commands of Start: a Sunder match on `map` with the human on
// `side` and both teams filled with bots ("mp_mode sunder\n...map <map>\n").
// False when they do not fit.
bool offline_start_commands(const OfflineOptions& options, std::string_view map, char* out, usize capacity);

// ---- Settings (cl_menu_settings.cpp) ---------------------------------------------------------------

void settings_rows(MenuScreen page, MenuRows* out);
void settings_activate(MenuScreen page, const MenuRow& row);
void settings_adjust(MenuScreen page, const MenuRow& row, i32 direction);
// Slider rows: sets the value at `fraction` (0..1) of the range (mouse).
void settings_set_fraction(MenuScreen page, const MenuRow& row, f32 fraction);
// The Video page shows the window mode and resolution the player is choosing
// until Apply; entering the page starts from the current ones.
void settings_video_begin();
// Keys page: binds `key` to the action of `row` (Quake rule: an action
// keeps two keys; a third replaces them). Esc and ` are refused (false).
bool settings_bind_key(const MenuRow& row, grim::Key key);
void settings_clear_binds(const MenuRow& row);

// ---- Match end (cl_menu_matchend.cpp) -----------------------------------------------------------

struct MatchEndPlayer {
    grim::FixedString<32> name;
    u8 team = kTeamNone;
    bool bot = false;
    bool local = false;  // the viewing player
    u32 kills = 0, deaths = 0, assists = 0, mvps = 0;
};

struct MatchEndTable {
    u8 winner = kTeamNone;  // kTeamNone: a draw
    u8 score[kTeamCount] = {};
    u32 rounds = 0;  // rounds played
    MatchEndPlayer players[kMaxPlayers];
    u32 count = 0;  // Covenant first, then Wardens, most kills first within a team
};
// The final table from the player config strings and the mode state;
// `local_slot` is the viewing player's slot (-1: none).
void match_end_build(const ConfigStrings& cs, const SunderHud& hud, i32 local_slot, MatchEndTable* out);
const MatchEndTable& menu_match_end_table();
// Draws the table on the menu canvas (cl_menu_draw.cpp).
void match_end_draw(const MatchEndTable& table, f32 x, f32 y, f32 w);

// ---- Between the menu files ---------------------------------------------------------------------

const MenuConfig& menu_config();
// Size of the menu text relative to the UI font (on the 640x360 canvas).
inline constexpr f32 kMenuTextScale = 0.75f;
// Start was chosen and the map has not appeared yet.
bool menu_loading();

struct MenuRowHit {
    u32 row = 0;
    f32 fraction = 0.0f;  // where on the row's value (or slider bar) the point is, 0..1
    bool on_bar = false;  // a Slider row's bar
};
// The row under the point (drawable pixels) as the last menu_draw laid
// `rows` out; false outside every row.
bool menu_hit_test(const MenuRows& rows, f32 x, f32 y, MenuRowHit* out);

// ---- HUD scale (cl_hud.cpp)------------------------------------------------------------------------

// The integer scale of the HUD canvas for a `width` x `height` drawable:
// the largest that keeps the 640x360 canvas on screen, or `setting` (cl_hud_scale,
// 0 = auto) when that is smaller. At least 1.
i32 hud_canvas_scale(i32 width, i32 height, i32 setting);

}  // namespace game

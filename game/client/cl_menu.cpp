// The menus' state, navigation and input, and the screens that are not
// settings pages: main, Play Offline, pause, the settings index, the
// match-end screen (see cl_menu.h). Drawing: cl_menu_draw.cpp.
#include "game/client/cl_menu.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/platform/platform.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/client/cl_maps.h"

namespace game {

namespace {

// The value is data: default.cfg sets it (not archived, so a new build's map reaches every player).
grim::Cvar ui_offline_map("ui_offline_map", "", grim::CVAR_NONE, "Map of the menu's Play Offline (set in default.cfg)");
grim::Cvar ui_offline_archetypes("ui_offline_archetypes", "1", grim::CVAR_ARCHIVE,
                                 "Play Offline with archetypes (1) or the Classic rule set (0): mp_archetypes");
// The picker's choice (cl_maps.h): a map of defs/maps.gdf, "random", or "" for ui_offline_map.
grim::Cvar ui_map("ui_map", "", grim::CVAR_ARCHIVE, "Play Offline's map: a map of defs/maps.gdf, random, or empty");
grim::Cvar ui_offline_rounds("ui_offline_rounds", "16", grim::CVAR_ARCHIVE,
                             "Play Offline match length: mp_maxrounds 16 (short, MR8) or 24 (full, MR12)", 2.0f, 60.0f);

// Frames the "Loading" line waits for the map before the menu gives up on it.
constexpr u32 kLoadingFrames = 30;

constexpr const char* kScreenNames[] = {"",      "main",  "offline", "online",    "pause", "settings", "video",
                                        "audio", "mouse", "keys",    "crosshair", "help",  "credits",  "matchend"};
static_assert(sizeof(kScreenNames) / sizeof(kScreenNames[0]) == static_cast<usize>(MenuScreen::Count),
              "one name per screen");

// Row ids of the screens built here.
enum MainRow : u8 { kMainPlay, kMainOnline, kMainSettings, kMainHelp, kMainCredits, kMainQuit };
enum PauseRow : u8 { kPauseResume, kPauseSettings, kPauseHelp, kPauseLeave };
enum OfflineRow : u8 {
    kOfflineSide,
    kOfflineDifficulty,
    kOfflineLength,
    kOfflineArchetypes,
    kOfflineArchetype,
    kOfflineMap,
    kOfflineStart
};
constexpr u8 kSettingsPage = 0;  // + the page's index in kSettingsPages
enum MatchEndRow : u8 { kMatchEndMenu };
constexpr u8 kBack = 255;  // "Back" on every sub-screen

struct MenuState {
    grim::FixedString<128> address, edit;
    grim::FixedString<160> notice;
    bool editing = false, pending = false;
    i32 side = 0;

    MenuConfig config;
    MenuScreen screen = MenuScreen::None;
    u32 cursor = 0;
    bool capturing = false;    // Keys page: waiting for the key to bind
    bool interactive = false;  // the main menu returns when the game ends
    bool has_world = false;
    u32 loading = 0;  // frames left showing "Loading" after Start
    MatchPhase last_phase = MatchPhase::Count;
    MatchEndTable match_end;
    f32 mouse_x = 0.0f, mouse_y = 0.0f;  // drawable pixels
    bool initialized = false;
};

MenuState& ms() {
    static MenuState s;
    return s;
}

// Changes a cvar the way the console does (flags such as COMPETITIVE_LOCKED apply).
void set_cvar(const char* name, std::string_view value) { grim::cvar_set(name, value, grim::CvarSource::Console); }

i32 cvar_int(const char* name, i32 fallback) {
    const grim::Cvar* c = grim::cvar_find(name);
    return c ? c->i() : fallback;
}

std::string_view cvar_text(const char* name) {
    const grim::Cvar* c = grim::cvar_find(name);
    return c ? c->view() : std::string_view();
}

bool selectable(const MenuRow& row) { return row.kind != MenuRowKind::Text && row.enabled; }

MenuScreen root_screen() { return ms().has_world ? MenuScreen::Pause : MenuScreen::Main; }

// Where Esc and "Back" go from `screen`.
MenuScreen parent_screen(MenuScreen screen) {
    switch (screen) {
        case MenuScreen::Video:
        case MenuScreen::Audio:
        case MenuScreen::Mouse:
        case MenuScreen::Keys:
        case MenuScreen::Crosshair: return MenuScreen::Settings;
        case MenuScreen::Main: return MenuScreen::Main;
        case MenuScreen::Pause:
        case MenuScreen::MatchEnd: return MenuScreen::None;
        default: return root_screen();
    }
}

// ---- Screens built here -----------------------------------------------------------------------------

void main_rows(MenuRows* out) {
    out->add(MenuRowKind::Button, kMainPlay, "Play Offline");
    out->add(MenuRowKind::Button, kMainOnline, "Play Online");
    out->add(MenuRowKind::Button, kMainSettings, "Settings");
    out->add(MenuRowKind::Button, kMainHelp, "Controls");
    out->add(MenuRowKind::Button, kMainCredits, "Credits");
    out->add(MenuRowKind::Button, kMainQuit, "Quit");
}

// The Side choices of the offline and the online screen: values of mp_humanteam and jointeam.
constexpr const char* kSides[] = {"auto", "covenant", "wardens"};
void online_rows(MenuRows* out) {
    auto& s = ms();
    if (s.pending) {
        out->add(MenuRowKind::Text, 0, s.notice.view());
        out->add(MenuRowKind::Text, 0, cvar_text("ui_last_server"));
        out->add(MenuRowKind::Button, 6, "Cancel");
        return;
    }
    constexpr const char* kLabels[] = {"Name", "Server address", "Password"};
    for (u8 i = 0; i < 3; ++i) {
        auto& row = out->add(MenuRowKind::Edit, i, kLabels[i]);
        bool active = s.editing && i == s.cursor;
        auto value = active   ? s.edit.view()
                     : i == 0 ? cvar_text("name")
                     : i == 1 ? s.address.view()
                              : cvar_text("password");
        if (value.size() > 30) value.remove_prefix(value.size() - 30);
        if (i == 2) {
            for (usize j = 0; j < value.size(); ++j) row.value.append_char('*');
        } else row.value.assign(value);
        if (active) row.value.append_char('_');
    }
    out->add(MenuRowKind::Value, 3, "Side").value.assign(kSides[s.side]);
    out->add(MenuRowKind::Button, 4, "Connect");
    auto last = cvar_text("ui_last_server");
    if (!last.empty()) {
        auto& row = out->add(MenuRowKind::Button, 5, "Rejoin ");
        row.label.append(last);
    }
    out->add(MenuRowKind::Button, kBack, "Back");
    for (auto msg = s.notice.view(); !msg.empty();) {
        auto n = msg.size() > 48 ? 48 : msg.size();
        out->add(MenuRowKind::Text, 0, msg.substr(0, n));
        msg.remove_prefix(n);
    }
}

void stop_edit() {
    if (ms().editing) grim::text_input_stop();
    ms().editing = false;
    ms().edit.clear();
}
void pause_rows(MenuRows* out) {
    out->add(MenuRowKind::Button, kPauseResume, "Resume");
    out->add(MenuRowKind::Button, kPauseSettings, "Settings");
    out->add(MenuRowKind::Button, kPauseHelp, "Controls");
    out->add(MenuRowKind::Button, kPauseLeave, cl_remote() ? "Disconnect" : "Leave match");
    if (cl_remote()) out->add(MenuRowKind::Text, 0, cl_remote_name());
}

const char* side_label(std::string_view team) {
    if (grim::str_iequal(team, "covenant")) return "Covenant (attack)";
    if (grim::str_iequal(team, "wardens")) return "Wardens (defend)";
    return "Auto";
}

constexpr const char* kDifficulty[] = {"Easy", "Normal", "Hard"};

// The archetypes a player can pick (MVP M8: the Wizard and the Warlock), "auto" first.
constexpr const char* kArchetypes[] = {"auto", "wizard", "warlock"};

const char* archetype_label(std::string_view name) {
    if (grim::str_iequal(name, "wizard")) return "Wizard (Arcane Barrier)";
    if (grim::str_iequal(name, "warlock")) return "Warlock (Hex Mark)";
    return "Auto";
}

// ---- The map picker (cl_maps.h) ----------------------------------------------------------------------

constexpr const char* kMapsFile = "defs/maps.gdf";

struct MapPicker {
    MapList list;
    bool loaded = false;
};

MapPicker& mp() {
    static MapPicker p;
    return p;
}

const MapList& map_list() {
    MapPicker& p = mp();
    if (p.loaded) return p.list;
    p.loaded = true;
    if (!grim::fs_initialized() || !grim::fs_exists(kMapsFile)) return p.list;
    grim::Result<grim::Blob> text = grim::fs_read_text(kMapsFile, grim::MemTag::Temp);
    if (!text || !p.list.parse(text->text(), kMapsFile).ok())
        grim::log_warn("Play Offline: %s is unreadable", kMapsFile);
    return p.list;
}

bool map_compiled(std::string_view name, void* /*user*/) {
    char path[96];
    grim::str_format(path, sizeof(path), "maps/%.*s.gbsp", static_cast<int>(name.size()), name.data());
    return grim::fs_initialized() && grim::fs_exists(path);
}

// The available maps (indices into map_list()) and the current choice (count = random).
struct MapChoices {
    u8 maps[kMaxMapInfos];
    u32 count = 0;
    u32 choice = 0;
};

MapChoices map_choices() {
    MapChoices c;
    const MapList& list = map_list();
    c.count = maps_available(list, &map_compiled, nullptr, c.maps);
    c.choice = map_choice(list, c.maps, c.count, ui_map.view(), ui_offline_map.view());
    return c;
}

// The Map row and the chosen map's description; none without a map list (ui_offline_map alone).
void map_rows(MenuRows* out) {
    const MapChoices c = map_choices();
    if (c.count == 0) return;
    const bool random = c.choice == c.count;
    const MapInfo& m = map_list().at(c.maps[random ? 0 : c.choice]);
    out->add(MenuRowKind::Value, kOfflineMap, "Map").value.assign(random ? "Random" : m.title.view());
    out->add(MenuRowKind::Text, 0,
             random ? "One of the maps below, chosen when the match starts" : m.description.view());
}

void adjust_map(i32 direction) {
    const MapChoices c = map_choices();
    if (c.count == 0) return;
    const u32 n = c.count + 1;  // the maps and Random
    const u32 next = static_cast<u32>(static_cast<i32>(c.choice + n) + direction) % n;
    set_cvar("ui_map", next == c.count ? kMapRandom : map_list().at(c.maps[next]).name.c_str());
}

// The map Start loads: the picker's choice (Random draws one now), else ui_offline_map.
std::string_view offline_map() {
    const MapChoices c = map_choices();
    if (c.count == 0) return ui_offline_map.view();
    u32 pick = c.choice;
    if (pick == c.count) pick = static_cast<u32>(grim::time_nanoseconds() / 1000u % c.count);
    return map_list().at(c.maps[pick]).name.view();
}

void offline_rows(MenuRows* out) {
    out->add(MenuRowKind::Value, kOfflineSide, "Side").value.assign(side_label(cvar_text("mp_humanteam")));
    const i32 d = grim::clamp(cvar_int("bot_difficulty", 1), 0, 2);
    out->add(MenuRowKind::Value, kOfflineDifficulty, "Bot difficulty").value.assign(kDifficulty[d]);
    out->add(MenuRowKind::Value, kOfflineLength, "Match length")
        .value.assign(ui_offline_rounds.i() <= 16 ? "Short (MR8)" : "Full (MR12)");
    const bool archetypes = ui_offline_archetypes.b();
    out->add(MenuRowKind::Value, kOfflineArchetypes, "Archetypes").value.assign(archetypes ? "On" : "Off (Classic)");
    MenuRow& pick = out->add(MenuRowKind::Value, kOfflineArchetype, "Your archetype");
    pick.value.assign(archetype_label(cvar_text("cl_archetype")));
    pick.enabled = archetypes;
    map_rows(out);
    out->add(MenuRowKind::Button, kOfflineStart, "Start");
    out->add(MenuRowKind::Button, kBack, "Back");
}

constexpr struct {
    MenuScreen page;
    const char* title;
} kSettingsPages[] = {
    {MenuScreen::Video, "Video"},
    {MenuScreen::Audio, "Audio"},
    {MenuScreen::Mouse, "Mouse"},
    {MenuScreen::Keys, "Keys"},
    {MenuScreen::Crosshair, "Crosshair and HUD"},
};

void settings_index_rows(MenuRows* out) {
    for (u32 i = 0; i < sizeof(kSettingsPages) / sizeof(kSettingsPages[0]); ++i) {
        out->add(MenuRowKind::Button, static_cast<u8>(kSettingsPage + i), kSettingsPages[i].title);
    }
    out->add(MenuRowKind::Button, kBack, "Back");
}

void credits_rows(MenuRows* out) {
    constexpr const char* kLines[] = {
        "A tactical shooter of spells on the Grimoire engine.",
        "",
        "Libraries: SDL3, sokol, miniaudio, ENet, stb, LZ4, xxHash,",
        "           cgltf, meshoptimizer, rgbcx",
        "Fonts: Share Tech Mono, Press Start 2P (SIL OFL)",
        "Map tools: ericw-tools; shaders: sokol-shdc",
        "",
        "Licences of everything shipped: the LICENSES folder.",
    };
    for (const char* line : kLines) out->add(MenuRowKind::Text, 0, line);
    out->add(MenuRowKind::Button, kBack, "Back");
}

// ---- Actions ---------------------------------------------------------------------------------------

void go(MenuScreen screen) {
    stop_edit();
    if (screen == MenuScreen::Online && ms().address.empty()) ms().address.assign(cvar_text("ui_last_server"));
    MenuState& s = ms();
    // Leaving the settings saves them (config.cfg), so a crash later loses nothing.
    if (s.screen == MenuScreen::Settings && screen == parent_screen(MenuScreen::Settings)) {
        grim::cbuf_add_text("writeconfig\n");
    }
    if (screen == MenuScreen::Video) settings_video_begin();
    if (screen == MenuScreen::None) {
        menu_close();
        return;
    }
    s.screen = screen;
    s.capturing = false;
    MenuRows rows;
    menu_rows(&rows);
    s.cursor = 0;
    while (s.cursor < rows.count && !selectable(rows.rows[s.cursor])) ++s.cursor;
}

void start_offline() {
    OfflineOptions o;
    const std::string_view side = cvar_text("mp_humanteam");
    o.side = grim::str_iequal(side, "covenant")
                 ? static_cast<u8>(kTeamCovenant)
                 : (grim::str_iequal(side, "wardens") ? static_cast<u8>(kTeamWardens) : static_cast<u8>(kTeamNone));
    o.difficulty = cvar_int("bot_difficulty", 1);
    o.max_rounds = ui_offline_rounds.i();
    o.archetypes = ui_offline_archetypes.b();
    char text[256];
    if (!offline_start_commands(o, offline_map(), text, sizeof(text))) {
        grim::log_warn("Play Offline: no map (ui_offline_map, set in default.cfg)");
        return;
    }
    // One frame shows "Loading" before the (synchronous) map load runs.
    grim::cbuf_add_text("wait\n");
    grim::cbuf_add_text(text);
    ms().loading = kLoadingFrames;
}

void leave_match() {
    // Stops the listen server (its bots go with the world) or leaves the remote one.
    grim::cbuf_add_text("mp_bots 0\ndisconnect\n");
    ms().has_world = false;
    go(MenuScreen::Main);
}

void adjust_offline(u8 id, i32 direction) {
    if (id == kOfflineSide) {
        const std::string_view now = cvar_text("mp_humanteam");
        i32 i = grim::str_iequal(now, "covenant") ? 1 : (grim::str_iequal(now, "wardens") ? 2 : 0);
        i = (i + 3 + direction) % 3;
        set_cvar("mp_humanteam", kSides[i]);
    } else if (id == kOfflineDifficulty) {
        const i32 d = (grim::clamp(cvar_int("bot_difficulty", 1), 0, 2) + 3 + direction) % 3;
        char value[8];
        grim::str_format(value, sizeof(value), "%d", d);
        set_cvar("bot_difficulty", value);
    } else if (id == kOfflineLength) {
        set_cvar("ui_offline_rounds", ui_offline_rounds.i() <= 16 ? "24" : "16");
    } else if (id == kOfflineArchetypes) {
        set_cvar("ui_offline_archetypes", ui_offline_archetypes.b() ? "0" : "1");
    } else if (id == kOfflineMap) {
        adjust_map(direction);
    } else if (id == kOfflineArchetype) {
        const std::string_view now = cvar_text("cl_archetype");
        i32 i = 0;
        for (i32 k = 0; k < 3; ++k) {
            if (grim::str_iequal(now, kArchetypes[k])) i = k;
        }
        set_cvar("cl_archetype", kArchetypes[(i + 3 + direction) % 3]);
    }
}

void activate_row(const MenuRow& row) {
    MenuState& s = ms();
    if (row.id == kBack) {
        go(parent_screen(s.screen));
        return;
    }
    switch (s.screen) {
        case MenuScreen::Main:
            if (row.id == kMainPlay) go(MenuScreen::PlayOffline);
            if (row.id == kMainOnline) go(MenuScreen::Online);
            if (row.id == kMainSettings) go(MenuScreen::Settings);
            if (row.id == kMainHelp) go(MenuScreen::Help);
            if (row.id == kMainCredits) go(MenuScreen::Credits);
            if (row.id == kMainQuit) grim::cbuf_add_text("quit\n");
            break;
        case MenuScreen::Online:
            if (row.kind == MenuRowKind::Edit) {
                s.edit.assign(row.id == 0 ? cvar_text("name") : row.id == 1 ? s.address.view() : cvar_text("password"));
                s.editing = true;
                grim::text_input_start();
            } else if (row.id == 3) menu_adjust(1);
            else if (row.id == 6) {
                grim::cbuf_add_text("disconnect\n");
                menu_network("", false);
            } else cl_join(row.id == 5 ? cvar_text("ui_last_server") : s.address.view(), kSides[s.side]);
            break;
        case MenuScreen::Pause:
            if (row.id == kPauseResume) menu_close();
            if (row.id == kPauseSettings) go(MenuScreen::Settings);
            if (row.id == kPauseHelp) go(MenuScreen::Help);
            if (row.id == kPauseLeave) leave_match();
            break;
        case MenuScreen::PlayOffline:
            if (row.id == kOfflineStart && ms().loading == 0) start_offline();
            if (row.kind == MenuRowKind::Value) adjust_offline(row.id, 1);
            break;
        case MenuScreen::Settings: go(kSettingsPages[row.id - kSettingsPage].page); break;
        case MenuScreen::MatchEnd: leave_match(); break;
        default:
            if (row.kind == MenuRowKind::Bind) {
                s.capturing = true;
            } else {
                settings_activate(s.screen, row);
            }
            break;
    }
}

// The cursor row of a freshly built row list (false when there is none).
bool cursor_row(MenuRows* rows, MenuRow** out) {
    menu_rows(rows);
    MenuState& s = ms();
    if (s.cursor >= rows->count) return false;
    *out = &rows->rows[s.cursor];
    return true;
}

void move_cursor(i32 direction) {
    MenuState& s = ms();
    MenuRows rows;
    menu_rows(&rows);
    if (rows.count == 0) return;
    const u32 n = rows.count;
    u32 i = s.cursor;
    for (u32 step = 0; step < n; ++step) {
        i = direction > 0 ? (i + 1u) % n : (i + n - 1u) % n;
        if (selectable(rows.rows[i])) {
            s.cursor = i;
            return;
        }
    }
}

// A mouse click at the cursor position (drawable pixels).
void click() {
    MenuState& s = ms();
    MenuRows rows;
    menu_rows(&rows);
    MenuRowHit hit;
    if (!menu_hit_test(rows, s.mouse_x, s.mouse_y, &hit) || !selectable(rows.rows[hit.row])) return;
    s.cursor = hit.row;
    const MenuRow& row = rows.rows[hit.row];
    switch (row.kind) {
        case MenuRowKind::Value: menu_adjust(hit.fraction < 0.5f ? -1 : 1); break;
        case MenuRowKind::Slider:
            if (hit.on_bar) {
                settings_set_fraction(s.screen, row, hit.fraction);
            } else {
                menu_adjust(hit.fraction < 0.5f ? -1 : 1);
            }
            break;
        default: activate_row(row); break;
    }
}

bool capture_key(grim::Key key) {
    MenuState& s = ms();
    s.capturing = false;
    if (key == grim::KEY_ESCAPE) return true;
    MenuRows rows;
    MenuRow* row = nullptr;
    if (cursor_row(&rows, &row)) settings_bind_key(*row, key);
    return true;
}

bool key_down(grim::Key key) {
    MenuState& s = ms();
    if (s.capturing) return capture_key(key);
    switch (key) {
        case grim::KEY_ESCAPE: go(parent_screen(s.screen)); break;
        case grim::KEY_UPARROW:
        case grim::KEY_MWHEELUP: move_cursor(-1); break;
        case grim::KEY_DOWNARROW:
        case grim::KEY_MWHEELDOWN: move_cursor(1); break;
        case grim::KEY_LEFTARROW: menu_adjust(-1); break;
        case grim::KEY_RIGHTARROW: menu_adjust(1); break;
        case grim::KEY_ENTER:
        case grim::KEY_KP_ENTER: menu_activate(); break;
        case grim::KEY_BACKSPACE:
        case grim::KEY_DEL: {
            MenuRows rows;
            MenuRow* row = nullptr;
            if (cursor_row(&rows, &row) && row->kind == MenuRowKind::Bind) settings_clear_binds(*row);
            break;
        }
        case grim::KEY_MOUSE1: click(); break;
        default: break;
    }
    return true;  // a menu takes every press
}

// ---- Commands ----------------------------------------------------------------------------------------

void cmd_togglemenu(const grim::CmdArgs&) {
    MenuState& s = ms();
    s.interactive = true;
    if (s.screen == MenuScreen::None) {
        menu_open(root_screen());
    } else {
        go(parent_screen(s.screen));
    }
}

void cmd_menu_open(const grim::CmdArgs& args) {
    MenuScreen screen = MenuScreen::None;
    if (args.argc() != 2 || !menu_screen_from_name(args.argv(1), &screen)) {
        grim::log_info(
            "usage: menu_open <main|offline|online|pause|settings|video|audio|mouse|keys|crosshair|help|"
            "credits|matchend|none>");
        return;
    }
    ms().interactive = true;
    menu_open(screen);
}

}  // namespace

MenuRow& MenuRows::add(MenuRowKind kind, u8 id, std::string_view label) {
    MenuRow& row = rows[count < kMenuMaxRows ? count++ : kMenuMaxRows - 1];
    row = MenuRow{};
    row.kind = kind;
    row.id = id;
    row.label.assign(label);
    return row;
}

const char* menu_screen_name(MenuScreen screen) {
    const usize i = static_cast<usize>(screen);
    return i < static_cast<usize>(MenuScreen::Count) ? kScreenNames[i] : "";
}

bool menu_screen_from_name(std::string_view name, MenuScreen* out) {
    if (grim::str_iequal(name, "none")) {
        *out = MenuScreen::None;
        return true;
    }
    for (usize i = 1; i < static_cast<usize>(MenuScreen::Count); ++i) {
        if (grim::str_iequal(name, kScreenNames[i])) {
            *out = static_cast<MenuScreen>(i);
            return true;
        }
    }
    return false;
}

void menu_init(const MenuConfig& config) {
    MenuState& s = ms();
    s.config = config;
    if (s.initialized) return;
    s.initialized = true;
    static grim::ConCommand togglemenu_cmd("togglemenu", cmd_togglemenu,
                                           "Opens the pause menu (main menu without a game) or goes back");
    static grim::ConCommand menu_open_cmd("menu_open", cmd_menu_open, "Opens a menu screen: menu_open <screen>");
}

const MenuConfig& menu_config() { return ms().config; }

void menu_open(MenuScreen screen) {
    MenuState& s = ms();
    grim::log_info("menu: %s", screen == MenuScreen::None ? "closed" : menu_screen_name(screen));
    if (screen == MenuScreen::Main) s.interactive = true;
    if (s.screen == MenuScreen::None && screen != MenuScreen::None) {
        // Keys held for the game must not stay down behind the menu.
        binds_release_all();
        cl_input_release_all();
        buymenu_close();
    }
    go(screen);
}

void menu_close() {
    stop_edit();
    ms().pending = false;
    ms().notice.clear();
    MenuState& s = ms();
    s.screen = MenuScreen::None;
    s.capturing = false;
    s.cursor = 0;
}

MenuScreen menu_screen() { return ms().screen; }
bool menu_is_open() { return ms().screen != MenuScreen::None; }
bool menu_capturing_key() { return ms().capturing; }
u32 menu_cursor() { return ms().cursor; }
bool menu_loading() { return ms().loading > 0; }

void menu_text(std::string_view text) {
    auto& s = ms();
    if (!s.editing) return;
    const usize limit = s.cursor == 0 ? 31 : s.cursor == 1 ? 127 : 59 - sizeof(GAME_BUILD_ID);
    for (char c : text)
        if (c >= 32 && c < 127 && s.edit.size() < limit) s.edit.append_char(c);
}
void menu_network(std::string_view message, bool pending) {
    auto& s = ms();
    if (s.screen != MenuScreen::Online && !s.interactive) return;
    if (s.screen != MenuScreen::Online) menu_open(MenuScreen::Online);
    s.notice.assign(message);
    s.pending = pending;
    s.cursor = pending ? 2 : 4;
}

bool menu_key(grim::Key key, bool down, f32 x, f32 y) {
    MenuState& s = ms();
    if (key == grim::KEY_MOUSE1) menu_mouse(x, y);
    if (s.screen == MenuScreen::None) {
        if (!down || key != grim::KEY_ESCAPE) return false;
        s.interactive = true;
        menu_open(root_screen());
        return true;
    }
    // Releases pass: the binds end the +commands whose press they saw.
    if (!down) return false;
    if (s.editing) {
        if (key == grim::KEY_ENTER || key == grim::KEY_KP_ENTER) {
            if (s.cursor == 1) s.address.assign(s.edit.view());
            else set_cvar(s.cursor == 0 ? "name" : "password", s.edit.view());
            stop_edit();
        } else if (key == grim::KEY_ESCAPE) stop_edit();
        else if (key == grim::KEY_BACKSPACE && !s.edit.empty())
            s.edit.assign(s.edit.view().substr(0, s.edit.size() - 1));
        return true;
    }
    if (s.pending && key == grim::KEY_ESCAPE) {
        menu_activate();
        return true;
    }
    // Taking a screenshot and opening the console work in menus too.
    const char* bind = binds_get(key);
    if (!s.capturing && bind && (grim::str_iequal(bind, "screenshot") || grim::str_iequal(bind, "toggleconsole"))) {
        return false;
    }
    return key_down(key);
}

void menu_mouse(f32 x, f32 y) {
    MenuState& s = ms();
    s.mouse_x = x;
    s.mouse_y = y;
    if (s.screen == MenuScreen::None || s.editing || s.capturing) return;
    // Hovering moves the cursor, so the keyboard continues from there.
    MenuRows rows;
    menu_rows(&rows);
    MenuRowHit hit;
    if (menu_hit_test(rows, x, y, &hit) && selectable(rows.rows[hit.row])) s.cursor = hit.row;
}

void menu_frame(bool has_world) {
    MenuState& s = ms();
    const bool had_world = s.has_world;
    s.has_world = has_world;
    if (has_world && !had_world) {
        // A new game is on screen (Start, or `map` from the console): show it.
        s.loading = 0;
        s.last_phase = MatchPhase::Count;
        menu_close();
        return;
    }
    if (s.loading > 0) {
        --s.loading;
        if (s.loading == 0) grim::log_warn("menu: the offline map did not load (see above)");
    }
    if (!has_world && had_world && s.interactive &&
        (s.screen == MenuScreen::None || s.screen == MenuScreen::Pause || s.screen == MenuScreen::MatchEnd)) {
        go(MenuScreen::Main);
    }
}

void menu_observe(const ClientFrame& frame) {
    MenuState& s = ms();
    SunderHud hud;
    if (!frame.cs || !cl_frame_sunder_hud(frame, &hud)) return;
    const bool ended = hud.phase == MatchPhase::MatchEnd && s.last_phase != MatchPhase::MatchEnd;
    s.last_phase = hud.phase;
    if (!ended) return;
    match_end_build(*frame.cs, hud, frame.has_player ? static_cast<i32>(frame.player.slot) : -1, &s.match_end);
    s.interactive = true;
    menu_open(MenuScreen::MatchEnd);
}

const MatchEndTable& menu_match_end_table() { return ms().match_end; }

void menu_rows(MenuRows* out) {
    MenuState& s = ms();
    out->count = 0;
    switch (s.screen) {
        case MenuScreen::Main: main_rows(out); break;
        case MenuScreen::Pause: pause_rows(out); break;
        case MenuScreen::Online: online_rows(out); break;
        case MenuScreen::PlayOffline: offline_rows(out); break;
        case MenuScreen::Settings: settings_index_rows(out); break;
        case MenuScreen::Credits: credits_rows(out); break;
        case MenuScreen::MatchEnd: out->add(MenuRowKind::Button, kMatchEndMenu, "Back to menu"); break;
        case MenuScreen::None:
        case MenuScreen::Count: break;
        default:
            settings_rows(s.screen, out);
            out->add(MenuRowKind::Button, kBack, "Back");
            break;
    }
}

void menu_activate() {
    MenuRows rows;
    MenuRow* row = nullptr;
    if (cursor_row(&rows, &row) && selectable(*row)) activate_row(*row);
}

void menu_adjust(i32 direction) {
    MenuState& s = ms();
    MenuRows rows;
    MenuRow* row = nullptr;
    if (!cursor_row(&rows, &row) || !selectable(*row)) return;
    if (row->kind != MenuRowKind::Value && row->kind != MenuRowKind::Slider) return;
    if (s.screen == MenuScreen::Online) s.side = (s.side + 3 + direction) % 3;
    else if (s.screen == MenuScreen::PlayOffline) {
        adjust_offline(row->id, direction);
    } else {
        settings_adjust(s.screen, *row, direction);
    }
}

bool offline_start_commands(const OfflineOptions& options, std::string_view map, char* out, usize capacity) {
    const char* side = options.side == kTeamCovenant ? "covenant" : (options.side == kTeamWardens ? "wardens" : "auto");
    const usize n = grim::str_format(out, capacity,
                                     "mp_mode sunder\nmp_maxrounds %d\nmp_humanteam %s\nbot_difficulty %d\n"
                                     "mp_archetypes %d\nmp_bots 1\nmap %.*s\n",
                                     options.max_rounds, side, grim::clamp(options.difficulty, 0, 2),
                                     options.archetypes ? 1 : 0, static_cast<int>(map.size()), map.data());
    return !map.empty() && n + 1 < capacity;
}

}  // namespace game

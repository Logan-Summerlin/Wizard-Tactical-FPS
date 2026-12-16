// The buy menu (MVP M3; sunder-rules.md 3.2; see cl_local.h). `buymenu`
// (bound to B) opens it while the server says the player may buy
// (kModeCanBuy: alive, in the buy zone, in the buy time).
//
//   * number keys in the 1.6 tradition: 1-4 open a category (primary,
//     secondary, utility, equipment, as modes.gdf `buy_menu` lists them),
//     1-9 then buy an item; 0 goes back, then closes; Esc or B closes;
//   * the mouse: the cursor is free while the menu is open; click an entry.
//
// The menu is the server's: decoded from the kCsBuyMenu config strings of the
// frame (game/shared/buy_menu.h), so a remote client shows what the server
// sells, whatever its own modes.gdf says.
//
// Buying runs the console command `buy <item>`, so a purchase is the same
// recorded player action whether it comes from the menu, a bind or the
// console. The server validates it (gold, side, slots, zone, time); the
// menu greys out what it already knows cannot be bought.
#include "engine/core/cmd.h"
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "game/client/cl_local.h"
#include "game/shared/buy_menu.h"

namespace game {

namespace {

using grim::Rgba8;
using grim::rgba8;

constexpr f32 kRowHeight = 13.0f;
constexpr f32 kMenuWidth = 220.0f;
constexpr u32 kMaxRows = kBuyMenuItems + 1;  // the entries and "0 back"

struct Row {
    f32 x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    i32 key = -1;  // the number key it answers to
};

struct MenuState {
    bool open = false;
    i32 category = -1;                   // -1: the category list
    f32 mouse_x = 0.0f, mouse_y = 0.0f;  // drawable pixels
    f32 scale = 1.0f;                    // drawable pixels per canvas unit (last draw)
    Row rows[kMaxRows];
    u32 row_count = 0;
    bool open_requested = false;
    BuyMenu menu;  // decoded from the frame's config strings (last draw)
};

MenuState& ms() {
    static MenuState s;
    return s;
}

const char* category_title(std::string_view name) {
    if (name == "primary") return "Foci";
    if (name == "secondary") return "Wands";
    if (name == "utility") return "Scrolls and runes";
    if (name == "equipment") return "Equipment";
    return "Items";
}

void cmd_buymenu(const grim::CmdArgs&) {
    MenuState& s = ms();
    if (s.open) {
        buymenu_close();
        return;
    }
    s.open_requested = true;  // the next draw opens it when buying is possible
}

// Why an item cannot be bought, as far as the client knows ("" = it can).
const char* unavailable(const ClientFrame& f, const ItemDef& def, u32 id) {
    const PlayerState& p = f.player;
    const u8 side = p.team == kTeamCovenant ? static_cast<u8>(kItemSideCovenant)
                                            : (p.team == kTeamWardens ? static_cast<u8>(kItemSideWardens) : u8{0});
    if (!(def.sides & side)) return "other side";
    if (def.slot != ItemSlot::Equipment) {
        const ItemSpellDef* spell = cl_spells(*f.items).item(id);
        if (spell && !cast_delivery_executable(spell->cast[0].delivery)) return "not yet";
    }
    if (def.slot == ItemSlot::Equipment && def.seal_time > 0.0f && (p.mode_flags & kModeHasSigil)) return "owned";
    if (p.gold < def.cost && !(def.ward_hood && p.ward >= 100 && !p.has_hood && p.gold >= def.upgrade_cost)) {
        return "no gold";
    }
    return "";
}

u32 shown_price(const PlayerState& p, const ItemDef& def) {
    if (def.ward_hood && def.upgrade_cost && p.ward >= 100 && !p.has_hood) return def.upgrade_cost;
    return def.cost;
}

void buy(std::string_view item) {
    char line[64];
    grim::str_format(line, sizeof(line), "buy %.*s\n", static_cast<int>(item.size()), item.data());
    grim::cbuf_add_text(line);
}

// Runs the entry that answers to number key `key` (0-9).
void choose(i32 key) {
    MenuState& s = ms();
    const BuyMenu& menu = s.menu;
    if (key == 0) {
        if (s.category < 0) {
            buymenu_close();
        } else {
            s.category = -1;
        }
        return;
    }
    if (s.category < 0) {
        if (key - 1 < static_cast<i32>(menu.count)) s.category = key - 1;
        return;
    }
    const BuyMenuCategory& cat = menu.categories[s.category];
    if (key - 1 < static_cast<i32>(cat.count)) buy(cat.items[key - 1].view());
}

void add_row(f32 x, f32 y, i32 key) {
    MenuState& s = ms();
    if (s.row_count >= kMaxRows) return;
    s.rows[s.row_count++] = Row{x, y - 2.0f, kMenuWidth - 16.0f, kRowHeight, key};
}

bool hovered(const Row& r) {
    const MenuState& s = ms();
    const f32 mx = s.mouse_x / s.scale;
    const f32 my = s.mouse_y / s.scale;
    return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
}

void draw_entry(f32 x, f32 y, i32 key, std::string_view text, std::string_view right, bool enabled) {
    add_row(x, y, key);
    const Row& r = ms().rows[ms().row_count - 1];
    if (hovered(r)) grim::draw2d_rect(r.x, r.y, r.w, r.h, rgba8(255, 255, 255, 40));
    const Rgba8 c = enabled ? rgba8(245, 240, 225) : rgba8(130, 125, 120);
    char line[80];
    grim::str_format(line, sizeof(line), "%d  %.*s", key, static_cast<int>(text.size()), text.data());
    hud_text(hud_font_ui(), x, y, line, c);
    if (!right.empty())
        hud_text_right(hud_font_ui(), x + kMenuWidth - 18.0f, y, right, enabled ? rgba8(140, 230, 120) : c);
}

void draw_categories(const BuyMenu& menu, f32 x, f32 y) {
    for (u32 i = 0; i < menu.count; ++i) {
        draw_entry(x, y, static_cast<i32>(i + 1), category_title(menu.categories[i].name.view()), "", true);
        y += kRowHeight;
    }
    draw_entry(x, y + 4.0f, 0, "Close", "", true);
}

void draw_items(const ClientFrame& f, const BuyMenuCategory& cat, f32 x, f32 y) {
    const ItemTable& items = *f.items;
    for (u32 i = 0; i < cat.count; ++i) {
        const i32 id = items.find_id(cat.items[i].view());
        if (id < 0) continue;
        const ItemDef& def = items.at(static_cast<u32>(id));
        const char* why = unavailable(f, def, static_cast<u32>(id));
        char price[32];
        if (why[0]) {
            grim::str_format(price, sizeof(price), "$%u  (%s)", shown_price(f.player, def), why);
        } else {
            grim::str_format(price, sizeof(price), "$%u", shown_price(f.player, def));
        }
        draw_entry(x, y, static_cast<i32>(i + 1), def.display_name.view(), price, why[0] == '\0');
        y += kRowHeight;
    }
    draw_entry(x, y + 4.0f, 0, "Back", "", true);
}

}  // namespace

void buymenu_init() {
    static grim::ConCommand buymenu_cmd("buymenu", cmd_buymenu,
                                        "Opens or closes the buy menu (Sunder, in the buy zone)");
}

bool buymenu_is_open() { return ms().open; }

void buymenu_close() {
    MenuState& s = ms();
    s.open = false;
    s.open_requested = false;
    s.category = -1;
    s.row_count = 0;
}

bool buymenu_key(grim::Key key, bool down, f32 x, f32 y) {
    MenuState& s = ms();
    if (!s.open) return false;
    const bool digit = key >= static_cast<grim::Key>('0') && key <= static_cast<grim::Key>('9');
    if (!digit && key != grim::KEY_ESCAPE && key != grim::KEY_MOUSE1) return false;
    if (!down) return true;  // the release of a consumed press
    if (key == grim::KEY_ESCAPE) {
        buymenu_close();
        return true;
    }
    if (digit) {
        choose(static_cast<i32>(key) - '0');
        return true;
    }
    buymenu_mouse(x, y);
    for (u32 i = 0; i < s.row_count; ++i) {
        if (hovered(s.rows[i])) {
            choose(s.rows[i].key);
            break;
        }
    }
    return true;
}

void buymenu_mouse(f32 x, f32 y) {
    ms().mouse_x = x;
    ms().mouse_y = y;
}

void buymenu_draw(const ClientFrame& frame, f32 ch, f32 scale) {
    MenuState& s = ms();
    const bool can_buy = frame.has_player && frame.player.alive && (frame.player.mode_flags & kModeCanBuy) &&
                         frame.items && frame.cs && buy_menu_decode(*frame.cs, &s.menu) && s.menu.count > 0;
    if (s.open_requested) {
        s.open_requested = false;
        if (can_buy) {
            s.open = true;
            s.category = -1;
        } else if (frame.has_player) {
            hud_center_message(frame.player.alive ? "You cannot buy here or now" : "You are dead", 2.0f);
        }
    }
    if (!s.open) return;
    if (!can_buy) {
        buymenu_close();
        return;
    }
    s.scale = scale > 0.0f ? scale : 1.0f;
    s.row_count = 0;
    const BuyMenu& menu = s.menu;
    if (s.category >= static_cast<i32>(menu.count)) s.category = -1;
    const f32 x = 24.0f;
    const f32 rows = static_cast<f32>(s.category < 0 ? menu.count : menu.categories[s.category].count) + 3.0f;
    const f32 h = rows * kRowHeight + 20.0f;
    const f32 y = grim::max(110.0f, (ch - h) * 0.5f);
    grim::draw2d_rect(x - 8.0f, y - 8.0f, kMenuWidth, h, rgba8(12, 12, 16, 215));
    grim::draw2d_rect_outline(x - 8.0f, y - 8.0f, kMenuWidth, h, 1.0f, rgba8(200, 180, 120, 160));
    char title[64];
    grim::str_format(title, sizeof(title), "%s   $%u",
                     s.category < 0 ? "BUY" : category_title(menu.categories[s.category].name.view()),
                     frame.player.gold);
    hud_text(hud_font_ui(), x, y, title, rgba8(255, 220, 150));
    if (s.category < 0) {
        draw_categories(menu, x, y + 16.0f);
    } else {
        draw_items(frame, menu.categories[s.category], x, y + 16.0f);
    }
}

}  // namespace game

// Drawing of the menus (see cl_menu.h) on the HUD's integer-scaled 640x360
// canvas, anchored to its centre and edges (D-31): a dimmed backdrop, the
// screen title, a panel of rows (scrolled to keep the cursor visible), a key
// hint, the version on the main and pause menus, the crosshair preview and
// the match-end table. The row rectangles of the last draw answer the mouse
// (menu_hit_test).
#include <cmath>

#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "game/client/cl_local.h"
#include "game/client/cl_menu.h"

namespace game {

namespace {

using grim::Rgba8;
using grim::rgba8;

constexpr f32 kRowHeight = 14.0f;
constexpr i32 kCanvasW = 640;
constexpr i32 kCanvasH = 360;

struct Layout {
    bool valid = false;
    f32 scale = 1.0f;  // drawable pixels per canvas unit
    f32 x = 0.0f;      // the rows' panel
    f32 w = 0.0f;
    f32 rows_y = 0.0f;  // top of the first visible row
    u32 first = 0;      // first visible row
    u32 visible = 0;    // rows that fit
};

Layout& layout() {
    static Layout l;
    return l;
}

const char* screen_title(MenuScreen screen) {
    switch (screen) {
        case MenuScreen::Online: return "PLAY ONLINE / JOIN";
        case MenuScreen::PlayOffline: return "PLAY OFFLINE";
        case MenuScreen::Pause: return "PAUSED";
        case MenuScreen::Settings: return "SETTINGS";
        case MenuScreen::Video: return "VIDEO";
        case MenuScreen::Audio: return "AUDIO";
        case MenuScreen::Mouse: return "MOUSE";
        case MenuScreen::Keys: return "KEYS";
        case MenuScreen::Crosshair: return "CROSSHAIR AND HUD";
        case MenuScreen::Help: return "CONTROLS";
        case MenuScreen::Credits: return "CREDITS";
        default: return "";
    }
}

// The slider bar of a row at (x, y) in a panel `w` wide.
void slider_bar(f32 x, f32 w, f32* bar_x, f32* bar_w) {
    *bar_x = x + std::floor(w * 0.5f);
    *bar_w = w - std::floor(w * 0.5f) - 56.0f;
}

// Where the rows go on `screen` for a cw x ch canvas.
Layout place(MenuScreen screen, u32 count, f32 cw, f32 ch) {
    Layout l = layout();
    l.valid = true;
    l.w = screen == MenuScreen::Main || screen == MenuScreen::Pause || screen == MenuScreen::Settings ? 220.0f : 380.0f;
    if (screen == MenuScreen::Help || screen == MenuScreen::Credits) l.w = 460.0f;
    l.x = std::floor((cw - l.w) * 0.5f);
    if (screen == MenuScreen::Crosshair) l.x -= 60.0f;  // room for the preview on the right
    l.rows_y = screen == MenuScreen::Main ? std::floor(ch * 0.42f) : 70.0f;
    if (screen == MenuScreen::MatchEnd) l.rows_y = ch - 46.0f;
    const f32 room = ch - l.rows_y - 50.0f;
    l.visible = grim::max(1u, static_cast<u32>(room / kRowHeight));
    if (count <= l.visible) l.first = 0;
    // Keep the cursor visible.
    const u32 cursor = menu_cursor();
    if (cursor < l.first) l.first = cursor;
    if (cursor >= l.first + l.visible) l.first = cursor + 1 - l.visible;
    if (l.first + l.visible > count) l.first = count > l.visible ? count - l.visible : 0;
    return l;
}

void draw_value(const MenuRow& row, f32 x, f32 y, f32 w, Rgba8 color) {
    const grim::FontHandle font = menu_config().ui_font;
    const f32 right = x + w - 8.0f;
    if (row.kind == MenuRowKind::Slider) {
        f32 bar_x = 0.0f, bar_w = 0.0f;
        slider_bar(x, w, &bar_x, &bar_w);
        hud_bar(bar_x, y + 3.0f, bar_w, 6.0f, row.fraction, row.enabled ? rgba8(220, 190, 110) : rgba8(110, 110, 110));
        hud_text_right(font, right, y, row.value.view(), color, kMenuTextScale);
        return;
    }
    if (row.kind == MenuRowKind::Edit) {
        const f32 left = x + w * 0.42f;
        grim::draw2d_rect(left, y - 1, right - left + 3, kRowHeight - 2, rgba8(4, 5, 12, 200));
        if (row.value.empty()) {
            const char* placeholder = row.id == 1 ? "Host or IP[:port]" : row.id == 2 ? "Optional" : "Player";
            hud_text_right(font, right, y, placeholder, rgba8(150, 145, 135), kMenuTextScale);
            return;
        }
    }
    if (row.kind == MenuRowKind::Value && row.enabled) {
        char text[64];
        grim::str_format(text, sizeof(text), "<  %s  >", row.value.c_str());
        hud_text_right(font, right, y, text, color, kMenuTextScale);
        return;
    }
    hud_text_right(font, right, y, row.value.view(), color, kMenuTextScale);
}

void draw_row(const MenuRow& row, bool selected, f32 x, f32 y, f32 w) {
    const grim::FontHandle font = menu_config().ui_font;
    if (selected) grim::draw2d_rect(x, y - 2.0f, w, kRowHeight, rgba8(255, 220, 150, 50));
    Rgba8 color = selected ? rgba8(255, 235, 170) : rgba8(235, 230, 215);
    if (!row.enabled) color = rgba8(125, 120, 115);
    if (row.kind == MenuRowKind::Text) color = rgba8(205, 200, 190);
    if (row.kind == MenuRowKind::Button) {
        hud_text_center(font, x + w * 0.5f, y, row.label.view(), color, kMenuTextScale);
        return;
    }
    hud_text(font, x + 8.0f, y, row.label.view(), color, kMenuTextScale);
    if (row.kind == MenuRowKind::Text) {
        // Text rows are two columns (controls help).
        hud_text(font, x + std::floor(w * 0.5f) + 8.0f, y, row.value.view(), color, kMenuTextScale);
        return;
    }
    draw_value(row, x, y, w, color);
}

void draw_rows(const MenuRows& rows, const Layout& l) {
    const f32 top = l.rows_y - 8.0f;
    const u32 shown = grim::min(l.visible, rows.count - grim::min(rows.count, l.first));
    const f32 h = static_cast<f32>(shown) * kRowHeight + 12.0f;
    grim::draw2d_rect(l.x, top, l.w, h, rgba8(12, 12, 16, 210));
    grim::draw2d_rect_outline(l.x, top, l.w, h, 1.0f, rgba8(200, 180, 120, 150));
    for (u32 v = 0; v < shown; ++v) {
        const u32 i = l.first + v;
        draw_row(rows.rows[i], i == menu_cursor(), l.x, l.rows_y + static_cast<f32>(v) * kRowHeight, l.w);
    }
    // More rows above or below: a small marker on the panel's edge.
    const Rgba8 more = rgba8(220, 200, 150);
    if (l.first > 0) hud_text_center(menu_config().ui_font, l.x + l.w * 0.5f, top - 11.0f, "...", more, kMenuTextScale);
    if (l.first + shown < rows.count)
        hud_text_center(menu_config().ui_font, l.x + l.w * 0.5f, top + h, "...", more, kMenuTextScale);
}

void draw_crosshair_preview(const Layout& l) {
    const f32 size = 100.0f;
    const f32 x = l.x + l.w + 16.0f;
    const f32 y = l.rows_y - 8.0f;
    grim::draw2d_rect_gradient(x, y, size, size, rgba8(120, 135, 160), rgba8(70, 62, 55));
    grim::draw2d_rect_outline(x, y, size, size, 1.0f, rgba8(200, 180, 120, 150));
    crosshair_draw(crosshair_from_cvars(), x + size * 0.5f + 0.5f, y + size * 0.5f + 0.5f);
    hud_text_center(menu_config().ui_font, x + size * 0.5f, y + size + 4.0f, "Preview", rgba8(205, 200, 190),
                    kMenuTextScale);
}

const char* hint(MenuScreen screen) {
    if (menu_capturing_key()) return "Press the key to bind   Esc: cancel";
    if (screen == MenuScreen::Keys) return "Enter: change   Backspace: clear   Esc: back";
    if (screen == MenuScreen::Online) return "Enter: edit or accept   Backspace: delete   Esc: cancel or back";
    if (screen == MenuScreen::Main) return "Arrows or mouse: choose   Enter: select";
    if (screen == MenuScreen::MatchEnd) return "Enter: back to the menu   Esc: stay";
    return "Arrows or mouse: choose   Left / right: change   Enter: select   Esc: back";
}

void draw_title(MenuScreen screen, f32 cw, f32 ch) {
    const MenuConfig& config = menu_config();
    if (screen == MenuScreen::Main) {
        char title[64];
        grim::str_format(title, sizeof(title), "%s", config.title.c_str());
        for (char* p = title; *p; ++p) *p = grim::to_upper_ascii(*p);
        hud_text_center(config.big_font, std::floor(cw * 0.5f), std::floor(ch * 0.25f), title, rgba8(255, 215, 140),
                        3.0f);
        return;
    }
    hud_text_center(config.big_font, std::floor(cw * 0.5f), 40.0f, screen_title(screen), rgba8(255, 215, 140), 2.0f);
}

}  // namespace

void menu_draw(i32 width, i32 height) {
    const MenuScreen screen = menu_screen();
    if (screen == MenuScreen::None || width <= 0 || height <= 0) return;
    const MenuConfig& config = menu_config();
    grim::draw2d_set_canvas(kCanvasW, kCanvasH, grim::Draw2DMode::IntegerScaled);
    const grim::Vec2 canvas = grim::draw2d_canvas_size();
    const f32 cw = canvas.x;
    const f32 ch = canvas.y;
    // The title scene behind the main menu is darker than a paused game.
    if (screen == MenuScreen::Online) {
        grim::draw2d_rect(0, 0, cw, ch, rgba8(16, 16, 26));
        grim::draw2d_rect(0, 0, cw, 3, rgba8(180, 145, 88));
        hud_text_center(config.ui_font, std::floor(cw * 0.5f), ch - 55,
                        "Auto joins your friends when their side has room.", rgba8(218, 198, 154), kMenuTextScale);
    } else grim::draw2d_rect(0.0f, 0.0f, cw, ch, rgba8(0, 0, 0, screen == MenuScreen::Main ? 215 : 170));
    MenuRows rows;
    menu_rows(&rows);
    Layout l = place(screen, rows.count, cw, ch);
    l.scale = static_cast<f32>(width) / cw;
    layout() = l;
    draw_title(screen, cw, ch);
    if (screen == MenuScreen::MatchEnd)
        match_end_draw(menu_match_end_table(), std::floor((cw - 520.0f) * 0.5f), 40.0f, 520.0f);
    draw_rows(rows, l);
    if (screen == MenuScreen::Crosshair) draw_crosshair_preview(l);
    hud_text_center(config.ui_font, std::floor(cw * 0.5f), ch - 30.0f, hint(screen), rgba8(170, 165, 150),
                    kMenuTextScale);
    if (screen == MenuScreen::Main || screen == MenuScreen::Pause) {
        hud_text_right(config.ui_font, cw - 6.0f, ch - 15.0f, config.version.view(), rgba8(150, 145, 135),
                       kMenuTextScale);
    }
    if (menu_loading()) {
        grim::draw2d_rect(0.0f, 0.0f, cw, ch, rgba8(0, 0, 0, 160));
        hud_text_center(config.big_font, std::floor(cw * 0.5f), std::floor(ch * 0.5f), "LOADING", rgba8(255, 215, 140),
                        2.0f);
    }
    grim::draw2d_set_canvas_native();
}

bool menu_hit_test(const MenuRows& rows, f32 x, f32 y, MenuRowHit* out) {
    const Layout& l = layout();
    if (!l.valid || l.scale <= 0.0f) return false;
    const f32 mx = x / l.scale;
    const f32 my = y / l.scale;
    if (mx < l.x || mx >= l.x + l.w || my < l.rows_y - 2.0f) return false;
    const u32 v = static_cast<u32>((my - (l.rows_y - 2.0f)) / kRowHeight);
    const u32 i = l.first + v;
    if (v >= l.visible || i >= rows.count) return false;
    out->row = i;
    out->on_bar = false;
    // Values: where on the right half of the row (the label half counts as "next"); sliders: their bar.
    const f32 half = l.x + l.w * 0.5f;
    out->fraction = mx < half ? 1.0f : grim::clamp((mx - half) / (l.w * 0.5f), 0.0f, 1.0f);
    if (rows.rows[i].kind == MenuRowKind::Slider) {
        f32 bar_x = 0.0f, bar_w = 0.0f;
        slider_bar(l.x, l.w, &bar_x, &bar_w);
        out->on_bar = mx >= bar_x - 3.0f && mx <= bar_x + bar_w + 3.0f;
        if (out->on_bar) out->fraction = grim::clamp((mx - bar_x) / bar_w, 0.0f, 1.0f);
    }
    return true;
}

}  // namespace game

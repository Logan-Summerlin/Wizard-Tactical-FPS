// HUD of the game client (PROJECT_PLAN 13.1, 9.14, 8.11; see cl_local.h):
// what every mode shows. Sunder adds HUD v1 (cl_hud_sunder.cpp).
//
// Bottom left: health and ward (with the hood marker). Bottom right: the held
// item, its charges and reserve, recharge / deploy progress. Centre: the
// crosshair, a hit marker, the speed readout (cl_showspeed). Top right: the
// kill feed and fps (cl_showfps). Edges: a damage flash toward the attacker.
// Dead: the respawn countdown. net_graph 1..3: the network panel. The status
// line (demo, recording, connecting) sits top left.
//
// Every element is drawn on an integer-scaled 640x360 canvas so the Classic
// pixel font stays crisp at any resolution; cl_hud_scale makes the scale
// smaller than the largest that fits (hud_canvas_scale). Nothing allocates.
#include <cmath>

#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "game/client/cl_hud.h"
#include "game/client/cl_local.h"
#include "game/client/cl_menu.h"
#include "game/shared/status.h"

namespace game {

grim::Cvar cl_drawhud("cl_drawhud", "1", grim::CVAR_ARCHIVE, "Draw the HUD; 0 hides it (render tests, screenshots)",
                      0.0f, 1.0f);
grim::Cvar net_graph("net_graph", "0", grim::CVAR_ARCHIVE, "Network graph: 0 off, 1 summary, 2 + rates, 3 + prediction",
                     0.0f, 3.0f);
grim::Cvar cl_showspeed("cl_showspeed", "0", grim::CVAR_ARCHIVE, "Shows the horizontal speed (u/s) under the crosshair",
                        0.0f, 1.0f);
grim::Cvar cl_showfps("cl_showfps", "1", grim::CVAR_ARCHIVE, "Shows the frame rate in the top right corner", 0.0f,
                      1.0f);

namespace {

using grim::Rgba8;
using grim::rgba8;

grim::Cvar cl_hud_scale("cl_hud_scale", "0", grim::CVAR_ARCHIVE,
                        "HUD scale: 0 = the largest integer scale that fits, N = at most N", 0.0f, 8.0f);

constexpr i32 kCanvasW = 640;
constexpr i32 kCanvasH = 360;
constexpr u32 kKillFeedLines = 5;
constexpr f32 kKillFeedSeconds = 6.0f;

struct KillLine {
    grim::FixedString<32> killer;
    grim::FixedString<32> victim;
    char icon[4] = {};  // initials of the weapon ("FS")
    u8 killer_team = 0;
    u8 victim_team = 0;
    ItemSlot slot = ItemSlot::None;
    bool headshot = false;
    f32 age = 0.0f;
    bool used = false;
};

struct HudState {
    grim::FontHandle ui;
    grim::FontHandle big;
    f32 damage_alpha = 0.0f;
    grim::Vec3 damage_dir;
    bool ward_flash = false;
    f32 hit_alpha = 0.0f;
    bool hit_headshot = false;
    bool hit_kill = false;
    KillLine kills[kKillFeedLines];
    grim::FixedString<96> center;
    f32 center_time = 0.0f;
};

HudState& hs() {
    static HudState s;
    return s;
}

Rgba8 fade(Rgba8 c, f32 a) { return grim::with_alpha(c, static_cast<u8>(grim::clamp(a, 0.0f, 1.0f) * c.a)); }

void text_right(grim::FontHandle font, f32 right, f32 y, std::string_view text, Rgba8 color, f32 scale = 1.0f) {
    const f32 w = grim::font_text_width(font, text, scale, grim::TEXT_COLOR_CODES);
    grim::draw2d_text(font, right - w, y, text, color, scale, grim::TEXT_COLOR_CODES | grim::TEXT_SHADOW);
}

void text_center(grim::FontHandle font, f32 cx, f32 y, std::string_view text, Rgba8 color, f32 scale = 1.0f) {
    const f32 w = grim::font_text_width(font, text, scale, grim::TEXT_COLOR_CODES);
    grim::draw2d_text(font, cx - w * 0.5f, y, text, color, scale, grim::TEXT_COLOR_CODES | grim::TEXT_SHADOW);
}

void bar(f32 x, f32 y, f32 w, f32 h, f32 frac, Rgba8 fill) {
    grim::draw2d_rect(x, y, w, h, rgba8(0, 0, 0, 140));
    const f32 f = grim::clamp(frac, 0.0f, 1.0f);
    if (f > 0.0f) grim::draw2d_rect(x + 1.0f, y + 1.0f, (w - 2.0f) * f, h - 2.0f, fill);
}

void draw_crosshair(f32 cx, f32 cy, bool alive) {
    if (!alive) return;
    crosshair_draw(crosshair_from_cvars(), cx, cy);
    HudState& s = hs();
    if (s.hit_alpha > 0.0f) {
        const Rgba8 h = s.hit_kill ? rgba8(255, 60, 60) : (s.hit_headshot ? rgba8(255, 220, 60) : grim::kRgbaWhite);
        const Rgba8 hc = fade(h, s.hit_alpha);
        grim::draw2d_line(cx - 8.0f, cy - 8.0f, cx - 4.0f, cy - 4.0f, 1.0f, hc);
        grim::draw2d_line(cx + 8.0f, cy - 8.0f, cx + 4.0f, cy - 4.0f, 1.0f, hc);
        grim::draw2d_line(cx - 8.0f, cy + 8.0f, cx - 4.0f, cy + 4.0f, 1.0f, hc);
        grim::draw2d_line(cx + 8.0f, cy + 8.0f, cx + 4.0f, cy + 4.0f, 1.0f, hc);
    }
}

void draw_damage(const ClientFrame& frame, f32 cw, f32 ch) {
    HudState& s = hs();
    if (s.damage_alpha <= 0.0f) return;
    // Direction of the hit relative to the view: flash the edge it came from.
    grim::Vec3 fwd, right;
    grim::angle_vectors(frame.view_angles, &fwd, &right, nullptr);
    const grim::Vec3 d = s.damage_dir;
    const f32 front = -grim::dot(d, fwd);  // the hit travels along d: it came from -d
    const f32 side = -grim::dot(d, right);
    const Rgba8 base = s.ward_flash ? rgba8(90, 160, 255, 150) : rgba8(220, 20, 20, 150);
    const Rgba8 c = fade(base, s.damage_alpha);
    const f32 t = 10.0f;
    const bool has_dir = grim::length_sq(d) > 1e-6f;
    if (!has_dir || front > 0.5f) grim::draw2d_rect(0.0f, 0.0f, cw, t, c);
    if (!has_dir || front < -0.5f) grim::draw2d_rect(0.0f, ch - t, cw, t, c);
    if (!has_dir || side > 0.5f) grim::draw2d_rect(cw - t, 0.0f, t, ch, c);
    if (!has_dir || side < -0.5f) grim::draw2d_rect(0.0f, 0.0f, t, ch, c);
}

// Screen covers that hiding the HUD does not remove (gameplay, MVP M6): the fog around a camera
// inside a cloud, under the HUD, and a Blind's whiteout over everything.
void draw_fog_cover(f32 cw, f32 ch) {
    const f32 cover = view_fog_cover();
    if (cover > 0.0f) grim::draw2d_rect(0.0f, 0.0f, cw, ch, rgba8(178, 178, 186, static_cast<u8>(cover * 248.0f)));
}

void draw_whiteout(const ClientFrame& frame, f32 cw, f32 ch) {
    if (!frame.has_player || !frame.player.alive) return;
    const f32 time = static_cast<f32>(frame.server_time / grim::kTickSeconds);
    const f32 white = status_blind_whiteout(frame.player.status_end_tick, time);
    if (white > 0.0f) grim::draw2d_rect(0.0f, 0.0f, cw, ch, rgba8(255, 255, 250, static_cast<u8>(white * 255.0f)));
}

void draw_vitals(const ClientFrame& frame, f32 ch) {
    HudState& s = hs();
    const PlayerState& p = frame.player;
    const f32 y = ch - 28.0f;
    char text[32];
    grim::str_format(text, sizeof(text), "%d", static_cast<int>(p.health));
    const Rgba8 hp_color = p.health <= 25 ? rgba8(255, 80, 60) : rgba8(240, 240, 230);
    grim::draw2d_text(s.big, 12.0f, y, "+", rgba8(255, 90, 80), 1.0f, grim::TEXT_SHADOW);
    grim::draw2d_text(s.big, 24.0f, y, text, hp_color, 1.0f, grim::TEXT_SHADOW);
    bar(12.0f, y + 12.0f, 70.0f, 5.0f, static_cast<f32>(p.health) / 100.0f, rgba8(220, 60, 50));
    grim::str_format(text, sizeof(text), "%d%s", static_cast<int>(p.ward), p.has_hood ? " H" : "");
    grim::draw2d_text(s.big, 96.0f, y, "W", rgba8(110, 170, 255), 1.0f, grim::TEXT_SHADOW);
    grim::draw2d_text(s.big, 108.0f, y, text, rgba8(170, 205, 255), 1.0f, grim::TEXT_SHADOW);
    bar(96.0f, y + 12.0f, 70.0f, 5.0f, static_cast<f32>(p.ward) / 100.0f, rgba8(80, 140, 255));
}

// Above the vitals: the statuses that change how the player moves or hurt over time (arsenal-v2
// 3.4), one word each, while they last.
void draw_statuses(const ClientFrame& frame, f32 ch) {
    struct Shown {
        u32 status;
        const char* label;
        Rgba8 color;
    };
    static constexpr Shown kShown[] = {
        {kStatusBurn, "BURNING", {255, 140, 60, 255}},
        {kStatusChill, "CHILLED", {150, 210, 255, 255}},
        {kStatusRime, "RIME", {190, 230, 255, 255}},
        {kStatusGrounded, "GROUNDED", {200, 180, 255, 255}},
    };
    const PlayerState& p = frame.player;
    if (!p.alive) return;
    f32 x = 12.0f;
    for (const Shown& sh : kShown) {
        if (!status_active(p.status_end_tick, sh.status, frame.server_tick)) continue;
        grim::draw2d_text(hs().ui, x, ch - 44.0f, sh.label, sh.color, 1.0f, grim::TEXT_SHADOW);
        x += 64.0f;
    }
}

void draw_item(const ClientFrame& frame, f32 cw, f32 ch) {
    HudState& s = hs();
    const PlayerState& p = frame.player;
    if (p.held_index >= p.inventory_count || p.held_index >= kMaxInventory) return;
    const u16 item_plus_one = p.inventory[p.held_index];
    std::string_view name;
    if (item_plus_one && frame.cs) name = frame.cs->get(kCsItems + item_plus_one);
    if (item_plus_one && frame.items && item_plus_one - 1u < frame.items->count()) {
        name = frame.items->at(item_plus_one - 1u).display_name.view();
    }
    const f32 y = ch - 28.0f;
    char text[96];
    grim::str_format(text, sizeof(text), "%.*s", static_cast<int>(name.size()), name.data());
    text_right(s.ui, cw - 12.0f, y - 16.0f, text, rgba8(230, 220, 190));
    const u32 i = p.held_index;
    grim::str_format(text, sizeof(text), "%u / %u", p.spell.charges[i], p.spell.reserve[i]);
    text_right(s.big, cw - 12.0f, y, text, rgba8(250, 240, 210));
    const u32 tick = frame.server_tick;
    if (p.spell.recharge_end_tick > tick) {
        text_right(s.ui, cw - 12.0f, y + 12.0f, "recharging", rgba8(255, 200, 90));
    } else if (p.item_switch_tick > tick) {
        text_right(s.ui, cw - 12.0f, y + 12.0f, "drawing", rgba8(200, 200, 200));
    } else if (p.spell.heat > 0.01f) {
        bar(cw - 82.0f, y + 14.0f, 70.0f, 4.0f, p.spell.heat, rgba8(255, 140, 40));
    }
}

Rgba8 team_text_color(u8 team) {
    if (team == kTeamCovenant) return rgba8(255, 150, 90);
    if (team == kTeamWardens) return rgba8(120, 180, 255);
    return rgba8(240, 240, 240);
}

// Weapon icon colours by item class (temporary art: a framed tag with the item's initials).
Rgba8 slot_color(ItemSlot slot) {
    switch (slot) {
        case ItemSlot::Primary: return rgba8(200, 120, 255);
        case ItemSlot::Secondary: return rgba8(120, 220, 160);
        case ItemSlot::Melee: return rgba8(220, 220, 220);
        case ItemSlot::Utility: return rgba8(255, 200, 90);
        default: return rgba8(160, 160, 160);
    }
}

void initials(std::string_view weapon, char out[4]) {
    u32 n = 0;
    bool start = true;
    for (char c : weapon) {
        if (c == ' ' || c == '_') {
            start = true;
            continue;
        }
        if (start && n < 3) out[n++] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        start = false;
    }
    if (n == 0) out[n++] = '*';
    out[n] = '\0';
}

// One line, right-aligned: killer [icon] victim.
void draw_kill_line(const KillLine& k, f32 right, f32 y, f32 a) {
    HudState& s = hs();
    const std::string_view icon(k.icon);
    const f32 vw = grim::font_text_width(s.ui, k.victim.view(), 1.0f, 0);
    const f32 iw = grim::font_text_width(s.ui, icon, 1.0f, 0) + 6.0f + (k.headshot ? 6.0f : 0.0f);
    const f32 kw = grim::font_text_width(s.ui, k.killer.view(), 1.0f, 0);
    f32 x = right - vw;
    grim::draw2d_text(s.ui, x, y, k.victim.view(), fade(team_text_color(k.victim_team), a), 1.0f, grim::TEXT_SHADOW);
    x -= iw + 4.0f;
    const Rgba8 ic = slot_color(k.slot);
    grim::draw2d_rect(x, y - 1.0f, iw, 10.0f, fade(rgba8(0, 0, 0, 150), a));
    grim::draw2d_rect_outline(x, y - 1.0f, iw, 10.0f, 1.0f, fade(ic, a));
    grim::draw2d_text(s.ui, x + 3.0f, y, icon, fade(ic, a), 1.0f, 0);
    if (k.headshot) grim::draw2d_rect(x + iw - 6.0f, y + 2.0f, 3.0f, 3.0f, fade(rgba8(255, 220, 60), a));
    x -= kw + 4.0f;
    grim::draw2d_text(s.ui, x, y, k.killer.view(), fade(team_text_color(k.killer_team), a), 1.0f, grim::TEXT_SHADOW);
}

void draw_kill_feed(f32 cw, f32 dt, bool show_fps) {
    HudState& s = hs();
    f32 y = show_fps ? 18.0f : 6.0f;
    for (KillLine& k : s.kills) {
        if (!k.used) continue;
        k.age += dt;
        if (k.age > kKillFeedSeconds) {
            k.used = false;
            continue;
        }
        const f32 a = k.age > kKillFeedSeconds - 1.0f ? kKillFeedSeconds - k.age : 1.0f;
        draw_kill_line(k, cw - 6.0f, y, a);
        y += 12.0f;
    }
}

void draw_net(const HudNet& n, f32 ch) {
    if (!n.show) return;
    HudState& s = hs();
    char line[128];
    f32 y = ch - 120.0f;
    const Rgba8 c = rgba8(200, 255, 200);
    grim::str_format(line, sizeof(line), "ping %.0f ms  jitter %.1f  loss %.1f/%.1f%%  choke %.0f%%",
                     static_cast<f64>(n.ping_ms), static_cast<f64>(n.jitter_ms), static_cast<f64>(n.loss_in),
                     static_cast<f64>(n.loss_out), static_cast<f64>(n.choke));
    grim::draw2d_text(s.ui, 12.0f, y, line, c, 1.0f, grim::TEXT_SHADOW);
    y += 11.0f;
    if (n.level >= 2) {
        grim::str_format(line, sizeof(line), "in %.1f KB/s  out %.1f KB/s  snap %u B  sv %.2f ms",
                         static_cast<f64>(n.in_rate) / 1024.0, static_cast<f64>(n.out_rate) / 1024.0, n.snapshot_bytes,
                         static_cast<f64>(n.server_ms));
        grim::draw2d_text(s.ui, 12.0f, y, line, c, 1.0f, grim::TEXT_SHADOW);
        y += 11.0f;
    }
    if (n.level >= 3) {
        grim::str_format(line, sizeof(line), "pred err %llu (last %.2f u)  lead %.2f t  interp %.0f ms%s",
                         static_cast<unsigned long long>(n.prediction_errors), static_cast<f64>(n.last_error),
                         static_cast<f64>(n.lead_ticks), static_cast<f64>(n.interp_ms),
                         n.extrapolating ? "  EXTRAP" : "");
        grim::draw2d_text(s.ui, 12.0f, y, line, c, 1.0f, grim::TEXT_SHADOW);
    }
}

}  // namespace

grim::FontHandle hud_font_ui() { return hs().ui; }
grim::FontHandle hud_font_big() { return hs().big; }
void hud_text(grim::FontHandle font, f32 x, f32 y, std::string_view text, grim::Rgba8 color, f32 scale) {
    grim::draw2d_text(font, x, y, text, color, scale, grim::TEXT_COLOR_CODES | grim::TEXT_SHADOW);
}
void hud_text_right(grim::FontHandle font, f32 right, f32 y, std::string_view text, grim::Rgba8 color, f32 scale) {
    text_right(font, right, y, text, color, scale);
}
void hud_text_center(grim::FontHandle font, f32 cx, f32 y, std::string_view text, grim::Rgba8 color, f32 scale) {
    text_center(font, cx, y, text, color, scale);
}
void hud_bar(f32 x, f32 y, f32 w, f32 h, f32 frac, grim::Rgba8 fill) { bar(x, y, w, h, frac, fill); }
grim::Rgba8 hud_team_color(u8 team) { return team_text_color(team); }

void hud_init(grim::FontHandle ui_font, grim::FontHandle hud_font) {
    HudState& s = hs();
    s.ui = ui_font;
    s.big = hud_font.valid() ? hud_font : ui_font;
    hud_reset();
}

void hud_reset() {
    HudState& s = hs();
    s.damage_alpha = 0.0f;
    s.hit_alpha = 0.0f;
    for (KillLine& k : s.kills) k.used = false;
    s.center_time = 0.0f;
    hud_sunder_reset();
}

void hud_damage_taken(f32 damage, grim::Vec3 direction, bool ward_hit, bool ward_broke) {
    HudState& s = hs();
    s.damage_alpha = grim::clamp(0.35f + damage / 60.0f, 0.35f, 1.0f);
    s.damage_dir = grim::length_sq(direction) > 1e-6f ? grim::normalize(direction) : grim::Vec3();
    s.ward_flash = ward_hit && !ward_broke;
}

void hud_hit_confirmed(bool headshot, bool killed) {
    HudState& s = hs();
    s.hit_alpha = 1.0f;
    s.hit_headshot = headshot;
    s.hit_kill = killed;
}

void hud_kill_message(const KillFeedEntry& entry) {
    HudState& s = hs();
    // Oldest slot first when full.
    KillLine* slot = nullptr;
    for (KillLine& k : s.kills) {
        if (!k.used) {
            slot = &k;
            break;
        }
        if (!slot || k.age > slot->age) slot = &k;
    }
    slot->used = true;
    slot->age = 0.0f;
    slot->killer.assign(entry.killer.substr(0, 31));
    slot->victim.assign(entry.victim.substr(0, 31));
    initials(entry.weapon, slot->icon);
    slot->killer_team = entry.killer_team;
    slot->victim_team = entry.victim_team;
    slot->slot = entry.weapon_slot;
    slot->headshot = entry.headshot;
}

void hud_center_message(std::string_view text, f32 seconds) {
    HudState& s = hs();
    s.center.assign(text);
    s.center_time = seconds;
}

void hud_draw(const ClientFrame& frame, const HudNet& net, i32 width, i32 height, f64 smoothed_ms, f32 dt,
              std::string_view status_line) {
    HudState& s = hs();
    // Feedback timers run even with the HUD hidden.
    s.damage_alpha = grim::max(0.0f, s.damage_alpha - dt * 1.5f);
    s.hit_alpha = grim::max(0.0f, s.hit_alpha - dt * 4.0f);
    s.center_time = grim::max(0.0f, s.center_time - dt);
    if (width <= 0 || height <= 0) return;
    const i32 k = hud_canvas_scale(width, height, cl_hud_scale.i());
    grim::draw2d_set_canvas(width / k, height / k, grim::Draw2DMode::IntegerScaled);
    const grim::Vec2 canvas = grim::draw2d_canvas_size();
    const f32 cw = canvas.x;
    const f32 ch = canvas.y;
    draw_fog_cover(cw, ch);
    if (!cl_drawhud.b()) {
        draw_whiteout(frame, cw, ch);
        grim::draw2d_set_canvas_native();
        return;
    }
    const f32 cx = std::floor(cw * 0.5f) + 0.5f;
    const f32 cy = std::floor(ch * 0.5f) + 0.5f;

    SunderHud mode;
    const bool sunder = cl_frame_sunder_hud(frame, &mode);
    if (frame.has_player) {
        const PlayerState& p = frame.player;
        draw_damage(frame, cw, ch);
        draw_crosshair(cx, cy, p.alive != 0);
        draw_vitals(frame, ch);
        draw_statuses(frame, ch);
        draw_item(frame, cw, ch);
        hud_archetype_draw(frame, cw, ch, dt);
        if (cl_showspeed.b()) {
            char text[32];
            grim::str_format(text, sizeof(text), "%.0f", static_cast<f64>(grim::length2d(frame.player_velocity)));
            text_center(s.ui, cx, cy + 24.0f, text, rgba8(255, 255, 255, 200));
        }
        if (!p.alive && !sunder) {
            char text[64];
            const u32 now = frame.server_tick;
            if (p.respawn_tick > now) {
                grim::str_format(text, sizeof(text), "You are dead. Respawn in %.1f s",
                                 static_cast<f64>(p.respawn_tick - now) * grim::kTickSeconds);
            } else {
                grim::str_format(text, sizeof(text), "You are dead.");
            }
            text_center(s.big, cx, cy - 40.0f, text, rgba8(255, 110, 90));
        }
    }
    if (s.center_time > 0.0f) text_center(s.big, cx, ch * 0.3f, s.center.view(), fade(grim::kRgbaWhite, s.center_time));
    const bool show_fps = cl_showfps.b();
    if (show_fps) {
        char text[32];
        grim::str_format(text, sizeof(text), "%.0f fps", smoothed_ms > 0.0 ? 1000.0 / smoothed_ms : 0.0);
        text_right(s.ui, cw - 6.0f, 4.0f, text, rgba8(255, 255, 255, 180));
    }
    draw_kill_feed(cw, dt, show_fps);
    if (sunder) {
        hud_sunder_draw(frame, mode, cw, ch, dt);
        buymenu_draw(frame, ch, static_cast<f32>(width) / cw);
    } else {
        buymenu_close();
        hud_scoreboard_draw(frame, nullptr, cw, ch);
    }
    draw_net(net, ch);
    if (!status_line.empty()) {
        grim::draw2d_text(s.ui, 6.0f, 4.0f, status_line, rgba8(255, 230, 160), 1.0f,
                          grim::TEXT_COLOR_CODES | grim::TEXT_SHADOW);
    }
    draw_whiteout(frame, cw, ch);
    grim::draw2d_set_canvas_native();
}

std::string_view cl_player_name(const ConfigStrings& cs, u32 slot) { return cl_player_field(cs, slot, 0); }

std::string_view cl_player_field(const ConfigStrings& cs, u32 slot, u32 index) {
    if (slot >= kMaxPlayers) return {};
    std::string_view entry = cs.get(kCsPlayers + slot);  // "name\team\flags[\kills\...]"
    for (u32 i = 0; i < index; ++i) {
        const usize sep = entry.find('\\');
        if (sep == std::string_view::npos) return {};
        entry.remove_prefix(sep + 1);
    }
    const usize end = entry.find('\\');
    return end == std::string_view::npos ? entry : entry.substr(0, end);
}

u32 cl_player_field_u32(const ConfigStrings& cs, u32 slot, u32 index) {
    u32 n = 0;
    for (char c : cl_player_field(cs, slot, index)) {
        if (c < '0' || c > '9') break;
        n = n * 10u + static_cast<u32>(c - '0');
    }
    return n;
}

i32 hud_canvas_scale(i32 width, i32 height, i32 setting) {
    const i32 fit = grim::max(1, grim::min(width / kCanvasW, height / kCanvasH));
    return setting > 0 ? grim::min(setting, fit) : fit;
}

u8 cl_player_team(const ConfigStrings& cs, u32 slot) {
    const std::string_view t = cl_player_field(cs, slot, 1);
    if (t == "covenant") return kTeamCovenant;
    if (t == "wardens") return kTeamWardens;
    return kTeamNone;
}

}  // namespace game

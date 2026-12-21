// The match-end screen's table (see cl_menu.h): built once from the player
// config strings ("name\team\flags\kills\deaths\assists\gold\mvps\alive")
// and the mode state when a Sunder match ends, then drawn from the copy.
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "game/client/cl_local.h"
#include "game/client/cl_menu.h"
#include "game/client/cl_team_colors.h"

namespace game {

namespace {

using grim::Rgba8;
using grim::rgba8;

constexpr u32 kFieldFlags = 2, kFieldKills = 3, kFieldDeaths = 4, kFieldAssists = 5, kFieldMvps = 7;

// Team order of the table, then most kills first (insertion sort: at most 32 rows).
bool before(const MatchEndPlayer& a, const MatchEndPlayer& b) {
    if (a.team != b.team) return a.team == kTeamCovenant || (a.team == kTeamWardens && b.team == kTeamNone);
    return a.kills > b.kills;
}

const char* team_title(u8 team) {
    if (team == kTeamCovenant) return "Covenant";
    if (team == kTeamWardens) return "Wardens";
    return "Players";
}

// One team's rows; returns the y below them.
f32 draw_team(const MatchEndTable& t, u8 team, f32 x, f32 y, f32 w) {
    const grim::FontHandle font = menu_config().ui_font;
    const Rgba8 head = rgba8(200, 200, 200);
    hud_text(font, x, y, team_title(team), team_ui_color(team), kMenuTextScale);
    constexpr const char* kColumns[] = {"K", "D", "A", "MVP"};
    for (u32 c = 0; c < 4; ++c)
        hud_text_right(font, x + w - 120.0f + 40.0f * static_cast<f32>(c), y, kColumns[c], head, kMenuTextScale);
    y += 14.0f;
    for (u32 i = 0; i < t.count; ++i) {
        const MatchEndPlayer& p = t.players[i];
        if (p.team != team) continue;
        const Rgba8 c = p.local ? rgba8(255, 240, 160) : rgba8(235, 235, 235);
        if (p.local) grim::draw2d_rect(x - 2.0f, y - 1.0f, w + 4.0f, 13.0f, rgba8(255, 255, 255, 30));
        char text[48];
        grim::str_format(text, sizeof(text), "%s%s", p.name.c_str(), p.bot ? " (bot)" : "");
        hud_text(font, x, y, text, c, kMenuTextScale);
        const u32 values[4] = {p.kills, p.deaths, p.assists, p.mvps};
        for (u32 v = 0; v < 4; ++v) {
            grim::str_format(text, sizeof(text), "%u", values[v]);
            hud_text_right(font, x + w - 120.0f + 40.0f * static_cast<f32>(v), y, text, c, kMenuTextScale);
        }
        y += 13.0f;
    }
    return y;
}

}  // namespace

void match_end_build(const ConfigStrings& cs, const SunderHud& hud, i32 local_slot, MatchEndTable* out) {
    *out = MatchEndTable{};
    out->winner = hud.match_winner;
    for (u32 t = 0; t < kTeamCount; ++t) out->score[t] = hud.score[t];
    out->rounds = hud.round_number;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const std::string_view name = cl_player_name(cs, slot);
        if (name.empty()) continue;
        MatchEndPlayer p;
        p.name.assign(name.substr(0, decltype(p.name)::capacity()));
        p.team = cl_player_team(cs, slot);
        p.bot = cl_player_field(cs, slot, kFieldFlags) == "1";
        p.local = local_slot >= 0 && static_cast<u32>(local_slot) == slot;
        p.kills = cl_player_field_u32(cs, slot, kFieldKills);
        p.deaths = cl_player_field_u32(cs, slot, kFieldDeaths);
        p.assists = cl_player_field_u32(cs, slot, kFieldAssists);
        p.mvps = cl_player_field_u32(cs, slot, kFieldMvps);
        u32 at = out->count++;
        for (; at > 0 && before(p, out->players[at - 1]); --at) out->players[at] = out->players[at - 1];
        out->players[at] = p;
    }
}

void match_end_draw(const MatchEndTable& t, f32 x, f32 y, f32 w) {
    const MenuConfig& config = menu_config();
    u32 per_team[kTeamCount] = {};
    for (u32 i = 0; i < t.count; ++i) ++per_team[t.players[i].team < kTeamCount ? t.players[i].team : 0];
    const u32 rows = grim::max(per_team[kTeamCovenant], per_team[kTeamWardens]);
    const f32 h = 44.0f + 14.0f + 13.0f * static_cast<f32>(rows) + 8.0f;
    grim::draw2d_rect(x - 10.0f, y - 10.0f, w + 20.0f, h + 10.0f, rgba8(12, 12, 16, 240));
    grim::draw2d_rect_outline(x - 10.0f, y - 10.0f, w + 20.0f, h + 10.0f, 1.0f, rgba8(200, 180, 120, 150));
    char text[96];
    Rgba8 color = rgba8(250, 245, 230);
    if (t.winner == kTeamNone) {
        grim::str_format(text, sizeof(text), "DRAW");
    } else {
        grim::str_format(text, sizeof(text), "%s WIN THE MATCH", t.winner == kTeamCovenant ? "COVENANT" : "WARDENS");
        color = team_ui_color(t.winner);
    }
    hud_text_center(config.big_font, x + w * 0.5f, y, text, color, 2.0f);
    grim::str_format(text, sizeof(text), "Covenant %u - %u Wardens   (%u rounds)", t.score[kTeamCovenant],
                     t.score[kTeamWardens], t.rounds);
    hud_text_center(config.ui_font, x + w * 0.5f, y + 22.0f, text, rgba8(230, 225, 210), kMenuTextScale);
    const f32 half = (w - 16.0f) * 0.5f;
    draw_team(t, kTeamCovenant, x, y + 44.0f, half);
    draw_team(t, kTeamWardens, x + half + 16.0f, y + 44.0f, half);
}

}  // namespace game

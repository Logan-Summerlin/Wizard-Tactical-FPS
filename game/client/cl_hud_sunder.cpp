// HUD v1 of Sunder (PROJECT_PLAN 13.1; MVP M3; see cl_local.h): what the
// mode adds to the common HUD (cl_hud.cpp).
//
//   top centre    score, round, the phase timer or the Rift status
//   top left      the radar (cl_radar.cpp)
//   bottom left   gold above health and ward, reward flashes
//   bottom right  the item slots (key, name, charges) above the held item
//   centre        plant and Seal progress, banners (round end, halftime,
//                 overtime, match end), hints (buy, the seed), spectating
//   Tab           the scoreboard
//
// The state comes from the kCsModeState config string (SunderHud): the
// server writes it on changes and the client counts the timers down from
// the snapshot tick. Nothing allocates.
#include <cmath>

#include "engine/core/fixed_string.h"
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"

namespace game {

namespace {

using grim::Rgba8;
using grim::rgba8;

constexpr f32 kRewardFlashSeconds = 2.0f;

struct ModeHudState {
    i32 reward = 0;  // gold of the last reward (flash)
    f32 reward_time = 0.0f;
    f32 time = 0.0f;  // pulses
};

ModeHudState& ms() {
    static ModeHudState s;
    return s;
}

const char* team_title(u8 team) {
    if (team == kTeamCovenant) return "COVENANT";
    if (team == kTeamWardens) return "WARDENS";
    return "NOBODY";
}

u32 ticks_left(u32 end_tick, u32 now) { return end_tick > now ? end_tick - now : 0u; }

void format_clock(char* out, usize capacity, u32 ticks) {
    const u32 seconds = (ticks + grim::kTickRate - 1u) / grim::kTickRate;
    grim::str_format(out, capacity, "%u:%02u", seconds / 60u, seconds % 60u);
}

const char* reason_text(RoundEndReason reason) {
    switch (reason) {
        case RoundEndReason::Elimination: return "Enemies eliminated";
        case RoundEndReason::Time: return "The Covenant ran out of time";
        case RoundEndReason::Eruption: return "The Rift erupted";
        case RoundEndReason::Seal: return "The Rift is sealed";
        default: return "";
    }
}

// Top centre: Covenant score, the clock, Wardens score; the round below.
void draw_score(const ClientFrame& f, const SunderHud& h, f32 cx) {
    const u32 now = f.server_tick;
    char clock[32] = "";
    Rgba8 clock_color = rgba8(250, 245, 230);
    const char* label = "";
    switch (h.phase) {
        case MatchPhase::Warmup:
            label = "WARMUP";
            if (h.phase_end_tick) format_clock(clock, sizeof(clock), ticks_left(h.phase_end_tick, now));
            break;
        case MatchPhase::Countdown:
            label = "MATCH STARTS";
            format_clock(clock, sizeof(clock), ticks_left(h.phase_end_tick, now));
            break;
        case MatchPhase::FreezeTime:
            label = "BUY";
            format_clock(clock, sizeof(clock), ticks_left(h.phase_end_tick, now));
            break;
        case MatchPhase::Live: format_clock(clock, sizeof(clock), ticks_left(h.live_end_tick, now)); break;
        case MatchPhase::RiftPlanted: {
            const f32 pulse = 0.6f + 0.4f * std::fabs(std::sin(ms().time * 4.0f));
            clock_color = rgba8(255, static_cast<u8>(90 * pulse), 255);
            if (h.rift_timer_hud) {
                format_clock(clock, sizeof(clock), ticks_left(h.rift_end_tick, now));
            } else {
                grim::str_format(clock, sizeof(clock), "RIFT %c", h.rift_site ? h.rift_site : '?');
            }
            break;
        }
        default: format_clock(clock, sizeof(clock), ticks_left(h.phase_end_tick, now)); break;
    }
    const grim::FontHandle big = hud_font_big();
    const grim::FontHandle ui = hud_font_ui();
    grim::draw2d_rect(cx - 70.0f, 2.0f, 140.0f, 26.0f, rgba8(0, 0, 0, 120));
    char text[16];
    grim::str_format(text, sizeof(text), "%u", h.score[kTeamCovenant]);
    hud_text_right(big, cx - 30.0f, 6.0f, text, hud_team_color(kTeamCovenant));
    grim::str_format(text, sizeof(text), "%u", h.score[kTeamWardens]);
    hud_text(big, cx + 30.0f, 6.0f, text, hud_team_color(kTeamWardens));
    hud_text_center(big, cx, 6.0f, clock, clock_color);
    char round[48];
    if (h.round_number > 0) {
        grim::str_format(round, sizeof(round), "%s%sRound %u/%u%s", label, label[0] ? "  " : "", h.round_number,
                         h.max_rounds, h.overtime_index ? "  OT" : "");
    } else {
        grim::str_format(round, sizeof(round), "%s", label);
    }
    hud_text_center(ui, cx, 19.0f, round, rgba8(220, 215, 200));
}

// Bottom left, above health and ward: gold and the last reward.
void draw_gold(const ClientFrame& f, f32 ch, f32 dt) {
    ModeHudState& s = ms();
    char text[32];
    grim::str_format(text, sizeof(text), "$ %u", f.player.gold);
    const f32 y = ch - 44.0f;
    hud_text(hud_font_big(), 12.0f, y, text, rgba8(140, 230, 120));
    if (f.player.mode_flags & kModeCanBuy) hud_text(hud_font_ui(), 72.0f, y + 2.0f, "[B] buy", rgba8(200, 230, 190));
    if (s.reward_time > 0.0f) {
        s.reward_time = grim::max(0.0f, s.reward_time - dt);
        grim::str_format(text, sizeof(text), "%+d", s.reward);
        const u8 a = static_cast<u8>(grim::clamp(s.reward_time / kRewardFlashSeconds, 0.0f, 1.0f) * 255.0f);
        const Rgba8 c = s.reward >= 0 ? rgba8(160, 255, 140, a) : rgba8(255, 110, 90, a);
        hud_text(hud_font_ui(), 12.0f, y - 11.0f, text, c);
    }
}

// The key that selects an item class (cl_input.cpp: slot1..slot5).
char slot_key(ItemSlot slot) {
    switch (slot) {
        case ItemSlot::Primary: return '1';
        case ItemSlot::Secondary: return '2';
        case ItemSlot::Melee: return '3';
        case ItemSlot::Utility: return '4';
        case ItemSlot::Objective: return '5';
        default: return ' ';
    }
}

// Bottom right, above the held item: every carried item with its key; the held one bright.
void draw_slots(const ClientFrame& f, f32 cw, f32 ch) {
    const PlayerState& p = f.player;
    if (!f.items || !p.alive) return;
    f32 y = ch - 58.0f - 11.0f * static_cast<f32>(p.inventory_count);
    for (u32 i = 0; i < p.inventory_count && i < kMaxInventory; ++i) {
        const u16 item = p.inventory[i];
        if (!item || item - 1u >= f.items->count()) continue;
        const ItemDef& def = f.items->at(item - 1u);
        char text[64];
        if (def.slot == ItemSlot::Utility) {
            grim::str_format(text, sizeof(text), "%s x%u  [%c]", def.display_name.c_str(), p.spell.charges[i],
                             slot_key(def.slot));
        } else {
            grim::str_format(text, sizeof(text), "%s  [%c]", def.display_name.c_str(), slot_key(def.slot));
        }
        const bool held = i == p.held_index;
        const Rgba8 c = def.slot == ItemSlot::Objective ? rgba8(220, 140, 255)
                                                        : (held ? rgba8(255, 245, 200) : rgba8(170, 165, 150, 200));
        hud_text_right(hud_font_ui(), cw - 12.0f, y, text, c);
        y += 11.0f;
    }
    // Equipment that is not held: the Sealing Sigil.
    if (p.mode_flags & kModeHasSigil)
        hud_text_right(hud_font_ui(), cw - 12.0f, y, "Sealing Sigil", rgba8(150, 200, 255));
}

// Centre: the plant and Seal bars for the channelling side.
void draw_channels(const ClientFrame& f, const SunderHud& h, f32 cx, f32 cy) {
    const u8 team = f.player.team;
    const u32 me = f.player.slot + 1u;
    char text[64];
    if (h.planter && team == kTeamCovenant && h.plant_ticks) {
        const f32 frac = static_cast<f32>(f.server_tick - grim::min(f.server_tick, h.plant_start_tick)) /
                         static_cast<f32>(h.plant_ticks);
        grim::str_format(text, sizeof(text), h.planter == me ? "Planting the Rift Seed" : "%.*s is planting",
                         static_cast<int>(cl_player_name(*f.cs, h.planter - 1u).size()),
                         cl_player_name(*f.cs, h.planter - 1u).data());
        hud_text_center(hud_font_ui(), cx, cy + 30.0f, text, rgba8(255, 170, 120));
        hud_bar(cx - 60.0f, cy + 42.0f, 120.0f, 6.0f, frac, rgba8(255, 120, 60));
    }
    const u32 progress = sunder_hud_seal_progress(h, f.server_tick);
    if ((h.sealer || progress > 0) && team == kTeamWardens && h.seal_total &&
        (h.phase == MatchPhase::RiftPlanted || h.sealer)) {
        if (h.sealer) {
            grim::str_format(text, sizeof(text), h.sealer == me ? "Sealing the Rift" : "%.*s is sealing",
                             static_cast<int>(cl_player_name(*f.cs, h.sealer - 1u).size()),
                             cl_player_name(*f.cs, h.sealer - 1u).data());
        } else {
            grim::str_format(text, sizeof(text), "Seal %u%%", progress * 100u / h.seal_total);
        }
        hud_text_center(hud_font_ui(), cx, cy + 30.0f, text, rgba8(140, 200, 255));
        hud_bar(cx - 60.0f, cy + 42.0f, 120.0f, 6.0f, static_cast<f32>(progress) / static_cast<f32>(h.seal_total),
                rgba8(90, 160, 255));
        grim::draw2d_rect(cx - 0.5f, cy + 41.0f, 1.0f, 8.0f, rgba8(255, 255, 255, 200));  // the 50% checkpoint
    }
}

// Centre, upper third: what the phase means.
void draw_banner(const SunderHud& h, f32 cx, f32 ch) {
    char line1[64] = "";
    char line2[64] = "";
    Rgba8 c = rgba8(250, 245, 230);
    switch (h.phase) {
        case MatchPhase::RoundEnd:
            grim::str_format(line1, sizeof(line1), "%s WIN THE ROUND", team_title(h.winner));
            grim::str_format(line2, sizeof(line2), "%s", reason_text(h.result));
            c = hud_team_color(h.winner);
            break;
        case MatchPhase::Halftime:
            grim::str_format(line1, sizeof(line1), "HALFTIME");
            grim::str_format(line2, sizeof(line2), "The sides switch");
            break;
        case MatchPhase::OvertimeIntro:
            grim::str_format(line1, sizeof(line1), "OVERTIME %u", h.overtime_index + 1u);
            grim::str_format(line2, sizeof(line2), "%u-%u", h.score[kTeamCovenant], h.score[kTeamWardens]);
            break;
        case MatchPhase::MatchEnd:
            if (h.match_winner == kTeamNone) {
                grim::str_format(line1, sizeof(line1), "DRAW");
            } else {
                grim::str_format(line1, sizeof(line1), "%s WIN THE MATCH", team_title(h.match_winner));
                c = hud_team_color(h.match_winner);
            }
            grim::str_format(line2, sizeof(line2), "Covenant %u - %u Wardens", h.score[kTeamCovenant],
                             h.score[kTeamWardens]);
            break;
        case MatchPhase::Warmup: grim::str_format(line1, sizeof(line1), "WARMUP"); break;
        default: return;
    }
    hud_text_center(hud_font_big(), cx, ch * 0.26f, line1, c);
    if (line2[0]) hud_text_center(hud_font_ui(), cx, ch * 0.26f + 14.0f, line2, rgba8(230, 225, 210));
}

// Bottom centre: the seed carrier's hint, or who is being spectated.
void draw_hints(const ClientFrame& f, f32 cx, f32 ch) {
    const PlayerState& p = f.player;
    if (!p.alive) {
        char text[80];
        if (f.spectated && f.cs) {
            const std::string_view name = cl_player_name(*f.cs, f.spectated - 1u);
            grim::str_format(text, sizeof(text), "Spectating %.*s  (click: next teammate)",
                             static_cast<int>(name.size()), name.data());
        } else {
            grim::str_format(text, sizeof(text), "You are dead. You play again next round.");
        }
        hud_text_center(hud_font_ui(), cx, ch - 70.0f, text, rgba8(255, 200, 170));
        return;
    }
    if (!f.items) return;
    for (u32 i = 0; i < p.inventory_count && i < kMaxInventory; ++i) {
        const u16 item = p.inventory[i];
        if (item && item - 1u < f.items->count() && f.items->at(item - 1u).slot == ItemSlot::Objective) {
            hud_text_center(hud_font_ui(), cx, ch - 70.0f, "You carry the Rift Seed: hold [E] at a Nexus to plant",
                            rgba8(220, 160, 255));
            return;
        }
    }
}

}  // namespace

void hud_sunder_reset() { ms() = ModeHudState{}; }

void hud_sunder_event(const ClientFrame& f, const GameEvent& e) {
    const bool own = f.own_entity != 0 && e.entity.index() == f.own_entity;
    const u8 team = f.has_player ? f.player.team : static_cast<u8>(kTeamNone);
    char text[96];
    switch (static_cast<ModeEventKind>(e.flags)) {
        case ModeEventKind::Reward:
            if (own) {
                ms().reward = e.iparam;
                ms().reward_time = kRewardFlashSeconds;
            }
            break;
        case ModeEventKind::RoundLive: hud_center_message("Go!", 1.5f); break;
        case ModeEventKind::Planted:
            grim::str_format(text, sizeof(text), "The Rift Seed is planted at Nexus %c", e.iparam ? e.iparam : 'A');
            hud_center_message(text, 3.0f);
            break;
        case ModeEventKind::Sealed: hud_center_message("The Rift is sealed", 3.0f); break;
        case ModeEventKind::BuyRefused:
            if (own) hud_center_message(buy_refusal_text(static_cast<BuyRefusal>(e.iparam)), 2.0f);
            break;
        case ModeEventKind::SeedTaken:
            if (own) hud_center_message("You have the Rift Seed", 2.5f);
            break;
        case ModeEventKind::SeedDropped:
            if (team == kTeamCovenant) hud_center_message("The Rift Seed was dropped", 2.5f);
            break;
        case ModeEventKind::SeedReturned:
            if (team == kTeamCovenant) hud_center_message("The Rift Seed returned to safety", 2.5f);
            break;
        case ModeEventKind::SealStart:
            if (team == kTeamCovenant) hud_center_message("The Wardens are sealing the Rift!", 2.0f);
            break;
        default: break;
    }
}

void hud_sunder_draw(const ClientFrame& frame, const SunderHud& hud, f32 cw, f32 ch, f32 dt) {
    ModeHudState& s = ms();
    s.time += dt;
    const f32 cx = std::floor(cw * 0.5f) + 0.5f;
    const f32 cy = std::floor(ch * 0.5f) + 0.5f;
    draw_score(frame, hud, cx);
    draw_banner(hud, cx, ch);
    if (frame.has_player) {
        draw_gold(frame, ch, dt);
        draw_slots(frame, cw, ch);
        draw_channels(frame, hud, cx, cy);
        draw_hints(frame, cx, ch);
    }
    radar_draw(frame, 6.0f, 16.0f, 88.0f);
    hud_scoreboard_draw(frame, &hud, cw, ch);
}

// ---- Scoreboard ---------------------------------------------------------------------------------

namespace {

struct ScoreRow {
    u32 slot = 0;
    u32 kills = 0;
};

u32 field_u32(const ConfigStrings& cs, u32 slot, u32 index) {
    const std::string_view v = cl_player_field(cs, slot, index);
    u32 n = 0;
    for (char c : v) {
        if (c < '0' || c > '9') break;
        n = n * 10u + static_cast<u32>(c - '0');
    }
    return n;
}

// One team's table: name, kills, deaths, assists, gold (own team only), MVPs.
f32 draw_team_table(const ClientFrame& f, u8 team, f32 x, f32 y, f32 w, bool show_gold, bool sunder) {
    const ConfigStrings& cs = *f.cs;
    ScoreRow rows[kMaxPlayers];
    u32 n = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (cl_player_name(cs, slot).empty() || cl_player_team(cs, slot) != team) continue;
        rows[n++] = ScoreRow{slot, field_u32(cs, slot, 3)};
    }
    // Most kills first (insertion sort: at most 32 rows).
    for (u32 i = 1; i < n; ++i) {
        for (u32 j = i; j > 0 && rows[j].kills > rows[j - 1].kills; --j) {
            const ScoreRow t = rows[j];
            rows[j] = rows[j - 1];
            rows[j - 1] = t;
        }
    }
    const grim::FontHandle ui = hud_font_ui();
    hud_text(ui, x, y, team == kTeamNone ? "PLAYERS" : team_title(team), hud_team_color(team));
    if (sunder) {
        hud_text_right(ui, x + w - 150.0f, y, "K", rgba8(200, 200, 200));
        hud_text_right(ui, x + w - 125.0f, y, "D", rgba8(200, 200, 200));
        hud_text_right(ui, x + w - 100.0f, y, "A", rgba8(200, 200, 200));
        hud_text_right(ui, x + w - 45.0f, y, "$", rgba8(200, 200, 200));
        hud_text_right(ui, x + w - 4.0f, y, "MVP", rgba8(200, 200, 200));
    }
    y += 12.0f;
    for (u32 i = 0; i < n; ++i) {
        const u32 slot = rows[i].slot;
        const bool alive = !sunder || field_u32(cs, slot, 8) != 0;
        const bool me = f.has_player && f.player.slot == slot;
        const Rgba8 c = !alive ? rgba8(140, 140, 140) : (me ? rgba8(255, 240, 160) : rgba8(235, 235, 235));
        if (me) grim::draw2d_rect(x - 2.0f, y - 1.0f, w + 4.0f, 11.0f, rgba8(255, 255, 255, 30));
        const std::string_view name = cl_player_name(cs, slot);
        char text[48];
        grim::str_format(text, sizeof(text), "%.*s%s", static_cast<int>(name.size()), name.data(),
                         cl_player_field(cs, slot, 2) == "1" ? " (bot)" : "");
        hud_text(ui, x, y, text, c);
        if (sunder) {
            for (u32 col = 0; col < 3; ++col) {
                grim::str_format(text, sizeof(text), "%u", field_u32(cs, slot, 3 + col));
                hud_text_right(ui, x + w - 150.0f + 25.0f * static_cast<f32>(col), y, text, c);
            }
            if (show_gold) {
                grim::str_format(text, sizeof(text), "%u", field_u32(cs, slot, 6));
                hud_text_right(ui, x + w - 45.0f, y, text, rgba8(140, 230, 120));
            }
            grim::str_format(text, sizeof(text), "%u", field_u32(cs, slot, 7));
            hud_text_right(ui, x + w - 4.0f, y, text, c);
        }
        y += 11.0f;
    }
    return y;
}

}  // namespace

void hud_scoreboard_draw(const ClientFrame& frame, const SunderHud* hud, f32 cw, f32 ch) {
    if (!cl_button_down(kClShowScores) || !frame.cs) return;
    const f32 w = grim::min(560.0f, cw - 40.0f);
    const f32 x = std::floor((cw - w) * 0.5f);
    const f32 y = 40.0f;
    grim::draw2d_rect(x - 8.0f, y - 8.0f, w + 16.0f, ch - 2.0f * y + 16.0f, rgba8(10, 10, 14, 200));
    const u8 mine = frame.has_player ? frame.player.team : static_cast<u8>(kTeamNone);
    if (!hud) {
        draw_team_table(frame, kTeamNone, x, y, w, false, false);
        return;
    }
    char title[96];
    grim::str_format(title, sizeof(title), "Covenant %u - %u Wardens   round %u/%u", hud->score[kTeamCovenant],
                     hud->score[kTeamWardens], hud->round_number, hud->max_rounds);
    hud_text_center(hud_font_ui(), x + w * 0.5f, y, title, rgba8(250, 240, 210));
    const f32 half = std::floor((w - 16.0f) * 0.5f);
    draw_team_table(frame, kTeamCovenant, x, y + 16.0f, half, mine == kTeamCovenant, true);
    draw_team_table(frame, kTeamWardens, x + half + 16.0f, y + 16.0f, half, mine == kTeamWardens, true);
}

}  // namespace game

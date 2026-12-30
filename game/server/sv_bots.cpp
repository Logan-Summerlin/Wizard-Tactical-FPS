// Bot population of the server host: `bot_difficulty`, the `mp_bots` team filling, `bot_fill`, and a bot giving up its
// place to a joining human. The world knows nothing about this: the host adds and removes bot players between ticks
// like `bot_add` / `bot_kick` do, so demos record the changes.
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/server/bot_director.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_main.h"

namespace game {

grim::Cvar bot_difficulty("bot_difficulty", "1", grim::CVAR_SERVER | grim::CVAR_ARCHIVE,
                          "Skill of bots added from now on: 0 easy, 1 normal, 2 hard (bots.gdf)", 0.0f, 2.0f);

grim::Cvar bot_debug("bot_debug", "-1", grim::CVAR_SERVER,
                     "Logs the state of the Sunder bot in this slot twice a second (-1 = off, 64 = every bot)", -1.0f,
                     static_cast<f32>(kBotDebugAll));

namespace {

grim::Cvar mp_bots("mp_bots", "0", grim::CVAR_SERVER,
                   "Sunder: keep both teams filled with bots to mp_team_size; a joining human takes a bot's place",
                   0.0f, 1.0f);
grim::Cvar mp_team_size("mp_team_size", "5", grim::CVAR_SERVER, "Sunder: players per team that mp_bots fills to", 1.0f,
                        static_cast<f32>(kMaxPlayers) * 0.5f);

u32 team_count(const GameWorld& w, u8 team, bool bots_only) {
    u32 n = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = w.player(s);
        if (p && p->team == team && (!bots_only || p->bot)) ++n;
    }
    return n;
}

// The bot of `team` that joined last (the highest slot), or -1.
i32 last_bot_of(const GameWorld& w, u8 team) {
    for (u32 s = kMaxPlayers; s-- > 0;) {
        const PlayerComponent* p = w.player(s);
        if (p && p->bot && p->team == team && sv_bot(s)) return static_cast<i32>(s);
    }
    return -1;
}

// Adds bots to `team` until it has `size` players or the server is full. Returns the number added.
u32 fill_team(GameWorld& w, u8 team, u32 size) {
    static bool s_warned = false;  // the teams are filled every tick
    u32 added = 0;
    while (team_count(w, team, false) < size) {
        if (w.player_count() >= static_cast<u32>(sv_maxplayers.i())) {
            if (!s_warned) {
                grim::log_warn("bots: sv_maxplayers %d leaves no room for two teams of %u", sv_maxplayers.i(), size);
            }
            s_warned = true;
            break;
        }
        if (sv_add_bot(sv_next_bot_name(), sv_default_bot_behavior(), team) < 0) break;
        ++added;
    }
    return added;
}

void cmd_bot_fill(const grim::CmdArgs&) {
    GameWorld* w = sv_world();
    if (!w || !game_rules_sunder(w->rules())) {
        grim::log_warn("bot_fill: needs a running Sunder map (mp_mode sunder)");
        return;
    }
    const u32 size = static_cast<u32>(mp_team_size.i());
    const u32 n = fill_team(*w, kTeamCovenant, size) + fill_team(*w, kTeamWardens, size);
    grim::log_info("bot_fill: %u bot(s) added", n);
}

// Prints the bot tables of the map; with "hints", the derived points as info_nav_hint entities to paste into the .map.
void print_point(const char* what, char site, const BotPoint& p, bool as_entity, u32 hint, u32 team) {
    if (as_entity) {
        grim::log_info(
            "{\n\"classname\" \"info_nav_hint\"\n\"origin\" \"%.0f %.0f %.0f\"\n\"hint\" \"%u\"\n"
            "\"team\" \"%u\"\n}",
            static_cast<double>(p.pos.x), static_cast<double>(p.pos.y), static_cast<double>(p.pos.z + 8.0f), hint,
            team);
        return;
    }
    grim::log_info("  %c %-8s (%6.0f %6.0f %5.0f) team %s", site, what, static_cast<double>(p.pos.x),
                   static_cast<double>(p.pos.y), static_cast<double>(p.pos.z), team_name(p.team));
}

void print_route(char site, u32 index, const BotRoute& r) {
    grim::log_info("  %c route %u: via (%.0f %.0f %.0f), stage (%.0f %.0f %.0f) after %.1f s, %.0f u", site, index,
                   static_cast<double>(r.via.x), static_cast<double>(r.via.y), static_cast<double>(r.via.z),
                   static_cast<double>(r.stage.x), static_cast<double>(r.stage.y), static_cast<double>(r.stage.z),
                   static_cast<double>(r.stage_seconds), static_cast<double>(r.length));
}

void cmd_bot_annotations(const grim::CmdArgs& args) {
    const BotDirector* d = sv_bot_director();
    GameWorld* w = sv_world();
    if (!d || !w) return;
    const BotAnnotations& a = d->annotations();
    const bool hints = grim::str_iequal(args.argv(1), "hints");
    grim::log_info("bot annotations: %u site(s), %u hint(s) (%u off the mesh), %u choke(s), %u sniper spot(s)",
                   a.site_count(), a.hint_count(), a.dropped_count(), a.choke_count(), a.sniper_count());
    for (u32 i = 0; i < a.site_count(); ++i) {
        const BotSite& s = a.site_at(i);
        if (!hints) {
            grim::log_info("site %c: centre (%.0f %.0f %.0f), walk from covenant %.0f, wardens %.0f", s.letter,
                           static_cast<double>(s.center.x), static_cast<double>(s.center.y),
                           static_cast<double>(s.center.z), static_cast<double>(s.path_from_spawn[kTeamCovenant]),
                           static_cast<double>(s.path_from_spawn[kTeamWardens]));
            for (u32 k = 0; k < s.route_count; ++k) print_route(s.letter, k, s.route[k]);
        }
        for (u32 k = 0; k < s.plant_count; ++k) print_point("plant", s.letter, s.plant[k], hints, 3, 0);
        for (u32 k = 0; k < s.hold_count; ++k) print_point("hold", s.letter, s.hold[k], hints, 0, 2);
        for (u32 k = 0; k < s.retake_count; ++k) print_point("retake", s.letter, s.retake[k], hints, 4, 2);
    }
    for (u32 k = 0; k < a.choke_count(); ++k) print_point("choke", '-', a.choke(k), hints, 2, 0);
    for (u32 k = 0; k < a.sniper_count(); ++k) print_point("sniper", '-', a.sniper(k), hints, 1, 0);
}

grim::ConCommand g_bot_fill("bot_fill", cmd_bot_fill, "Sunder: adds bots until both teams have mp_team_size players");
grim::ConCommand g_bot_annotations("bot_annotations", cmd_bot_annotations,
                                   "Prints the bots' map tables (sites, plant spots, holds): bot_annotations [hints]");

}  // namespace

bool sv_bots_auto() { return mp_bots.b(); }

void sv_bots_balance() {
    GameWorld* w = sv_world();
    if (!mp_bots.b() || !w || !game_rules_sunder(w->rules())) return;
    const u32 size = static_cast<u32>(mp_team_size.i());
    for (u8 team : {static_cast<u8>(kTeamCovenant), static_cast<u8>(kTeamWardens)}) {
        while (team_count(*w, team, false) > size) {
            const i32 bot = last_bot_of(*w, team);
            if (bot < 0) break;
            sv_remove_player(static_cast<u32>(bot));
        }
        fill_team(*w, team, size);
    }
}

bool sv_bots_make_room(u8 team) {
    GameWorld* w = sv_world();
    if (!mp_bots.b() || !w || team == kTeamNone) return false;
    i32 bot = last_bot_of(*w, team);
    if (bot < 0) bot = last_bot_of(*w, team_opponent(team));
    if (bot < 0) return false;
    grim::log_info("server: bot %s leaves to make room for a player", w->player(static_cast<u32>(bot))->name.c_str());
    return sv_remove_player(static_cast<u32>(bot));
}

}  // namespace game

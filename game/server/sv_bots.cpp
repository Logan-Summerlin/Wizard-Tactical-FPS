// Bot population of the server host (MVP_PLAN M5): `bot_difficulty`, the
// `mp_bots` team filling, `bot_fill`, and a bot giving up its place to a
// joining human (docs/design/bots.md 6).
//
// The world knows nothing about this: the host adds and removes bot players
// between ticks like `bot_add` / `bot_kick` do, so demos record the changes.
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_main.h"

namespace game {

grim::Cvar bot_difficulty("bot_difficulty", "1", grim::CVAR_SERVER | grim::CVAR_ARCHIVE,
                          "Skill of bots added from now on: 0 easy, 1 normal, 2 hard (bots.gdf)", 0.0f, 2.0f);

namespace {

grim::Cvar mp_bots("mp_bots", "0", grim::CVAR_SERVER,
                   "Sunder: keep both teams filled with bots to mp_team_size; a joining human takes a bot's place",
                   0.0f, 1.0f);
grim::Cvar mp_team_size("mp_team_size", "5", grim::CVAR_SERVER, "Sunder: players per team that mp_bots fills to", 1.0f,
                        static_cast<f32>(kMaxPlayers / 2));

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

// Adds bots to `team` until it has `size` players. Returns the number added.
u32 fill_team(GameWorld& w, u8 team, u32 size) {
    u32 added = 0;
    while (team_count(w, team, false) < size) {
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

grim::ConCommand g_bot_fill("bot_fill", cmd_bot_fill, "Sunder: adds bots until both teams have mp_team_size players");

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

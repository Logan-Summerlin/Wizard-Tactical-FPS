// Server cvars of game/server (defined in sv_commands.cpp). Internal to
// game/server; other modules use cvar_find() or the console.
#pragma once

#include "engine/core/cvar.h"
#include "game/shared/game_types.h"

namespace game {

extern grim::Cvar sv_cheats;      // allows noclip/god/ent_fire (CHEAT cvars and commands)
extern grim::Cvar sv_maxplayers;  // player slots offered (humans + bots), 1..32
extern grim::Cvar hostname;
extern grim::Cvar sv_respawn_time;       // GameRules::respawn_time
extern grim::Cvar mp_friendlyfire;       // GameRules::friendly_fire
extern grim::Cvar sv_fall_damage;        // GameRules::fall_damage
extern grim::Cvar sv_seed;               // world RNG seed for the next map ("0" = secret, drawn per map)
extern grim::Cvar sv_conduct_kick;       // disconnect who aims like a program (sv_conduct.h)
extern grim::Cvar sv_dummy_report;       // log every hit on a training dummy
extern grim::Cvar bot_difficulty;        // skill of new bots: 0 easy, 1 normal, 2 hard (sv_bots.cpp)
extern grim::Cvar bot_debug;             // slot of a Sunder bot whose state is logged (-1 off)
inline constexpr i32 kBotDebugAll = 64;  // bot_debug value that logs every bot

// A slot number or a player name ("" = the first human player, else the first
// player, when `default_first`); -1 when there is no such player.
i32 sv_resolve_player(const char* arg, bool default_first);

}  // namespace game

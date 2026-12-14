// Server cvars of game/server (defined in sv_commands.cpp). Internal to
// game/server; other modules use cvar_find() or the console.
#pragma once

#include "engine/core/cvar.h"

namespace game {

extern grim::Cvar sv_cheats;          // allows noclip/god/ent_fire (CHEAT cvars and commands)
extern grim::Cvar sv_maxplayers;      // player slots offered (humans + bots), 1..32
extern grim::Cvar hostname;
extern grim::Cvar sv_respawn_time;    // GameRules::respawn_time
extern grim::Cvar mp_friendlyfire;    // GameRules::friendly_fire
extern grim::Cvar sv_fall_damage;     // GameRules::fall_damage
extern grim::Cvar sv_seed;            // world RNG seed for the next map ("0" = default)
extern grim::Cvar sv_dummy_report;    // log every hit on a training dummy

}  // namespace game

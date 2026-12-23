// The playable characters of each team: which character model a player shows (the character second). Each team has
// kRosterPerTeam characters of its own. All of them carry the blockout's skeleton, animation clips and hit boxes, so
// the choice changes nothing but the look.
#pragma once

#include "engine/core/types.h"

namespace game {

using grim::u32;
using grim::u8;

inline constexpr u32 kRosterPerTeam = 5;

// Model ("characters/cinder_witch", for grim::model_get) of character `index` of `team`: index below kRosterPerTeam,
// team the Covenant or the Wardens. Any other team has no roster and gets roster_team_model(team).
const char* roster_model_at(u8 team, u32 index);

// The model the player in `slot` shows. Team-mates in slots that follow each other, or in every
// second slot, all differ.
const char* roster_model(u8 team, u32 slot);

// The one model a team had before the roster ("characters/covenant", "characters/warden";
// "characters/blockout" for no team): drawn when a roster model is missing.
const char* roster_team_model(u8 team);

}  // namespace game

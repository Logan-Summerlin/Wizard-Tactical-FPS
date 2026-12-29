// The playable characters of each team: which character model a player shows (the character second). Each team has
// kRosterPerTeam characters of its own. All character models carry the blockout's skeleton, animation clips and hit
// boxes, so the choice changes nothing but the look.
#pragma once

#include "engine/core/types.h"

namespace game {

using grim::u32;
using grim::u8;

inline constexpr u32 kRosterPerTeam = 5;

// Model ("characters/cinder_witch", for grim::model_get) of character `index` of `team`: index below kRosterPerTeam,
// team the Covenant or the Wardens. Anything else gets kPlainCharacterModel.
const char* roster_model_at(u8 team, u32 index);

// The character the player in `slot` shows. Team-mates in slots that follow each other, or in every second slot, all
// differ. A player without a team shows a character of either team.
struct RosterPick {
    u8 team = 0;
    u32 index = 0;
};
RosterPick roster_pick(u8 team, u32 slot);

// The model of roster_pick().
const char* roster_model(u8 team, u32 slot);

// The training dummies of the practice range.
inline constexpr const char* kDummyModel = "characters/straw_dummy";
// The mannequin the hit boxes come from: drawn when another character's model is missing.
inline constexpr const char* kPlainCharacterModel = "characters/blockout";

}  // namespace game

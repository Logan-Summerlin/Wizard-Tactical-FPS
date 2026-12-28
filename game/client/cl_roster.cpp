// The table of playable characters (see cl_roster.h).
#include "game/client/cl_roster.h"

#include "game/shared/game_types.h"

namespace game {
namespace {

// Ashen Covenant (attackers): occult fire-and-ash warlocks.
constexpr const char* kCovenant[kRosterPerTeam] = {
    "characters/cinder_witch", "characters/grave_warlock", "characters/blood_hexer",
    "characters/storm_oni",    "characters/thorn_shaman",
};

// Lantern Wardens (defenders): an order of scholars and guardians.
constexpr const char* kWardens[kRosterPerTeam] = {
    "characters/star_scholar", "characters/frost_oracle",   "characters/lantern_knight",
    "characters/gale_dancer",  "characters/moon_priestess",
};

}  // namespace

const char* roster_model_at(u8 team, u32 index) {
    if (index < kRosterPerTeam && team == kTeamCovenant) return kCovenant[index];
    if (index < kRosterPerTeam && team == kTeamWardens) return kWardens[index];
    return kPlainCharacterModel;
}

RosterPick roster_pick(u8 team, u32 slot) {
    if (team != kTeamNone) return {team, slot % kRosterPerTeam};
    return {slot % 2 ? u8{kTeamWardens} : u8{kTeamCovenant}, slot / 2 % kRosterPerTeam};
}

const char* roster_model(u8 team, u32 slot) {
    const RosterPick pick = roster_pick(team, slot);
    return roster_model_at(pick.team, pick.index);
}

}  // namespace game

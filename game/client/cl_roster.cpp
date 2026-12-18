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

constexpr const char* kTeamModels[kTeamCount] = {"characters/blockout", "characters/covenant", "characters/warden"};

}  // namespace

const char* roster_model_at(u8 team, u32 index) {
    if (index >= kRosterPerTeam) return roster_team_model(team);
    if (team == kTeamCovenant) return kCovenant[index];
    if (team == kTeamWardens) return kWardens[index];
    return roster_team_model(team);
}

const char* roster_model(u8 team, u32 slot) { return roster_model_at(team, slot % kRosterPerTeam); }

const char* roster_team_model(u8 team) { return kTeamModels[team < kTeamCount ? team : u8{kTeamNone}]; }

}  // namespace game

// The character roster (game/client/cl_roster.h): which model a player's slot and team select.
#include "doctest.h"

#include <string_view>

#include "game/client/cl_roster.h"
#include "game/shared/game_types.h"

namespace {

using namespace game;

bool all_differ(u8 team, const u32* slots, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        for (u32 j = i + 1; j < count; ++j) {
            if (std::string_view(roster_model(team, slots[i])) == roster_model(team, slots[j])) return false;
        }
    }
    return true;
}

}  // namespace

TEST_CASE("roster: each team has kRosterPerTeam characters of its own") {
    for (u32 i = 0; i < kRosterPerTeam; ++i) {
        const std::string_view covenant = roster_model_at(kTeamCovenant, i);
        const std::string_view warden = roster_model_at(kTeamWardens, i);
        CHECK(covenant.starts_with("characters/"));
        CHECK(warden.starts_with("characters/"));
        CHECK(covenant != roster_team_model(kTeamCovenant));
        CHECK(warden != roster_team_model(kTeamWardens));
        for (u32 j = 0; j < kRosterPerTeam; ++j) {
            CHECK(covenant != roster_model_at(kTeamWardens, j));
            if (j != i) CHECK(covenant != roster_model_at(kTeamCovenant, j));
            if (j != i) CHECK(warden != roster_model_at(kTeamWardens, j));
        }
    }
}

TEST_CASE("roster: five team-mates in neighbouring or alternating slots all differ") {
    const u32 first_five[] = {0, 1, 2, 3, 4};
    const u32 second_five[] = {5, 6, 7, 8, 9};
    const u32 even[] = {0, 2, 4, 6, 8};
    const u32 odd[] = {1, 3, 5, 7, 9};
    for (const u8 team : {u8{kTeamCovenant}, u8{kTeamWardens}}) {
        CHECK(all_differ(team, first_five, 5));
        CHECK(all_differ(team, second_five, 5));
        CHECK(all_differ(team, even, 5));
        CHECK(all_differ(team, odd, 5));
    }
}

TEST_CASE("roster: a slot keeps its character and the roster repeats after kRosterPerTeam slots") {
    CHECK(std::string_view(roster_model(kTeamCovenant, 3)) == roster_model_at(kTeamCovenant, 3));
    CHECK(std::string_view(roster_model(kTeamWardens, 7)) == roster_model_at(kTeamWardens, 2));
    CHECK(std::string_view(roster_model(kTeamWardens, 31)) == roster_model_at(kTeamWardens, 1));
}

TEST_CASE("roster: no team, an unknown team and an index out of range get the team's one model") {
    CHECK(std::string_view(roster_team_model(kTeamNone)) == "characters/blockout");
    CHECK(std::string_view(roster_team_model(kTeamCovenant)) == "characters/covenant");
    CHECK(std::string_view(roster_team_model(kTeamWardens)) == "characters/warden");
    CHECK(std::string_view(roster_team_model(200)) == "characters/blockout");
    CHECK(std::string_view(roster_model(kTeamNone, 4)) == "characters/blockout");
    CHECK(std::string_view(roster_model(200, 4)) == "characters/blockout");
    CHECK(std::string_view(roster_model_at(kTeamCovenant, kRosterPerTeam)) == "characters/covenant");
}

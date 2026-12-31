// The config strings as the players of one team may read them. Most strings are for everyone; a few hold what only one
// side may know (gold, charges, who channels since when), and those are kept here in the words of this team. A string
// counts as changed only when this team could notice it, so that not even the time of the other side's purchases shows.
#pragma once

#include "game/shared/config_strings.h"

namespace game {

class TeamStrings {
public:
    // Forgets everything (another map: its table starts over).
    void reset(u8 team);
    // Takes over what changed in `table`, which must live as long as this is read. `slot_team`: the team of the player
    // in each slot (kTeamNone when empty).
    void refresh(const ConfigStrings& table, const u8 (&slot_team)[kMaxPlayers]);

    std::string_view get(u32 index) const;
    // ConfigStrings::serial() at the last change of string `index` that this team can see.
    u32 modified_serial(u32 index) const;
    u32 serial() const { return table_ ? table_->serial() : 0; }

private:
    static constexpr u32 kSecrets = 2 + kTeamCount;
    static u32 secret_slot(u32 index);

    const ConfigStrings* table_ = nullptr;
    u8 team_ = kTeamNone;
    u32 seen_serial_ = 0;
    grim::FixedString<kConfigStringLength> text_[kSecrets];
    u32 modified_[kSecrets] = {};
};

}  // namespace game

// Config strings in the words of one team (see team_strings.h).
#include "game/shared/team_strings.h"

#include "game/shared/sunder.h"

namespace game {

namespace {

using Text = grim::FixedString<kConfigStringLength>;

// kCsArchetypes: two characters per slot, archetype and charges. The other side's read as "none".
void archetypes_for_team(std::string_view text, u8 team, const u8 (&slot_team)[kMaxPlayers], Text& out) {
    out.clear();
    for (usize i = 0; i < text.size(); ++i) {
        const usize slot = i / 2;
        const bool own = slot < kMaxPlayers && team != kTeamNone && slot_team[slot] == team;
        out.append_char(own ? text[i] : '0');
    }
}

// Secret string `index` as a player of `team` may read it; empty when it is not theirs at all.
void text_for_team(const ConfigStrings& table, u32 index, u8 team, const u8 (&slot_team)[kMaxPlayers], Text& out) {
    const std::string_view text = table.get(index);
    if (index == kCsModeState) {
        if (!sunder_hud_for_team(text, team, out)) out.clear();
    } else if (index == kCsArchetypes) {
        archetypes_for_team(text, team, slot_team, out);
    } else if (team != kTeamNone && index == team_gold_string(team)) {
        out.assign(text);
    } else {
        out.clear();
    }
}

}  // namespace

u32 TeamStrings::secret_slot(u32 index) {
    if (index == kCsModeState) return 0;
    return index == kCsArchetypes ? 1 : 2 + (index - kCsTeamGold);
}

void TeamStrings::reset(u8 team) {
    table_ = nullptr;
    team_ = team;
    seen_serial_ = 0;
    for (u32 i = 0; i < kSecrets; ++i) {
        text_[i].clear();
        modified_[i] = 0;
    }
}

void TeamStrings::refresh(const ConfigStrings& table, const u8 (&slot_team)[kMaxPlayers]) {
    if (table_ == &table && seen_serial_ == table.serial()) return;
    table_ = &table;
    seen_serial_ = table.serial();
    for (u32 i = kCsModeState; i < kCsCount; ++i) {
        if (!config_string_secret(i)) continue;
        Text text;
        text_for_team(table, i, team_, slot_team, text);
        const u32 slot = secret_slot(i);
        if (text.view() == text_[slot].view()) continue;
        text_[slot] = text;
        modified_[slot] = seen_serial_;
    }
}

std::string_view TeamStrings::get(u32 index) const {
    if (index >= kCsCount || !table_) return {};
    return config_string_secret(index) ? text_[secret_slot(index)].view() : table_->get(index);
}

u32 TeamStrings::modified_serial(u32 index) const {
    if (index >= kCsCount || !table_) return 0;
    return config_string_secret(index) ? modified_[secret_slot(index)] : table_->modified_serial(index);
}

}  // namespace game

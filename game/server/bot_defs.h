// Bot definitions: skill levels, names and buy lists (defs/bots.gdf;
// docs/design/bots.md 5).
//
//   BotDefs defs;
//   defs.load(text, "defs/bots.gdf", world.items());   // or load_builtin(items)
//   const BotSkill& s = defs.skill(BotDifficulty::Normal);
//   const BotBuyList& b = defs.buy(kTeamCovenant);
//
// Item names resolve to ItemTable ids at load (unknown names are dropped
// with a warning), so the brains never compare strings. Plain data: no
// allocation after load.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "game/shared/game_types.h"
#include "game/shared/items.h"

namespace game {

enum class BotDifficulty : u8 { Easy = 0, Normal, Hard, Count };
const char* bot_difficulty_name(BotDifficulty d);

inline constexpr u32 kMaxBotListItems = 8;
inline constexpr u32 kMaxBotNames = 32;

// Item ids of one preference list (ItemTable ids).
struct BotItemList {
    u16 ids[kMaxBotListItems] = {};
    u32 count = 0;
};

struct BotSkill {
    f32 reaction = 0.45f;     // seconds from first sight to the first cast (the view starts turning halfway)
    f32 aim_error = 6.0f;     // degrees at the first cast
    f32 aim_floor = 1.6f;     // degrees the aim keeps wandering by while it tracks (never settles below)
    f32 track_lag = 0.15f;    // seconds the aim lags a moving target by
    f32 turn_rate = 260.0f;   // degrees per second
    f32 overshoot = 0.25f;    // share of a flick that overshoots
    f32 head_chance = 0.2f;   // share of engagements aimed at the head
    f32 stop_chance = 0.5f;   // share of casts made standing still
    f32 tap_interval = 0.3f;  // seconds between presses of a non-automatic item (at least)
    f32 burst_time = 0.45f;   // automatic items fire in bursts this long ...
    f32 burst_pause = 0.35f;  // ... with pauses this long between them
    BotItemList utility;      // utilities it throws (M6)
};

struct BotBuyList {
    BotItemList primary;
    BotItemList force;
    BotItemList armour;
    BotItemList utility;
    BotItemList sigil;
};

class BotDefs {
public:
    // Parses bots.gdf text. Unknown keys and item names warn; a syntax error
    // fails and leaves the built-in values.
    grim::Status load(std::string_view text, const char* source_name, const ItemTable& items);
    // The values of content/defs/bots.gdf, compiled in.
    void load_builtin(const ItemTable& items);

    const BotSkill& skill(BotDifficulty d) const;
    const BotBuyList& buy(u8 team) const { return buy_[team == kTeamWardens ? 1 : 0]; }
    u32 name_count() const { return name_count_; }
    std::string_view name(u32 i) const { return i < name_count_ ? names_[i].view() : std::string_view(); }

private:
    BotSkill skills_[static_cast<u32>(BotDifficulty::Count)];
    BotBuyList buy_[2];  // covenant, wardens
    grim::FixedString<kMaxPlayerNameLength> names_[kMaxBotNames];
    u32 name_count_ = 0;
};

}  // namespace game

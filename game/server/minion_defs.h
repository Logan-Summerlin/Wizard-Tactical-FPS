// Minion definitions: the `minion` blocks of defs/items.gdf (PROJECT_PLAN 9.11,
// 11.1; docs/design/minions.md).
//
//   MinionTable t;
//   t.load(text, "defs/items.gdf");       // or t.load_builtin()
//   i32 id = t.find_id("skeleton");        // -1 if missing
//   const MinionDef& d = t.at(id);
//
// Ids are block indices in file order (MinionComponent::kind). Plain data: no
// allocation after load.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "game/shared/spell_defs.h"

namespace game {

inline constexpr u32 kMaxMinionDefs = 4;

struct MinionDef {
    grim::FixedString<32> name;          // "skeleton"
    grim::FixedString<48> display_name;  // "Skeleton"
    f32 health = 60.0f;
    f32 move_speed = 230.0f;       // u/s
    f32 damage = 20.0f;            // per swing
    f32 attack_interval = 1.0f;    // seconds between swings
    f32 attack_range = 64.0f;      // reach of a swing, from its hull's edge
    f32 sight_range = 600.0f;      // sees and engages enemies this close
    f32 lifetime = 20.0f;          // when the summon does not say
    f32 windup = 0.4f;             // the telegraph before a swing lands
    f32 rise_time = 1.0f;          // standing up before it acts
    f32 think_rate = 10.0f;        // decisions per second
    u32 cap_per_team = 4;          // alive per team; the oldest collapses
    u32 kill_reward = 50;          // gold for destroying it
    SpellName model;
    SpellName rise_sound;
    SpellName swing_sound;
    SpellName death_sound;
};

class MinionTable {
public:
    // Reads every `minion` block of items.gdf text (other blocks are skipped).
    // Unknown keys warn; a syntax error fails and leaves the table empty.
    grim::Status load(std::string_view text, const char* source_name);
    // The skeleton of content/defs/items.gdf, compiled in.
    void load_builtin();

    u32 count() const { return count_; }
    const MinionDef& at(u32 id) const { return defs_[id < count_ ? id : 0]; }
    i32 find_id(std::string_view name) const;

private:
    MinionDef defs_[kMaxMinionDefs];
    u32 count_ = 0;
};

}  // namespace game

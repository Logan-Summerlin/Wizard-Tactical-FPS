// Item definitions from defs/items.gdf (PROJECT_PLAN 9.8, 10.2;
// docs/design/game.md 8).
//
// The world needs only what affects movement and inventories (slot, side,
// move_speed); the spell system (Spike D) reads the cast blocks through
// gdf_node(id), so items.gdf is parsed once per process.
//
//   ItemTable items;
//   GRIM_TRY(items.load_gdf(text, "defs/items.gdf"));   // or items.load_builtin()
//   i32 id = items.find_id("dagger");                     // index, -1 if missing
//   f32 speed = items.at(id).move_speed;                  // 250
//
// Ids are indices in file order (deterministic). EntityState/PlayerState
// store id + 1 so 0 means "none". Load-time only: parsing allocates.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/gdf.h"
#include "engine/core/result.h"
#include "game/shared/game_types.h"

namespace game {

inline constexpr u32 kMaxItemDefs = 64;

enum class ItemSlot : u8 {
    None = 0,
    Primary,     // foci (key 1)
    Secondary,   // wands (key 2)
    Melee,       // dagger, arming sword (key 3)
    Utility,     // scrolls and runes (key 4)
    Equipment,   // ward, hood, sigil (not held)
};
const char* item_slot_name(ItemSlot slot);
ItemSlot item_slot_from_name(std::string_view name);

enum ItemSideMask : u8 {
    kItemSideCovenant = 1u << 0,
    kItemSideWardens = 1u << 1,
    kItemSideBoth = kItemSideCovenant | kItemSideWardens,
};

struct ItemDef {
    grim::FixedString<32> name;          // "fireball_staff"
    grim::FixedString<48> display_name;  // "Fireball Staff"
    grim::FixedString<64> viewmodel;     // "models/viewmodels/v_staff" (may be empty)
    grim::FixedString<64> worldmodel;
    ItemSlot slot = ItemSlot::None;
    u8 sides = kItemSideBoth;            // ItemSideMask
    u16 id = 0;                          // index in the table
    f32 move_speed = 250.0f;             // u/s while held (PmoveInput::max_speed)
    f32 move_speed_zoomed = 0.0f;        // u/s while zoomed (0 = same as move_speed)
    f32 ward_points = 0.0f;              // equipment: ward granted
    bool ward_hood = false;              // equipment: covers the head
    bool droppable = true;
    u32 cost = 0;
    u32 gdf_line = 0;                    // source line of the item block
};

class ItemTable {
public:
    ItemTable() = default;
    ~ItemTable() = default;
    ItemTable(const ItemTable&) = delete;
    ItemTable& operator=(const ItemTable&) = delete;

    // Parses items.gdf text (every `item <name> { ... }` block; other top-level
    // statements such as minion/drift are ignored). On error the table is empty.
    grim::Status load_gdf(std::string_view text, const char* source_name);
    // Minimal built-in table (dagger, hex_wand, warden_wand, fireball_staff,
    // stormcaller_staff with the plan's move speeds) for tests and for running
    // without content.
    void load_builtin();
    void clear();

    u32 count() const { return count_; }
    const ItemDef& at(u32 id) const { return defs_[id < count_ ? id : 0]; }
    // -1 when missing.
    i32 find_id(std::string_view name) const;
    const ItemDef* find(std::string_view name) const {
        const i32 id = find_id(name);
        return id >= 0 ? &defs_[id] : nullptr;
    }
    // The parsed GDF block of item `id` (nullptr for built-in tables).
    const grim::GdfNode* gdf_node(u32 id) const { return id < count_ ? nodes_[id] : nullptr; }
    // xxHash64 of every field that affects the simulation (names, slots,
    // move speeds): demos record it to detect item-data mismatches.
    u64 sim_hash() const;

private:
    grim::GdfDocument doc_;
    ItemDef defs_[kMaxItemDefs];
    const grim::GdfNode* nodes_[kMaxItemDefs] = {};
    u32 count_ = 0;
};

// The Phase 1 sandbox loadout (docs/design/game.md 8): every listed item that
// exists in the table, in inventory order (primary, secondary, melee): the
// Fireball Staff and Stormcaller Staff, the Hex Wand, the Dagger. Writes item
// ids to `out` and returns the count.
u32 sandbox_loadout(const ItemTable& items, u16* out, u32 capacity);

}  // namespace game

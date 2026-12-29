// Item definitions from defs/items.gdf. The world needs only what affects movement and inventories (slot, side,
// move_speed); the spell system reads the cast blocks through gdf_node(id), so items.gdf is parsed once per process.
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
    Primary,    // foci (key 1)
    Secondary,  // wands (key 2)
    Melee,      // dagger, arming sword (key 3)
    Utility,    // scrolls and runes (key 4)
    Equipment,  // ward, hood, sigil (not held)
    Objective,  // the Rift Seed (key 5)
    Count,
};
ItemSlot item_slot_from_name(std::string_view name);

enum ItemSideMask : u8 {
    kItemSideCovenant = 1u << 0,
    kItemSideWardens = 1u << 1,
    kItemSideBoth = kItemSideCovenant | kItemSideWardens,
};

struct ItemDef {
    grim::FixedString<32> name;          // "fireball_staff"
    grim::FixedString<48> display_name;  // "Fireball Staff"
    grim::FixedString<64> viewmodel;     // "models/viewmodels/v_hex_wand" (may be empty)
    grim::FixedString<64> worldmodel;
    ItemSlot slot = ItemSlot::None;
    u8 sides = kItemSideBoth;      // ItemSideMask
    u16 id = 0;                    // index in the table
    f32 move_speed = 250.0f;       // u/s while held (PmoveInput::max_speed)
    f32 move_speed_zoomed = 0.0f;  // u/s while zoomed (0 = same as move_speed)
    f32 ward_points = 0.0f;        // equipment: ward granted
    bool ward_hood = false;        // equipment: covers the head
    bool droppable = true;
    u8 max_carry = 1;      // utility: how many one player may carry
    u32 cost = 0;          // gold
    u32 upgrade_cost = 0;  // equipment: price of the upgrade from the lower tier (Ward -> Ward + Hood)
    u32 kill_reward = 0;   // gold for a kill with this item (0: the economy default)
    f32 seal_time = 0.0f;  // equipment: Seal channel with this item (Sealing Sigil)
    u32 gdf_line = 0;      // source line of the item block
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
    // The dagger, hex_wand, warden_wand, fireball_staff and stormcaller_staff of the build's items.gdf, without prices
    // and models: for tests and for running without content.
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
    // xxHash64 of every field that affects the simulation (names, slots, move speeds, and when set the economy fields):
    // demos record it to detect item-data mismatches.
    u64 sim_hash() const;

private:
    grim::GdfDocument doc_;
    ItemDef defs_[kMaxItemDefs];
    const grim::GdfNode* nodes_[kMaxItemDefs] = {};
    u32 count_ = 0;
};

// ---- Item selection (UserCmd::item_select) ----
// 1..kMaxInventory select an inventory index (index + 1); these select
// relative to the held item or by slot.
inline constexpr u8 kItemSelectNext = 0xFF;
inline constexpr u8 kItemSelectPrev = 0xFE;
inline constexpr u8 kItemSelectLast = 0xFD;  // quick switch to the previously held item
// kItemSelectSlotBase + ItemSlot: the first item of that slot, or the next one
// of the same slot when one is held (utilities cycle). Client keys 1..5.
inline constexpr u8 kItemSelectSlotBase = 0xE0;
constexpr u8 item_select_for_slot(ItemSlot slot) {
    return static_cast<u8>(kItemSelectSlotBase + static_cast<u8>(slot));
}

// The inventory index `item_select` chooses among `count` items, or a value >= count when it chooses none. `slots` holds
// the slot of each carried item. Shared by the server (GameWorld::select_item) and client prediction so both agree;
// the client does not know `last_held` and passes `count`.
u32 inventory_select_index(const ItemSlot* slots, u32 count, u32 held, u32 last_held, u8 item_select);
inline constexpr f32 kItemDeploySeconds = 0.5f;  // from the selection of an item to its first cast
// Sort key of an inventory slot: primary, secondary, melee, utility, objective.
u32 item_slot_order(ItemSlot slot);

// The sandbox loadout: every listed item that exists in the table, in inventory order (primary, secondary,
// melee): the Fireball Staff and Stormcaller Staff, the Hex Wand, the Dagger.
u32 sandbox_loadout(const ItemTable& items, u16* out, u32 capacity);

}  // namespace game

// The buy menu of a mode and its config strings (docs/design/game.md 4,
// docs/design/sunder.md 2).
//
// The server reads the menu from defs/modes.gdf (`mode sunder { buy_menu {
// primary [ ... ] ... } }`, game/server/sv_mode.cpp) and the world writes it
// to the kCsBuyMenu config strings in Sunder, one string per category: the
// category name, then the item ids of its entries (ItemTable id + 1, the
// kCsItems index), so the string stays short whatever the item names are.
// A client draws the menu it decodes from those strings, never from its own
// copy of modes.gdf, so it shows what the server sells.
//
//   buy_menu_write(&menu, items, cs);                 // server: "primary 4 9 2"
//   BuyMenu shown;
//   if (buy_menu_decode(cs, &shown)) ...               // client: names from kCsItems
//
// game/shared: no allocation; the decoder accepts any bytes (fuzzed).
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "game/shared/config_strings.h"
#include "game/shared/game_types.h"

namespace game {

class ItemTable;

inline constexpr u32 kBuyMenuCategories = kCsMaxBuyMenu;
inline constexpr u32 kBuyMenuItems = 10;

// Categories in menu order, item names in each.
using BuyMenuName = grim::FixedString<32>;
struct BuyMenuCategory {
    BuyMenuName name;  // "primary", "secondary", "utility", "equipment"
    u32 count = 0;
    BuyMenuName items[kBuyMenuItems];
};
struct BuyMenu {
    u32 count = 0;
    BuyMenuCategory categories[kBuyMenuCategories];
};

// Writes the kCsBuyMenu strings: one per category of `menu` (entries that are
// not in `items` are left out), the rest empty. `menu` nullptr empties them all.
void buy_menu_write(const BuyMenu* menu, const ItemTable& items, ConfigStrings& cs);

// Reads the kCsBuyMenu strings up to the first empty one; item names come
// from the kCsItems strings. False (and `out` untouched) when a string is
// malformed: a bad category name, a non-number, an id with no item name, or
// more than kBuyMenuItems entries.
bool buy_menu_decode(const ConfigStrings& cs, BuyMenu* out);

}  // namespace game

// The buy menu of a mode and its config strings. A client draws the menu it decodes from those strings, never from its
// own copy of modes.gdf, so it shows what the server sells.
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
// not in `items` warn and are left out), the rest empty. `menu` nullptr empties them all.
void buy_menu_write(const BuyMenu* menu, const ItemTable& items, ConfigStrings& cs);

// Reads the kCsBuyMenu strings up to the first empty one; item names come from the kCsItems strings.
bool buy_menu_decode(const ConfigStrings& cs, BuyMenu* out);

}  // namespace game

// What a third-person character holds: the focus class of each item from content/defs/held.gdf, and what a class means
// for the presentation: whether something is seen in the hand (the item's own model, models/world/w_<item>), the
// upper-body clip of a cast with it, the channel pose and the sound of drawing it. held.gdf (typed schema: the `held`
// class at the end of content/defs/defschema.gdf).
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "game/client/cl_character_anim.h"
#include "game/shared/items.h"

namespace game {

enum class FocusClass : u8 { None = 0, Wand, Staff, Bow, Lance, Dagger, Tome, Censer, Thrown, Count };
inline constexpr u32 kFocusClassCount = static_cast<u32>(FocusClass::Count);

// "wand", "staff" ... (held.gdf's values); "none" for None.
const char* focus_class_name(FocusClass focus);
// The class named `name`; false when there is none.
bool focus_class_from_name(std::string_view name, FocusClass* out);
// False for the classes that leave the hand empty (none, thrown).
bool focus_in_hand(FocusClass focus);
// The upper-body clip of a cast (wand -> cast_wand, staff and lance -> cast, bow -> cast_bow,
// dagger -> melee, tome -> cast_tome, censer -> cast_stream, thrown -> cast_throw, none -> cast).
CharClip focus_cast_clip(FocusClass focus);
// The looping pose of a channelled spell (tome -> cast_tome, the others cast_stream).
CharClip focus_channel_clip(FocusClass focus);
// The sound of drawing the item (sounds.gdf name, "" for none): player/draw_wand, draw_staff,
// draw_tome or draw_blade.
const char* focus_draw_sound(FocusClass focus);
// The class of an item missing from held.gdf, by its slot.
FocusClass focus_class_by_slot(ItemSlot slot);

inline constexpr u32 kMaxHeldEntries = 96;

class HeldTable {
public:
    // Parses held.gdf. A statement that is not `held <item> { focus <class> }`, or an unknown
    // class, is skipped with a warning; fails only when the text does not parse.
    grim::Status parse(std::string_view text, const char* source_name);
    void clear();
    u32 count() const { return count_; }
    // The class of the item named `item`; false when the file does not list it.
    bool find(std::string_view item, FocusClass* out) const;

private:
    struct Entry {
        grim::FixedString<32> item;
        FocusClass focus = FocusClass::None;
    };
    Entry entries_[kMaxHeldEntries];
    u32 count_ = 0;
};

// The name of an item's world model: "world/w_<item>", for grim::model_get.
grim::FixedString<64> item_world_model(std::string_view item);

// The focus class of `item`: the table's, else focus_class_by_slot (reported once per item id
// below 256 through `reported`, a bit set the caller keeps).
FocusClass held_focus_of(const HeldTable& table, const ItemDef& item, grim::u64 reported[4]);

}  // namespace game

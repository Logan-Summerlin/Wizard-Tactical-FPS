// Focus classes of the held items and what each class shows (see cl_held.h).
#include "game/client/cl_held.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace game {
namespace {

struct FocusInfo {
    const char* name;
    bool in_hand;
    CharClip cast;
    CharClip channel;
    const char* draw_sound;
};

// The one table of the focus classes (the clips table).
constexpr FocusInfo kFoci[kFocusClassCount] = {
    {"none", false, CharClip::Cast, CharClip::CastStream, ""},
    {"wand", true, CharClip::CastWand, CharClip::CastStream, "player/draw_wand"},
    {"staff", true, CharClip::Cast, CharClip::CastStream, "player/draw_staff"},
    {"bow", true, CharClip::CastBow, CharClip::CastStream, "player/draw_staff"},
    {"lance", true, CharClip::Cast, CharClip::CastStream, "player/draw_staff"},
    {"dagger", true, CharClip::Melee, CharClip::CastStream, "player/draw_blade"},
    {"tome", true, CharClip::CastTome, CharClip::CastTome, "player/draw_tome"},
    {"censer", true, CharClip::CastStream, CharClip::CastStream, "player/draw_staff"},
    {"thrown", false, CharClip::CastThrow, CharClip::CastStream, ""},
};

const FocusInfo& info(FocusClass focus) { return kFoci[focus < FocusClass::Count ? static_cast<u32>(focus) : 0u]; }

}  // namespace

const char* focus_class_name(FocusClass focus) { return info(focus).name; }

bool focus_class_from_name(std::string_view name, FocusClass* out) {
    for (u32 i = 0; i < kFocusClassCount; ++i) {
        if (name == kFoci[i].name) {
            *out = static_cast<FocusClass>(i);
            return true;
        }
    }
    return false;
}

bool focus_in_hand(FocusClass focus) { return info(focus).in_hand; }
CharClip focus_cast_clip(FocusClass focus) { return info(focus).cast; }
CharClip focus_channel_clip(FocusClass focus) { return info(focus).channel; }
const char* focus_draw_sound(FocusClass focus) { return info(focus).draw_sound; }

FocusClass focus_class_by_slot(ItemSlot slot) {
    switch (slot) {
        case ItemSlot::Melee: return FocusClass::Dagger;
        case ItemSlot::Secondary: return FocusClass::Wand;
        case ItemSlot::Primary: return FocusClass::Staff;
        case ItemSlot::Utility: return FocusClass::Thrown;
        default: return FocusClass::None;
    }
}

grim::Status HeldTable::parse(std::string_view text, const char* source_name) {
    clear();
    grim::GdfDocument doc(grim::MemTag::Game);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        FocusClass focus = FocusClass::None;
        if (n.key != "held" || n.value_count() != 1 || !focus_class_from_name(n.get_str("focus"), &focus)) {
            grim::log_warn("%s:%u: expected 'held <item> { focus <class> }' with a known class; skipped", source_name,
                           n.line);
            continue;
        }
        if (count_ == kMaxHeldEntries) {
            grim::log_warn("%s:%u: more than %u items; the rest are skipped", source_name, n.line, kMaxHeldEntries);
            break;
        }
        entries_[count_].item.assign(n.value(0));
        entries_[count_].focus = focus;
        ++count_;
    }
    return grim::Status::success();
}

void HeldTable::clear() { count_ = 0; }

bool HeldTable::find(std::string_view item, FocusClass* out) const {
    for (u32 i = 0; i < count_; ++i) {
        if (entries_[i].item.view() == item) {
            *out = entries_[i].focus;
            return true;
        }
    }
    return false;
}

grim::FixedString<64> item_world_model(std::string_view item) {
    char name[64];
    grim::str_format(name, sizeof(name), "world/w_%.*s", static_cast<int>(item.size()), item.data());
    return grim::FixedString<64>(name);
}

FocusClass held_focus_of(const HeldTable& table, const ItemDef& item, grim::u64 reported[4]) {
    FocusClass focus = FocusClass::None;
    if (table.find(item.name.view(), &focus)) return focus;
    focus = focus_class_by_slot(item.slot);
    if (item.id < 256) {
        grim::u64& word = reported[item.id / 64];
        const grim::u64 bit = grim::u64{1} << (item.id % 64);
        if (!(word & bit)) {
            word |= bit;
            grim::log_warn("held: item '%s' is not in defs/held.gdf; it is held as a %s (by its slot)",
                           item.name.c_str(), focus_class_name(focus));
        }
    }
    return focus;
}

}  // namespace game

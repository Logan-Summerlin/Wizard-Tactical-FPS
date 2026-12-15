// items.gdf loader (docs/design/game.md 8).
#include "game/shared/items.h"

#include <cstring>

#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace game {

const char* item_slot_name(ItemSlot slot) {
    switch (slot) {
        case ItemSlot::None: return "none";
        case ItemSlot::Primary: return "primary";
        case ItemSlot::Secondary: return "secondary";
        case ItemSlot::Melee: return "melee";
        case ItemSlot::Utility: return "utility";
        case ItemSlot::Equipment: return "equipment";
    }
    return "?";
}

ItemSlot item_slot_from_name(std::string_view name) {
    if (name == "primary") return ItemSlot::Primary;
    if (name == "secondary") return ItemSlot::Secondary;
    if (name == "melee") return ItemSlot::Melee;
    if (name == "utility") return ItemSlot::Utility;
    if (name == "equipment") return ItemSlot::Equipment;
    return ItemSlot::None;
}

void ItemTable::clear() {
    doc_.clear();
    for (u32 i = 0; i < kMaxItemDefs; ++i) {
        defs_[i] = ItemDef{};
        nodes_[i] = nullptr;
    }
    count_ = 0;
}

namespace {

f32 sane_speed(f32 v, f32 fallback, const char* item, const char* key) {
    if (!grim::is_finite(v) || v < 0.0f || v > 2000.0f) {
        grim::log_warn("items: %s %s %g out of range [0, 2000], using %g", item, key, static_cast<double>(v),
                       static_cast<double>(fallback));
        return fallback;
    }
    return v;
}

}  // namespace

grim::Status ItemTable::load_gdf(std::string_view text, const char* source_name) {
    clear();
    if (grim::Status st = grim::gdf_parse(text, source_name, doc_); !st) {
        clear();
        return st;
    }
    for (const grim::GdfNode& node : doc_.root().children()) {
        if (node.key != "item") continue;
        const std::string_view name = node.value(0);
        if (name.empty() || name.size() >= 32) {
            grim::log_warn("%s:%u: item name missing or longer than 31 characters, ignored", source_name, node.line);
            continue;
        }
        if (find_id(name) >= 0) {
            grim::log_warn("%s:%u: duplicate item '%.*s' ignored", source_name, node.line,
                           static_cast<int>(name.size()), name.data());
            continue;
        }
        if (count_ >= kMaxItemDefs) {
            grim::log_warn("%s:%u: more than %u items, '%.*s' ignored", source_name, node.line, kMaxItemDefs,
                           static_cast<int>(name.size()), name.data());
            continue;
        }
        ItemDef& d = defs_[count_];
        d = ItemDef{};
        d.id = static_cast<u16>(count_);
        d.name.assign(name);
        d.display_name.assign(node.get_str("display_name", name));
        d.viewmodel.assign(node.get_str("viewmodel"));
        d.worldmodel.assign(node.get_str("worldmodel"));
        d.slot = item_slot_from_name(node.get_str("slot"));
        const std::string_view side = node.get_str("side", "both");
        d.sides = side == "covenant" ? kItemSideCovenant : (side == "wardens" ? kItemSideWardens : kItemSideBoth);
        d.move_speed = sane_speed(node.get_f32("move_speed", 250.0f), 250.0f, d.name.c_str(), "move_speed");
        d.move_speed_zoomed =
            sane_speed(node.get_f32("move_speed_zoomed", 0.0f), 0.0f, d.name.c_str(), "move_speed_zoomed");
        f32 ward = node.get_f32("ward_points", 0.0f);
        if (!grim::is_finite(ward) || ward < 0.0f) ward = 0.0f;
        d.ward_points = ward > 1000.0f ? 1000.0f : ward;
        d.ward_hood = node.get_str("coverage") == "body_and_head";
        d.droppable = node.get_bool("droppable", true);
        const i32 cost = node.get_i32("cost", 0);
        d.cost = cost > 0 ? static_cast<u32>(cost) : 0u;
        d.gdf_line = node.line;
        nodes_[count_] = &node;
        ++count_;
    }
    if (count_ == 0) grim::log_warn("%s: no item definitions", source_name);
    return {};
}

void ItemTable::load_builtin() {
    clear();
    struct Builtin {
        const char* name;
        const char* display;
        ItemSlot slot;
        u8 sides;
        f32 speed;
    };
    static constexpr Builtin kBuiltin[] = {
        {"dagger", "Dagger", ItemSlot::Melee, kItemSideBoth, 250.0f},
        {"hex_wand", "Hex Wand", ItemSlot::Secondary, kItemSideCovenant, 240.0f},
        {"warden_wand", "Warden Wand", ItemSlot::Secondary, kItemSideWardens, 240.0f},
        {"fireball_staff", "Fireball Staff", ItemSlot::Primary, kItemSideBoth, 215.0f},
        {"stormcaller_staff", "Stormcaller Staff", ItemSlot::Primary, kItemSideCovenant, 221.0f},
    };
    for (const Builtin& b : kBuiltin) {
        ItemDef& d = defs_[count_];
        d = ItemDef{};
        d.id = static_cast<u16>(count_);
        d.name.assign(b.name);
        d.display_name.assign(b.display);
        d.slot = b.slot;
        d.sides = b.sides;
        d.move_speed = b.speed;
        d.droppable = b.slot != ItemSlot::Melee;
        ++count_;
    }
}

i32 ItemTable::find_id(std::string_view name) const {
    for (u32 i = 0; i < count_; ++i) {
        if (defs_[i].name.view() == name) return static_cast<i32>(i);
    }
    return -1;
}

u64 ItemTable::sim_hash() const {
    grim::Hasher64 h(0x4954454D53494D31ull);  // "ITEMSIM1"
    for (u32 i = 0; i < count_; ++i) {
        const ItemDef& d = defs_[i];
        h.update(d.name.view());
        const u8 slot = static_cast<u8>(d.slot);
        h.update(&slot, 1);
        u32 bits = 0;
        static_assert(sizeof(bits) == sizeof(f32));
        std::memcpy(&bits, &d.move_speed, 4);
        h.update(&bits, 4);
        std::memcpy(&bits, &d.move_speed_zoomed, 4);
        h.update(&bits, 4);
    }
    return h.digest();
}

u32 sandbox_loadout(const ItemTable& items, u16* out, u32 capacity) {
    static constexpr const char* kLoadout[] = {"fireball_staff", "stormcaller_staff", "hex_wand", "dagger"};
    u32 n = 0;
    for (const char* name : kLoadout) {
        const i32 id = items.find_id(name);
        if (id < 0 || n >= capacity) continue;
        out[n++] = static_cast<u16>(id);
    }
    return n;
}

}  // namespace game

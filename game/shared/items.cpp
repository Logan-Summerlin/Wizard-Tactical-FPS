// items.gdf loader (docs/design/game.md 8).
#include "game/shared/items.h"

#include <cstring>

#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace game {

ItemSlot item_slot_from_name(std::string_view name) {
    if (name == "primary") return ItemSlot::Primary;
    if (name == "secondary") return ItemSlot::Secondary;
    if (name == "melee") return ItemSlot::Melee;
    if (name == "utility") return ItemSlot::Utility;
    if (name == "equipment") return ItemSlot::Equipment;
    if (name == "objective") return ItemSlot::Objective;
    return ItemSlot::None;
}

const char* item_slot_name(ItemSlot slot) {
    switch (slot) {
        case ItemSlot::Primary: return "primary";
        case ItemSlot::Secondary: return "secondary";
        case ItemSlot::Melee: return "melee";
        case ItemSlot::Utility: return "utility";
        case ItemSlot::Equipment: return "equipment";
        case ItemSlot::Objective: return "objective";
        case ItemSlot::None:
        case ItemSlot::Count: break;
    }
    return "";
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

// Gold amounts: negative -> 0, at most 65535 (PlayerState carries gold in 16 bits).
u32 sane_gold(i32 v) { return v <= 0 ? 0u : (v > 65535 ? 65535u : static_cast<u32>(v)); }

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
        d.cost = sane_gold(node.get_i32("cost", 0));
        d.upgrade_cost = sane_gold(node.get_i32("upgrade_cost", 0));
        d.kill_reward = sane_gold(node.get_i32("kill_reward", 0));
        const i32 carry = node.get_i32("max_carry", 1);
        d.max_carry = static_cast<u8>(carry < 1 ? 1 : (carry > 4 ? 4 : carry));
        const f32 seal = node.get_f32("seal_time", 0.0f);
        d.seal_time = grim::is_finite(seal) && seal > 0.0f ? (seal > 120.0f ? 120.0f : seal) : 0.0f;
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
        // Economy fields (MVP M3): hashed only when set, so Phase 1 tables keep their hash.
        const u32 extra[] = {d.cost, d.upgrade_cost, d.kill_reward, d.max_carry != 1 ? d.max_carry : 0u};
        for (const u32 v : extra) {
            if (v) h.update(&v, 4);
        }
        if (d.seal_time > 0.0f) {
            std::memcpy(&bits, &d.seal_time, 4);
            h.update(&bits, 4);
        }
    }
    return h.digest();
}

u32 item_slot_order(ItemSlot slot) {
    switch (slot) {
        case ItemSlot::Primary: return 1;
        case ItemSlot::Secondary: return 2;
        case ItemSlot::Melee: return 3;
        case ItemSlot::Utility: return 4;
        case ItemSlot::Objective: return 5;
        case ItemSlot::Equipment: return 6;
        case ItemSlot::None:
        case ItemSlot::Count: break;
    }
    return 7;
}

u32 inventory_select_index(const ItemTable& items, const u16* inventory, u32 count, u32 held, u32 last_held,
                           u8 item_select) {
    if (count == 0 || item_select == 0) return count;
    const u32 cur = held < count ? held : 0;
    if (item_select == kItemSelectNext) return (cur + 1) % count;
    if (item_select == kItemSelectPrev) return (cur + count - 1) % count;
    if (item_select == kItemSelectLast) return last_held < count ? last_held : count;
    if (item_select >= 1 && item_select <= count) return item_select - 1u;
    if (item_select > kItemSelectSlotBase && item_select < kItemSelectSlotBase + static_cast<u8>(ItemSlot::Count)) {
        const ItemSlot want = static_cast<ItemSlot>(item_select - kItemSelectSlotBase);
        // Holding an item of this slot: the next one of the slot (cycle); else the first.
        const bool holding = held < count && items.at(inventory[held]).slot == want;
        const u32 start = holding ? held + 1 : 0;
        for (u32 k = 0; k < count; ++k) {
            const u32 i = (start + k) % count;
            if (items.at(inventory[i]).slot == want) return i;
        }
    }
    return count;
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

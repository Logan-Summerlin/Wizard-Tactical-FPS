// Fuzz target: item and spell definitions (game/shared/items.h, spell_defs.h): ItemTable::load_gdf and
// SpellTable::load_gdf. Input: items.gdf text.
#include <memory>

#include "game/shared/items.h"
#include "game/shared/spell_defs.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

void check_items(const ItemTable& items) {
    check(items.count() <= kMaxItemDefs);
    for (u32 i = 0; i < items.count(); ++i) {
        const ItemDef& d = items.at(i);
        const i32 found = items.find_id(d.name.view());
        check(!d.name.empty() && found >= 0 && static_cast<u32>(found) <= i);
        check(d.slot < ItemSlot::Count && d.max_carry >= 1);
    }
}

void check_cast(const SpellTable& spells, const CastDef& c) {
    check(c.delivery <= CastDelivery::Leap);
    check(c.delivery != CastDelivery::Barrier || c.barrier.enabled);
    check(c.delivery != CastDelivery::Leap || c.self_impulse > 0.0f);
    check(c.thrown.on_blast_count <= kMaxOnBlast);
    check(c.thrown.fuse != FuseKind::Proximity || c.thrown.trigger_radius > 0.0f);
    check(!c.channel || c.automatic);
    check(c.chain.count <= 8 && c.bounce_mult >= 0.0f && c.bounce_mult <= 1.0f);
    check(c.pellets >= 1 && c.burst >= 1 && c.zoom.count <= kMaxZoomLevels);
    check(c.drift < 0 || spells.drift(c.drift) != nullptr);
    check(!(c.draw.time > 0.0f) || !(c.draw.min_time > c.draw.time));
}

void check_spells(const ItemTable& items, const SpellTable& spells) {
    check(spells.item_count() <= items.count());
    for (u32 i = 0; i < items.count(); ++i) {
        const ItemSpellDef* def = spells.item(i);
        if (!def) continue;
        check(def->item_id == i);
        for (const CastDef& c : def->cast) {
            if (c.defined) check_cast(spells, c);
        }
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 256 * 1024) return 0;
    const std::string_view text = as_text(data, size);
    const auto items = std::make_unique<ItemTable>();
    const auto spells = std::make_unique<SpellTable>();
    if (!items->load_gdf(text, "fuzz.gdf").ok()) {
        check(items->count() == 0);  // an error leaves the table empty
        return 0;
    }
    check_items(*items);
    const bool spells_ok = spells->load_gdf(text, "fuzz.gdf", *items).ok();
    if (spells_ok) check_spells(*items, *spells);
    // Deterministic: a second load of the same text gives the same tables.
    const auto items2 = std::make_unique<ItemTable>();
    const auto spells2 = std::make_unique<SpellTable>();
    check(items2->load_gdf(text, "fuzz.gdf").ok() && items2->sim_hash() == items->sim_hash());
    check(spells2->load_gdf(text, "fuzz.gdf", *items2).ok() == spells_ok);
    check(!spells_ok || spells2->sim_hash() == spells->sim_hash());
    return 0;
}

// Fuzz target: item and spell definitions (game/shared/items.h,
// spell_defs.h): ItemTable::load_gdf and SpellTable::load_gdf on hostile
// items.gdf text, including the MVP M2/M3 keys (draw_time, min_draw,
// speed_min_draw, damage_min_draw, zoom_levels, glint, spread_zoomed, action,
// max_carry, upgrade_cost, kill_reward, seal_time, the objective slot) and the arsenal v2 keys
// (channel, stream, chain, aura, pass_through, bounces, bounce_mult, tick_rate, channel_fx).
//
// Input: GDF text. Checks: the item table stays within kMaxItemDefs, every
// item finds itself by name (the first of equal names), slots and sides are
// in range, max_carry >= 1; the spell table describes only items of the
// table, every defined cast has a known delivery, at least one pellet and
// burst, at most kMaxZoomLevels zoom levels, a drift index that exists, and a
// draw whose minimum is not longer than the full draw; loading the same text
// again gives the same tables (sim hashes) -- the loaders are deterministic.
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string_view>

#include "game/shared/items.h"
#include "game/shared/spell_defs.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using game::ItemTable;
using game::SpellTable;

void check(bool ok) {
    if (!ok) std::abort();  // invariant violated: a real bug, keep the crash
}

void check_items(const ItemTable& items) {
    check(items.count() <= game::kMaxItemDefs);
    for (grim::u32 i = 0; i < items.count(); ++i) {
        const game::ItemDef& d = items.at(i);
        check(!d.name.empty());
        const grim::i32 found = items.find_id(d.name.view());
        check(found >= 0 && static_cast<grim::u32>(found) <= i);
        check(d.slot < game::ItemSlot::Count);
        check(d.max_carry >= 1);
    }
}

void check_spells(const ItemTable& items, const SpellTable& spells) {
    check(spells.item_count() <= items.count());
    for (grim::u32 i = 0; i < items.count(); ++i) {
        const game::ItemSpellDef* def = spells.item(i);
        if (!def) continue;
        check(def->item_id == i);
        for (const game::CastDef& c : def->cast) {
            if (!c.defined) continue;
            check(c.delivery <= game::CastDelivery::Leap);
            check(c.delivery != game::CastDelivery::Barrier || c.barrier.enabled);
            check(c.delivery != game::CastDelivery::Leap || c.self_impulse > 0.0f);
            check(c.thrown.on_blast_count <= game::kMaxOnBlast);
            check(c.thrown.fuse != game::FuseKind::Proximity || c.thrown.trigger_radius > 0.0f);
            check(!c.channel || c.automatic);
            check(c.chain.count <= 8 && c.bounce_mult >= 0.0f && c.bounce_mult <= 1.0f);
            check(c.pellets >= 1 && c.burst >= 1);
            check(c.zoom.count <= game::kMaxZoomLevels);
            check(c.drift < 0 || spells.drift(c.drift) != nullptr);
            check(!(c.draw.time > 0.0f) || !(c.draw.min_time > c.draw.time));
        }
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* /*argc*/, char*** /*argv*/) {
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 256 * 1024) return 0;
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    auto items = std::make_unique<ItemTable>();
    auto spells = std::make_unique<SpellTable>();
    if (!items->load_gdf(text, "fuzz.gdf").ok()) {
        check(items->count() == 0);  // an error leaves the table empty
        return 0;
    }
    check_items(*items);
    const bool spells_ok = spells->load_gdf(text, "fuzz.gdf", *items).ok();
    if (spells_ok) check_spells(*items, *spells);
    // Deterministic: a second load of the same text gives the same tables.
    auto items2 = std::make_unique<ItemTable>();
    auto spells2 = std::make_unique<SpellTable>();
    check(items2->load_gdf(text, "fuzz.gdf").ok());
    check(items2->sim_hash() == items->sim_hash());
    check(spells2->load_gdf(text, "fuzz.gdf", *items2).ok() == spells_ok);
    if (spells_ok) check(spells2->sim_hash() == spells->sim_hash());
    return 0;
}

// Definitions the game client reads for itself (see cl_local.h): the
// archetypes (the HUD's signature slot, the Barrier's preview), the spell
// table of the item table it shows (zoom levels for the field of view, cast
// deliveries for the buy menu), and the frame's mode helpers. A remote client
// has no server world, so it loads defs/items.gdf from its own content.
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/fs/fs.h"
#include "game/client/cl_local.h"

namespace game {

namespace {

struct DefsState {
    ArchetypeTable* archetypes = nullptr;
    SpellTable* spells = nullptr;
    const ItemTable* items = nullptr;  // the table `spells` was loaded for
    u32 item_count = 0;
};

DefsState& ds() {
    static DefsState s;
    return s;
}

void load_spells(DefsState& s, const ItemTable& items) {
    if (s.spells) grim::mem_delete(s.spells);
    s.spells = grim::mem_new<SpellTable>(grim::MemTag::Game);
    s.items = &items;
    s.item_count = items.count();
    if (grim::fs_initialized() && grim::fs_exists("defs/items.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/items.gdf", grim::MemTag::Temp);
        if (text && s.spells->load_gdf(text->text(), "defs/items.gdf", items).ok()) return;
        grim::log_warn("client: defs/items.gdf: unreadable spell definitions, using the built-in ones");
    }
    s.spells->load_builtin(items);
}

}  // namespace

const SpellTable& cl_spells(const ItemTable& items) {
    DefsState& s = ds();
    if (!s.spells || s.items != &items || s.item_count != items.count()) load_spells(s, items);
    return *s.spells;
}

const ArchetypeTable& cl_archetypes() {
    DefsState& s = ds();
    if (s.archetypes) return *s.archetypes;
    s.archetypes = grim::mem_new<ArchetypeTable>(grim::MemTag::Game);
    if (grim::fs_initialized() && grim::fs_exists("defs/archetypes.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/archetypes.gdf", grim::MemTag::Temp);
        if (text && s.archetypes->load_gdf(text->text(), "defs/archetypes.gdf").ok()) return *s.archetypes;
    }
    s.archetypes->load_builtin();
    return *s.archetypes;
}

void cl_defs_shutdown() {
    DefsState& s = ds();
    if (s.spells) grim::mem_delete(s.spells);
    if (s.archetypes) grim::mem_delete(s.archetypes);
    s = DefsState{};
}

bool cl_frame_sunder(const ClientFrame& frame) { return frame.cs && frame.cs->get(kCsMode) == "sunder"; }

bool cl_frame_sunder_hud(const ClientFrame& frame, SunderHud* out) {
    return cl_frame_sunder(frame) && sunder_hud_decode(frame.cs->get(kCsModeState), out);
}

}  // namespace game

// Definitions the game client reads for itself (see cl_local.h): the archetypes (the HUD's signature slot, the
// Barrier's preview), the spell table of the item table it shows (zoom levels for the field of view, cast deliveries
// for the buy menu), and the frame's mode helpers.
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/fs/fs.h"
#include "game/client/cl_local.h"
#include "game/server/sv_main.h"

namespace game {

namespace {

struct DefsState {
    ArchetypeTable* archetypes = nullptr;
    SpellTable* spells = nullptr;
    const ItemTable* items = nullptr;  // the table `spells` was loaded for
    u32 version = 0;                   // sv_definitions_version() they were loaded at
};

DefsState& ds() {
    static DefsState s;
    return s;
}

void load_spells(DefsState& s, const ItemTable& items) {
    if (s.spells) grim::mem_delete(s.spells);
    s.spells = grim::mem_new<SpellTable>(grim::MemTag::Game);
    s.items = &items;
    if (grim::fs_initialized() && grim::fs_exists("defs/items.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/items.gdf", grim::MemTag::Temp);
        if (text && s.spells->load_gdf(text->text(), "defs/items.gdf", items).ok()) return;
        grim::log_warn("client: defs/items.gdf: unreadable spell definitions, using the built-in ones");
    }
    s.spells->load_builtin(items);
}

// Drops the tables when the server's definitions, the items they go with, were read again (`reload_defs`, a new map).
DefsState& current() {
    DefsState& s = ds();
    if (s.version != sv_definitions_version()) {
        cl_defs_shutdown();
        s.version = sv_definitions_version();
    }
    return s;
}

}  // namespace

const SpellTable& cl_spells(const ItemTable& items) {
    DefsState& s = current();
    if (!s.spells || s.items != &items) load_spells(s, items);
    return *s.spells;
}

const ArchetypeTable& cl_archetypes() {
    DefsState& s = current();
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

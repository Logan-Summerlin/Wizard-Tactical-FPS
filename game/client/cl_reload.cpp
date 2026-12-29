// Live reload of effects, sprites, materials, held items and sounds (see cl_reload.h).
#include "game/client/cl_reload.h"

#include <string_view>

#include "engine/audio/audio.h"
#include "engine/core/array.h"
#include "engine/core/log.h"
#include "engine/fs/fs.h"
#include "engine/render/fx.h"
#include "engine/render/fx_defs.h"
#include "engine/render/sprite.h"
#include "game/client/cl_character.h"
#include "game/client/cl_local.h"

namespace game {
namespace {

constexpr const char* kSoundDefs = "sounds/sounds.gdf";

grim::Array<grim::FsWatchId>& watches() {
    static grim::Array<grim::FsWatchId> ids(grim::MemTag::Game);
    return ids;
}

void watch(std::string_view path, grim::FsWatchFn fn) {
    if (const grim::FsWatchId id = grim::fs_watch(path, fn, nullptr)) watches().push_back(id);
}

void report(const char* path, const grim::Status& st) {
    if (st) {
        grim::log_info("reload: %s", path);
    } else {
        grim::log_warn("reload: %s", st.error().message);
    }
}

// Effects name sprites by number, and the map's glows do too: both tables are read, and the world is shown anew.
void on_effects(const char* path, void*) {
    grim::fx_stop_all();
    grim::Status st = grim::sprite_defs_load();
    if (st) st = grim::fx_defs_load();
    report(path, st);
    cl_rebind_map();
}

void on_materials(const char* path, void*) {
    report(path, {});
    cl_rebind_map();
}

void on_held(const char* path, void*) {
    report(path, {});
    character_reload_items();
}

void on_sound(const char* path, void*) { report(path, grim::sound_reload(path)); }

void on_sound_defs(const char* path, void*) {
    report(path, grim::sound_defs_load(path));
    cl_rebind_map();  // the ambient loops look their sounds up when the map is bound
}

}  // namespace

void reload_init() {
    if (!grim::fs_dev_mode()) return;
    watch("sprites/sprites.gdf", on_effects);
    watch("defs/fx.gdf", on_effects);
    watch("defs/materials.gdf", on_materials);
    watch("defs/held.gdf", on_held);
    if (!grim::audio_initialized()) return;
    watch(kSoundDefs, on_sound_defs);
    for (u32 i = 0; i < grim::sound_def_count(); ++i) {
        if (const grim::SoundDef* def = grim::sound_def_get(grim::SoundDefId{i + 1})) watch(def->file.view(), on_sound);
    }
}

void reload_shutdown() {
    for (const grim::FsWatchId id : watches()) grim::fs_unwatch(id);
    watches().reset();
}

}  // namespace game

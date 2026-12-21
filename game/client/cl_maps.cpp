// The shipped-map list of the Play Offline picker (see cl_maps.h).
#include "game/client/cl_maps.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"

namespace game {

grim::Status MapList::parse(std::string_view text, const char* source_name) {
    count_ = 0;
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key != "map" || n.value_count() != 1 || !n.has_block) {
            grim::log_warn("%s:%u: expected 'map <name> { ... }'; skipped", source_name, n.line);
            continue;
        }
        if (count_ == kMaxMapInfos) break;
        MapInfo& m = maps_[count_++];
        m = MapInfo{};
        m.name.assign(n.value(0));
        m.title.assign(n.get_str("title", n.value(0)));
        m.description.assign(n.get_str("description"));
        m.sky.assign(n.get_str("sky"));
    }
    return grim::Status::success();
}

grim::i32 MapList::find(std::string_view name) const {
    for (u32 i = 0; i < count_; ++i) {
        if (maps_[i].name.view() == name) return static_cast<grim::i32>(i);
    }
    return -1;
}

u32 maps_available(const MapList& list, MapExistsFn exists, void* user, u8 out[kMaxMapInfos]) {
    u32 n = 0;
    for (u32 i = 0; i < list.count() && n < kMaxMapInfos; ++i) {
        if (exists(list.at(i).name.view(), user)) out[n++] = static_cast<u8>(i);
    }
    return n;
}

u32 map_choice(const MapList& list, const u8* available, u32 count, std::string_view chosen,
               std::string_view fallback) {
    if (chosen == kMapRandom && count > 0) return count;
    for (const std::string_view want : {chosen, fallback}) {
        for (u32 i = 0; i < count; ++i) {
            if (list.at(available[i]).name.view() == want) return i;
        }
    }
    return 0;
}

}  // namespace game

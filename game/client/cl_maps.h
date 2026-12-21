// The shipped maps (docs/design/client.md 8): content/defs/maps.gdf lists them for the Play
// Offline map picker (and tools/ci/mem_check.py's default maps). The menu offers the listed maps
// whose compiled maps/<name>.gbsp exists in the game data, plus a random pick among them.
//
// maps.gdf (typed schema: class `map` at the end of content/defs/defschema.gdf):
//
//   map <name> {                      // maps/<name>.gbsp
//       title       "<title>"         // as the menu shows it
//       description "<one line>"
//       sky         "<sky box>"       // its sky (textures/sky/sky_gold)
//   }
//
// Load-time parse (allocates through the GDF parser); the lookups allocate nothing.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace game {

using grim::u32;
using grim::u8;

inline constexpr u32 kMaxMapInfos = 16;

struct MapInfo {
    grim::FixedString<32> name;
    grim::FixedString<48> title;
    grim::FixedString<128> description;
    grim::FixedString<48> sky;
};

class MapList {
public:
    // Parses maps.gdf; a statement that is not `map <name> { ... }` is skipped with a warning.
    // Fails only when the text does not parse.
    grim::Status parse(std::string_view text, const char* source_name);
    u32 count() const { return count_; }
    const MapInfo& at(u32 i) const { return maps_[i < count_ ? i : 0]; }
    // Index of the map named `name`; -1 when the list lacks it.
    grim::i32 find(std::string_view name) const;

private:
    MapInfo maps_[kMaxMapInfos];
    u32 count_ = 0;
};

// The maps of `list` that `exists` says are playable, as indices into `list` in file order.
// Returns how many were written to `out` (at most kMaxMapInfos).
using MapExistsFn = bool (*)(std::string_view name, void* user);
u32 maps_available(const MapList& list, MapExistsFn exists, void* user, u8 out[kMaxMapInfos]);

// The value of ui_map that means "a random available map".
inline constexpr const char* kMapRandom = "random";

// The picker's current choice among `available` (`count` of them) and the random entry: the
// index of `chosen` in `available`, `count` for kMapRandom, else the index of `fallback`
// (ui_offline_map), else 0.
u32 map_choice(const MapList& list, const u8* available, u32 count, std::string_view chosen, std::string_view fallback);

}  // namespace game

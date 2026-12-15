// Bridge step 1-4: prepare a .map for ericw-tools.
//
// Implements the "ericw-tools translation table" of
// tools/content_gen/mapgen/README.md (the Python reference is
// tools/content_gen/bridge_check.py):
//
//   * worldspawn: "wad" removed, "_wad" "grim_bridge.wad" set;
//   * light_environment (at most one, point entity) is removed and becomes
//     worldspawn _sunlight / _sun_mangle / _sunlight_color / _sunlight2 /
//     _sunlight2_color / _sunlight_penumbra;
//   * light_spot -> light: "angle" dropped, "_cone" (default 40) -> "angle",
//     "mangle" defaults to "0 -90 0";
//   * light_style_controller is removed (runtime only);
//   * bare liquid texture file names become their '*' names (water1 -> *water1);
//   * everything else is copied unchanged.
//
// The names-only WAD2 holds one miptex header (name, width, height, no
// pixels) per texture the map uses plus every tool texture.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace grimc {

constexpr const char* kBridgeWadName = "grim_bridge.wad";

struct TranslateResult {
    std::vector<std::string> notes;      // human-readable summary of what changed
    std::vector<std::string> textures;   // canonical texture names used by the map (sorted, unique)
    int renamed_faces = 0;               // liquid faces renamed to their '*' name
};

// Translates `map` in place (call on a copy of the source map). Throws on
// rule violations (second light_environment, brush light_environment,
// malformed _light, texture names that break the bridge rule).
TranslateResult translate_for_ericw(MapFile& map, const MaterialDb& materials);

// Validates a texture name against the bridge rule (throws Error).
void validate_texture_name(std::string_view name);

// WAD2 with lump type 0x44 entries holding only the 40-byte miptex header.
std::vector<u8> build_names_only_wad(const std::map<std::string, std::pair<u32, u32>>& sizes);

}  // namespace grimc

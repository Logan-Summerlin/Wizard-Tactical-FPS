// Bridge step 1-4: prepare a .map for ericw-tools.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace grimc {

constexpr const char* kBridgeWadName = "grim_bridge.wad";

struct TranslateResult {
    std::vector<std::string> notes;     // human-readable summary of what changed
    std::vector<std::string> textures;  // canonical texture names used by the map (sorted, unique)
    int renamed_faces = 0;              // liquid faces renamed to their '*' name
};

// Translates `map` in place (call on a copy of the source map). Throws on rule violations (second light_environment,
// brush light_environment, malformed _light, texture names that break the bridge rule).
TranslateResult translate_for_ericw(MapFile& map, const MaterialDb& materials);

// Validates a texture name against the bridge rule (throws Error).
void validate_texture_name(std::string_view name);

// WAD2 with lump type 0x44 entries holding only the 40-byte miptex header.
std::vector<u8> build_names_only_wad(const std::map<std::string, std::pair<u32, u32>>& sizes);

}  // namespace grimc

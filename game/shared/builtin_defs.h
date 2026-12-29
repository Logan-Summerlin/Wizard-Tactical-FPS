// The definition files the game falls back to when it runs without content: content/defs/<name>.gdf as they were when
// the game was built. The build generates the texts (cmake/EmbedDefs.cmake), so there is no second copy to keep equal.
#pragma once

#include <string_view>

namespace game {

std::string_view builtin_items_gdf();
std::string_view builtin_archetypes_gdf();
std::string_view builtin_bots_gdf();
std::string_view builtin_surfaces_gdf();

}  // namespace game

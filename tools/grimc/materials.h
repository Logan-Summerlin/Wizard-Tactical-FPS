// Texture names, material flags and texture sizes for the bridge.
//
// Naming rule (architecture.md §6, formats.md §6): map texture names are at
// most 15 characters, lower case, flat namespace. Prefixes: 'sky' sky, '*'
// (or '!') liquid, '{' alpha-tested, '+0'..'+9' animated; tool textures
// clip, skip, hint, trigger, origin, nodraw are never drawn.
//
// The file of a texture is <textures>/<stem>.png where the stem drops a
// leading '*' ('*' is not a legal Windows file name character):
// '*water1' -> water1.png, '{grate1' -> {grate1.png.
//
// content/defs/materials.gdf adds flags (alphatest, fullbright, nodraw, sky,
// liquid) and collision contents for tool textures; a material named '*x'
// makes the bare name 'x' an alias the bridge rewrites to '*x'.
#pragma once

#include <map>
#include <string>
#include <string_view>

#include "tools/grimc/grimc_common.h"

namespace grimc {

constexpr size_t kMaxTextureName = 15;

// Texture categories by name.
bool is_sky_texture(std::string_view name);
bool is_liquid_texture(std::string_view name);
bool is_alpha_texture(std::string_view name);
bool is_animated_texture(std::string_view name);
bool is_tool_texture(std::string_view name);   // clip skip hint trigger origin nodraw
std::string texture_file_stem(std::string_view name);
// Liquid contents for a liquid texture name: *slime* -> slime, *lava* -> lava, else water.
u32 liquid_contents(std::string_view name);

struct MaterialDef {
    std::string name;
    u32 flags = 0;              // gbsp::MaterialFlags from the 'flags' statement
    std::string contents;       // 'contents' statement (tool textures), may be empty
};

class MaterialDb {
public:
    // Loads materials.gdf (throws on syntax errors). Missing file: no-op.
    void load(const fs::path& gdf_path);
    void add(const MaterialDef& def) { defs_[to_lower(def.name)] = def; }
    const MaterialDef* find(std::string_view name) const;
    size_t size() const { return defs_.size(); }

    // Canonical map name: bare liquid file names become their '*' material
    // name ('water1' -> '*water1', matched case-insensitively); other names
    // are returned unchanged (the bridge rule then rejects upper case).
    std::string canonical_name(std::string_view name) const;
    // gbsp::MaterialFlags for a texture: prefix rules OR the definition's flags.
    u32 material_flags(std::string_view name) const;

private:
    std::map<std::string, MaterialDef> defs_;
};

// Texture size from <textures_dir>/<stem>.png (PNG header only). Returns
// false if the file is missing or unreadable.
bool png_texture_size(const fs::path& textures_dir, std::string_view name, u32* width, u32* height);

// Size for the bridge WAD: the PNG, else 64x64 with a warning (once per name).
void texture_size_or_default(const fs::path& textures_dir, std::string_view name, u32* width, u32* height);

}  // namespace grimc

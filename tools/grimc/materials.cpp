// MaterialDb: texture name rules, material flags and texture sizes (see materials.h).
#include "tools/grimc/materials.h"

#include <set>

#include "engine/core/gdf.h"
#include "engine/formats/gbsp.h"
#include "stb_image.h"

namespace grimc {

bool is_sky_texture(std::string_view name) { return starts_with(to_lower(name), "sky"); }

bool is_liquid_texture(std::string_view name) { return !name.empty() && (name[0] == '*' || name[0] == '!'); }

bool is_alpha_texture(std::string_view name) { return !name.empty() && name[0] == '{'; }

bool is_animated_texture(std::string_view name) {
    return name.size() >= 2 && name[0] == '+' &&
           ((name[1] >= '0' && name[1] <= '9') || (name[1] >= 'a' && name[1] <= 'j'));
}

bool is_tool_texture(std::string_view name) {
    const std::string n = to_lower(name);
    return n == "clip" || n == "skip" || n == "hint" || n == "trigger" || n == "origin" || n == "nodraw";
}

std::string texture_file_stem(std::string_view name) {
    if (!name.empty() && name[0] == '*') name.remove_prefix(1);
    return std::string(name);
}

u32 liquid_contents(std::string_view name) {
    const std::string n = to_lower(name);
    if (n.find("slime") != std::string::npos) return grim::gbsp::kContentsSlime;
    if (n.find("lava") != std::string::npos) return grim::gbsp::kContentsLava;
    return grim::gbsp::kContentsWater;
}

void MaterialDb::load(const fs::path& gdf_path) {
    std::error_code ec;
    if (!fs::exists(gdf_path, ec)) return;
    const std::string text = read_text_file(gdf_path);
    grim::GdfDocument doc(grim::MemTag::Tools);
    const grim::Status st = grim::gdf_parse(text, gdf_path.string().c_str(), doc);
    if (!st) fail("%s", st.error().message);
    for (const grim::GdfNode& node : doc.root().children()) {
        if (node.key != "material" || node.values.empty()) continue;
        MaterialDef def;
        def.name = to_lower(node.values[0]);
        if (const grim::GdfNode* flags = node.find("flags")) {
            for (std::string_view f : flags->values) {
                const std::string fl = to_lower(f);
                if (fl == "alphatest") def.flags |= grim::gbsp::kMatAlphaTest;
                else if (fl == "fullbright") def.flags |= grim::gbsp::kMatFullbright;
                else if (fl == "nodraw") def.flags |= grim::gbsp::kMatNoDraw;
                else if (fl == "sky") def.flags |= grim::gbsp::kMatSky;
                else if (fl == "liquid") def.flags |= grim::gbsp::kMatLiquid;
                else if (fl == "animated") def.flags |= grim::gbsp::kMatAnimated;
                else warn("%s:%u: unknown material flag '%s'", gdf_path.string().c_str(), flags->line, fl.c_str());
            }
        }
        def.contents = to_lower(node.get_str("contents"));
        add(def);
    }
}

const MaterialDef* MaterialDb::find(std::string_view name) const {
    const auto it = defs_.find(to_lower(name));
    return it == defs_.end() ? nullptr : &it->second;
}

std::string MaterialDb::canonical_name(std::string_view name) const {
    const std::string n = to_lower(name);
    if (n.empty() || n[0] == '*' || n[0] == '!') return std::string(name);
    if (find(n) == nullptr && find("*" + n) != nullptr) return "*" + n;
    return std::string(name);
}

u32 MaterialDb::material_flags(std::string_view name) const {
    using namespace grim::gbsp;
    u32 flags = 0;
    if (is_sky_texture(name)) flags |= kMatSky;
    if (is_liquid_texture(name)) flags |= kMatLiquid;
    if (is_alpha_texture(name)) flags |= kMatAlphaTest;
    if (is_animated_texture(name)) flags |= kMatAnimated;
    if (is_tool_texture(name)) flags |= kMatNoDraw;
    if (const MaterialDef* def = find(name)) flags |= def->flags;
    return flags;
}

bool png_texture_size(const fs::path& textures_dir, std::string_view name, u32* width, u32* height) {
    if (textures_dir.empty()) return false;
    const fs::path png = textures_dir / (texture_file_stem(name) + ".png");
    std::error_code ec;
    if (!fs::is_regular_file(png, ec)) return false;
    int w = 0, h = 0, comp = 0;
    if (!stbi_info(png.string().c_str(), &w, &h, &comp) || w <= 0 || h <= 0 || w > 65535 || h > 65535) return false;
    *width = static_cast<u32>(w);
    *height = static_cast<u32>(h);
    return true;
}

void texture_size_or_default(const fs::path& textures_dir, std::string_view name, u32* width, u32* height) {
    if (png_texture_size(textures_dir, name, width, height)) return;
    static std::set<std::string> warned;
    const std::string key = to_lower(name);
    if (warned.insert(key).second) {
        warn("texture '%s' not found in '%s' (expected %s.png): using 64x64", key.c_str(),
             textures_dir.string().c_str(), texture_file_stem(key).c_str());
    }
    *width = 64;
    *height = 64;
}

}  // namespace grimc

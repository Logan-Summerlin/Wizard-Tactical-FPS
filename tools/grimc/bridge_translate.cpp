// Rewrites a .map into what ericw-tools accepts and builds the names-only texture WAD (see bridge_translate.h).
#include "tools/grimc/bridge_translate.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace grimc {

namespace {

std::vector<double> floats_of(const std::string& text, const char* what) {
    std::vector<double> out;
    for (std::string_view part : split_ws(text)) {
        double v = 0;
        if (!parse_double(part, &v))
            fail("malformed number '%.*s' in %s", static_cast<int>(part.size()), part.data(), what);
        out.push_back(v);
    }
    return out;
}

std::string join_nums(const std::vector<double>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) s += ' ';
        s += fmt_num(v[i]);
    }
    return s;
}

void put_u32(std::vector<u8>& out, u32 v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>(v >> (8 * i)));
}

}  // namespace

void validate_texture_name(std::string_view name) {
    if (name.empty()) fail("empty texture name");
    if (name.size() > kMaxTextureName) {
        fail("texture name '%.*s' is longer than %zu characters (bridge rule)", static_cast<int>(name.size()),
             name.data(), kMaxTextureName);
    }
    for (char c : name) {
        if (c == ' ' || c == '\t' || (c >= 'A' && c <= 'Z') || static_cast<unsigned char>(c) < 32 || c == '"') {
            fail("texture name '%.*s' must be lower case without spaces (bridge rule)", static_cast<int>(name.size()),
                 name.data());
        }
    }
}

TranslateResult translate_for_ericw(MapFile& map, const MaterialDb& materials) {
    TranslateResult r;
    if (map.entities.empty() || map.entities[0].classname() != "worldspawn")
        fail("the first entity must be worldspawn");
    MapEntity& world = map.entities[0];
    world.remove("wad");
    world.set("_wad", kBridgeWadName);
    r.notes.push_back(format("worldspawn: \"_wad\" \"%s\"", kBridgeWadName));

    // light_environment -> worldspawn sun keys.
    int suns = 0;
    for (const MapEntity& e : map.entities) {
        if (e.classname() != "light_environment") continue;
        if (++suns > 1) fail("at most one light_environment is supported by the bridge (line %d)", e.line);
        if (!e.brushes.empty()) fail("light_environment must be a point entity (line %d)", e.line);
        double intensity = 200.0;
        std::vector<double> color;
        const std::vector<double> light = floats_of(e.get("_light"), "light_environment _light");
        if (light.size() == 1) {
            intensity = light[0];
        } else if (light.size() == 4) {  // Source style "r g b brightness"
            color.assign(light.begin(), light.begin() + 3);
            intensity = light[3];
        } else if (!light.empty()) {
            fail("light_environment \"_light\" must be \"n\" or \"r g b n\" (line %d)", e.line);
        }
        if (!e.get("_color").empty()) color = floats_of(e.get("_color"), "light_environment _color");
        double yaw = 0, pitch = -90;
        if (!e.get("mangle").empty()) {
            const std::vector<double> m = floats_of(e.get("mangle"), "light_environment mangle");
            if (m.size() < 2) fail("light_environment \"mangle\" needs yaw and pitch (line %d)", e.line);
            yaw = m[0];
            pitch = m[1];
        } else {
            const std::string a = e.get("angle", "0");
            const std::string p = e.get("pitch", "-90");
            if (!a.empty() && !parse_double(a, &yaw))
                fail("light_environment \"angle\" is not a number (line %d)", e.line);
            if (!p.empty() && !parse_double(p, &pitch))
                fail("light_environment \"pitch\" is not a number (line %d)", e.line);
        }
        world.set("_sunlight", fmt_num(intensity));
        world.set("_sun_mangle", fmt_num(yaw) + " " + fmt_num(pitch) + " 0");
        if (!color.empty()) world.set("_sunlight_color", join_nums(color));
        if (!e.get("_ambient").empty()) world.set("_sunlight2", e.get("_ambient"));
        if (!e.get("_ambient_color").empty()) world.set("_sunlight2_color", e.get("_ambient_color"));
        if (!e.get("_penumbra").empty()) world.set("_sunlight_penumbra", e.get("_penumbra"));
        r.notes.push_back(format("light_environment -> worldspawn _sunlight %s, _sun_mangle %s %s 0",
                                 fmt_num(intensity).c_str(), fmt_num(yaw).c_str(), fmt_num(pitch).c_str()));
    }
    map.entities.erase(std::remove_if(map.entities.begin(), map.entities.end(),
                                      [](const MapEntity& e) { return e.classname() == "light_environment"; }),
                       map.entities.end());

    // light_spot -> light with ericw spot keys.
    int spots = 0;
    for (MapEntity& e : map.entities) {
        if (e.classname() != "light_spot") continue;
        std::string cone = e.get("_cone", "40");
        if (cone.empty()) cone = "40";
        e.set("classname", "light");
        e.remove("angle");
        e.remove("_cone");
        e.set("angle", cone);
        if (e.get("mangle").empty()) e.set("mangle", "0 -90 0");
        ++spots;
    }
    if (spots) r.notes.push_back(format("light_spot x%d -> light (mangle kept, _cone -> angle)", spots));

    // Runtime-only entities that ericw would treat as lights.
    const size_t before = map.entities.size();
    map.entities.erase(std::remove_if(map.entities.begin(), map.entities.end(),
                                      [](const MapEntity& e) { return e.classname() == "light_style_controller"; }),
                       map.entities.end());
    if (before != map.entities.size()) {
        r.notes.push_back(format("dropped %zu light_style_controller (runtime-only)", before - map.entities.size()));
    }

    // Texture names: canonicalise liquids, validate, collect.
    std::set<std::string> used;
    for (MapEntity& e : map.entities) {
        for (MapBrush& b : e.brushes) {
            for (MapFace& f : b.faces) {
                const std::string canonical = materials.canonical_name(f.texture);
                if (canonical != f.texture) {
                    ++r.renamed_faces;
                    f.texture = canonical;
                }
                validate_texture_name(f.texture);
                used.insert(f.texture);
            }
        }
    }
    if (r.renamed_faces) r.notes.push_back(format("%d liquid faces renamed to their '*' names", r.renamed_faces));
    r.textures.assign(used.begin(), used.end());
    return r;
}

std::vector<u8> build_names_only_wad(const std::map<std::string, std::pair<u32, u32>>& sizes) {
    // Layout: header (12 bytes), lump data (40 bytes each), directory (32 bytes each).
    std::vector<u8> out;
    const u32 count = static_cast<u32>(sizes.size());
    out.insert(out.end(), {'W', 'A', 'D', '2'});
    put_u32(out, count);
    put_u32(out, 12u + 40u * count);
    std::vector<u32> offsets;
    for (const auto& [name, size] : sizes) {
        validate_texture_name(name);
        offsets.push_back(static_cast<u32>(out.size()));
        char raw[16] = {};  // NUL-padded; validate_texture_name() keeps names <= 15 characters
        std::copy_n(name.data(), std::min(name.size(), sizeof(raw) - 1), raw);
        out.insert(out.end(), raw, raw + 16);
        put_u32(out, size.first);
        put_u32(out, size.second);
        for (int i = 0; i < 4; ++i) put_u32(out, 0);
    }
    size_t i = 0;
    for (const auto& [name, size] : sizes) {
        (void)size;
        put_u32(out, offsets[i++]);  // filepos
        put_u32(out, 40);            // disksize
        put_u32(out, 40);            // size
        out.push_back(0x44);         // type: miptex
        out.push_back(0);            // compression
        out.push_back(0);            // pad
        out.push_back(0);
        char raw[16] = {};  // NUL-padded; validate_texture_name() keeps names <= 15 characters
        std::copy_n(name.data(), std::min(name.size(), sizeof(raw) - 1), raw);
        out.insert(out.end(), raw, raw + 16);
    }
    return out;
}

}  // namespace grimc

// Records of what each compile step read (see compile_cache.h).
#include "tools/grimc/compile_cache.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <set>

#include "engine/core/hash.h"
#include "tools/grimc/process.h"

namespace grimc {

namespace {

// Bumped when the bridge calls the tools differently.
constexpr std::string_view kRecordVersion = "bridge 1";

bool is_light(const MapEntity& e) { return starts_with(e.classname(), "light"); }

// Worldspawn keys that only light reads (the translation puts the sun there too).
bool is_lighting_key(std::string_view key) {
    for (const std::string_view prefix : {"light", "_sun", "_minlight", "_bounce", "_dirt", "_range", "_gamma"}) {
        if (starts_with(key, prefix)) return true;
    }
    return false;
}

u64 hash_text(const std::string& text) { return grim::hash_bytes(text.data(), text.size()); }

std::string tool_identity(const ToolSetup& setup) {
    std::string out(kRecordVersion);
    for (const char* tool : {"qbsp", "vis", "light"}) {
        const fs::path exe = setup.ericw_dir / executable_name(tool);
        if (!fs::exists(exe)) continue;  // the bridge reports a missing tool when it runs it
        const std::vector<u8> bytes = read_file(exe);
        out += format(" %s %016" PRIx64, tool, grim::hash_bytes(bytes.data(), bytes.size()));
    }
    return out;
}

i32 leaf_contents(const Bsp2File& bsp, DVec3 p) {
    i32 n = bsp.models.empty() ? -1 : bsp.models[0].headnode[0];
    while (n >= 0) {
        const Bsp2Node& node = bsp.nodes[static_cast<size_t>(n)];
        const Bsp2Plane& plane = bsp.planes[static_cast<size_t>(node.plane)];
        const double d = p.x * plane.normal[0] + p.y * plane.normal[1] + p.z * plane.normal[2] - plane.dist;
        n = node.children[d >= 0 ? 0 : 1];
    }
    return bsp.leafs[static_cast<size_t>(-(n + 1))].contents;
}

bool same_place(DVec3 a, DVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

}  // namespace

CompileRecord make_compile_record(const MapFile& map, const std::vector<u8>& wad, const ToolSetup& setup) {
    std::set<std::string> aimed_at;  // targetnames of what the lights point to
    for (const MapEntity& e : map.entities) {
        if (is_light(e) && e.has("target")) aimed_at.insert(e.get("target"));
    }
    CompileRecord record;
    MapFile geometry, lights;
    geometry.format = map.format;
    for (size_t i = 0; i < map.entities.size(); ++i) {
        const MapEntity& e = map.entities[i];
        if (i == 0) {
            MapEntity world, sun;
            world.brushes = e.brushes;
            for (const auto& kv : e.keys) (is_lighting_key(kv.first) ? sun : world).keys.push_back(kv);
            geometry.entities.push_back(std::move(world));
            lights.entities.push_back(std::move(sun));
            continue;
        }
        if (!e.brushes.empty()) {
            geometry.entities.push_back(e);
            continue;
        }
        double at[3] = {};
        if (parse_doubles(e.get("origin"), at, 3)) record.origins.emplace_back(at[0], at[1], at[2]);
        if (is_light(e) || (e.has("targetname") && aimed_at.contains(e.get("targetname")))) {
            lights.entities.push_back(e);
        }
    }
    const std::string options = tool_identity(setup) + (setup.fast ? " fast" : " full");
    record.geometry = hash_text(options + format(" wad %016" PRIx64 "\n", grim::hash_bytes(wad.data(), wad.size())) +
                                write_map(geometry));
    record.light = hash_text(options + (setup.write_lit ? " lit\n" : "\n") + write_map(lights));
    return record;
}

ReusableSteps reusable_steps(const CompileRecord& last, const CompileRecord& now, const Bsp2File& kept) {
    if (last.geometry != now.geometry) return ReusableSteps::None;
    for (const DVec3& p : now.origins) {
        const bool known =
            std::any_of(last.origins.begin(), last.origins.end(), [&p](DVec3 o) { return same_place(o, p); });
        if (!known && leaf_contents(kept, p) == q1::kContentsSolid) return ReusableSteps::None;
    }
    return last.light == now.light ? ReusableSteps::All : ReusableSteps::QbspAndVis;
}

std::string write_compile_record(const CompileRecord& record) {
    std::string out = format("geometry %016" PRIx64 "\nlight %016" PRIx64 "\n", record.geometry, record.light);
    for (const DVec3& p : record.origins) out += format("origin %.17g %.17g %.17g\n", p.x, p.y, p.z);
    return out;
}

bool parse_compile_record(std::string_view text, CompileRecord* out) {
    *out = {};
    const std::string copy(text);
    int used = 0;
    if (std::sscanf(copy.c_str(), "geometry %" SCNx64 " light %" SCNx64 " %n", &out->geometry, &out->light, &used) !=
        2) {
        return false;
    }
    const std::vector<std::string_view> words = split_ws(std::string_view(copy).substr(static_cast<size_t>(used)));
    if (words.size() % 4 != 0) return false;
    for (size_t i = 0; i < words.size(); i += 4) {
        DVec3 p;
        if (words[i] != "origin" || !parse_double(words[i + 1], &p.x) || !parse_double(words[i + 2], &p.y) ||
            !parse_double(words[i + 3], &p.z)) {
            return false;
        }
        out->origins.push_back(p);
    }
    return true;
}

}  // namespace grimc

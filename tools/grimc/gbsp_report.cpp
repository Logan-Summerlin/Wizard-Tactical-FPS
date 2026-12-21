// `grimc info` and `grimc validate`: statistics and checks of a compiled .gbsp (see gbsp_report.h).
#include "tools/grimc/gbsp_report.h"

#include <algorithm>
#include <cstdio>
#include <map>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"
#include "engine/nav/nav_mesh.h"
#include "tools/grimc/entity_check.h"

namespace grimc {

namespace gb = grim::gbsp;

namespace {

const char* lump_name(u32 i) {
    static const char* const kNames[] = {"entities",    "planes",   "materials",  "vertices",   "indices", "faces",
                                         "nodes",       "leafs",    "leaf_faces", "visibility", "models",  "brushes",
                                         "brush_sides", "lm_pages", "lightmaps",  "light_grid"};
    return i < sizeof(kNames) / sizeof(kNames[0]) ? kNames[i] : "?";
}

double mib(size_t bytes) { return static_cast<double>(bytes) / (1024.0 * 1024.0); }

bool load(const fs::path& path, grim::BspMap& map, std::vector<u8>& bytes) {
    try {
        bytes = read_file(path);
    } catch (const Error& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return false;
    }
    const grim::Status st =
        map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Tools, path.stem().string());
    if (!st) {
        std::fprintf(stderr, "error: %s: %s\n", path.string().c_str(), st.error().message);
        return false;
    }
    return true;
}

bool is_spawn_class(const ValidateOptions& opt, std::string_view c) {
    return std::find(opt.spawn_classes.begin(), opt.spawn_classes.end(), c) != opt.spawn_classes.end();
}

// The navmesh loads, and every spawn point is on it and reaches the first one.
void check_navmesh(const grim::BspMap& map, const grim::EntityList& ents, const ValidateOptions& opt, GbspReport* r) {
    grim::NavMesh nav;
    if (const grim::Status s = nav.load(map.lump_bytes(gb::kLumpNavMesh)); !s) {
        r->failures.push_back(std::string("navmesh: ") + s.error().message);
        return;
    }
    if (!nav.loaded()) {
        r->failures.push_back("the project bakes navmeshes (game.gdf nav) but the map has none");
        return;
    }
    r->nav_polys = nav.poly_count();
    bool have_first = false;
    grim::Vec3 first;
    for (u32 i = 0; i < ents.count(); ++i) {
        if (!is_spawn_class(opt, ents.classname(i))) continue;
        const grim::Vec3 o = ents.origin(i);
        grim::Vec3 on;
        if (!nav.find_nearest(o, &on)) {
            ++r->spawns_off_nav;
            r->failures.push_back(grimc::format("%.*s at (%g %g %g) is not on the navmesh",
                                                static_cast<int>(ents.classname(i).size()), ents.classname(i).data(),
                                                o.x, o.y, o.z));
            continue;
        }
        if (!have_first) {
            have_first = true;
            first = o;
            r->nav_reachable_polys = nav.reachable_poly_count(o);
            continue;
        }
        if (nav.path_length(first, o) < 0.0f) {
            ++r->spawns_unconnected;
            r->failures.push_back(grimc::format("%.*s at (%g %g %g) cannot walk to the first spawn point",
                                                static_cast<int>(ents.classname(i).size()), ents.classname(i).data(),
                                                o.x, o.y, o.z));
        }
    }
}

}  // namespace

GbspReport analyse_gbsp(const grim::BspMap& map, const ValidateOptions& opt) {
    GbspReport r;
    r.file_bytes = map.file_size();
    r.map_memory_bytes = map.memory_bytes();
    for (const gb::LightmapPage& p : map.lightmap_pages()) {
        r.gpu_lightmap_bytes += static_cast<size_t>(p.width) * p.height * 4u;
        ((p.flags & gb::kPageDynamic) ? r.dynamic_pages : r.static_pages)++;
    }
    r.gpu_geometry_bytes = map.vertices().size_bytes() + map.indices().size_bytes();

    // Entities and spawns.
    grim::EntityList ents;
    if (const grim::Status s = ents.parse(map.entities_text(), grim::MemTag::Tools); !s) {
        r.failures.push_back(std::string("entity text: ") + s.error().message);
    } else {
        r.entities = ents.count();
        double spawn_visible = 0;
        u32 spawn_clusters = 0;
        for (u32 i = 0; i < ents.count(); ++i) {
            if (!is_spawn_class(opt, ents.classname(i))) continue;
            ++r.spawns;
            const grim::Vec3 o = ents.origin(i);
            const u32 contents = map.leaf_contents_for_point(o);
            const i32 cluster = map.cluster_for_point(o);
            if (cluster >= 0 && map.num_clusters() > 0) {
                spawn_visible += 100.0 * map.visible_cluster_count(cluster) / map.num_clusters();
                ++spawn_clusters;
            }
            if (contents & (gb::kContentsSolid | gb::kContentsSky)) {
                ++r.spawns_in_solid;
                r.failures.push_back(grimc::format("%.*s at (%g %g %g) is in a solid leaf",
                                                   static_cast<int>(ents.classname(i).size()), ents.classname(i).data(),
                                                   o.x, o.y, o.z));
            }
        }
        if (spawn_clusters) r.spawn_visible_percent = spawn_visible / spawn_clusters;
        if (opt.require_navmesh) check_navmesh(map, ents, opt, &r);
    }

    // PVS statistics over open leafs' clusters.
    {
        u64 total = 0;
        u32 counted = 0;
        std::vector<bool> seen(map.num_clusters(), false);
        for (const gb::Leaf& l : map.leafs()) {
            if (l.cluster < 0 || seen[static_cast<size_t>(l.cluster)] || (l.contents & gb::kContentsSolid)) continue;
            seen[static_cast<size_t>(l.cluster)] = true;
            const u32 v = map.visible_cluster_count(l.cluster);
            total += v;
            r.max_visible_clusters = std::max(r.max_visible_clusters, v);
            ++counted;
        }
        r.avg_visible_clusters = counted ? static_cast<double>(total) / counted : 0.0;
        r.avg_visible_percent = map.num_clusters() ? 100.0 * r.avg_visible_clusters / map.num_clusters() : 100.0;
    }

    // Light floor at nominal style brightness.
    {
        double sum = 0;
        double minv = 1e30;
        const auto faces = map.faces();
        for (u32 fi = 0; fi < faces.size(); ++fi) {
            const gb::Face& f = faces[fi];
            if (f.lm_page < 0 || (f.flags & (gb::kFaceSky | gb::kFaceLiquid | gb::kFaceNoDraw))) continue;
            const u32 layers = grim::BspMap::face_layer_count(f);
            const size_t n = static_cast<size_t>(f.lm_w) * f.lm_h;
            for (size_t s = 0; s < n; ++s) {
                double rgb[3] = {0, 0, 0};
                for (u32 l = 0; l < layers; ++l) {
                    const grim::Span<const u8> layer = map.face_lightmap_layer(fi, l);
                    for (int c = 0; c < 3; ++c) rgb[c] += layer[s * 3 + static_cast<size_t>(c)];
                }
                for (double& c : rgb) c = std::min(c, 255.0);
                const double luma = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
                ++r.floor_luxels;
                if (luma < opt.light_floor) ++r.dark_luxels;
                sum += luma;
                minv = std::min(minv, luma);
            }
        }
        if (r.floor_luxels) {
            r.dark_percent = 100.0 * static_cast<double>(r.dark_luxels) / static_cast<double>(r.floor_luxels);
            r.mean_luxel = sum / static_cast<double>(r.floor_luxels);
            r.min_luxel = minv;
        }
    }

    // Budgets.
    if (r.map_memory_bytes > opt.max_map_bytes) {
        r.failures.push_back(grimc::format("map data %.1f MB exceeds the %.0f MB budget", mib(r.map_memory_bytes),
                                           mib(opt.max_map_bytes)));
    }
    if (map.lightmap_pages().size() > opt.max_lightmap_pages) {
        r.failures.push_back(grimc::format("%zu lightmap pages exceed the budget of %u", map.lightmap_pages().size(),
                                           opt.max_lightmap_pages));
    }
    if (r.entities > opt.max_entities) {
        r.failures.push_back(grimc::format("%u entities exceed the budget of %u", r.entities, opt.max_entities));
    }
    if (r.dark_percent > opt.max_dark_percent) {
        r.failures.push_back(grimc::format("%.2f%% of luxels are below the light floor (%.2f), limit %.2f%%",
                                           r.dark_percent, opt.light_floor, opt.max_dark_percent));
    }
    if (map.model_count() == 0 || map.models()[0].num_brushes == 0) {
        r.notes.push_back("the world has no collision brushes");
    }
    return r;
}

int cmd_info(const fs::path& path) {
    grim::BspMap map;
    std::vector<u8> bytes;
    if (!load(path, map, bytes)) return 1;
    const gb::Header& h = map.header();
    const GbspReport r = analyse_gbsp(map, ValidateOptions{});

    std::printf("%s: %zu bytes, .gbsp version %u, source '%s' (xxh64 %016llx)\n", path.string().c_str(), bytes.size(),
                h.version, std::string(map.name()).c_str(), static_cast<unsigned long long>(h.source_checksum));
    std::printf("flags:%s%s%s\n", (h.flags & gb::kHeaderHasVis) ? " vis" : " no-vis",
                (h.flags & gb::kHeaderHasColorLight) ? " color-light" : " gray-light",
                (h.flags & gb::kHeaderFromBridge) ? " bridge" : "");
    std::printf("lumps:\n");
    const size_t counts[gb::kLumpCount] = {r.entities,
                                           map.planes().size(),
                                           map.materials().size(),
                                           map.vertices().size(),
                                           map.indices().size(),
                                           map.faces().size(),
                                           map.nodes().size(),
                                           map.leafs().size(),
                                           map.leaf_faces().size(),
                                           map.num_clusters(),
                                           map.models().size(),
                                           map.brushes().size(),
                                           map.brush_sides().size(),
                                           map.lightmap_pages().size(),
                                           map.lightmap_data().size(),
                                           map.light_grid_cells().size()};
    for (u32 i = 0; i < gb::kLumpCount; ++i) {
        std::printf("  %2u %-12s %10u bytes  %8zu %s\n", i, lump_name(i), h.lumps[i].size, counts[i],
                    i == gb::kLumpEntities     ? "entities"
                    : i == gb::kLumpVisibility ? "clusters"
                    : i == gb::kLumpLightmaps  ? "bytes"
                    : i == gb::kLumpLightGrid  ? "cells"
                                               : "");
    }

    size_t drawn = 0, nodraw = 0, sky = 0, liquid = 0, lit = 0, alpha = 0;
    for (const gb::Face& f : map.faces()) {
        if (f.flags & gb::kFaceNoDraw) ++nodraw;
        else ++drawn;
        if (f.flags & gb::kFaceSky) ++sky;
        if (f.flags & gb::kFaceLiquid) ++liquid;
        if (f.flags & gb::kFaceAlphaTest) ++alpha;
        if (f.lm_page >= 0) ++lit;
    }
    std::printf(
        "geometry: %zu faces (%zu drawn, %zu nodraw, %zu sky, %zu liquid, %zu alpha-tested, %zu lit), "
        "%zu vertices, %zu triangles, %zu materials\n",
        map.faces().size(), drawn, nodraw, sky, liquid, alpha, lit, map.vertices().size(), map.indices().size() / 3,
        map.materials().size());
    std::printf("lightmaps: %u static + %u dynamic pages:", r.static_pages, r.dynamic_pages);
    for (const gb::LightmapPage& p : map.lightmap_pages()) {
        std::printf(" %ux%u%s", p.width, p.height, (p.flags & gb::kPageDynamic) ? "d" : "");
    }
    std::printf("; %zu bytes of luxels\n", map.lightmap_data().size());
    std::printf("light: luxel luminance (128 = 1.0) min %.1f mean %.1f; %.2f%% below the floor %.2f\n", r.min_luxel,
                r.mean_luxel, r.dark_percent, ValidateOptions{}.light_floor);

    size_t empty_leafs = 0, solid_leafs = 0, liquid_leafs = 0;
    for (const gb::Leaf& l : map.leafs()) {
        if (l.contents & gb::kContentsSolid) ++solid_leafs;
        else if (l.contents & gb::kMaskLiquid) ++liquid_leafs;
        else ++empty_leafs;
    }
    std::printf("bsp: %zu nodes, %zu leafs (%zu empty, %zu liquid, %zu solid/sky), %u clusters\n", map.nodes().size(),
                map.leafs().size(), empty_leafs, liquid_leafs, solid_leafs, map.num_clusters());
    std::printf("pvs: %s; average %.1f of %u clusters visible (%.1f%%), worst %u\n",
                map.has_vis() ? "yes" : "none (everything visible)", r.avg_visible_clusters, map.num_clusters(),
                r.avg_visible_percent, r.max_visible_clusters);

    std::map<u32, size_t> by_contents;
    size_t bevels = 0;
    for (const gb::Brush& b : map.brushes()) by_contents[b.contents]++;
    for (const gb::BrushSide& s : map.brush_sides()) bevels += (s.flags & gb::kSideBevel) ? 1 : 0;
    std::printf("collision: %zu brushes, %zu sides (%zu bevels); by contents:", map.brushes().size(),
                map.brush_sides().size(), bevels);
    for (const auto& [contents, n] : by_contents) std::printf(" 0x%x:%zu", contents, n);
    std::printf("\nmodels: %u (world + %u brush entities)\n", map.model_count(), map.model_count() - 1);
    for (u32 m = 0; m < map.model_count(); ++m) {
        const gb::Model& md = map.models()[m];
        std::printf("  *%u: faces %u, brushes %u, bounds (%g %g %g) - (%g %g %g)\n", m, md.num_faces, md.num_brushes,
                    md.mins[0], md.mins[1], md.mins[2], md.maxs[0], md.maxs[1], md.maxs[2]);
    }
    if (const gb::LightGridHeader* g = map.light_grid_header()) {
        size_t solid_cells = 0;
        for (const gb::LightGridCell& c : map.light_grid_cells()) {
            if ((c.ambient[0] | c.ambient[1] | c.ambient[2] | c.directed[0] | c.directed[1] | c.directed[2] |
                 c.dir_lat | c.dir_lon) == 0)
                ++solid_cells;
        }
        std::printf("light grid: %u x %u x %u cells of %g x %g x %g (%zu solid), %zu bytes\n", g->dims[0], g->dims[1],
                    g->dims[2], g->cell_size[0], g->cell_size[1], g->cell_size[2], solid_cells,
                    map.light_grid_cells().size_bytes());
    } else {
        std::printf("light grid: none\n");
    }
    std::printf("entities: %u (%u spawn points, %.1f%% of clusters visible from spawns)\n", r.entities, r.spawns,
                r.spawn_visible_percent);
    std::printf(
        "memory estimate: map data %.2f MB (file %.2f MB + PVS), GPU lightmaps %.2f MB (RGBA8), "
        "GPU geometry %.2f MB; total %.2f MB\n",
        mib(r.map_memory_bytes), mib(r.file_bytes), mib(r.gpu_lightmap_bytes), mib(r.gpu_geometry_bytes),
        mib(r.map_memory_bytes + r.gpu_lightmap_bytes + r.gpu_geometry_bytes));
    return 0;
}

int cmd_validate(const fs::path& path, const ValidateOptions& opt) {
    grim::BspMap map;
    std::vector<u8> bytes;
    if (!load(path, map, bytes)) {
        std::printf("%s: FAIL (does not load)\n", path.string().c_str());
        return 1;
    }
    GbspReport r = analyse_gbsp(map, opt);
    if (!opt.schema_path.empty()) {
        grim::EntitySchema schema(grim::MemTag::Temp);
        load_entity_schema(opt.schema_path, schema);
        grim::EntityList list;
        if (grim::Status st = list.parse(map.entities_text(), grim::MemTag::Temp); !st) {
            r.failures.push_back(std::string("entities: ") + st.error().message);
        } else {
            const EntityCheckResult ec = check_entities(schema, grim::EntityListSource(list), path.generic_string());
            for (const std::string& line : ec.lines) {
                (line.find(": error: ") != std::string::npos ? r.failures : r.notes).push_back(line);
            }
            r.notes.push_back("entity schema " + opt.schema_path + ": " + std::to_string(ec.counts.errors) +
                              " error(s), " + std::to_string(ec.counts.warnings) + " warning(s)");
        }
    }
    std::printf("%s: structure OK (%zu bytes)\n", path.string().c_str(), bytes.size());
    std::printf(
        "  budgets: map data %.2f / %.0f MB, lightmap pages %zu / %u (%u static, %u dynamic), entities %u / %u\n",
        mib(r.map_memory_bytes), mib(opt.max_map_bytes), map.lightmap_pages().size(), opt.max_lightmap_pages,
        r.static_pages, r.dynamic_pages, r.entities, opt.max_entities);
    std::printf("  budget profile: %s\n", opt.budget_profile.empty() ? "(grimc defaults)" : opt.budget_profile.c_str());
    std::printf("  light floor: %llu of %llu luxels below %.2f (%.3f%%, limit %.2f%%); min %.1f, mean %.1f\n",
                static_cast<unsigned long long>(r.dark_luxels), static_cast<unsigned long long>(r.floor_luxels),
                opt.light_floor, r.dark_percent, opt.max_dark_percent, r.min_luxel, r.mean_luxel);
    // One stable line for tools (map_report.py reads the mean; 128 = full brightness).
    std::printf("  light_stats: mean_luxel=%.2f min_luxel=%.2f dark_percent=%.3f light_floor=%.2f\n", r.mean_luxel,
                r.min_luxel, r.dark_percent, opt.light_floor);
    std::printf("  spawns: %u, %u in solid; PVS from spawns: %.1f%% of clusters visible (%.1f%% culled)\n", r.spawns,
                r.spawns_in_solid, r.spawn_visible_percent, 100.0 - r.spawn_visible_percent);
    std::printf("  pvs: average %.1f of %u clusters visible (%.1f%%)\n", r.avg_visible_clusters, map.num_clusters(),
                r.avg_visible_percent);
    if (opt.require_navmesh) {
        std::printf("  navmesh: %u polygons, %u reachable from the spawns; %u spawn(s) off the mesh, %u unconnected\n",
                    r.nav_polys, r.nav_reachable_polys, r.spawns_off_nav, r.spawns_unconnected);
    }
    if (opt.spawn_classes.empty()) std::printf("  note: no schema roles: spawn points not checked\n");
    for (const std::string& n : r.notes) std::printf("  note: %s\n", n.c_str());
    for (const std::string& f : r.failures) std::printf("  FAIL: %s\n", f.c_str());
    std::printf("%s: %s\n", path.string().c_str(), r.failures.empty() ? "PASS" : "FAIL");
    return r.failures.empty() ? 0 : 1;
}

}  // namespace grimc

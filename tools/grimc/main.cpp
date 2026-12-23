// grimc: the Grimoire map compiler (Phase 1: the ericw-tools bridge).
//
//   grimc bridge <map.map> -o <out.gbsp> --textures <dir> --ericw <dir>
//         [--work <dir>] [--materials <materials.gdf>] [--fast] [--keep] [--lit]
//         [--threads N] [--allow-warnings] [--no-light-grid] [--reuse]
//         [--project <game.gdf>] [--schema <entities.gdf>]
//   grimc convert --bsp <x.bsp> --map <x.map> [--lit <x.lit>] --textures <dir>
//         -o <out.gbsp> [--materials <materials.gdf>] [--threads N] [--no-light-grid]
//         [--project <game.gdf>] [--schema <entities.gdf>]
//   grimc info <file.gbsp>
//   grimc validate <file.gbsp> [--max-dark-percent P] [--schema <entities.gdf>] [--project <game.gdf>]
//
// --reuse: skip the steps whose input did not change since the last compile in the same --work directory.
// --project: the manifest's `nav` block bakes a navmesh (bridge, convert)
// and requires one (validate); its budget profile for the map sets validate's limits.
// --schema: the class roles (spawn points, navmesh blockers).
//   grimc entities --schema <entities.gdf> <file.map|file.gbsp>... [--werror]
//
// Exit status: 0 on success, 1 on any failure, 2 on usage errors.
// See docs/design/grimc.md.
#include <cstdio>
#include <string>
#include <vector>

#include "engine/core/log.h"
#include "tools/grimc/bridge.h"
#include "tools/grimc/entity_check.h"
#include "tools/grimc/gbsp_report.h"
#include "tools/grimc/project_settings.h"

using namespace grimc;

namespace {

void usage() {
    std::fprintf(stderr,
                 "usage:\n"
                 "  grimc bridge <map.map> -o <out.gbsp> --textures <dir> --ericw <dir> [--work <dir>]\n"
                 "               [--materials <gdf>] [--fast] [--keep] [--lit] [--threads N]\n"
                 "               [--allow-warnings] [--no-light-grid] [--reuse] [--project <game.gdf>]\n"
                 "               [--schema <gdf>]\n"
                 "  grimc convert --bsp <x.bsp> --map <x.map> [--lit <x.lit>] --textures <dir> -o <out.gbsp>\n"
                 "               [--materials <gdf>] [--threads N] [--no-light-grid] [--project <game.gdf>]\n"
                 "               [--schema <gdf>]\n"
                 "  grimc info <file.gbsp>\n"
                 "  grimc validate <file.gbsp> [--max-dark-percent P] [--schema <entities.gdf>]\n"
                 "               [--project <game.gdf>]\n"
                 "  grimc entities --schema <entities.gdf> <file.map|file.gbsp>... [--werror]\n");
}

struct Args {
    std::vector<std::string> positional;
    std::vector<std::pair<std::string, std::string>> options;  // name -> value ("" for flags)

    std::string get(const std::string& name) const {
        for (const auto& kv : options) {
            if (kv.first == name) return kv.second;
        }
        return {};
    }
    bool has(const std::string& name) const {
        for (const auto& kv : options) {
            if (kv.first == name) return true;
        }
        return false;
    }
};

// Options taking a value; everything else starting with '-' is a flag.
bool takes_value(const std::string& opt) {
    static const char* const kValued[] = {
        "-o",    "--out",      "--textures",         "--ericw",  "--work",   "--materials", "--threads", "--bsp",
        "--map", "--lit-file", "--max-dark-percent", "--schema", "--project"};
    for (const char* v : kValued) {
        if (opt == v) return true;
    }
    return false;
}

bool parse_args(int argc, char** argv, int first, const std::string& command, Args* out) {
    for (int i = first; i < argc; ++i) {
        std::string a = argv[i];
        if (a.size() > 1 && a[0] == '-') {
            // `convert --lit <file>` takes a value, `bridge --lit` is a flag.
            const bool valued = takes_value(a) || (a == "--lit" && command == "convert");
            if (valued) {
                if (i + 1 >= argc) {
                    std::fprintf(stderr, "error: %s needs a value\n", a.c_str());
                    return false;
                }
                if (a == "--lit") a = "--lit-file";
                out->options.emplace_back(a, argv[++i]);
            } else {
                out->options.emplace_back(a, "");
            }
        } else {
            out->positional.push_back(a);
        }
    }
    return true;
}

int threads_of(const Args& a) {
    const std::string t = a.get("--threads");
    int n = 0;
    if (!t.empty() && (!parse_int(t, &n) || n < 0 || n > 256)) fail("--threads must be 0..256");
    return n;
}

// validate's limits: the project's budget profile for this map (the profile whose `maps` list
// names the file's stem, else budget_profile), then --max-dark-percent.
ValidateOptions validate_options(const Args& a, const fs::path& map_path) {
    ValidateOptions vo;
    const ProjectSettings project = load_project_settings(a.get("--project"), a.get("--schema"));
    const grim::ProjectBudget& b = grim::project_budget_for_map(project.manifest, map_path.stem().string());
    if (b.defined) {
        vo.budget_profile = b.id.c_str();
        vo.max_map_bytes = static_cast<u64>(b.map_memory_mb) * 1024u * 1024u;
        vo.max_lightmap_pages = b.lightmap_pages;
        vo.max_entities = b.entities;
        vo.max_dark_percent = static_cast<double>(b.max_dark_percent);
        vo.light_floor =
            static_cast<double>(b.light_floor_percent) / 100.0 * static_cast<double>(grim::gbsp::kLuxelOne);
    }
    const std::string p = a.get("--max-dark-percent");
    if (!p.empty() && !parse_double(p, &vo.max_dark_percent)) fail("--max-dark-percent must be a number");
    vo.schema_path = a.get("--schema");
    vo.spawn_classes = project.spawn_classes;
    vo.require_navmesh = project.manifest.nav.enabled;
    return vo;
}

int cmd_bridge(const Args& a) {
    BridgeOptions o;
    if (a.positional.size() != 1) {
        usage();
        return 2;
    }
    o.map_path = a.positional[0];
    o.out_path = a.has("-o") ? a.get("-o") : a.get("--out");
    o.textures_dir = a.get("--textures");
    o.ericw_dir = a.get("--ericw");
    o.work_dir = a.get("--work");
    o.materials_gdf = a.get("--materials");
    o.fast = a.has("--fast");
    o.keep = a.has("--keep");
    o.write_lit = a.has("--lit");
    o.allow_warnings = a.has("--allow-warnings");
    o.reuse = a.has("--reuse");
    o.light_grid = !a.has("--no-light-grid");
    o.threads = threads_of(a);
    o.project_gdf = a.get("--project");
    o.schema_gdf = a.get("--schema");
    if (o.out_path.empty() || o.ericw_dir.empty()) {
        usage();
        return 2;
    }
    note("grimc bridge %s", o.map_path.string().c_str());
    const ConvertStats s = run_bridge(o);
    note(
        "  %zu faces (%zu drawn, %zu lit, %zu on dynamic pages), %zu triangles, %zu static + %zu dynamic lightmap "
        "pages",
        s.faces, s.drawn_faces, s.lit_faces, s.dynamic_faces, s.triangles, s.static_pages, s.dynamic_pages);
    note(
        "  %zu models, %zu brushes (%zu bevels, %zu degenerate, %zu non-colliding), %zu clusters (avg %.1f visible), "
        "light grid %u x %u x %u",
        s.models, s.brushes, s.bevels, s.degenerate_brushes, s.excluded_brushes, s.clusters, s.avg_visible_clusters,
        s.grid_dims[0], s.grid_dims[1], s.grid_dims[2]);
    return 0;
}

int cmd_convert(const Args& a) {
    const std::string bsp_path = a.get("--bsp");
    const std::string map_path = a.get("--map");
    const std::string out = a.has("-o") ? a.get("-o") : a.get("--out");
    if (bsp_path.empty() || map_path.empty() || out.empty()) {
        usage();
        return 2;
    }
    const fs::path textures = a.get("--textures");
    Bsp2File bsp = load_bsp2(bsp_path);
    const std::string lit = a.get("--lit-file");
    if (!lit.empty()) {
        load_lit_file(bsp, lit);
    } else if (!bsp.has_rgb) {
        warn("no RGBLIGHTING lump and no --lit file: using grayscale lighting");
    }
    const MapFile source = load_map(map_path);
    MaterialDb materials;
    const fs::path gdf = a.has("--materials") ? fs::path(a.get("--materials")) : default_materials_path(textures);
    if (!gdf.empty()) materials.load(gdf);
    ConvertOptions o;
    o.name = fs::path(map_path).stem().string();
    o.textures_dir = textures;
    o.threads = threads_of(a);
    o.light_grid = !a.has("--no-light-grid");
    const ProjectSettings project = load_project_settings(a.get("--project"), a.get("--schema"));
    const NavBakeOptions nav = project.nav_options();
    if (project.manifest.nav.enabled) o.nav = &nav;
    const ConvertResult r = convert_bsp(bsp, source, materials, o);
    write_file(out, r.file.data(), r.file.size());
    note("wrote %s (%zu bytes): %zu faces, %zu brushes, %zu static + %zu dynamic pages", out.c_str(), r.file.size(),
         r.stats.faces, r.stats.brushes, r.stats.static_pages, r.stats.dynamic_pages);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    grim::log_set_stdout_enabled(false);  // grimc prints its own diagnostics
    if (argc < 2) {
        usage();
        return 2;
    }
    const std::string cmd = argv[1];
    Args args;
    if (!parse_args(argc, argv, 2, cmd, &args)) return 2;
    try {
        if (cmd == "bridge") return cmd_bridge(args);
        if (cmd == "convert") return cmd_convert(args);
        if (cmd == "info") {
            if (args.positional.size() != 1) {
                usage();
                return 2;
            }
            return cmd_info(args.positional[0]);
        }
        if (cmd == "validate") {
            if (args.positional.size() != 1) {
                usage();
                return 2;
            }
            return cmd_validate(args.positional[0], validate_options(args, args.positional[0]));
        }
        if (cmd == "entities") {
            if (args.positional.empty() || args.get("--schema").empty()) {
                usage();
                return 2;
            }
            return cmd_entities(args.positional, args.get("--schema"), args.has("--werror"));
        }
        if (cmd == "-h" || cmd == "--help" || cmd == "help") {
            usage();
            return 0;
        }
        std::fprintf(stderr, "error: unknown command '%s'\n", cmd.c_str());
        usage();
        return 2;
    } catch (const Error& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}

// `grimc bridge`: runs ericw-tools on the translated .map and converts the result to .gbsp (see bridge.h).
#include "tools/grimc/bridge.h"

#include <chrono>
#include <cstdlib>
#include <map>

#include "tools/grimc/bridge_translate.h"
#include "tools/grimc/process.h"
#include "tools/grimc/project_settings.h"

namespace grimc {

namespace {

std::vector<std::string_view> lines_of(const std::string& text) {
    std::vector<std::string_view> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        out.push_back(std::string_view(text).substr(start, end - start));
        start = end + 1;
    }
    return out;
}

bool contains(std::string_view s, std::string_view needle) { return s.find(needle) != std::string_view::npos; }

std::string join_command(const std::vector<std::string>& argv) {
    std::string s;
    for (const std::string& a : argv) {
        if (!s.empty()) s += ' ';
        s += a;
    }
    return s;
}

}  // namespace

fs::path default_materials_path(const fs::path& textures_dir) {
    if (textures_dir.empty()) return {};
    return textures_dir.parent_path() / "defs" / "materials.gdf";
}

std::vector<std::string> unexpected_warnings(const std::string& tool, const std::string& output) {
    std::vector<std::string> out;
    for (std::string_view line : lines_of(output)) {
        const bool warning = contains(line, "WARNING");
        const bool error = tool != "qbsp" && (contains(line, "ERROR") || contains(line, "Error"));
        if (!warning && !error) continue;
        if (tool == "qbsp" && (contains(line, "Multiple info_player_start entities") ||
                               contains(line, "No info_player_coop") || contains(line, "No info_player_deathmatch"))) {
            continue;
        }
        out.emplace_back(trim_view(line));
    }
    return out;
}

ConvertStats run_bridge(const BridgeOptions& opt) {
    const auto t_start = std::chrono::steady_clock::now();
    const std::string name = opt.map_path.stem().string();
    if (name.empty()) fail("invalid map path '%s'", opt.map_path.string().c_str());
    fs::path work_root = opt.work_dir.empty() ? fs::temp_directory_path() / "grimc_work" : opt.work_dir;
    const fs::path work = fs::absolute(work_root / name);
    std::error_code ec;
    fs::create_directories(work, ec);
    if (ec) fail("cannot create work directory '%s': %s", work.string().c_str(), ec.message().c_str());
    for (const char* ext : {".bsp", ".prt", ".pts", ".lit", ".log", ".texinfo", ".map", ".lin"}) {
        fs::remove(work / (name + ext), ec);
    }

    // 1. Source map, translation, WAD.
    const MapFile source = load_map(opt.map_path);
    MaterialDb materials;
    const fs::path gdf = opt.materials_gdf.empty() ? default_materials_path(opt.textures_dir) : opt.materials_gdf;
    if (!gdf.empty()) materials.load(gdf);
    MapFile ericw_map = source;
    const TranslateResult tr = translate_for_ericw(ericw_map, materials);
    for (const std::string& n : tr.notes) note("  bridge: %s", n.c_str());
    std::map<std::string, std::pair<u32, u32>> sizes;
    for (const std::string& t : tr.textures) {
        u32 w = 0, h = 0;
        texture_size_or_default(opt.textures_dir, t, &w, &h);
        sizes[t] = {w, h};
    }
    for (const char* tool : {"clip", "skip", "hint", "trigger", "origin", "nodraw"}) {
        if (sizes.contains(tool)) continue;
        u32 w = 64, h = 64;
        if (!png_texture_size(opt.textures_dir, tool, &w, &h)) w = h = 64;
        sizes[tool] = {w, h};
    }
    const std::vector<u8> wad = build_names_only_wad(sizes);
    write_file(work / kBridgeWadName, wad.data(), wad.size());
    const fs::path work_map = work / (name + ".map");
    write_file(work_map, write_map(ericw_map, "grimc bridge copy of " + opt.map_path.filename().string()));

    // 2. ericw-tools.
    const fs::path ericw = fs::absolute(opt.ericw_dir);
    std::vector<std::pair<std::string, std::string>> env;
#if !defined(_WIN32)
    {
        std::string ld = ericw.string();
        if (const char* old = std::getenv("LD_LIBRARY_PATH"); old && *old) ld += std::string(":") + old;
        env.emplace_back("LD_LIBRARY_PATH", ld);
    }
#endif
    const fs::path bsp_path = work / (name + ".bsp");
    const fs::path log_path = work / (name + ".log");
    std::string log;
    const std::string threads = opt.threads > 0 ? std::to_string(opt.threads) : std::string();

    auto run_step = [&](const std::string& tool, std::vector<std::string> args) {
        const fs::path exe = ericw / executable_name(tool);
        if (!fs::exists(exe, ec))
            fail("%s not found in '%s' (--ericw)", executable_name(tool).c_str(), ericw.string().c_str());
        args.insert(args.begin(), exe.string());
        const auto t0 = std::chrono::steady_clock::now();
        const ProcessResult r = run_process(args, work, env);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        log += "$ " + join_command(args) + "\n" + r.output + "\n";
        write_file(log_path, log);  // overwrites qbsp's own <name>.log with the full transcript
        if (!r.started) fail("%s: %s", tool.c_str(), r.error.c_str());
        note("  %s: %.1f s", tool.c_str(), secs);
        if (r.exit_code != 0)
            fail("%s failed with exit code %d (see %s)", tool.c_str(), r.exit_code, log_path.string().c_str());
        return r.output;
    };

    const std::string qbsp_out = run_step("qbsp", {"-bsp2", "-notex", "-wadpath", work.string(), work_map.string()});
    const fs::path pts = work / (name + ".pts");
    if (fs::exists(pts, ec) || contains(qbsp_out, "Reached occupant") || contains(qbsp_out, "Leak file written") ||
        contains(qbsp_out, "LEAK")) {
        fail("map '%s' leaks: load the pointfile %s in TrenchBroom (File > Load Point File) to find the hole",
             name.c_str(), pts.string().c_str());
    }
    std::vector<std::string> problems;
    for (const std::string& w : unexpected_warnings("qbsp", qbsp_out)) problems.push_back("qbsp: " + w);
    if (!fs::exists(bsp_path, ec))
        fail("qbsp did not write %s (see %s)", bsp_path.string().c_str(), log_path.string().c_str());

    std::vector<std::string> vis_args;
    if (opt.fast) vis_args.push_back("-fast");
    if (!threads.empty()) vis_args.insert(vis_args.end(), {"-threads", threads});
    vis_args.push_back(bsp_path.string());
    const std::string vis_out = run_step("vis", vis_args);
    for (const std::string& w : unexpected_warnings("vis", vis_out)) problems.push_back("vis: " + w);

    std::vector<std::string> light_args{"-bspxlit"};
    if (opt.write_lit) light_args.push_back("-lit");
    if (!opt.fast) light_args.insert(light_args.end(), {"-extra4", "-bounce"});
    if (!threads.empty()) light_args.insert(light_args.end(), {"-threads", threads});
    light_args.push_back(bsp_path.string());
    const std::string light_out = run_step("light", light_args);
    for (const std::string& w : unexpected_warnings("light", light_out)) problems.push_back("light: " + w);

    if (!problems.empty()) {
        for (const std::string& p : problems) warn("%s", p.c_str());
        if (!opt.allow_warnings) {
            fail("%zu unexpected tool warning(s) for '%s' (see %s; --allow-warnings to accept)", problems.size(),
                 name.c_str(), log_path.string().c_str());
        }
    }

    // 3. Conversion.
    Bsp2File bsp = load_bsp2(bsp_path);
    if (!bsp.has_rgb) {
        const fs::path lit = work / (name + ".lit");
        if (fs::exists(lit, ec)) {
            load_lit_file(bsp, lit);
        } else {
            warn("no RGBLIGHTING lump and no .lit file: using grayscale lighting");
        }
    }
    ConvertOptions copt;
    copt.name = name;
    copt.textures_dir = opt.textures_dir;
    copt.light_grid = opt.light_grid;
    copt.threads = opt.threads;
    const ProjectSettings project = load_project_settings(opt.project_gdf, opt.schema_gdf);
    const NavBakeOptions nav = project.nav_options();
    if (project.manifest.nav.enabled) copt.nav = &nav;
    const auto t_convert = std::chrono::steady_clock::now();
    ConvertResult cr = convert_bsp(bsp, source, materials, copt);
    note("  convert: %.1f s", std::chrono::duration<double>(std::chrono::steady_clock::now() - t_convert).count());
    write_file(opt.out_path, cr.file.data(), cr.file.size());
    if (!opt.keep) {
        for (const char* ext : {".prt", ".lit"}) fs::remove(work / (name + ext), ec);
    }
    note("  wrote %s (%zu bytes) in %.1f s", opt.out_path.string().c_str(), cr.file.size(),
         std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count());
    return cr.stats;
}

}  // namespace grimc

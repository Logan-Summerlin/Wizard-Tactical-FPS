// `grimc bridge`: runs ericw-tools on the translated .map and converts the result to .gbsp (see bridge.h).
#include "tools/grimc/bridge.h"

#include <chrono>
#include <cstdlib>
#include <initializer_list>
#include <map>

#include "tools/grimc/bridge_translate.h"
#include "tools/grimc/compile_advice.h"
#include "tools/grimc/compile_cache.h"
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

double seconds_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// The external tools of one compile: their files in the work directory, their output so far.
struct ToolRun {
    const BridgeOptions& opt;
    const CompileAdvice& advice;
    std::string name;  // of the map
    fs::path work;     // <work>/<name>, absolute
    fs::path ericw;    // absolute
    std::string log;
    std::vector<std::string> problems;  // warnings the bridge does not accept

    fs::path file(const char* extension) const { return work / (name + extension); }
};

// Runs one tool in the work directory, adds its output to <name>.log and collects its warnings.
std::string run_tool(ToolRun& run, const std::string& tool, std::vector<std::string> args) {
    const fs::path exe = run.ericw / executable_name(tool);
    std::error_code ec;
    if (!fs::exists(exe, ec)) {
        fail("%s not found in '%s' (--ericw)", executable_name(tool).c_str(), run.ericw.string().c_str());
    }
    args.insert(args.begin(), exe.string());
    std::vector<std::pair<std::string, std::string>> env;
#if !defined(_WIN32)
    std::string ld = run.ericw.string();
    if (const char* old = std::getenv("LD_LIBRARY_PATH"); old && *old) ld += std::string(":") + old;
    env.emplace_back("LD_LIBRARY_PATH", ld);
#endif
    const auto t0 = std::chrono::steady_clock::now();
    const ProcessResult r = run_process(args, run.work, env);
    run.log += "$ " + join_command(args) + "\n" + r.output + "\n";
    const fs::path log_path = run.file(".log");
    write_file(log_path, run.log);  // overwrites qbsp's own <name>.log with the full transcript
    if (!r.started) fail("%s: %s", tool.c_str(), r.error.c_str());
    note("  %s: %.1f s", tool.c_str(), seconds_since(t0));
    if (r.exit_code != 0) {
        fail("%s failed with exit code %d (see %s)", tool.c_str(), r.exit_code, log_path.string().c_str());
    }
    for (const std::string& w : unexpected_warnings(tool, r.output)) run.problems.push_back(tool + ": " + w);
    return r.output;
}

std::vector<std::string> thread_args(const ToolRun& run) {
    if (run.opt.threads <= 0) return {};
    return {"-threads", std::to_string(run.opt.threads)};
}

void run_qbsp(ToolRun& run) {
    const std::string out =
        run_tool(run, "qbsp", {"-bsp2", "-notex", "-wadpath", run.work.string(), run.file(".map").string()});
    const fs::path pts = run.file(".pts");
    std::error_code ec;
    if (fs::exists(pts, ec) || contains(out, "Reached occupant") || contains(out, "Leak file written") ||
        contains(out, "LEAK")) {
        const std::string way = run.advice.explain_leak(out, fs::exists(pts, ec) ? read_text_file(pts) : "");
        fail("map '%s' leaks: %s. The pointfile %s shows the way in TrenchBroom (File > Load Point File)",
             run.name.c_str(), way.c_str(), pts.string().c_str());
    }
    if (!fs::exists(run.file(".bsp"), ec)) {
        fail("qbsp did not write %s (see %s)", run.file(".bsp").string().c_str(), run.file(".log").string().c_str());
    }
}

// Replaces the entity text of the kept .bsp by the map's.
void run_qbsp_onlyents(ToolRun& run) {
    run_tool(run, "qbsp", {"-bsp2", "-notex", "-onlyents", "-wadpath", run.work.string(), run.file(".map").string()});
}

void run_vis(ToolRun& run) {
    std::vector<std::string> args = thread_args(run);
    if (run.opt.fast) args.insert(args.begin(), "-fast");
    args.push_back(run.file(".bsp").string());
    run_tool(run, "vis", args);
}

void run_light(ToolRun& run) {
    std::vector<std::string> args{"-bspxlit"};
    if (run.opt.write_lit) args.push_back("-lit");
    if (!run.opt.fast) args.insert(args.end(), {"-extra4", "-bounce"});
    const std::vector<std::string> threads = thread_args(run);
    args.insert(args.end(), threads.begin(), threads.end());
    args.push_back(run.file(".bsp").string());
    run_tool(run, "light", args);
}

void report_problems(const ToolRun& run) {
    for (const std::string& p : run.advice.explain(run.problems)) warn("%s", p.c_str());
    if (run.problems.empty() || run.opt.allow_warnings) return;
    fail("%zu unexpected tool warning(s) for '%s' (see %s; --allow-warnings to accept)", run.problems.size(),
         run.name.c_str(), run.file(".log").string().c_str());
}

// The light tool would only find these after qbsp and vis.
void check_lights(const ToolRun& run) {
    const std::vector<std::string> bad = run.advice.lights_in_solid();
    for (const std::string& b : bad) warn("%s", b.c_str());
    if (bad.empty() || run.opt.allow_warnings) return;
    fail("%zu light(s) of '%s' stand inside solid brushes", bad.size(), run.name.c_str());
}

// Writes <work>/<name>.map and the WAD for the tools; returns the record of what they will read.
CompileRecord write_tool_input(const ToolRun& run, const MapFile& source, const MaterialDb& materials) {
    MapFile map = source;
    const TranslateResult tr = translate_for_ericw(map, materials);
    for (const std::string& n : tr.notes) note("  bridge: %s", n.c_str());
    std::map<std::string, std::pair<u32, u32>> sizes;
    for (const std::string& t : tr.textures) {
        u32 w = 0, h = 0;
        texture_size_or_default(run.opt.textures_dir, t, &w, &h);
        sizes[t] = {w, h};
    }
    for (const char* tool : {"clip", "skip", "hint", "trigger", "origin", "nodraw"}) {
        if (sizes.contains(tool)) continue;
        u32 w = 64, h = 64;
        if (!png_texture_size(run.opt.textures_dir, tool, &w, &h)) w = h = 64;
        sizes[tool] = {w, h};
    }
    const std::vector<u8> wad = build_names_only_wad(sizes);
    write_file(run.work / kBridgeWadName, wad.data(), wad.size());
    write_file(run.file(".map"), write_map(map, "grimc bridge copy of " + run.opt.map_path.filename().string()));
    if (!run.opt.reuse) return {};
    return make_compile_record(map, wad, {run.ericw, run.opt.fast, run.opt.write_lit});
}

// The steps of the last compile in this work directory that still hold (--reuse).
ReusableSteps check_kept_compile(const ToolRun& run, const CompileRecord& now) {
    std::error_code ec;
    if (!run.opt.reuse || !fs::exists(run.file(".record"), ec) || !fs::exists(run.file(".bsp"), ec)) {
        return ReusableSteps::None;
    }
    CompileRecord last;
    if (!parse_compile_record(read_text_file(run.file(".record")), &last)) return ReusableSteps::None;
    return reusable_steps(last, now, load_bsp2(run.file(".bsp")));
}

void remove_files(const ToolRun& run, std::initializer_list<const char*> extensions) {
    std::error_code ec;
    for (const char* ext : extensions) fs::remove(run.file(ext), ec);
}

// Brings <work>/<name>.bsp up to date with the map.
void run_tools(ToolRun& run, const CompileRecord& now) {
    const ReusableSteps kept = check_kept_compile(run, now);
    if (kept == ReusableSteps::All) {
        note("  reuse: the brushes and the lights are those of the last compile");
        write_file(run.file(".record"), write_compile_record(now));
        return;
    }
    check_lights(run);
    remove_files(run, {".record", ".pts"});  // a compile that fails leaves nothing to reuse
    if (kept == ReusableSteps::QbspAndVis) {
        note("  reuse: only lights changed, the brushes are those of the last compile");
        run_qbsp_onlyents(run);
    } else {
        remove_files(run, {".bsp", ".prt", ".lit", ".log", ".texinfo", ".lin"});
        run_qbsp(run);
        run_vis(run);
    }
    run_light(run);
    report_problems(run);
    if (run.opt.reuse && run.problems.empty()) write_file(run.file(".record"), write_compile_record(now));
}

Bsp2File load_lit_bsp(const ToolRun& run) {
    Bsp2File bsp = load_bsp2(run.file(".bsp"));
    if (bsp.has_rgb) return bsp;
    std::error_code ec;
    if (fs::exists(run.file(".lit"), ec)) {
        load_lit_file(bsp, run.file(".lit"));
    } else {
        warn("no RGBLIGHTING lump and no .lit file: using grayscale lighting");
    }
    return bsp;
}

}  // namespace

fs::path default_materials_path(const fs::path& textures_dir) {
    if (textures_dir.empty()) return {};
    return textures_dir.parent_path() / "defs" / "materials.gdf";
}

std::vector<std::string> unexpected_warnings(const std::string& tool, const std::string& output) {
    std::vector<std::string> out;
    const std::vector<std::string_view> lines = lines_of(output);
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        const bool warning = contains(line, "WARNING");
        const bool error = tool != "qbsp" && (contains(line, "ERROR") || contains(line, "Error"));
        if (!warning && !error) continue;
        if (tool == "qbsp" && (contains(line, "Multiple info_player_start entities") ||
                               contains(line, "No info_player_coop") || contains(line, "No info_player_deathmatch"))) {
            continue;
        }
        out.emplace_back(trim_view(line));
        // light prints where on the next line.
        if (i + 1 < lines.size() && contains(lines[i + 1], "lightmap point near")) {
            out.back() += " " + std::string(trim_view(lines[i + 1]));
        }
    }
    return out;
}

ConvertStats run_bridge(const BridgeOptions& opt) {
    const auto t_start = std::chrono::steady_clock::now();
    const MapFile source = load_map(opt.map_path);
    MaterialDb materials;
    const fs::path gdf = opt.materials_gdf.empty() ? default_materials_path(opt.textures_dir) : opt.materials_gdf;
    if (!gdf.empty()) materials.load(gdf);
    const CompileAdvice advice(source, materials);
    ToolRun run{.opt = opt,
                .advice = advice,
                .name = opt.map_path.stem().string(),
                .work = {},
                .ericw = {},
                .log = {},
                .problems = {}};
    if (run.name.empty()) fail("invalid map path '%s'", opt.map_path.string().c_str());
    run.work =
        fs::absolute((opt.work_dir.empty() ? fs::temp_directory_path() / "grimc_work" : opt.work_dir) / run.name);
    run.ericw = fs::absolute(opt.ericw_dir);
    std::error_code ec;
    fs::create_directories(run.work, ec);
    if (ec) fail("cannot create work directory '%s': %s", run.work.string().c_str(), ec.message().c_str());

    run_tools(run, write_tool_input(run, source, materials));

    const Bsp2File bsp = load_lit_bsp(run);
    ConvertOptions copt;
    copt.name = run.name;
    copt.textures_dir = opt.textures_dir;
    copt.light_grid = opt.light_grid;
    copt.threads = opt.threads;
    const ProjectSettings project = load_project_settings(opt.project_gdf, opt.schema_gdf);
    const NavBakeOptions nav = project.nav_options();
    if (project.manifest.nav.enabled) copt.nav = &nav;
    const auto t_convert = std::chrono::steady_clock::now();
    const ConvertResult cr = convert_bsp(bsp, source, materials, copt);
    note("  convert: %.1f s", seconds_since(t_convert));
    write_file(opt.out_path, cr.file.data(), cr.file.size());
    if (!opt.keep) remove_files(run, {".prt", ".lit"});
    note("  wrote %s (%zu bytes) in %.1f s", opt.out_path.string().c_str(), cr.file.size(), seconds_since(t_start));
    return cr.stats;
}

}  // namespace grimc

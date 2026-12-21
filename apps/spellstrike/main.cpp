// SPELLSTRIKE client executable (PROJECT_PLAN 5.3, 5.4): platform, files,
// configs, window, renderer, audio and the console around the game client
// (game/client/cl_main.h: listen server, prediction, rendering, HUD, demos).
// Without a map it shows the title scene (app_scene.cpp).
//
// Command line:
//   -basedir <dir>       content root (default <exe_dir>/base, else
//                        <exe_dir>/../base: a package, then a build tree)
//   -version             finds the game data, prints the version and build id
//                        and exits (no window; release smoke tests)
//   -userdir <dir>       writable user directory (default SDL pref path)
//   -dev                 developer mode (fs hot reload)
//   -width N -height N   window size (sets vid_width / vid_height)
//   -fullscreen | -borderless | -windowed
//   -nomessagebox        print fatal errors instead of showing a dialog
//   -nosound             no audio device (a null device keeps the mixer running)
//   -benchframes N       measure N frames (after 30 warm-up frames), log the
//                        frame-time summary and quit
//   -game <dir>          mounts an extra game directory over the base dir
//                        (loose files and its *.gpk), e.g. compiled maps:
//                        -basedir content -game build/dev/base
//   -benchmap <name>     Spike A benchmark: loads maps/<name>.gbsp, runs
//   [-benchseconds N]    benchmark_world N (default 30), writes
//                        <userdir>/benchmarks/<name>.json and quits
//   +cmd args ...        console commands run after the configs, e.g.
//                        +wait 5 +screenshot +wait 2 +quit, +map gb_box
//   -gfxdebug | -nogfxdebug   graphics API validation (default on in
//                        GRIM_GFX_VALIDATION builds; engine/render/render.h)
//   -gfxstrict           exit code 3 when any graphics validation error was
//                        counted (r_gfx_selftest triggers one)
// Start-up configs: default.cfg, firstrun.cfg (only without a config.cfg in
// the user directory and without a scripted command line), config.cfg (the
// user's saved settings, written on exit and by `writeconfig`), autoexec.cfg.
// A command line with no +commands and no -benchmap opens the main menu
// (game/client/cl_menu.h; see queue_command_line). The build id
// (GAME_BUILD_ID, CMake's SPELLSTRIKE_BUILD_ID, docs/design/packaging.md) is
// in the log, the `version` command and the window title.
// Console: `map <name>` starts a local game (game/client/cl_main.h lists the
// client commands, game/client/cl_freecam.h the free camera and benchmark
// ones), `fs_adddir <dir>` (mount another game directory at run time).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "apps/spellstrike/app_scene.h"
#include "engine/audio/audio.h"
#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/project.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/fs/fs_project.h"
#include "engine/platform/platform.h"
#include "engine/render/console_host.h"
#include "engine/render/font.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/world.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_main.h"
#include "game/client/cl_menu.h"

// Build id of a playtest package (<milestone>-<date>-<short commit>, MVP_PLAN
// 7.1); apps/CMakeLists.txt always defines it, the fallback serves syntax-only
// checks (tools/ci/mingw_check.py).
#ifndef GAME_BUILD_ID
#define GAME_BUILD_ID "dev"
#endif

namespace {

using namespace grim;

constexpr const char* kBuildId = GAME_BUILD_ID;

// Project identity (game.gdf, engine/core/project.h, ADR-0016). This host runs
// one project; the built-in name is used until the manifest has been read and
// when the game data predates manifests.
constexpr const char* kProjectId = "spellstrike";
constexpr const char* kProjectName = "Spellstrike";
ProjectManifest g_project = project_manifest_fallback(kProjectId, kProjectName);

Cvar fps_max("fps_max", "0", CVAR_ARCHIVE, "Frame rate cap (0 = uncapped)", 0.0f, 1000.0f);
Cvar con_font_size("con_font_size", "16", CVAR_ARCHIVE, "Console font size in pixels (restart)", 8.0f, 64.0f);

bool g_quit = false;

void cmd_quit(const CmdArgs& args) {
    GRIM_UNUSED(args);
    g_quit = true;
}

// "Spellstrike 0.1.0 (build m1-20261215-ab12cd3)": the log, the `version`
// command, the window title and the console overlay all show this string, so
// a bug report names its build.
void format_version(char* out, usize cap) {
    str_format(out, cap, "%s %s (build %s)", g_project.name.c_str(), g_project.version.c_str(), kBuildId);
}

void cmd_version(const CmdArgs& args) {
    GRIM_UNUSED(args);
    char version[128];
    format_version(version, sizeof(version));
    log_info("%s, Grimoire engine API %u  %s", version, kEngineApiVersion,
             render_initialized() ? render_description() : "");
}

void cmd_fs_adddir(const CmdArgs& args) {
    if (args.argc() != 2) {
        log_info("usage: fs_adddir <directory>   (mounts it as a game directory over the current ones)");
        return;
    }
    if (Status st = fs_mount_game_dir(args.argv(1)); !st) {
        log_warn("fs_adddir: %s", st.error().message);
    } else {
        log_info("fs_adddir: mounted %s", args.argv(1));
    }
}

ConCommand quit_cmd("quit", cmd_quit, "Exits the game");
ConCommand fs_adddir_cmd("fs_adddir", cmd_fs_adddir, "Mounts a directory as an extra game directory: fs_adddir <dir>");
ConCommand exit_cmd("exit", cmd_quit, "Exits the game");
ConCommand version_cmd("version", cmd_version, "Prints the version and renderer");

void fatal(const char* message) {
    log_error("%s", message);
    log_flush();
    if (!cmdline_has("-nomessagebox")) platform_message_box(nullptr, message);
}

// Executes a config if it exists (root or cfg/), like Quake's exec but quiet
// when the optional file is missing.
void exec_config(const char* name, bool required) {
    char cfg_path[64];
    str_format(cfg_path, sizeof(cfg_path), "cfg/%s", name);
    if (!required && !fs_exists(name) && !fs_exists(cfg_path)) return;
    char text[96];
    str_format(text, sizeof(text), "exec %s\n", name);
    cbuf_add_text(text, CmdSource::Config);
}

void write_config() {
    if (!fs_user_dir() || !fs_user_dir()[0]) return;
    TextBuilder out(MemTag::Temp);
    out.append("// Generated by ");
    out.append(g_project.name.view());
    out.append(" on exit and by the settings menu. Put your own settings in autoexec.cfg.\n");
    game::binds_write(out);
    cvar_write_archive(out);
    if (Status st = fs_write_user("config.cfg", out.c_str(), out.size()); !st) {
        log_warn("could not write config.cfg: %s", st.error().message);
    }
}

void cmd_writeconfig(const CmdArgs& args) {
    GRIM_UNUSED(args);
    write_config();
}

ConCommand writeconfig_cmd("writeconfig", cmd_writeconfig,
                           "Saves the key bindings and archived cvars to config.cfg (also done on exit)");

WindowMode window_mode_from_cvar() {
    switch (vid_mode.i()) {
        case 1: return WindowMode::Fullscreen;
        case 2: return WindowMode::Borderless;
        default: return WindowMode::Windowed;
    }
}

struct FrameTimes {
    i32 target = 0;  // -benchframes
    i32 warmup = 30;
    i32 recorded = 0;
    f64 sum = 0.0;
    f64 min_ms = 1e9;
    f64 max_ms = 0.0;
    f64* samples = nullptr;
};

void bench_record(FrameTimes& b, f64 ms) {
    if (b.target <= 0) return;
    if (b.warmup > 0) {
        --b.warmup;
        return;
    }
    if (b.recorded >= b.target) return;
    b.samples[b.recorded++] = ms;
    b.sum += ms;
    if (ms < b.min_ms) b.min_ms = ms;
    if (ms > b.max_ms) b.max_ms = ms;
    if (b.recorded == b.target) {
        // 99th percentile (one-off at the end of the run, not a per-frame path).
        const i32 k = b.target - 1 - b.target / 100;
        std::nth_element(b.samples, b.samples + k, b.samples + b.target);
        const f64 avg = b.sum / b.target;
        log_info(
            "benchframes: %d frames at %dx%d (vsync %s, fps_max %d): avg %.3f ms (%.1f fps), min %.3f, max %.3f, "
            "p99 %.3f ms",
            b.target, render_width(), render_height(), r_vsync.b() ? "on" : "off", fps_max.i(), avg,
            avg > 0.0 ? 1000.0 / avg : 0.0, b.min_ms, b.max_ms, b.samples[k]);
        g_quit = true;
    }
}

// ---------------------------------------------------------------------------
// Start-up steps, in the order main runs them. A step that can fail tells the
// user why (fatal), shuts down what the steps before it started and returns
// false.
// ---------------------------------------------------------------------------

// --- platform (SDL) -------------------------------------------------------
bool init_platform() {
    platform_set_app_name(kProjectName);  // until game.gdf names the project
    if (!platform_init()) {
        fatal("Could not initialise SDL (video). See the log for details.");
        return false;
    }
    if (const char* user = cmdline_value("-userdir")) platform_set_user_dir_override(user);
    return true;
}

// --- filesystem and project manifest ----------------------------------------

// The fatal message when the base directory is missing: the folder(s) the
// client looked in, so a player can see what is wrong with the extracted
// folder.
void report_missing_game_data(const Error& error) {
    TextBuilder msg(MemTag::Temp);
    msg.append("Could not find the game data (the base folder).\n\n");
    char exe_dir[kFsMaxRealPath];
    if (const char* base_dir = cmdline_value("-basedir")) {
        msg.appendf("Looked in (-basedir):\n  %s\n", base_dir);
    } else if (fs_executable_dir(exe_dir, sizeof(exe_dir))) {
        msg.append("Looked in:\n");
        char candidate[kFsMaxRealPath];
        for (u32 i = 0; i < kFsBaseDirCandidates; ++i) {
            if (fs_base_dir_candidate(exe_dir, i, candidate, sizeof(candidate))) msg.appendf("  %s\n", candidate);
        }
    }
    msg.appendf(
        "\nExtract the whole archive and keep the base folder next to the game, or start it with "
        "-basedir <folder>.\n(%s)",
        error.message);
    fatal(msg.c_str());
}

// The base directory and -game first, then game.gdf (the project's
// identity; a -game directory may override it), then the user directory
// it names, mounted on top as before.
bool mount_game_data() {
    FsConfig fs_config;
    fs_config.base_dir = cmdline_value("-basedir");
    fs_config.dev_mode = cmdline_has("-dev");
    if (Status st = fs_init(fs_config); !st) {
        report_missing_game_data(st.error());
        platform_shutdown();
        return false;
    }
    // -game <dir>: an extra game directory over the base (compiled maps,
    // textures from texc, ...). The user directory stays on top.
    if (const char* game = cmdline_value("-game")) {
        if (Status st = fs_mount_game_dir(game); !st) {
            log_warn("-game %s: %s", game, st.error().message);
        } else {
            log_info("game dir %s", game);
        }
    }
    return true;
}

// Reads game.gdf into g_project and names the application and its user
// directory after it.
bool load_project() {
    {
        ProjectHost host;
        host.expected_id = kProjectId;
        Result<ProjectManifest> project = fs_load_project_manifest_or_fallback(host, kProjectName);
        if (!project) {
            char msg[512];
            str_format(msg, sizeof(msg), "Invalid game data: %s", project.error().message);
            fatal(msg);
            fs_shutdown();
            platform_shutdown();
            return false;
        }
        g_project = *project;
    }
    platform_set_app_name(g_project.name.c_str());
    platform_set_user_dir_name(g_project.user_dir.c_str());
    return true;
}

// "Spellstrike 0.1.0 (build m1-...), Grimoire engine API 1": the first line
// of the log file, so a bug report names its build.
void log_version() {
    char version[128];
    format_version(version, sizeof(version));
    log_info("%s, Grimoire engine API %u", version, kEngineApiVersion);
}

// -version: finds the game data, logs the version line and exits without SDL
// or a window, so it also works on a headless machine.
int run_version_query() {
    if (!mount_game_data()) return 1;
    if (!load_project()) return 1;
    log_version();
    fs_shutdown();
    memory_shutdown();
    return 0;
}

// Mounts the project's user directory on top of the game data and opens the
// log file in it. Without a user directory the game runs but saves nothing.
void mount_user_dir() {
    char user_dir[1024] = {};
    if (!platform_user_dir(user_dir, sizeof(user_dir))) {
        log_warn("no user directory; settings will not be saved");
    } else if (Status st = fs_mount_user_dir(user_dir); !st) {
        log_warn("user directory %s: %s; settings will not be saved", user_dir, st.error().message);
    }
    fs_install_cmd_file_reader();
    char log_path[kFsMaxRealPath];
    char log_name[48];
    str_format(log_name, sizeof(log_name), "%s.log", g_project.id.c_str());
    if (fs_user_path(log_name, log_path, sizeof(log_path), true)) log_open_file(log_path);
    log_version();
    log_info("base dir %s, user dir %s", fs_base_dir(), fs_user_dir() ? fs_user_dir() : "(none)");
}

// The command line drives the client (+commands or -benchmap): no menu at
// start and no first-run settings, so tests and benchmarks run as scripted.
bool command_line_scripted() {
    TextBuilder plus(MemTag::Temp);
    cmdline_plus_commands(plus);
    return !plus.empty() || cmdline_value("-benchmap") != nullptr;
}

// --- configs (before the window so video settings apply) ------------------
void run_startup_configs() {
    game::binds_init();
    exec_config("default.cfg", true);
    cbuf_execute();
    // config.cfg keeps what differs from default.cfg (a value it overrides counts as a default too).
    cvar_set_archive_baseline(true);
    if (!fs_exists("config.cfg") && !command_line_scripted()) exec_config("firstrun.cfg", false);
    exec_config("config.cfg", false);
    exec_config("autoexec.cfg", false);
    cbuf_execute();  // stops at a `wait`; the rest runs in the first frames

    // Command-line video overrides.
    if (const i32 w = cmdline_int("-width", 0); w > 0) vid_width.set_i(w);
    if (const i32 h = cmdline_int("-height", 0); h > 0) vid_height.set_i(h);
    if (cmdline_has("-fullscreen")) vid_mode.set_i(1);
    if (cmdline_has("-borderless")) vid_mode.set_i(2);
    if (cmdline_has("-windowed")) vid_mode.set_i(0);
}

// --- window and renderer -----------------------------------------------
bool create_window_and_renderer() {
    char title[128];
    format_version(title, sizeof(title));
    WindowDesc desc;
    desc.title = title;
    desc.width = vid_width.i();
    desc.height = vid_height.i();
    desc.mode = window_mode_from_cvar();
    desc.vsync = r_vsync.b();
    desc.msaa_samples = r_msaa.i();
    if (!window_create(desc)) {
        fatal("Could not create the game window (OpenGL 4.1 / Direct3D 11 required). See the log.");
        fs_shutdown();
        platform_shutdown();
        return false;
    }
    RenderConfig render_config;
    render_config.msaa_samples = window_msaa_samples();
    render_config.vsync = r_vsync.b();
    if (!render_init(render_config)) {
        fatal("Could not initialise the renderer. See the log for details.");
        window_destroy();
        fs_shutdown();
        platform_shutdown();
        return false;
    }
    return true;
}

// Fonts: the console font at its pixel size, the Classic HUD pixel font.
// Gives the console its overlay, starts the title scene and returns the two
// fonts for the game client.
app::SceneFonts init_fonts_and_title_scene(ConsoleHost* console) {
    const f32 con_size = con_font_size.f();
    FontHandle con_font = font_load("fonts/ShareTechMono-Regular.ttf", con_size);
    FontHandle classic_font = font_load("fonts/PressStart2P-Regular.ttf", 8.0f, FONT_PIXEL);
    char version[128];
    format_version(version, sizeof(version));
    char overlay[160];
    str_format(overlay, sizeof(overlay), "%s  %s", version, render_backend_name());
    console->init_overlay(con_font, 1.0f, overlay);

    app::SceneFonts fonts;
    fonts.ui = con_font;
    fonts.classic = classic_font;
    app::scene_init(fonts, 30);
    return fonts;
}

// Models and effects, the world renderer, audio, then the game client.
// Cheat cvars and commands follow sv_cheats (a listen server grants them
// with `sv_cheats 1`; render tests and smoke runs pass +sv_cheats 1).
void init_game_client(const app::SceneFonts& fonts) {
    if (!render_scene_init()) log_error("model/effects renderer unavailable");
    if (!world_init()) log_error("world renderer unavailable");
    bool audio_ok = false;
    {
        AudioConfig ac;
        ac.null_device = cmdline_has("-nosound");
        ac.null_device_realtime = ac.null_device;
        if (Status st = audio_init(ac); !st) {
            log_warn("audio: %s (no sound)", st.error().message);
        } else {
            audio_ok = true;
            if (Status sd = sound_defs_load("sounds/sounds.gdf"); !sd) log_warn("audio: %s", sd.error().message);
        }
    }
    game::ClientConfig client_config;
    client_config.ui_font = fonts.ui;
    client_config.hud_font = fonts.classic;
    client_config.audio = audio_ok;
    client_config.title.assign(g_project.name.view());
    char version[128];
    format_version(version, sizeof(version));
    client_config.version.assign(version);
    if (!game::cl_init(client_config)) log_error("game client unavailable");
}

// Queues what the command line asks the running client to do: +commands and
// the -benchmap benchmark. A command line that asks for neither opens the
// main menu (what a player gets from a double-click); scripted runs (render,
// smoke and package tests, benchmarks) never see a menu unless they open one.
void queue_command_line() {
    // +commands run after the configs.
    TextBuilder plus(MemTag::Temp);
    cmdline_plus_commands(plus);
    if (!plus.empty()) cbuf_add_text(plus.view(), CmdSource::CommandLine);

    const char* benchmap = cmdline_value("-benchmap");
    if (benchmap) game::cl_queue_cmdline_benchmark(benchmap, static_cast<f32>(cmdline_int("-benchseconds", 30)));
    if (plus.empty() && !benchmap) game::menu_open(game::MenuScreen::Main);
}

// -benchframes N: allocates the sample buffer (freed at shutdown).
void bench_init(FrameTimes* bench) {
    bench->target = cmdline_int("-benchframes", 0);
    if (bench->target > 0) {
        if (bench->target > 100000) bench->target = 100000;
        bench->samples =
            static_cast<f64*>(mem_alloc(sizeof(f64) * static_cast<usize>(bench->target), 16, MemTag::Temp));
        log_info("benchframes: measuring %d frames after %d warm-up frames", bench->target, bench->warmup);
    }
}

// ---------------------------------------------------------------------------
// The frame loop
// ---------------------------------------------------------------------------

// What the frame loop carries from one frame to the next.
struct FrameLoop {
    f64 last_time = 0.0;  // start of the previous frame
    f64 smoothed_ms = 0.0;
    f64 frame_history[32] = {};
    u32 frame_history_pos = 0;
    bool relative = false;  // relative mouse mode (mouse look) is on
};

// OS events and input: the console sees every event first, then the binds
// and mouse look. Also switches relative mouse mode to what the game wants.
void pump_events(ConsoleHost* console, bool* relative) {
    Event e;
    while (platform_poll_event(&e)) {
        switch (e.type) {
            case EventType::Quit: g_quit = true; break;
            case EventType::WindowResized: render_resize(e.width, e.height); break;
            case EventType::FocusLost:
                game::binds_release_all();
                game::cl_focus_lost();
                break;
            default: break;
        }
        if (console->handle_event(e)) continue;
        if (e.type == EventType::Text) game::menu_text(e.text);
        // The game's menus (cl_menu.h, the buy menu) see keys before the binds.
        const bool key = e.type == EventType::KeyDown || e.type == EventType::KeyUp;
        if (key && !e.repeat && game::cl_key_event(e.key, e.type == EventType::KeyDown, e.x, e.y)) continue;
        if (e.type == EventType::KeyDown && !e.repeat) game::binds_key_event(e.key, true);
        if (e.type == EventType::KeyUp) game::binds_key_event(e.key, false);
        if (e.type == EventType::MouseMotion && *relative) game::cl_mouse_motion(e.dx, e.dy);
        if (e.type == EventType::MouseMotion && !*relative) game::cl_mouse_position(e.x, e.y);
    }
    // Mouse look while a map is shown and the console is closed.
    const bool want_relative = game::cl_wants_mouse() && !console->is_open();
    if (want_relative != *relative) {
        set_relative_mouse(want_relative);
        *relative = want_relative;
    }
}

// Draws the game, or the title scene while no map is loaded, then the open
// menu, and presents the frame.
void draw_frame(f64 frame_start, f64 smoothed_ms) {
    if (render_begin_frame()) {
        if (game::cl_has_world()) {
            game::cl_draw(render_width(), render_height(), smoothed_ms);
        } else {
            // NOLINTNEXTLINE(readability-suspicious-call-argument): the frame start time is the scene's clock
            app::scene_draw(render_width(), render_height(), frame_start, smoothed_ms);
        }
        game::cl_draw_menu(render_width(), render_height());
    }
    render_end_frame();
}

// Frame limiter (fps_max): sleep the rest of the frame budget.
void limit_frame_rate(f64 frame_start) {
    if (fps_max.i() > 0) {
        const f64 budget = 1.0 / fps_max.f();
        const f64 spent = time_seconds() - frame_start;
        if (spent < budget) sleep_precise(budget - spent);
    } else if (window_is_minimized()) {
        sleep_ms(10);
    }
}

// Displayed frame time: mean of the last 32 frame intervals.
void smooth_frame_time(FrameLoop* loop, f64 dt) {
    loop->frame_history[loop->frame_history_pos++ % 32] = dt * 1000.0;
    {
        const u32 n = loop->frame_history_pos < 32 ? loop->frame_history_pos : 32;
        f64 sum = 0.0;
        for (u32 i = 0; i < n; ++i) sum += loop->frame_history[i];
        loop->smoothed_ms = n > 0 ? sum / n : 0.0;
    }
}

// One frame: input, console commands, simulation, drawing, frame pacing.
void run_frame(ConsoleHost* console, FrameLoop* loop, FrameTimes* bench) {
    const f64 frame_start = time_seconds();
    const f64 dt = frame_start - loop->last_time;
    loop->last_time = frame_start;
    mem_begin_frame();

    pump_events(console, &loop->relative);

    // Console commands (configs, binds, +commands; `wait` defers to the next frame).
    cbuf_execute();
    fs_poll_watches();

    // Simulation and networking: listen server ticks (64 Hz), user commands,
    // snapshots, prediction, interpolation, demo playback.
    game::cl_update(dt);

    console->update(static_cast<f32>(dt));
    draw_frame(frame_start, loop->smoothed_ms);
    profile_counters_end_frame();
    game::cl_end_frame(dt * 1000.0);
    if (game::cl_quit_requested()) g_quit = true;

    const f64 frame_ms = (time_seconds() - frame_start) * 1000.0;
    limit_frame_rate(frame_start);
    smooth_frame_time(loop, dt);
    bench_record(*bench, dt > 0.0 && render_frame_index() > 1 ? dt * 1000.0 : frame_ms);
}

// --- main loop (PROJECT_PLAN 5.4) ----------------------------------------
// Runs frames until something asks to quit.
void run_frames(ConsoleHost* console, FrameTimes* bench) {
    FrameLoop loop;
    loop.last_time = time_seconds();
    while (!g_quit) run_frame(console, &loop, bench);
}

// --- shutdown ---------------------------------------------------------------
// Saves the settings, shuts every subsystem down (each one before the ones it
// uses) and returns the process exit code.
int shutdown_client(ConsoleHost* console, FrameTimes* bench) {
    log_info("shutting down");
    write_config();
    mem_free(bench->samples);
    const int client_exit = game::cl_exit_code();  // 1: a command-line timedemo could not start
    game::cl_shutdown();
    audio_shutdown();
    world_shutdown();
    render_scene_shutdown();
    app::scene_shutdown();
    console->shutdown();
    render_shutdown();
    const int exit_code = render_gfx_exit_code(client_exit);  // 3 under -gfxstrict with validation errors
    window_destroy();
    platform_shutdown();
    fs_shutdown();
    log_close_file();
    memory_shutdown();
    return exit_code;
}

}  // namespace

int main(int argc, char** argv) {
    cmdline_init(argc, argv);
    MemoryConfig memory_config;
    // Nothing allocates from the level arena (the map, collision, navmesh and world renderer keep
    // their own tagged blocks); its default 32 MiB reservation counted against the 48 MB map
    // budget while unused (tools/ci/mem_check.py).
    memory_config.level_arena_bytes = 1 * kMiB;
    if (!memory_init(memory_config)) {
        std::fprintf(stderr, "%s: memory initialisation failed\n", kProjectName);
        return 1;
    }

    if (cmdline_has("-version")) return run_version_query();

    // The console scrollback first, so every start-up message is captured.
    ConsoleHost console;
    console.init_buffer();
    console.set_on_open(game::binds_release_all);  // keys held for gameplay must not stick

    if (!init_platform()) return 1;
    if (!mount_game_data()) return 1;
    if (!load_project()) return 1;
    mount_user_dir();
    run_startup_configs();
    if (!create_window_and_renderer()) return 1;
    const app::SceneFonts fonts = init_fonts_and_title_scene(&console);
    init_game_client(fonts);
    queue_command_line();
    FrameTimes bench;
    bench_init(&bench);

    run_frames(&console, &bench);
    return shutdown_client(&console, &bench);
}

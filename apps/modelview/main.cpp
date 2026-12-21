// modelview: development viewer for the model and effects renderer
// (PROJECT_PLAN 6.6, 6.7; docs/design/render-models-fx.md). Not shipped.
//
// Command line:
//   -basedir <dir> -userdir <dir> -dev      as the client
//   -game <dir>                             extra game directory over the base dir (as the client)
//   -map <name>                             loads maps/<name>.gbsp (BspMap, CollisionWorld,
//                                           world renderer, env_glow entities); the camera
//                                           starts at info_player_start
//   -width N -height N                      window size (default 1280 x 720)
//   -bench N                                builds the stress scene (32 skinned characters,
//                                           ~4000 particles, 20 beams), measures N frames
//                                           after 30 warm-up frames, prints avg / p99, quits
//   +cmd args                               console commands after start-up, e.g.
//                                           +mv_model characters/blockout +wait 10 +screenshot +quit
//   -gfxdebug | -nogfxdebug | -gfxstrict    graphics API validation (engine/render/render.h);
//                                           -gfxstrict: exit code 3 on validation errors
//   Cheats are enabled (no server): r_fixed_time <s> freezes the render clock and
//   mv_fixed_dt <s> the simulation step, for reproducible screenshots (tests/render).
//
// Console commands: mv_model <name> [count], mv_anim <clip|bind> [all], mv_time <t>,
// mv_play, mv_team crimson|sky|none|<r g b> [all], mv_rim none|<r g b> [all], mv_lod <n> [all], mv_fx <effect>
// [scale], mv_fx_loop <effect> <interval>, mv_beam [effect], mv_viewmodel <name|none>
// [clip] [left], mv_vm_anim <clip> [t], mv_fireball, mv_storm, mv_dlight [r g b
// radius], mv_props, mv_clear, mv_stress, setpos, setang, getpos, screenshot, quit.
// Keys: ` console, WASD/SPACE/C move (SHIFT fast), hold MOUSE2 to look, F fireball,
// G storm bolt, P pause animations.
#include <algorithm>
#include <cstdio>

#include "apps/modelview/mv_scene.h"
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

namespace {

using namespace grim;

bool g_quit = false;
Cvar mv_fixed_dt("mv_fixed_dt", "0", CVAR_NONE,
                 "modelview: simulate with this fixed frame time (seconds) for reproducible screenshots; 0 = real time",
                 0.0f, 0.1f);

void cmd_quit(const CmdArgs& args) {
    GRIM_UNUSED(args);
    g_quit = true;
}

ConCommand quit_cmd("quit", cmd_quit, "Exits modelview");
ConCommand exit_cmd("exit", cmd_quit, "Exits modelview");

struct Bench {
    i32 target = 0;
    i32 warmup = 30;
    i32 recorded = 0;
    f64* samples = nullptr;
    f64 sum = 0.0;
};

void bench_record(Bench& b, f64 ms) {
    if (b.target <= 0 || b.recorded >= b.target) return;
    if (b.warmup > 0) {
        --b.warmup;
        return;
    }
    b.samples[b.recorded++] = ms;
    b.sum += ms;
    if (b.recorded == b.target) {
        const i32 k = b.target - 1 - b.target / 100;
        std::nth_element(b.samples, b.samples + k, b.samples + b.target);
        const f64 p99 = b.samples[k];
        const f64 avg = b.sum / b.target;
        log_info("modelview bench: %d frames at %dx%d: avg %.3f ms (%.1f fps), p99 %.3f ms", b.target, render_width(),
                 render_height(), avg, avg > 0.0 ? 1000.0 / avg : 0.0, p99);
        mv::scene_print_stats();
        g_quit = true;
    }
}

}  // namespace

int main(int argc, char** argv) {
    cmdline_init(argc, argv);
    MemoryConfig memory_config;
    if (!memory_init(memory_config)) {
        std::fprintf(stderr, "modelview: memory initialisation failed\n");
        return 1;
    }
    ConsoleHost console;
    console.init_buffer();
    log_info("modelview (Grimoire models + effects viewer)");

    if (!platform_init()) {
        log_error("modelview: SDL initialisation failed");
        return 1;
    }
    if (const char* user = cmdline_value("-userdir")) platform_set_user_dir_override(user);
    FsConfig fs_config;
    fs_config.base_dir = cmdline_value("-basedir");
    fs_config.dev_mode = cmdline_has("-dev");
    if (Status st = fs_init(fs_config); !st) {
        log_error("modelview: %s (use -basedir <path>)", st.error().message);
        platform_shutdown();
        return 1;
    }
    // An engine tool: it opens any project's data (game.gdf with any id) and
    // shares that project's user directory.
    {
        const Result<ProjectManifest> project = fs_load_project_manifest_or_fallback(ProjectHost{{}, 0}, "Grimoire");
        if (!project) {
            log_error("modelview: %s", project.error().message);
            fs_shutdown();
            platform_shutdown();
            return 1;
        }
        platform_set_user_dir_name(project->user_dir.c_str());
        log_info("modelview: project %s (%s %s)", project->id.c_str(), project->name.c_str(), project->version.c_str());
    }
    char user_dir[1024] = {};
    if (platform_user_dir(user_dir, sizeof(user_dir))) {
        if (Status st = fs_mount_user_dir(user_dir); !st) log_warn("modelview: user dir: %s", st.error().message);
    }
    fs_install_cmd_file_reader();
    // -game <dir>: an extra game directory over the base dir, as in the
    // client (compiled test maps and textures: tests/render).
    if (const char* game = cmdline_value("-game")) {
        if (Status st = fs_mount_game_dir(game); !st) log_warn("-game %s: %s", game, st.error().message);
    }
    // default.cfg is not executed: its binds and client cvars belong to the
    // game client (`+exec default.cfg` runs it anyway).

    WindowDesc desc;
    desc.title = "Grimoire modelview";
    desc.width = cmdline_int("-width", 1280);
    desc.height = cmdline_int("-height", 720);
    desc.vsync = false;
    desc.msaa_samples = 1;
    if (!window_create(desc)) {
        log_error("modelview: cannot create the window");
        fs_shutdown();
        platform_shutdown();
        return 1;
    }
    r_vsync.set_i(0);
    RenderConfig rc;
    rc.msaa_samples = window_msaa_samples();
    rc.vsync = false;
    if (!render_init(rc)) {
        log_error("modelview: cannot initialise the renderer");
        window_destroy();
        fs_shutdown();
        platform_shutdown();
        return 1;
    }
    if (!render_scene_init()) {
        log_error("modelview: cannot initialise the model/effects renderer");
        render_shutdown();
        window_destroy();
        fs_shutdown();
        platform_shutdown();
        return 1;
    }
    world_init();
    // A local development viewer without a server (like the spellstrike map
    // viewer): the cheat cvars and commands (r_fixed_time, r_fullbright,
    // r_gfx_selftest, ...) are allowed, so render tests can freeze the clock.
    cvar_set_cheats_allowed(true);
    const FontHandle con_font = font_load("fonts/ShareTechMono-Regular.ttf", 16.0f);
    console.init_overlay(con_font, 1.0f, "modelview");

    if (!mv::scene_init(cmdline_value("-map"))) log_warn("modelview: continuing without the map");

    Bench bench;
    bench.target = cmdline_int("-bench", 0);
    if (bench.target > 0) {
        bench.target = std::min(bench.target, 100000);
        bench.samples = static_cast<f64*>(mem_alloc(sizeof(f64) * static_cast<usize>(bench.target), 16, MemTag::Temp));
        mv::scene_setup_stress();
    }
    {
        TextBuilder plus(MemTag::Temp);
        cmdline_plus_commands(plus);
        if (!plus.empty()) cbuf_add_text(plus.view(), CmdSource::CommandLine);
    }

    f64 last = time_seconds();
    while (!g_quit) {
        const f64 now = time_seconds();
        f32 dt = static_cast<f32>(now - last);
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        mem_begin_frame();
        Event e;
        while (platform_poll_event(&e)) {
            if (e.type == EventType::Quit) g_quit = true;
            if (e.type == EventType::WindowResized) render_resize(e.width, e.height);
            if (console.handle_event(e)) continue;
            mv::scene_handle_event(e);
        }
        cbuf_execute();
        // After this frame's commands, so `+mv_fixed_dt` on the command line
        // also fixes the first frame (effects spawned by `+mv_fx` in that
        // frame otherwise advance by the real frame time once).
        if (mv_fixed_dt.f() > 0.0f) dt = mv_fixed_dt.f();
        fs_poll_watches();
        console.update(dt);
        if (render_begin_frame()) mv::scene_frame(console.is_open() ? 0.0f : dt, now);
        render_end_frame();
        profile_counters_end_frame();
        bench_record(bench, static_cast<f64>(time_seconds() - now) * 1000.0);
    }

    mem_free(bench.samples);
    mv::scene_shutdown();
    console.shutdown();
    world_shutdown();
    render_scene_shutdown();
    render_shutdown();
    const int exit_code = render_gfx_exit_code(0);  // 3 under -gfxstrict with validation errors
    window_destroy();
    fs_shutdown();
    platform_shutdown();
    memory_shutdown();
    return exit_code;
}

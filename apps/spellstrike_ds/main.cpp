// spellstrike_ds: the headless dedicated server (PROJECT_PLAN 5.3, 5.4, 8;
// docs/design/game.md 12, docs/design/netcode.md 9).
//
//   spellstrike_ds [-basedir <dir>] [-userdir <dir>] [-content <dir>] [-dev]
//                  [-port N] [-ip <address>] [-nonet]
//                  [-ticks N] [-fast] [-stats N] [-log <file>] [+exec server.cfg] [+map ashford_gb] [+<command> ...]
//
//   -basedir   game directory (default <exe_dir>/../base)
//   -userdir   per-user directory for demos/logs (default: game.gdf user_dir under
//              $XDG_DATA_HOME or ~/.local/share in lower case, %APPDATA% on Windows)
//   -content   additionally mount a source content directory on top of base
//              (development: e.g. -content content finds maps/*.route.gdf and defs/*.gdf)
//   -port N    UDP port (default: the sv_port cvar, 27500; 0 = any free port)
//   -ip        interface to bind (default every interface; e.g. 127.0.0.1)
//   -nonet     no networking (offline simulation, demo generation)
//   -ticks N   run N server ticks (loop iterations), then quit (tests, CI)
//   -fast      run ticks back to back without real-time pacing (headless demo generation)
//   -stats N   every N seconds log one "ds: stats:" line (key=value: tick time, allocating
//              ticks, tracked heap and resident memory of the interval; tools/ci/soak.py)
//   -log       also write the log to a file
//
// The loop runs at a fixed 64 Hz: each iteration reads console lines from
// stdin into the command buffer, executes it once (so `wait` = one tick),
// runs one server tick when a map is loaded, then sleeps until the next tick
// boundary (sleep + spin). Networking: a game::NetServer (game/server/
// sv_net.h) over ENet, wrapped in FakeNetConditions (the net_fake* cvars
// condition the server's side, e.g. +net_fakelag 50 +net_fakeloss 2),
// installed as the sv_main net hook; while no map runs it keeps polling so
// connected clients wait for the gamestate. The authoritative tick loop is the
// game host's (sv_frame).
#include <cstdio>

#include "apps/spellstrike_ds/ds_sys.h"
#include "engine/core/cmd.h"
#include "engine/core/cmdline.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/project.h"
#include "engine/core/string_util.h"
#include "engine/core/tick_pacer.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/fs/fs_project.h"
#include "engine/net/enet_transport.h"
#include "engine/net/fake_net.h"
#include "game/server/sv_main.h"
#include "game/server/sv_net.h"

namespace {

// Project identity (game.gdf, ADR-0016): the manifest names the project; these
// are the expected id and the fallback name for game data without one.
constexpr const char* kProjectId = "spellstrike";
constexpr const char* kProjectName = "Spellstrike";

bool g_quit = false;

void cmd_quit(const grim::CmdArgs&) { g_quit = true; }

grim::ConCommand g_quit_cmd("quit", cmd_quit, "Stops the server");
grim::ConCommand g_exit_cmd("exit", cmd_quit, "Stops the server");

void print_usage() {
    std::printf(
        "usage: spellstrike_ds [-basedir <dir>] [-userdir <dir>] [-content <dir>] [-dev] [-port N] [-ip <addr>]\n"
        "                      [-nonet] [-ticks N] [-fast] [-stats N] [-log <file>] [+exec server.cfg] [+map <name>]\n"
        "                      [+<command> ...]\n");
}

}  // namespace

namespace {

// Tick-time distribution of the current map (fixed buckets: no allocation).
struct TickHistogram {
    static constexpr grim::u32 kBuckets = 400;  // 0.01 ms each, 0..4 ms
    static constexpr grim::f64 kBucketMs = 0.01;
    grim::u64 counts[kBuckets + 1] = {};  // last bucket: >= 4 ms
    grim::u64 total = 0;

    void add(grim::f64 ms) {
        grim::f64 b = ms / kBucketMs;
        if (!(b >= 0.0)) b = 0.0;
        const grim::u32 i = b >= static_cast<grim::f64>(kBuckets) ? kBuckets : static_cast<grim::u32>(b);
        ++counts[i];
        ++total;
    }
    // Upper edge of the bucket holding the q-quantile.
    grim::f64 percentile(grim::f64 q) const {
        if (total == 0) return 0.0;
        const grim::u64 want = static_cast<grim::u64>(q * static_cast<grim::f64>(total - 1)) + 1;
        grim::u64 seen = 0;
        for (grim::u32 i = 0; i <= kBuckets; ++i) {
            seen += counts[i];
            if (seen >= want) return static_cast<grim::f64>(i + 1) * kBucketMs;
        }
        return static_cast<grim::f64>(kBuckets + 1) * kBucketMs;
    }
    grim::u64 over(grim::f64 ms) const {
        grim::u64 n = 0;
        for (grim::u32 i = static_cast<grim::u32>(ms / kBucketMs); i <= kBuckets; ++i) n += counts[i];
        return n;
    }
};

}  // namespace

int main(int argc, char** argv) {
    grim::cmdline_init(argc, argv);
    if (grim::cmdline_has("-h") || grim::cmdline_has("-help") || grim::cmdline_has("--help")) {
        print_usage();
        return 0;
    }
    grim::MemoryConfig mem;
    mem.level_arena_bytes = 8 * grim::kMiB;  // the server does not use the level arena for render data
    mem.frame_arena_bytes = 256 * grim::kKiB;
    // NetServer: per-client snapshot entity rings (~0.5 MB each) and tables.
    mem.budgets[static_cast<grim::usize>(grim::MemTag::Network)] = 32 * grim::kMiB;
    grim::memory_init(mem);
    if (const char* log_path = grim::cmdline_value("-log")) {
        if (!grim::log_open_file(log_path)) grim::log_warn("ds: cannot open log file '%s'", log_path);
    }

    // Game data first, then the project manifest (game.gdf: the project's
    // identity and its user directory name), then the user directory on top.
    grim::FsConfig fs;
    fs.base_dir = grim::cmdline_value("-basedir");
    fs.dev_mode = grim::cmdline_has("-dev");
    if (grim::Status st = grim::fs_init(fs); !st) {
        grim::log_error("ds: %s (use -basedir <dir>)", st.error().message);
        return 1;
    }
    grim::fs_install_cmd_file_reader();
    if (const char* content = grim::cmdline_value("-content")) {
        if (grim::Status st = grim::fs_mount_dir(content); !st) {
            grim::log_warn("ds: -content: %s", st.error().message);
        }
    }
    grim::ProjectHost host;
    host.expected_id = kProjectId;
    const grim::Result<grim::ProjectManifest> project = grim::fs_load_project_manifest_or_fallback(host, kProjectName);
    if (!project) {
        grim::log_error("ds: invalid game data: %s", project.error().message);
        return 1;
    }
    grim::log_info("ds: %s %s (Grimoire engine, API %u)", project->name.c_str(), project->version.c_str(),
                   grim::kEngineApiVersion);
    char user_dir[1024] = {};
    const char* user = grim::cmdline_value("-userdir");
    if (!user) user = ds::user_dir(project->user_dir.c_str(), user_dir, sizeof(user_dir)) ? user_dir : nullptr;
    if (user) {
        if (grim::Status st = grim::fs_mount_user_dir(user); !st) {
            grim::log_warn("ds: user dir %s: %s", user, st.error().message);
        }
    }
    grim::log_info("ds: base %s, user dir %s", grim::fs_base_dir(),
                   grim::fs_user_dir()[0] ? grim::fs_user_dir() : "(none: demos cannot be written)");

    game::ServerConfig server;
    server.dedicated = true;
    game::sv_init(server);

    // Networking: NetServer over ENet, conditioned by the net_fake* cvars.
    grim::EnetTransport* udp = nullptr;
    grim::FakeNetConditions* net = nullptr;
    game::NetServer* net_server = nullptr;
    if (!grim::cmdline_has("-nonet")) {
        grim::EnetTransportConfig ec;
        if (const char* ip = grim::cmdline_value("-ip")) {
            grim::NetAddress bind;
            if (!grim::NetAddress::parse(ip, &bind, 0) || !bind.is_ipv4()) {
                grim::log_error("ds: -ip: '%s' is not an IPv4 address", ip);
                return 1;
            }
            ec.bind_address = bind;
        }
        const grim::i32 port = grim::cmdline_int("-port", game::sv_net_port());
        if (port < 0 || port > 65535) {
            grim::log_error("ds: -port %d out of range", port);
            return 1;
        }
        udp = grim::mem_new<grim::EnetTransport>(grim::MemTag::Network, ec);
        net = grim::mem_new<grim::FakeNetConditions>(grim::MemTag::Network, *udp);
        if (grim::Status st = net->listen(static_cast<grim::u16>(port), game::kMaxPlayers); !st) {
            grim::log_error("ds: cannot listen on port %d: %s", port, st.error().message);
            return 1;
        }
        net_server = grim::mem_new<game::NetServer>(grim::MemTag::Network);
        if (grim::Status st = net_server->start(*net, game::NetServerConfig{}); !st) {
            grim::log_error("ds: %s", st.error().message);
            return 1;
        }
        game::sv_set_net_hook(net_server);
    }

    const grim::i32 tick_limit = grim::cmdline_int("-ticks", 0);
    const bool fast = grim::cmdline_has("-fast");
    ds::install_quit_handler();
    ds::console_init();

    grim::TextBuilder plus;
    grim::cmdline_plus_commands(plus);
    if (!plus.empty()) grim::cbuf_add_text(plus.view(), grim::CmdSource::CommandLine);

    // Periodic stats (-stats N seconds): one key=value line per interval.
    const grim::i32 stats_seconds = grim::cmdline_int("-stats", 0);
    const grim::u64 stats_every = stats_seconds > 0 ? static_cast<grim::u64>(stats_seconds) * grim::kTickRate : 0;
    TickHistogram interval_histogram;
    TickHistogram run_histogram;  // every tick since start (not reset on map changes)
    grim::u64 interval_alloc_ticks = 0;
    grim::f64 interval_max_ms = 0.0;
    grim::f64 interval_total_ms = 0.0;
    const grim::f64 start_time = grim::time_seconds();

    // Fixed 64 Hz loop (engine/core/tick_pacer.h).
    grim::TickPacer pacer;
    pacer.start(grim::time_seconds());
    grim::u64 iterations = 0;
    grim::u64 behind_warnings = 0;
    grim::u64 alloc_ticks = 0;  // ticks after the first second of a map that allocated
    TickHistogram histogram;
    grim::u64 histogram_ticks = 0;  // sv_timing().ticks at the last sample (resets on map change)
    while (!g_quit && !ds::quit_requested()) {
        char line[1024];
        while (ds::console_read_line(line, sizeof(line))) {
            grim::cbuf_add_text(line, grim::CmdSource::Console);
            grim::cbuf_add_text("\n", grim::CmdSource::Console);
        }
        grim::cbuf_execute();
        if (g_quit) break;
        grim::mem_begin_frame();  // counts the tick's own heap allocations (commands may allocate)
        if (game::sv_running()) {
            game::sv_frame();
            const game::ServerTiming& t = game::sv_timing();
            const bool allocated = t.ticks > static_cast<grim::u64>(grim::kTickRate) && t.last_allocs > 0;
            if (allocated) ++alloc_ticks;
            if (t.ticks != histogram_ticks) {
                if (t.ticks < histogram_ticks) histogram = TickHistogram();  // map changed: timing restarted
                histogram_ticks = t.ticks;
                histogram.add(t.last_ms);
                if (stats_every) {
                    interval_histogram.add(t.last_ms);
                    run_histogram.add(t.last_ms);
                    interval_total_ms += t.last_ms;
                    if (t.last_ms > interval_max_ms) interval_max_ms = t.last_ms;
                    if (allocated) ++interval_alloc_ticks;
                }
            }
        } else if (net_server) {
            net_server->poll_idle();  // clients wait for a map (gamestate)
        }
        ++iterations;
        if (stats_every && iterations % stats_every == 0) {
            const grim::u64 n = interval_histogram.total;
            grim::log_info(
                "ds: stats: t=%.1f map=%s ticks=%llu avg_ms=%.4f p50_ms=%.3f p99_ms=%.3f max_ms=%.3f "
                "over2ms=%llu alloc_ticks=%llu alloc_ticks_total=%llu run_ticks=%llu run_p99_ms=%.3f run_over2ms=%llu "
                "skips=%llu heap=%llu rss=%llu",
                grim::time_seconds() - start_time, game::sv_running() ? game::sv_world()->map_name().data() : "-",
                static_cast<unsigned long long>(n), n ? interval_total_ms / static_cast<grim::f64>(n) : 0.0,
                interval_histogram.percentile(0.5), interval_histogram.percentile(0.99), interval_max_ms,
                static_cast<unsigned long long>(interval_histogram.over(2.0)),
                static_cast<unsigned long long>(interval_alloc_ticks), static_cast<unsigned long long>(alloc_ticks),
                static_cast<unsigned long long>(run_histogram.total), run_histogram.percentile(0.99),
                static_cast<unsigned long long>(run_histogram.over(2.0)), static_cast<unsigned long long>(pacer.skips),
                static_cast<unsigned long long>(grim::mem_total_current()),
                static_cast<unsigned long long>(grim::process_resident_bytes()));
            interval_histogram = TickHistogram();
            interval_alloc_ticks = 0;
            interval_max_ms = 0.0;
            interval_total_ms = 0.0;
        }
        if (tick_limit > 0 && iterations >= static_cast<grim::u64>(tick_limit)) break;
        if (fast) continue;
        const grim::f64 skipped_before = pacer.skipped_seconds;
        const grim::u64 skips_before = pacer.skips;
        const grim::f64 wait = pacer.after_tick(grim::time_seconds());
        if (wait > 0.0) {
            grim::sleep_precise(wait);
        } else if (pacer.skips != skips_before && behind_warnings++ < 5) {
            grim::log_warn("ds: running %.0f ms behind, skipping ahead",
                           (pacer.skipped_seconds - skipped_before) * 1000.0);
        }
    }

    if (game::sv_running()) {
        const game::ServerTiming& t = game::sv_timing();
        grim::log_info("ds: %llu ticks on %s: avg %.3f ms, max %.3f ms per tick; %llu ticks allocated heap memory",
                       static_cast<unsigned long long>(t.ticks), game::sv_world()->map_name().data(),
                       t.ticks ? t.total_ms / static_cast<grim::f64>(t.ticks) : 0.0, t.max_ms,
                       static_cast<unsigned long long>(alloc_ticks));
        grim::log_info("ds: tick time p50 %.3f ms, p99 %.3f ms, p99.9 %.3f ms; %llu tick(s) over 1 ms, %llu over 2 ms",
                       histogram.percentile(0.5), histogram.percentile(0.99), histogram.percentile(0.999),
                       static_cast<unsigned long long>(histogram.over(1.0)),
                       static_cast<unsigned long long>(histogram.over(2.0)));
    }
    if (net_server) {
        const game::NetServerStats& ns = net_server->stats();
        grim::log_info(
            "ds: net: %llu connects, %llu refused, %llu disconnects (%llu timeouts, %llu protocol errors), "
            "%llu snapshots, %.1f KB",
            static_cast<unsigned long long>(ns.connects), static_cast<unsigned long long>(ns.rejects),
            static_cast<unsigned long long>(ns.disconnects), static_cast<unsigned long long>(ns.timeouts),
            static_cast<unsigned long long>(ns.protocol_errors), static_cast<unsigned long long>(ns.snapshots_sent),
            static_cast<double>(ns.snapshot_bytes) / 1024.0);
        net_server->stop("server shutting down");
        // Keep servicing the transport briefly so the disconnect notices go out.
        const grim::f64 end = grim::time_seconds() + 0.2;
        while (grim::time_seconds() < end) {
            net_server->poll_idle();
            grim::sleep_ms(5);
        }
        game::sv_set_net_hook(nullptr);
    }
    ds::console_shutdown();
    game::sv_shutdown();
    if (net_server) grim::mem_delete(net_server);
    if (net) {
        net->shutdown();
        grim::mem_delete(net);
    }
    if (udp) grim::mem_delete(udp);
    grim::fs_shutdown();
    grim::log_flush();
    return 0;
}

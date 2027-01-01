// spike_netsim: netcode load test. Runs a dedicated server and N headless clients with prediction under fake network conditions
// and reports stability, prediction, bandwidth, server and interpolation numbers; exits non-zero when the gate fails.
// With --match it counts the traffic of a bot match instead (match_traffic.h).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#include "apps/spike_netsim/match_traffic.h"
#include "engine/core/cmdline.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/net/enet_transport.h"
#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "game/client_net/cl_cvars.h"
#include "game/client_net/headless_client.h"
#include "game/server/map_rules.h"
#include "game/server/sv_main.h"
#include "game/server/sv_net.h"

#include <cstdlib>
#include "engine/net/gns_transport.h"
namespace {

using grim::f32;
using grim::f64;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u64;

constexpr u32 kMaxClients = 32;

struct Options {
    u32 clients = 10;
    f64 seconds = 120.0;
    f64 warmup = 2.0;
    grim::FixedString<64> map = "ashford_gb";
    f32 lag_ms = 50.0f;
    f32 loss_pct = 2.0f;
    f32 jitter_ms = 0.0f;
    f32 dup_pct = 0.0f;
    bool matrix = false;
    bool match = false;
    f64 expect_kbs = 0.0;  // --expect: what --match should count, 0 = anything
    const char* connect = nullptr;
    u16 port = 0;
    bool loopback = false;
    bool enet = false;
    const char* side = nullptr;
    grim::FixedString<16> behavior = "mix";
    u32 fps = 128;
    u32 bots = 0;
    u32 show_error = 0;  // cl_showerror for every client
    u64 seed = 1;
    const char* basedir = nullptr;
    const char* content = nullptr;
    const char* report = nullptr;
    bool verbose = false;
};

struct Condition {
    const char* name;
    f32 lag_ms;  // one way, each side
    f32 loss_pct;
    f32 jitter_ms;
    f32 dup_pct;
    bool gate;
};

// Fixed-bucket histogram (no allocation): 0.01 ms buckets up to 20 ms.
struct MsHistogram {
    static constexpr u32 kBuckets = 2000;
    u64 counts[kBuckets + 1] = {};
    u64 total = 0;
    f64 sum = 0.0;
    f64 max = 0.0;
    void add(f64 ms) {
        f64 b = ms / 0.01;
        if (!(b >= 0.0)) b = 0.0;
        const u32 i = b >= kBuckets ? kBuckets : static_cast<u32>(b);
        ++counts[i];
        ++total;
        sum += ms;
        if (ms > max) max = ms;
    }
    f64 percentile(f64 q) const {
        if (total == 0) return 0.0;
        const u64 want = static_cast<u64>(q * static_cast<f64>(total - 1)) + 1;
        u64 seen = 0;
        for (u32 i = 0; i <= kBuckets; ++i) {
            seen += counts[i];
            if (seen >= want) return static_cast<f64>(i + 1) * 0.01;
        }
        return max;
    }
    f64 avg() const { return total ? sum / static_cast<f64>(total) : 0.0; }
};

struct ClientSlot {
    game::HeadlessClient* bot = nullptr;
    grim::Transport* inner = nullptr;  // EnetTransport or LoopbackTransport
    grim::FakeNetConditions* net = nullptr;
    f64 next_frame = 0.0;
    f64 frame_dt = 1.0 / 128.0;
    bool counted_disconnect = false;
    // Measurement window.
    f64 wire_in_start = 0;  // bytes, with kNetWireOverhead
    f64 wire_out_start = 0;
    f64 peak_in = 0.0;
    f64 peak_out = 0.0;
    f64 rtt_sum = 0.0;
    u64 rtt_samples = 0;
    u64 alloc_frames = 0;
    u64 frames = 0;
};

struct Result {
    Condition cond{};
    u32 clients = 0;
    u32 connected = 0;
    u64 unexpected_disconnects = 0;
    u64 timeouts = 0;
    u64 server_disconnects = 0;
    f64 seconds = 0.0;
    // Prediction.
    u64 checked = 0;
    u64 errors = 0;
    u64 kinds[game::kPredErrKinds] = {};
    f64 err_sum_char = 0.0, err_sum_other = 0.0;
    f32 err_max_char = 0.0f, err_max_other = 0.0f;
    u64 exact_mismatch = 0;
    u64 reconciles = 0, replays = 0;
    u32 replays_max = 0;
    u64 casts_shown = 0, casts_told = 0, cast_checked = 0, cast_errors = 0;
    // Snapshots.
    u64 snapshots = 0, snapshot_bytes = 0;
    u32 snapshot_max = 0;
    u64 hist[game::kSnapshotSizeBuckets] = {};
    f64 entities_avg = 0.0;  // relevant entities per snapshot (in-process only)
    // Bandwidth (bytes/s on the wire).
    f64 down_avg = 0.0, down_avg_max = 0.0, down_peak = 0.0;
    f64 up_avg = 0.0, up_peak = 0.0;
    // Server.
    MsHistogram tick;
    MsHistogram header_tick;  // server frame times from snapshot headers (external mode too)
    u64 server_alloc_ticks = 0;
    u64 client_alloc_frames = 0;
    u64 starved = 0, lost = 0;
    f64 buffer_avg = 0.0;
    u32 route_bots = 0, random_bots = 0;
    u64 waypoints = 0, stuck = 0;
    // Interpolation.
    u64 interp_frames = 0, extrapolated = 0, frozen = 0, underflow = 0, backwards = 0;
    // What the clients are told of the others, against what their players can see (in-process only).
    u64 seen = 0, seen_missing = 0;   // characters in sight, and of them those the client did not know
    u64 hidden = 0, hidden_told = 0;  // characters behind walls, and of them those the client knew
    // Clock.
    f64 clock_err_sum = 0.0, clock_abs_sum = 0.0, clock_abs_max = 0.0;
    u64 clock_samples = 0;
    // Per client.
    f64 rtt[kMaxClients] = {};
    f32 loss_in[kMaxClients] = {}, loss_out[kMaxClients] = {};
    f64 down[kMaxClients] = {};
    // Gate.
    bool pass = false;
    bool gate_connect = false, gate_pred = false, gate_tick = false, gate_bw = false, gate_sight = false;
    f64 rate_excl = 0.0, rate_all = 0.0;
};

bool g_quit = false;

void usage() {
    std::printf(
        "usage: spike_netsim [--clients N] [--seconds S] [--map NAME] [--lag MS] [--loss PCT] [--jitter MS]\n"
        "                    [--dup PCT] [--matrix] [--connect HOST:PORT] [--side auto|covenant|wardens] [--port N] "
        "[--transport gns|enet|loopback]\n"
        "                    [--match] [--expect KB/S]\n"
        "                    [--behavior mix|random|route|idle] [--fps N] [--bots N] [--seed N] [--warmup S]\n"
        "                    [--showerror 0-2] [--basedir DIR] [--content DIR] [--report FILE] [--verbose]\n");
}

// The command line while it is parsed: `i` is the option being looked at; its
// value, if it takes one, is the argument after it.
struct ArgReader {
    int argc = 0;
    char** argv = nullptr;
    int i = 1;

    // Moves on to the option's value; nullptr when the command line ends there.
    const char* next() { return i + 1 < argc ? argv[++i] : nullptr; }
    // The option's value as a number; false when it is missing or not a number.
    bool num(f64* out) {
        const char* v = next();
        f32 f = 0.0f;
        if (!v || !grim::parse_f32(v, &f)) return false;
        *out = f;
        return true;
    }
};

// What a group of options made of one argument.
enum class ParsedOption {
    NotMine,  // not an option of the group
    Ok,       // stored in Options
    Invalid,  // an option of the group with a missing or out-of-range value
};

// What to run: --clients, --seconds, --warmup, --map, --match, --expect.
ParsedOption parse_run_option(const char* a, ArgReader& args, Options& o) {
    f64 v = 0.0;
    if (!std::strcmp(a, "--clients")) {
        if (!args.num(&v) || v < 1 || v > kMaxClients) return ParsedOption::Invalid;
        o.clients = static_cast<u32>(v);
    } else if (!std::strcmp(a, "--seconds")) {
        if (!args.num(&v) || !(v > 0.0)) return ParsedOption::Invalid;
        o.seconds = v;
    } else if (!std::strcmp(a, "--warmup")) {
        if (!args.num(&v) || v < 0.0) return ParsedOption::Invalid;
        o.warmup = v;
    } else if (!std::strcmp(a, "--map")) {
        const char* m = args.next();
        if (!m) return ParsedOption::Invalid;
        o.map.assign(m);
    } else if (!std::strcmp(a, "--match")) {
        o.match = true;
    } else if (!std::strcmp(a, "--expect")) {
        if (!args.num(&v) || !(v > 0.0)) return ParsedOption::Invalid;
        o.expect_kbs = v;
    } else {
        return ParsedOption::NotMine;
    }
    return ParsedOption::Ok;
}

// The fake network conditions: --lag, --loss, --jitter, --dup, --matrix.
ParsedOption parse_condition_option(const char* a, ArgReader& args, Options& o) {
    f64 v = 0.0;
    if (!std::strcmp(a, "--lag")) {
        if (!args.num(&v) || v < 0 || v > 2000) return ParsedOption::Invalid;
        o.lag_ms = static_cast<f32>(v);
    } else if (!std::strcmp(a, "--loss")) {
        if (!args.num(&v) || v < 0 || v > 100) return ParsedOption::Invalid;
        o.loss_pct = static_cast<f32>(v);
    } else if (!std::strcmp(a, "--jitter")) {
        if (!args.num(&v) || v < 0 || v > 1000) return ParsedOption::Invalid;
        o.jitter_ms = static_cast<f32>(v);
    } else if (!std::strcmp(a, "--dup")) {
        if (!args.num(&v) || v < 0 || v > 100) return ParsedOption::Invalid;
        o.dup_pct = static_cast<f32>(v);
    } else if (!std::strcmp(a, "--matrix")) {
        o.matrix = true;
    } else {
        return ParsedOption::NotMine;
    }
    return ParsedOption::Ok;
}

// Where the server is and how to reach it: --connect, --port, --transport.
ParsedOption parse_connection_option(const char* a, ArgReader& args, Options& o) {
    f64 v = 0.0;
    if (!std::strcmp(a, "--connect")) {
        o.connect = args.next();
        if (!o.connect) return ParsedOption::Invalid;
    } else if (!std::strcmp(a, "--side")) {
        o.side = args.next();
        if (!o.side || (std::strcmp(o.side, "auto") != 0 && std::strcmp(o.side, "covenant") != 0 &&
                        std::strcmp(o.side, "wardens") != 0))
            return ParsedOption::Invalid;
    } else if (!std::strcmp(a, "--port")) {
        if (!args.num(&v) || v < 0 || v > 65535) return ParsedOption::Invalid;
        o.port = static_cast<u16>(v);
    } else if (!std::strcmp(a, "--transport")) {
        const char* t = args.next();
        if (!t) return ParsedOption::Invalid;
        if (!std::strcmp(t, "loopback")) {
            o.loopback = true;
        } else if (!std::strcmp(t, "enet")) {
            o.enet = true;
        } else if (std::strcmp(t, "gns") != 0) {
            return ParsedOption::Invalid;
        }
    } else {
        return ParsedOption::NotMine;
    }
    return ParsedOption::Ok;
}

// The headless clients and bots: --behavior, --fps, --showerror, --bots, --seed.
ParsedOption parse_client_option(const char* a, ArgReader& args, Options& o) {
    f64 v = 0.0;
    if (!std::strcmp(a, "--behavior")) {
        const char* b = args.next();
        if (!b) return ParsedOption::Invalid;
        o.behavior.assign(b);
    } else if (!std::strcmp(a, "--fps")) {
        if (!args.num(&v) || v < 16 || v > 1000) return ParsedOption::Invalid;
        o.fps = static_cast<u32>(v);
    } else if (!std::strcmp(a, "--showerror")) {
        if (!args.num(&v) || v < 0 || v > 2) return ParsedOption::Invalid;
        o.show_error = static_cast<u32>(v);
    } else if (!std::strcmp(a, "--bots")) {
        if (!args.num(&v) || v < 0 || v > 20) return ParsedOption::Invalid;
        o.bots = static_cast<u32>(v);
    } else if (!std::strcmp(a, "--seed")) {
        if (!args.num(&v) || v < 0) return ParsedOption::Invalid;
        o.seed = static_cast<u64>(v);
    } else {
        return ParsedOption::NotMine;
    }
    return ParsedOption::Ok;
}

// Files and output: --basedir, --content, --report, --verbose.
ParsedOption parse_output_option(const char* a, ArgReader& args, Options& o) {
    if (!std::strcmp(a, "--basedir")) {
        o.basedir = args.next();
        if (!o.basedir) return ParsedOption::Invalid;
    } else if (!std::strcmp(a, "--content")) {
        o.content = args.next();
        if (!o.content) return ParsedOption::Invalid;
    } else if (!std::strcmp(a, "--report")) {
        o.report = args.next();
        if (!o.report) return ParsedOption::Invalid;
    } else if (!std::strcmp(a, "--verbose")) {
        o.verbose = true;
    } else {
        return ParsedOption::NotMine;
    }
    return ParsedOption::Ok;
}

// Reads the command line into `o`. False when the caller should print the usage and stop: a bad value, an unknown
// option (named on stderr), --help, or --transport loopback together with --connect.
bool parse_options(int argc, char** argv, Options& o) {
    ArgReader args;
    args.argc = argc;
    args.argv = argv;
    for (; args.i < argc; ++args.i) {
        const char* a = argv[args.i];
        ParsedOption parsed = parse_run_option(a, args, o);
        if (parsed == ParsedOption::NotMine) parsed = parse_condition_option(a, args, o);
        if (parsed == ParsedOption::NotMine) parsed = parse_connection_option(a, args, o);
        if (parsed == ParsedOption::NotMine) parsed = parse_client_option(a, args, o);
        if (parsed == ParsedOption::NotMine) parsed = parse_output_option(a, args, o);
        if (parsed == ParsedOption::Invalid) return false;
        if (parsed == ParsedOption::Ok) continue;
        if (!std::strcmp(a, "-h") || !std::strcmp(a, "--help")) return false;
        std::fprintf(stderr, "spike_netsim: unknown option '%s'\n", a);
        return false;
    }
    return !(o.loopback && o.connect);
}

game::HeadlessBehavior behavior_for(const Options& o, u32 index) {
    if (o.behavior == "random") return game::HeadlessBehavior::Random;
    if (o.behavior == "route") return game::HeadlessBehavior::Route;
    if (o.behavior == "idle") return game::HeadlessBehavior::Idle;
    return index % 2 == 0 ? game::HeadlessBehavior::Route : game::HeadlessBehavior::Random;  // mix
}

f64 wire_in(const grim::NetStats& s) {
    return grim::net_wire_bytes(static_cast<f64>(s.total_bytes_in), static_cast<f64>(s.total_packets_in));
}
f64 wire_out(const grim::NetStats& s) {
    return grim::net_wire_bytes(static_cast<f64>(s.total_bytes_out), static_cast<f64>(s.total_packets_out));
}

void wait_until(f64 t) {
    const f64 now = grim::time_seconds();
    if (t > now) std::this_thread::sleep_for(std::chrono::microseconds(static_cast<i32>((t - now) * 1e6)));
}

// ---- Sight ----

// Compares what a client shows with what its player would see in the server's world: the other characters where they
// were at the client's interpolation time, seen from the predicted eye. An enemy who is in sight and missing would pop
// into view; one who is behind a wall and known is what a wall hack could show.
class SightAudit {
public:
    SightAudit() = default;
    ~SightAudit() { reset(); }
    SightAudit(const SightAudit&) = delete;
    SightAudit& operator=(const SightAudit&) = delete;
    void reset() {
        if (map_) grim::mem_delete(map_);
        map_ = nullptr;
    }
    // After a tick of the server.
    void record(const game::GameWorld& w) {
        if (!map_) map_ = grim::mem_new<game::MapSight>(grim::MemTag::Network, w, grim::MemTag::Network);
        Tick& t = ticks_[w.tick() % kTicks];
        t.tick = w.tick();
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            const game::PlayerComponent* p = w.player(slot);
            t.alive[slot] = p && p->alive;
            if (!t.alive[slot]) continue;
            t.origin[slot] = p->pm.origin;
            t.top[slot] = game::pmove_hull_maxs(p->pm).z;
        }
    }
    void check(const game::NetClient& c, Result* r) const {
        const game::LocalView& view = c.local_view();
        if (!map_ || !c.active() || !view.valid || !view.state.alive) return;
        const f64 time = c.interpolation_tick();
        const u32 tick = time > 0.0 ? static_cast<u32>(time) : 0u;
        const Tick& a = ticks_[tick % kTicks];
        const Tick& b = ticks_[(tick + 1) % kTicks];
        if (a.tick != tick || b.tick != tick + 1) return;
        const f32 fraction = static_cast<f32>(time - static_cast<f64>(tick));
        const grim::Vec3 eye = view.origin + grim::Vec3(0.0f, 0.0f, view.view_offset);
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            if (slot == view.state.slot || !a.alive[slot] || !b.alive[slot]) continue;
            if (grim::length(b.origin[slot] - a.origin[slot]) > 64.0f) continue;  // a new life
            const bool in_sight = sees(eye, a.origin[slot] + (b.origin[slot] - a.origin[slot]) * fraction, b.top[slot]);
            bool known = false;
            for (u32 i = 0; i < c.entity_count(); ++i) {
                known = known || c.entity(i).number == game::GameWorld::player_entity_index(slot);
            }
            ++(in_sight ? r->seen : r->hidden);
            if (in_sight && !known) ++r->seen_missing;
            if (!in_sight && known) ++r->hidden_told;
        }
    }

private:
    static constexpr u32 kTicks = 128;
    struct Tick {
        u32 tick = 0;
        bool alive[game::kMaxPlayers] = {};
        grim::Vec3 origin[game::kMaxPlayers];
        f32 top[game::kMaxPlayers] = {};  // of the hull, above the origin
    };

    // A grid of points on the body, as wide as the hull.
    bool sees(grim::Vec3 eye, grim::Vec3 body, f32 top) const {
        const grim::Vec3 to = body - eye;
        const grim::Vec3 side = grim::normalize_or(grim::Vec3(-to.y, to.x, 0.0f), grim::Vec3(0.0f, 1.0f, 0.0f));
        for (const f32 up : {0.9f, 0.4f, -0.2f, -0.9f}) {
            for (const f32 across : {0.0f, -15.0f, 15.0f, -7.5f, 7.5f}) {
                if (map_->clear_of_walls(eye, body + side * across + grim::Vec3(0.0f, 0.0f, up * top))) return true;
            }
        }
        return false;
    }

    game::MapSight* map_ = nullptr;
    Tick ticks_[kTicks];
};

// ---- The simulation ----

struct Harness {
    Options opt;
    // Server (in-process mode).
    grim::LoopbackHub* hub = nullptr;
    grim::Transport* server_inner = nullptr;
    grim::FakeNetConditions* server_net = nullptr;
    game::NetServer* server = nullptr;
    grim::NetAddress address;
    f64 next_tick = 0.0;
    f64 last_tick_time = 0.0;
    grim::u32 last_tick = 0;
    ClientSlot clients[kMaxClients];
    SightAudit sight;
    // The game's definitions, with which the clients predict their casts.
    game::ItemTable items;
    game::SpellTable spells;

    bool in_process() const { return opt.connect == nullptr; }

    void server_frame(f64 now, Result* r, bool measure) {
        grim::mem_begin_frame();
        game::sv_frame();
        const game::ServerTiming& t = game::sv_timing();
        if (measure && r) {
            r->tick.add(t.last_ms);
            if (t.last_allocs > 0) ++r->server_alloc_ticks;
        }
        last_tick_time = grim::time_seconds();
        if (game::GameWorld* w = game::sv_world()) {
            last_tick = w->tick();
            sight.record(*w);
        }
        GRIM_UNUSED(now);
    }

    void idle_server() {
        if (!in_process()) return;
        if (game::sv_running()) {
            game::sv_frame();
        } else if (server) {
            server->poll_idle();
        }
    }

    bool start_server() {
        game::ServerConfig sc;
        sc.dedicated = true;
        game::sv_init(sc);
        grim::cvar_find("sv_maxplayers")->set_i(static_cast<i32>(opt.clients + opt.bots));
        if (opt.loopback) {
            hub = grim::mem_new<grim::LoopbackHub>(grim::MemTag::Network);
            server_inner = grim::mem_new<grim::LoopbackTransport>(grim::MemTag::Network, *hub);
        } else {
            grim::EnetTransportConfig ec;
            ec.bind_address = grim::NetAddress::localhost(0);
            server_inner = grim::create_udp_transport(ec.bind_address);
        }
        server_net = grim::mem_new<grim::FakeNetConditions>(grim::MemTag::Network, *server_inner, opt.seed * 7919 + 1);
        server_net->set_settings(grim::FakeNetSettings{});
        if (grim::Status st = server_net->listen(opt.port, game::kMaxPlayers); !st) {
            grim::log_error("spike_netsim: listen: %s", st.error().message);
            return false;
        }
        server = grim::mem_new<game::NetServer>(grim::MemTag::Network);
        game::NetServerConfig nc;
        nc.max_clients = opt.clients;
        nc.max_players = opt.clients + opt.bots;
        if (grim::Status st = server->start(*server_net, nc); !st) {
            grim::log_error("spike_netsim: %s", st.error().message);
            return false;
        }
        game::sv_set_net_hook(server);
        grim::Status st = game::sv_map(opt.map.view());
        if (!st && opt.map != "gb_box") {
            grim::log_warn("spike_netsim: map %s failed (%s); falling back to gb_box", opt.map.c_str(),
                           st.error().message);
            opt.map.assign("gb_box");
            st = game::sv_map("gb_box");
        }
        if (!st) {
            grim::log_error("spike_netsim: cannot load a map: %s", st.error().message);
            return false;
        }
        for (u32 i = 0; i < opt.bots; ++i) game::sv_add_bot("", "", game::kTeamNone);
        address = opt.loopback ? grim::NetAddress::loopback() : server_net->local_address();
        if (!opt.loopback) address = grim::NetAddress::localhost(server_net->local_address().port);
        next_tick = grim::time_seconds();
        return true;
    }

    void load_spells() {
        if (const grim::Result<grim::Blob> text = grim::fs_read_text("defs/items.gdf", grim::MemTag::Temp)) {
            if (items.load_gdf(text->text(), "defs/items.gdf").ok() &&
                spells.load_gdf(text->text(), "defs/items.gdf", items).ok())
                return;
        }
        grim::log_warn("spike_netsim: no usable defs/items.gdf, using the built-in items");
        items.load_builtin();
        spells.load_builtin(items);
    }

    bool create_clients(const Condition& c) {
        grim::FakeNetSettings fs;
        fs.lag_ms = c.lag_ms;
        fs.loss_pct = c.loss_pct;
        fs.jitter_ms = c.jitter_ms;
        fs.duplicate_pct = c.dup_pct;
        for (u32 i = 0; i < opt.clients; ++i) {
            ClientSlot& s = clients[i];
            if (opt.loopback) {
                s.inner = grim::mem_new<grim::LoopbackTransport>(grim::MemTag::Network, *hub);
            } else {
                s.inner = grim::create_udp_transport();
            }
            s.net =
                grim::mem_new<grim::FakeNetConditions>(grim::MemTag::Network, *s.inner, opt.seed * 104729 + i * 31 + 7);
            s.net->set_settings(fs);
            s.bot = grim::mem_new<game::HeadlessClient>(grim::MemTag::Network);
            game::HeadlessConfig hc;
            if (const char* pw = std::getenv("SPELLSTRIKE_PASSWORD")) hc.net.password.assign(pw);
            hc.net.name.format("nsbot%02u", i);
            hc.behavior = behavior_for(opt, i);
            hc.seed = opt.seed * 1000 + i;
            hc.route_index = static_cast<i32>(i / 2);  // spread route bots over the map's routes
            if (grim::Status st = s.bot->init(hc); !st) return false;
            s.bot->client().set_spells(&spells);
            if (grim::Status st = s.bot->connect(*s.net, address); !st) {
                grim::log_error("spike_netsim: client %u: %s", i, st.error().message);
                return false;
            }
            s.frame_dt = 1.0 / static_cast<f64>(opt.fps);
            s.next_frame = grim::time_seconds() + s.frame_dt * static_cast<f64>(i) / static_cast<f64>(opt.clients);
            s.counted_disconnect = false;
        }
        return true;
    }

    void destroy_clients() {
        for (u32 i = 0; i < opt.clients; ++i) {
            ClientSlot& s = clients[i];
            if (s.bot) s.bot->disconnect("netsim done");
        }
        // Let the disconnects go out and the server notice them.
        const f64 end = grim::time_seconds() + 0.5;
        while (grim::time_seconds() < end) {
            const f64 now = grim::time_seconds();
            for (u32 i = 0; i < opt.clients; ++i) {
                if (clients[i].bot) clients[i].bot->update(now);
            }
            if (in_process() && now >= next_tick) {
                idle_server();
                next_tick += grim::kTickSeconds;
            }
            wait_until(now + 0.002);
        }
        for (u32 i = 0; i < opt.clients; ++i) {
            ClientSlot& s = clients[i];
            if (s.bot) grim::mem_delete(s.bot);
            if (s.net) {
                s.net->shutdown();
                grim::mem_delete(s.net);
            }
            if (s.inner) grim::mem_delete(s.inner);
            s = ClientSlot{};
        }
    }

    // Runs until `end` (real time). `measure`: collect into r.
    void run_until(f64 end, Result* r, bool measure) {
        f64 next_sample = grim::time_seconds() + 1.0;
        while (!g_quit) {
            const f64 now = grim::time_seconds();
            if (now >= end) break;
            if (in_process() && now >= next_tick) {
                server_frame(now, r, measure);
                next_tick += grim::kTickSeconds;
                if (now - next_tick > 0.25) next_tick = now;  // far behind: skip ahead
            }
            for (u32 i = 0; i < opt.clients; ++i) {
                ClientSlot& s = clients[i];
                if (!s.bot || now < s.next_frame) continue;
                grim::mem_begin_frame();
                s.bot->update(now);
                if (measure && grim::mem_frame_alloc_count() > 0) ++s.alloc_frames;
                if (measure && in_process() && ++s.frames % 4 == 0) sight.check(s.bot->client(), r);
                s.next_frame += s.frame_dt;
                if (now - s.next_frame > 0.25) s.next_frame = now;
                const game::NetClient& c = s.bot->client();
                if (c.state() == game::NetClientState::Disconnected && !s.counted_disconnect) {
                    s.counted_disconnect = true;
                    grim::log_error("spike_netsim: client %u disconnected: %s", i, c.disconnect_text());
                }
            }
            if (measure && now >= next_sample) {
                next_sample += 1.0;
                for (u32 i = 0; i < opt.clients; ++i) {
                    ClientSlot& s = clients[i];
                    if (!s.bot) continue;
                    const game::NetClient& c = s.bot->client();
                    const grim::NetStats& ns = c.connection_stats();
                    s.peak_in = std::max(s.peak_in, grim::net_wire_bytes(ns.bytes_in_per_sec, ns.packets_in_per_sec));
                    s.peak_out =
                        std::max(s.peak_out, grim::net_wire_bytes(ns.bytes_out_per_sec, ns.packets_out_per_sec));
                    if (ns.rtt_samples) {
                        s.rtt_sum += ns.rtt_ms;
                        ++s.rtt_samples;
                    }
                    r->header_tick.add(c.net_graph().server_frame_ms);
                    if (in_process() && c.active()) {
                        const f64 truth = static_cast<f64>(last_tick) * grim::kTickSeconds + (now - last_tick_time);
                        const f64 err = (c.server_time_estimate() - truth) * 1000.0;
                        r->clock_err_sum += err;
                        r->clock_abs_sum += std::fabs(err);
                        r->clock_abs_max = std::max(r->clock_abs_max, std::fabs(err));
                        ++r->clock_samples;
                    }
                }
            }
            // Sleep until the next event.
            f64 wake = end;
            if (in_process()) wake = std::min(wake, next_tick);
            for (u32 i = 0; i < opt.clients; ++i) {
                if (clients[i].bot) wake = std::min(wake, clients[i].next_frame);
            }
            wait_until(wake);
        }
    }

    u32 active_clients() const {
        u32 n = 0;
        for (u32 i = 0; i < opt.clients; ++i) {
            if (clients[i].bot && clients[i].bot->client().active() && clients[i].bot->client().local_view().valid) ++n;
        }
        return n;
    }

    Result run_condition(const Condition& cond) {
        Result r;
        r.cond = cond;
        r.clients = opt.clients;
        grim::log_info(
            "spike_netsim: === %s: %u clients, %.0f ms + %.0f ms lag, %.1f%% loss, %.0f ms jitter, %.0f s ===",
            cond.name, opt.clients, static_cast<double>(cond.lag_ms), static_cast<double>(cond.lag_ms),
            static_cast<double>(cond.loss_pct), static_cast<double>(cond.jitter_ms), opt.seconds);
        if (in_process()) {
            grim::FakeNetSettings fs;
            fs.lag_ms = cond.lag_ms;
            fs.loss_pct = cond.loss_pct;
            fs.jitter_ms = cond.jitter_ms;
            fs.duplicate_pct = cond.dup_pct;
            server_net->set_settings(fs);
        }
        const game::NetServerStats server_before = in_process() ? server->stats() : game::NetServerStats{};
        if (!create_clients(cond)) {
            destroy_clients();
            return r;
        }
        // Connect phase (at most 15 s).
        const f64 connect_deadline = grim::time_seconds() + 15.0;
        while (!g_quit && grim::time_seconds() < connect_deadline && active_clients() < opt.clients) {
            run_until(grim::time_seconds() + 0.1, nullptr, false);
            if (clients[0].bot->client().state() == game::NetClientState::Disconnected) break;
        }
        r.connected = active_clients();
        if (r.connected < opt.clients)
            grim::log_error("spike_netsim: only %u of %u clients connected", r.connected, opt.clients);
        if (opt.side && r.connected == opt.clients) {
            grim::FixedString<32> command("jointeam ");
            command.append(opt.side);
            for (u32 i = 0; i < opt.clients; ++i) clients[i].bot->client().send_command(command.view());
        }
        // Warm-up (spawn collisions settle, clock sync and command lead converge).
        run_until(grim::time_seconds() + opt.warmup, nullptr, false);
        if (opt.side)
            for (u32 i = 0; i < opt.clients; ++i) {
                auto& client = clients[i].bot->client();
                if (client.has_server_player())
                    grim::log_info("spike_netsim: player %u joined %s", i,
                                   game::team_name(client.server_player().team));
            }
        for (u32 i = 0; i < opt.clients; ++i) {
            ClientSlot& s = clients[i];
            s.bot->client().reset_stats();
            s.wire_in_start = wire_in(s.bot->client().connection_stats());
            s.wire_out_start = wire_out(s.bot->client().connection_stats());
            s.peak_in = s.peak_out = 0.0;
            s.rtt_sum = 0.0;
            s.rtt_samples = 0;
            s.alloc_frames = 0;
        }
        if (in_process()) game::sv_reset_timing();
        // Steady state from here: every tracked heap allocation is logged (with its tag).
        grim::mem_set_steady_state(true);
        const f64 t0 = grim::time_seconds();
        run_until(t0 + opt.seconds, &r, true);
        r.seconds = grim::time_seconds() - t0;
        grim::mem_set_steady_state(false);
        collect(r, server_before);
        destroy_clients();
        return r;
    }

    void collect(Result& r, const game::NetServerStats& server_before) {
        f64 down_sum = 0.0, up_sum = 0.0;
        u32 counted = 0;
        f64 buffer_sum = 0.0;
        u64 ent_sum = 0, ent_snaps = 0;
        for (u32 i = 0; i < opt.clients; ++i) {
            ClientSlot& s = clients[i];
            const game::NetClient& c = s.bot->client();
            const game::NetClientStats& st = c.stats();
            r.unexpected_disconnects += c.unexpected_disconnects();
            if (c.state() == game::NetClientState::Disconnected && c.disconnect_reason() == grim::kNetDisconnectTimeout)
                ++r.timeouts;
            r.checked += st.pred_checked;
            r.errors += st.pred_errors;
            for (u32 k = 0; k < game::kPredErrKinds; ++k) {
                r.kinds[k] += st.pred_errors_kind[k];
                if (k == game::kPredErrCharacter) {
                    r.err_sum_char += st.pred_error_sum[k];
                    r.err_max_char = std::max(r.err_max_char, st.pred_error_max[k]);
                } else {
                    r.err_sum_other += st.pred_error_sum[k];
                    r.err_max_other = std::max(r.err_max_other, st.pred_error_max[k]);
                }
            }
            r.exact_mismatch += st.pred_exact_mismatch;
            r.reconciles += st.reconciles;
            r.replays += st.replays;
            r.replays_max = std::max(r.replays_max, st.replays_max);
            r.snapshots += st.snapshots_received;
            r.snapshot_bytes += st.snapshot_bytes;
            r.snapshot_max = std::max(r.snapshot_max, st.max_snapshot_bytes);
            for (u32 b = 0; b < game::kSnapshotSizeBuckets; ++b) r.hist[b] += st.snapshot_size_hist[b];
            r.casts_shown += st.casts_shown;
            r.casts_told += st.casts_told;
            r.cast_checked += st.cast_checked;
            r.cast_errors += st.cast_errors;
            r.interp_frames += st.interp_frames;
            r.extrapolated += st.interp_extrapolated;
            r.frozen += st.interp_frozen;
            r.underflow += st.interp_underflow;
            r.backwards += st.interp_backwards;
            r.starved += st.server_starved;
            r.lost += st.server_lost;
            r.client_alloc_frames += s.alloc_frames;
            if (s.bot->behavior() == game::HeadlessBehavior::Route) {
                ++r.route_bots;
                r.waypoints += s.bot->route_input().waypoints_reached();
                r.stuck += s.bot->route_input().stuck_events();
            } else if (s.bot->behavior() == game::HeadlessBehavior::Random) {
                ++r.random_bots;
            }
            const grim::NetStats& ns = c.connection_stats();
            const f64 secs = r.seconds > 0.0 ? r.seconds : 1.0;
            const f64 down = (wire_in(ns) - s.wire_in_start) / secs;
            const f64 up = (wire_out(ns) - s.wire_out_start) / secs;
            r.down[i] = down;
            r.rtt[i] = s.rtt_samples ? s.rtt_sum / static_cast<f64>(s.rtt_samples) : ns.rtt_ms;
            r.loss_in[i] = ns.loss_in_pct;
            r.loss_out[i] = ns.loss_out_pct;
            down_sum += down;
            up_sum += up;
            r.down_avg_max = std::max(r.down_avg_max, down);
            r.down_peak = std::max(r.down_peak, s.peak_in);
            r.up_peak = std::max(r.up_peak, s.peak_out);
            ++counted;
            if (in_process()) {
                game::NetServerClientInfo info;
                if (server->client_info(i, &info)) {
                    buffer_sum += info.cmd_buffer_avg;
                    ent_sum += info.snapshot_entities;
                    ent_snaps += info.snapshots_sent;
                }
            }
        }
        r.down_avg = counted ? down_sum / counted : 0.0;
        r.up_avg = counted ? up_sum / counted : 0.0;
        r.buffer_avg = counted ? buffer_sum / counted : 0.0;
        r.entities_avg = ent_snaps ? static_cast<f64>(ent_sum) / static_cast<f64>(ent_snaps) : 0.0;
        if (in_process()) {
            const game::NetServerStats& now = server->stats();
            r.server_disconnects = now.disconnects - server_before.disconnects;
            r.timeouts += now.timeouts - server_before.timeouts;
        }
        // Gate.
        const u64 excl = r.errors - r.kinds[game::kPredErrCharacter];
        r.rate_excl = r.checked ? static_cast<f64>(excl) / static_cast<f64>(r.checked) : 1.0;
        r.rate_all = r.checked ? static_cast<f64>(r.errors) / static_cast<f64>(r.checked) : 1.0;
        r.gate_connect = r.connected == r.clients && r.unexpected_disconnects == 0 && r.server_disconnects == 0;
        r.gate_pred = r.checked > 0 && r.rate_excl < 0.01;
        const f64 tick_avg = in_process() ? r.tick.avg() : r.header_tick.avg();
        r.gate_tick = tick_avg <= 2.0;
        r.gate_bw = r.down_avg_max <= 40000.0;
        r.gate_sight = r.seen_missing * 1000 <= r.seen;
        r.pass = r.gate_connect && r.gate_pred && r.gate_tick && r.gate_bw && r.gate_sight;
    }
};

u32 snapshot_p95(const Result& r) {
    u64 total = 0;
    for (u64 c : r.hist) total += c;
    if (total == 0) return 0;
    const u64 want = static_cast<u64>(0.95 * static_cast<f64>(total - 1)) + 1;
    u64 seen = 0;
    for (u32 b = 0; b < game::kSnapshotSizeBuckets; ++b) {
        seen += r.hist[b];
        if (seen >= want) return (b + 1) * 16;
    }
    return r.snapshot_max;
}

void print_result(const Options& o, const Result& r, FILE* out, bool markdown) {
    const f64 n_char = static_cast<f64>(r.kinds[game::kPredErrCharacter]);
    const f64 n_other = static_cast<f64>(r.errors) - n_char;
    const bool inproc = o.connect == nullptr;
    const f64 tick_avg = inproc ? r.tick.avg() : r.header_tick.avg();
    const f64 tick_p99 = inproc ? r.tick.percentile(0.99) : r.header_tick.percentile(0.99);
    const f64 tick_max = inproc ? r.tick.max : r.header_tick.max;
    const char* bullet = markdown ? "* " : "  ";
    std::fprintf(out, "%s%s: %s\n", markdown ? "### " : "", r.cond.name, r.pass ? "PASS" : "FAIL");
    if (markdown) std::fprintf(out, "\n");
    std::fprintf(out,
                 "%sconditions: %u clients, %.0f+%.0f ms lag (RTT %.0f ms), %.1f%% loss each way, %.0f ms jitter, %.0f "
                 "s measured\n",
                 bullet, r.clients, static_cast<double>(r.cond.lag_ms), static_cast<double>(r.cond.lag_ms),
                 static_cast<double>(2.0f * r.cond.lag_ms), static_cast<double>(r.cond.loss_pct),
                 static_cast<double>(r.cond.jitter_ms), r.seconds);
    std::fprintf(out,
                 "%sconnections: %u/%u connected, %llu unexpected client disconnects, %llu server-side disconnects, "
                 "%llu timeouts\n",
                 bullet, r.connected, r.clients, static_cast<unsigned long long>(r.unexpected_disconnects),
                 static_cast<unsigned long long>(r.server_disconnects), static_cast<unsigned long long>(r.timeouts));
    std::fprintf(
        out,
        "%sprediction: %llu commands checked, %llu errors (%.3f%%); excluding player-player: %.0f (%.3f%%); "
        "kinds: character %llu, mover %llu, server-input %llu, teleport %llu, other %llu; not bit-exact %llu\n",
        bullet, static_cast<unsigned long long>(r.checked), static_cast<unsigned long long>(r.errors),
        r.rate_all * 100.0, n_other, r.rate_excl * 100.0,
        static_cast<unsigned long long>(r.kinds[game::kPredErrCharacter]),
        static_cast<unsigned long long>(r.kinds[game::kPredErrMover]),
        static_cast<unsigned long long>(r.kinds[game::kPredErrServerInput]),
        static_cast<unsigned long long>(r.kinds[game::kPredErrTeleport]),
        static_cast<unsigned long long>(r.kinds[game::kPredErrOther]),
        static_cast<unsigned long long>(r.exact_mismatch));
    const f64 client_minutes = static_cast<f64>(r.connected) * r.seconds / 60.0;
    std::fprintf(out, "%serrors per client-minute: %.2f all, %.2f excluding player-player (%.1f client-minutes)\n",
                 bullet, client_minutes > 0.0 ? static_cast<f64>(r.errors) / client_minutes : 0.0,
                 client_minutes > 0.0 ? n_other / client_minutes : 0.0, client_minutes);
    std::fprintf(out, "%serror magnitude: player-player avg %.3f / max %.3f u; others avg %.3f / max %.3f u\n", bullet,
                 n_char > 0 ? r.err_sum_char / n_char : 0.0, static_cast<double>(r.err_max_char),
                 n_other > 0 ? r.err_sum_other / n_other : 0.0, static_cast<double>(r.err_max_other));
    std::fprintf(out, "%sreconciliation: %.2f commands replayed per snapshot (max %u)\n", bullet,
                 r.reconciles ? static_cast<f64>(r.replays) / static_cast<f64>(r.reconciles) : 0.0, r.replays_max);
    std::fprintf(out,
                 "%sown casts: %llu shown at once, %llu when the server told of them; %llu commands checked, %llu "
                 "corrections\n",
                 bullet, static_cast<unsigned long long>(r.casts_shown), static_cast<unsigned long long>(r.casts_told),
                 static_cast<unsigned long long>(r.cast_checked), static_cast<unsigned long long>(r.cast_errors));
    std::fprintf(out, "%ssnapshots: %llu received, avg %.0f B, p95 %u B, max %u B; %.1f entities per snapshot\n",
                 bullet, static_cast<unsigned long long>(r.snapshots),
                 r.snapshots ? static_cast<f64>(r.snapshot_bytes) / static_cast<f64>(r.snapshots) : 0.0,
                 snapshot_p95(r), r.snapshot_max, r.entities_avg);
    std::fprintf(out,
                 "%sbandwidth per client, on the wire: down avg %.2f KB/s (worst client %.2f), peak %.2f KB/s; up avg "
                 "%.2f KB/s, peak %.2f KB/s\n",
                 bullet, r.down_avg / 1000.0, r.down_avg_max / 1000.0, r.down_peak / 1000.0, r.up_avg / 1000.0,
                 r.up_peak / 1000.0);
    std::fprintf(out, "%sserver tick: avg %.3f ms, p99 %.3f ms, max %.3f ms%s; %llu ticks allocated\n", bullet,
                 tick_avg, tick_p99, tick_max, inproc ? " (sv_frame incl. netcode)" : " (from snapshot headers)",
                 static_cast<unsigned long long>(r.server_alloc_ticks));
    std::fprintf(out, "%scommands at the server: %llu starved ticks, %llu lost, avg buffer %.2f\n", bullet,
                 static_cast<unsigned long long>(r.starved), static_cast<unsigned long long>(r.lost), r.buffer_avg);
    std::fprintf(out,
                 "%sinterpolation: %llu frames, %llu extrapolated (%.3f%%), %llu underruns/frozen (%.3f%%), %llu "
                 "before the oldest snapshot, %llu backwards\n",
                 bullet, static_cast<unsigned long long>(r.interp_frames),
                 static_cast<unsigned long long>(r.extrapolated),
                 r.interp_frames ? 100.0 * static_cast<f64>(r.extrapolated) / static_cast<f64>(r.interp_frames) : 0.0,
                 static_cast<unsigned long long>(r.frozen),
                 r.interp_frames ? 100.0 * static_cast<f64>(r.frozen) / static_cast<f64>(r.interp_frames) : 0.0,
                 static_cast<unsigned long long>(r.underflow), static_cast<unsigned long long>(r.backwards));
    if (inproc && r.clock_samples) {
        std::fprintf(out, "%sclock sync: server time estimate error mean %+.2f ms, mean abs %.2f ms, max abs %.2f ms\n",
                     bullet, r.clock_err_sum / static_cast<f64>(r.clock_samples),
                     r.clock_abs_sum / static_cast<f64>(r.clock_samples), r.clock_abs_max);
    }
    if (inproc && r.seen + r.hidden) {
        std::fprintf(
            out,
            "%ssight: %llu characters in view, %llu of them unknown to the client (%.3f%%); %llu behind walls, "
            "%.1f%% of them known\n",
            bullet, static_cast<unsigned long long>(r.seen), static_cast<unsigned long long>(r.seen_missing),
            r.seen ? 100.0 * static_cast<f64>(r.seen_missing) / static_cast<f64>(r.seen) : 0.0,
            static_cast<unsigned long long>(r.hidden),
            r.hidden ? 100.0 * static_cast<f64>(r.hidden_told) / static_cast<f64>(r.hidden) : 0.0);
    }
    std::fprintf(out, "%sinputs: %u route bunny-hop bots (%llu waypoints reached, %llu stuck events), %u random bots\n",
                 bullet, r.route_bots, static_cast<unsigned long long>(r.waypoints),
                 static_cast<unsigned long long>(r.stuck), r.random_bots);
    std::fprintf(out, "%sclient frames that allocated: %llu\n", bullet,
                 static_cast<unsigned long long>(r.client_alloc_frames));
    std::fprintf(out, "%sper client (rtt ms / loss in%% / loss out%% / down KB/s):", bullet);
    for (u32 i = 0; i < r.clients; ++i) {
        std::fprintf(out, " %.0f/%.1f/%.1f/%.1f", r.rtt[i], static_cast<double>(r.loss_in[i]),
                     static_cast<double>(r.loss_out[i]), r.down[i] / 1000.0);
    }
    std::fprintf(out, "\n");
    if (r.cond.gate) {
        std::fprintf(out,
                     "%sgate: connections %s, prediction %s (%.3f%% < 1%%), server tick %s (%.3f <= 2 ms), bandwidth "
                     "%s (%.2f <= 40 KB/s), sight %s (unknown in view <= 0.1%%)\n",
                     bullet, r.gate_connect ? "ok" : "FAIL", r.gate_pred ? "ok" : "FAIL", r.rate_excl * 100.0,
                     r.gate_tick ? "ok" : "FAIL", tick_avg, r.gate_bw ? "ok" : "FAIL", r.down_avg_max / 1000.0,
                     r.gate_sight ? "ok" : "FAIL");
    }
    if (markdown) std::fprintf(out, "\n");
}

void print_table(const Options& o, const Result* results, u32 count, FILE* out) {
    const bool inproc = o.connect == nullptr;
    std::fprintf(
        out,
        "| Condition | Clients | Disconnects | Pred. errors (all) | excl. player-player | Replays/snapshot avg (max) | "
        "Snapshot avg / p95 / max B | Down avg / peak KB/s | Up avg KB/s | Server tick avg / p99 / max ms | "
        "Underruns | Clock err (mean abs) ms | Gate |\n");
    std::fprintf(out, "|---|---:|---:|---:|---:|---:|---|---|---:|---|---:|---:|---|\n");
    for (u32 i = 0; i < count; ++i) {
        const Result& r = results[i];
        const f64 tick_avg = inproc ? r.tick.avg() : r.header_tick.avg();
        const f64 tick_p99 = inproc ? r.tick.percentile(0.99) : r.header_tick.percentile(0.99);
        const f64 tick_max = inproc ? r.tick.max : r.header_tick.max;
        std::fprintf(
            out,
            "| %s | %u/%u | %llu | %llu (%.3f%%) | %llu (%.3f%%) | %.2f (%u) | %.0f / %u / %u | %.2f / %.2f | %.2f | "
            "%.3f / %.3f / %.3f | %.3f%% | %.2f | %s |\n",
            r.cond.name, r.connected, r.clients,
            static_cast<unsigned long long>(r.unexpected_disconnects) +
                static_cast<unsigned long long>(r.server_disconnects),
            static_cast<unsigned long long>(r.errors), r.rate_all * 100.0,
            static_cast<unsigned long long>(r.errors) -
                static_cast<unsigned long long>(r.kinds[game::kPredErrCharacter]),
            r.rate_excl * 100.0, r.reconciles ? static_cast<f64>(r.replays) / static_cast<f64>(r.reconciles) : 0.0,
            r.replays_max, r.snapshots ? static_cast<f64>(r.snapshot_bytes) / static_cast<f64>(r.snapshots) : 0.0,
            snapshot_p95(r), r.snapshot_max, r.down_avg / 1000.0, r.down_peak / 1000.0, r.up_avg / 1000.0, tick_avg,
            tick_p99, tick_max,
            r.interp_frames ? 100.0 * static_cast<f64>(r.frozen) / static_cast<f64>(r.interp_frames) : 0.0,
            r.clock_samples ? r.clock_abs_sum / static_cast<f64>(r.clock_samples) : 0.0,
            r.cond.gate ? (r.pass ? "PASS" : "FAIL") : (r.pass ? "(pass)" : "(fail)"));
    }
}

}  // namespace

int main(int argc, char** argv) {
    grim::cmdline_init(argc, argv);
    Options opt;
    if (!parse_options(argc, argv, opt)) {
        usage();
        return 2;
    }
    grim::mem_set_budget(grim::MemTag::Network, 96 * grim::kMiB);
    grim::mem_set_budget(grim::MemTag::Map, 256 * grim::kMiB);
    if (!opt.verbose) grim::log_set_min_level(grim::LogLevel::Info);

    grim::FsConfig fs;
    fs.base_dir = opt.basedir;
    if (grim::Status st = grim::fs_init(fs); !st) {
        grim::log_error("spike_netsim: %s (use --basedir <dir>, e.g. build/bsp/base)", st.error().message);
        return 2;
    }
    if (opt.content) {
        if (grim::Status st = grim::fs_mount_dir(opt.content); !st)
            grim::log_warn("spike_netsim: --content: %s", st.error().message);
    }
    game::cl_net_link();
    game::sv_net_link();
    if (opt.show_error > 0) {
        if (grim::Cvar* cv = grim::cvar_find("cl_showerror")) cv->set_i(static_cast<i32>(opt.show_error));
    }

    if (opt.match) {
        const bool pass = match_traffic_run({opt.map.view(), opt.seconds, opt.lag_ms, opt.loss_pct, opt.expect_kbs});
        grim::fs_shutdown();
        grim::log_flush();
        return pass ? 0 : 1;
    }

    Harness h;
    h.opt = opt;
    h.load_spells();
    if (opt.enet) grim::cvar_set("net_transport", "enet", grim::CvarSource::Code);
    if (opt.connect) {
        grim::Result<grim::NetAddress> a = grim::EnetTransport::resolve(opt.connect, grim::kNetDefaultPort);
        if (!a) {
            grim::log_error("spike_netsim: --connect %s: %s", opt.connect, a.error().message);
            return 2;
        }
        h.address = *a;
    } else if (!h.start_server()) {
        return 2;
    }

    Condition single{"custom", opt.lag_ms, opt.loss_pct, opt.jitter_ms, opt.dup_pct, true};
    if (opt.lag_ms == 50.0f && opt.loss_pct == 2.0f && opt.jitter_ms == 0.0f && opt.dup_pct == 0.0f) {
        single.name = "100 ms RTT / 2% loss (gate)";
    }
    constexpr u32 kMatrix = 5;
    const Condition matrix[kMatrix] = {
        {"0 ms / 0% loss", 0.0f, 0.0f, 0.0f, 0.0f, false},
        {"60 ms RTT / 1% loss", 30.0f, 1.0f, opt.jitter_ms, opt.dup_pct, false},
        {"100 ms RTT / 2% loss (gate)", 50.0f, 2.0f, opt.jitter_ms, opt.dup_pct, true},
        {"150 ms RTT / 2% loss", 75.0f, 2.0f, opt.jitter_ms, opt.dup_pct, false},
        {"200 ms RTT / 5% loss", 100.0f, 5.0f, opt.jitter_ms, opt.dup_pct, false},
    };
    const Condition* conds = opt.matrix ? matrix : &single;
    const u32 count = opt.matrix ? kMatrix : 1u;
    Result results[kMatrix];
    for (u32 i = 0; i < count && !g_quit; ++i) {
        results[i] = h.run_condition(conds[i]);
        print_result(opt, results[i], stdout, false);
        std::fflush(stdout);
    }
    std::printf("\n");
    print_table(opt, results, count, stdout);

    if (opt.report) {
        if (FILE* f = std::fopen(opt.report, "w")) {
            std::fprintf(f, "## spike_netsim: map %s, %u clients, %.0f s per condition, %s transport%s\n\n",
                         opt.map.c_str(), opt.clients, opt.seconds,
                         opt.loopback ? "loopback"
                         : opt.enet   ? "ENet"
                                      : "GNS",
                         opt.connect ? " (external server)" : "");
            print_table(opt, results, count, f);
            std::fprintf(f, "\n");
            for (u32 i = 0; i < count; ++i) print_result(opt, results[i], f, true);
            std::fclose(f);
        } else {
            grim::log_warn("spike_netsim: cannot write %s", opt.report);
        }
    }

    bool pass = true;
    for (u32 i = 0; i < count; ++i) {
        if (conds[i].gate && !results[i].pass) pass = false;
    }
    if (h.in_process()) {
        if (h.server) h.server->stop("spike_netsim done");
        const f64 end = grim::time_seconds() + 0.2;
        while (grim::time_seconds() < end) {
            if (h.server) h.server->poll_idle();
            wait_until(grim::time_seconds() + 0.005);
        }
        game::sv_set_net_hook(nullptr);
        h.sight.reset();
        game::sv_shutdown();
        if (h.server) grim::mem_delete(h.server);
        if (h.server_net) {
            h.server_net->shutdown();
            grim::mem_delete(h.server_net);
        }
        if (h.server_inner) grim::mem_delete(h.server_inner);
        if (h.hub) grim::mem_delete(h.hub);
    }
    grim::fs_shutdown();
    std::printf("spike_netsim: gate %s\n", pass ? "PASSED" : "FAILED");
    grim::log_flush();
    return pass ? 0 : 1;
}

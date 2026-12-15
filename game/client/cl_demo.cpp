// Demo playback in the game client: playdemo and timedemo (PROJECT_PLAN 5.4,
// 19.1 Phase 1 "demo record and timedemo"; docs/design/client.md 6).
//
// A GDEM demo (game/shared/demo.h) stores the inputs of a world, not its
// snapshots, so playback re-simulates it: a separate GameWorld driven by
// DemoPlayback (game/server/sv_demo.h). The client draws that world through
// the same presentation path as live play (a ClientFrame built from
// GameWorld::fill_entity_state / fill_player_state), following the demo's
// first human player (else the first player).
//
// playdemo: real time at 64 ticks/s; entity and player origins are
// interpolated between the last two ticks. timedemo: exactly one tick per
// rendered frame, as fast as possible (vsync and fps_max are switched off for
// the run), then a report: frames, seconds, average fps, frame-time
// percentiles, 1% low, peak memory, world statistics. Written to
// <userdir>/benchmarks/timedemo_<name>.json and logged as one line
//   timedemo <name>: <frames> frames <seconds> s <fps> fps ...
// A timedemo started from the command line (+timedemo <name>) quits the
// client when it ends (smoke tests).
//
// Relit maps: the light compiler is not deterministic, so a rebuilt map has
// another checksum than the one a demo recorded. When demos/<name>.checkpoints
// exists (tools/ci/replay.py goldens ship it next to the demo) and its
// map_sim_hash equals the loaded map's simulation hash, the demo plays.
#include <algorithm>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/render/render.h"
#include "engine/render/world.h"
#include "game/client/cl_demo.h"
#include "game/client/cl_local.h"
#include "game/client/cl_sysmem.h"
#include "game/server/sv_main.h"
#include "game/server/sv_replay.h"
#include "game/server/sv_state_dump.h"

namespace game {
namespace {

struct DemoState {
    GameWorld* world = nullptr;
    DemoPlayback play;
    grim::Blob bytes;
    grim::FixedString<64> name;
    bool active = false;
    bool timedemo = false;
    bool quit_when_done = false;
    bool finished = false;  // playback reached the end (frame shows the last tick until stopdemo)
    bool quit = false;
    bool failed = false;  // a command-line timedemo could not start: the app exits with 1
    // Entity states of the last two ticks (interpolation), and the frame's output.
    EntityState* prev = nullptr;  // kMaxEntities
    EntityState* cur = nullptr;   // kMaxEntities
    u8* prev_valid = nullptr;
    u8* cur_valid = nullptr;
    EntityState* out = nullptr;  // kMaxEntities (compacted)
    u32 out_count = 0;
    PlayerState player_prev;
    PlayerState player_cur;
    bool has_player = false;
    i32 view_slot = -1;
    u32 view_entity = 0;
    // Events of the ticks run this frame.
    GameEvent events[kMaxEventsPerTick * 2];
    u32 event_count = 0;
    // Pacing.
    f64 accumulator = 0.0;
    f32 alpha = 0.0f;
    // timedemo statistics.
    f64* frame_ms = nullptr;
    u32 frame_capacity = 0;
    u32 frames = 0;
    f64 start_time = 0.0;
    u32 ticks_at_start = 0;
    u32 saved_vsync = 1;
    grim::FixedString<32> saved_fps_max;
    f64 tris = 0.0, draws = 0.0;
    grim::usize mem_peak = 0;
};

DemoState& ds() {
    static DemoState s;
    return s;
}

void free_buffers(DemoState& s) {
    grim::mem_free(s.prev);
    grim::mem_free(s.cur);
    grim::mem_free(s.prev_valid);
    grim::mem_free(s.cur_valid);
    grim::mem_free(s.out);
    grim::mem_free(s.frame_ms);
    s.prev = s.cur = s.out = nullptr;
    s.prev_valid = s.cur_valid = nullptr;
    s.frame_ms = nullptr;
}

// The player the demo is watched through: the first human, else the first player.
i32 pick_view_slot(const GameWorld& w) {
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (p && !p->bot) return static_cast<i32>(slot);
    }
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (w.player(slot)) return static_cast<i32>(slot);
    }
    return -1;
}

// Copies the world's presentation state after a tick (cur -> prev first).
void capture(DemoState& s) {
    std::swap(s.prev, s.cur);
    std::swap(s.prev_valid, s.cur_valid);
    s.player_prev = s.player_cur;
    const GameWorld& w = *s.world;
    const u32 n = w.entities().high_water();
    for (u32 i = 0; i < kMaxEntities; ++i) {
        s.cur_valid[i] = i < n && w.fill_entity_state(i, s.cur[i]) ? 1 : 0;
    }
    if (s.view_slot < 0 || !w.player(static_cast<u32>(s.view_slot))) s.view_slot = pick_view_slot(w);
    s.has_player = s.view_slot >= 0 && w.fill_player_state(static_cast<u32>(s.view_slot), s.player_cur);
    s.view_entity = s.has_player ? s.player_cur.entity : 0;
    for (const GameEvent& e : w.events()) {
        if (s.event_count < sizeof(s.events) / sizeof(s.events[0])) s.events[s.event_count++] = e;
    }
}

// Accepts a relit build of the demo's map when the demo ships its checkpoints
// (map_sim_hash); see the top of the file.
grim::Status prepare_relit_map(DemoState& s, const DemoHeader& header) {
    s.play.accept_map_checksum(0);  // never inherit another demo's acceptance
    const GameWorldConfig cfg = sv_world_config();
    if (!s.world->loaded() || s.world->map_name() != header.map_name.view()) {
        GRIM_TRY(s.world->load_map(header.map_name.view(), cfg));
    }
    if (s.world->map_checksum() == header.map_checksum) return {};
    char rel[160];
    grim::str_format(rel, sizeof(rel), "demos/%s.checkpoints", s.name.c_str());
    if (!grim::fs_exists(rel)) return {};  // DemoPlayback reports the mismatch
    grim::Result<grim::Blob> text = grim::fs_read_text(rel, grim::MemTag::Temp);
    if (!text) return {};
    CheckpointFile file;
    if (!checkpoints_parse(text->text(), &file)) return {};
    if (file.header.map_sim_hash != 0 && file.header.map_sim_hash == map_simulation_hash(s.world->bsp())) {
        s.play.accept_map_checksum(s.world->map_checksum());
        grim::log_info("demo %s: map %s was relit since the recording (same simulation data): playing", s.name.c_str(),
                       header.map_name.c_str());
    }
    return {};
}

void write_report(DemoState& s) {
    const u32 n = s.frames;
    if (n == 0 || !s.frame_ms) return;
    f64 total = 0.0;
    for (u32 i = 0; i < n; ++i) total += s.frame_ms[i];
    std::sort(s.frame_ms, s.frame_ms + n);
    const auto pct = [&](f64 p) {
        const f64 rank = p * static_cast<f64>(n - 1);
        const u32 lo = static_cast<u32>(rank);
        const u32 hi = lo + 1 < n ? lo + 1 : lo;
        return s.frame_ms[lo] + (s.frame_ms[hi] - s.frame_ms[lo]) * (rank - static_cast<f64>(lo));
    };
    const f64 seconds = total / 1000.0;
    const f64 fps = seconds > 0.0 ? static_cast<f64>(n) / seconds : 0.0;
    const u32 worst = n / 100 > 0 ? n / 100 : 1u;
    f64 worst_ms = 0.0;
    for (u32 i = n - worst; i < n; ++i) worst_ms += s.frame_ms[i];
    const f64 low1 = worst_ms > 0.0 ? 1000.0 * static_cast<f64>(worst) / worst_ms : 0.0;
    const f64 rss_mb = static_cast<f64>(sysmem_peak_resident_bytes()) / (1024.0 * 1024.0);
    const f64 inv = 1.0 / static_cast<f64>(n);
    const DemoPlaybackReport& r = s.play.report();
    grim::TextBuilder j(grim::MemTag::Temp);
    j.append("{\n");
    j.appendf("  \"demo\": \"%s\",\n", s.name.c_str());
    j.appendf("  \"map\": \"%s\",\n", s.play.header().map_name.c_str());
    j.appendf("  \"frames\": %u,\n", n);
    j.appendf("  \"ticks\": %u,\n", r.ticks);
    j.appendf("  \"seconds\": %.3f,\n", seconds);
    j.appendf("  \"avg_fps\": %.1f,\n", fps);
    j.appendf("  \"median_ms\": %.3f,\n", pct(0.5));
    j.appendf("  \"p95_ms\": %.3f,\n", pct(0.95));
    j.appendf("  \"p99_ms\": %.3f,\n", pct(0.99));
    j.appendf("  \"max_ms\": %.3f,\n", s.frame_ms[n - 1]);
    j.appendf("  \"p1_low_fps\": %.1f,\n", low1);
    j.appendf("  \"sim_ms_per_tick\": %.4f,\n", r.ticks ? r.seconds * 1000.0 / static_cast<f64>(r.ticks) : 0.0);
    j.appendf("  \"hash_mismatches\": %u,\n", r.mismatches);
    // A relit map cannot reproduce the recorded hashes (they cover the map checksum): null.
    j.appendf("  \"deterministic\": %s,\n",
              !r.hashes_comparable
                  ? "null"
                  : (r.complete && r.mismatches == 0 && r.final_hash == r.recorded_final_hash ? "true" : "false"));
    j.appendf("  \"relit_map\": %s,\n", r.hashes_comparable ? "false" : "true");
    j.appendf("  \"world_tris_avg\": %.0f,\n", s.tris * inv);
    j.appendf("  \"draw_calls_avg\": %.1f,\n", s.draws * inv);
    j.appendf("  \"mem_tracked_peak_mb\": %.2f,\n", static_cast<f64>(s.mem_peak) / (1024.0 * 1024.0));
    j.appendf("  \"rss_peak_mb\": %.2f,\n", rss_mb);
    j.appendf("  \"renderer\": \"%s\",\n", grim::render_description());
    j.appendf("  \"width\": %d,\n  \"height\": %d\n", grim::render_width(), grim::render_height());
    j.append("}\n");
    char rel[160];
    grim::str_format(rel, sizeof(rel), "benchmarks/timedemo_%s.json", s.name.c_str());
    if (grim::Status st = grim::fs_write_user(rel, j.c_str(), j.size()); !st) {
        grim::log_warn("timedemo: cannot write %s: %s", rel, st.error().message);
    }
    grim::log_info(
        "timedemo %s: %u frames %.2f s %.1f fps (median %.3f ms, p99 %.3f ms, 1%% low %.1f fps), %u ticks, "
        "peak RSS %.1f MB, %s",
        s.name.c_str(), n, seconds, fps, pct(0.5), pct(0.99), low1, r.ticks, rss_mb,
        !r.hashes_comparable ? "relit map: hashes not compared"
                             : (r.mismatches == 0 ? "deterministic" : "HASH MISMATCH"));
}

void finish(DemoState& s) {
    if (s.finished) return;
    s.finished = true;
    const DemoPlaybackReport& r = s.play.report();
    grim::log_info("demo %s: end after %u ticks (%s)", s.name.c_str(), r.ticks,
                   !r.hashes_comparable ? "relit map: world hashes not compared"
                                        : (r.mismatches == 0 ? "re-simulation matches the recording"
                                                             : "re-simulation differs from the recording"));
    if (r.mismatches) {
        grim::log_warn("demo %s: %u tick(s) differ from the recording, first at tick %u", s.name.c_str(), r.mismatches,
                       r.first_mismatch_tick);
    }
    if (s.timedemo) {
        write_report(s);
        grim::r_vsync.set_i(static_cast<i32>(s.saved_vsync));
        if (grim::Cvar* fps = grim::cvar_find("fps_max")) fps->set(s.saved_fps_max.view());
    }
    if (s.quit_when_done) s.quit = true;
}

void cmd_timedemo(const grim::CmdArgs& args) {
    if (args.argc() < 2) {
        grim::log_info("usage: timedemo <name>   (plays demos/<name>.gdem as fast as possible)");
        return;
    }
    if (!demo_start(args.argv(1), true, args.source() == grim::CmdSource::CommandLine)) {
        if (args.source() == grim::CmdSource::CommandLine) {
            ds().quit = true;    // never hang a smoke test,
            ds().failed = true;  // and never let it pass without a measurement
        }
    }
}

void cmd_stopdemo(const grim::CmdArgs&) {
    if (!demo_active()) {
        grim::log_info("stopdemo: no demo is playing");
        return;
    }
    demo_stop();
}

// game/server's `playdemo` calls this in the client (visual playback).
// A visual playdemo never quits the client, also from the command line (only
// timedemo does: tests/render/README.md section 2, client.md section 6).
bool demo_viewer(std::string_view name, bool /*from_command_line*/) { return demo_start(name, false, false); }

}  // namespace

void demo_init() {
    static grim::ConCommand timedemo_cmd(
        "timedemo", cmd_timedemo, "Plays a demo as fast as possible and reports the frame rate: timedemo <name>");
    static grim::ConCommand stopdemo_cmd("stopdemo", cmd_stopdemo, "Stops demo playback");
    sv_set_demo_viewer(&demo_viewer);
}

void demo_shutdown() {
    demo_stop();
    sv_set_demo_viewer(nullptr);
}

bool demo_start(std::string_view name, bool timedemo, bool quit_when_done) {
    DemoState& s = ds();
    demo_stop();
    if (name.empty() || name.size() >= 60 || name.find_first_of("/\\.:") != std::string_view::npos) {
        grim::log_error("demo: invalid name '%.*s'", static_cast<int>(name.size()), name.data());
        return false;
    }
    s.name.assign(name);
    char rel[128];
    grim::str_format(rel, sizeof(rel), "demos/%s.gdem", s.name.c_str());
    grim::Result<grim::Blob> bytes = grim::fs_read(rel, grim::MemTag::Demo);
    if (!bytes) {
        grim::log_error("demo: %s", bytes.error().message);
        return false;
    }
    s.bytes = std::move(bytes.value());
    DemoReader probe;
    if (grim::Status st = probe.open(s.bytes.span()); !st) {
        grim::log_error("demo %s: %s", rel, st.error().message);
        s.bytes.reset();
        return false;
    }
    s.world = grim::mem_new<GameWorld>(grim::MemTag::Game);
    if (grim::Status st = prepare_relit_map(s, probe.header()); !st) {
        grim::log_error("demo %s: %s", rel, st.error().message);
        demo_stop();
        return false;
    }
    if (grim::Status st = s.play.begin(*s.world, s.bytes.span(), sv_world_config()); !st) {
        grim::log_error("demo %s: %s", rel, st.error().message);
        demo_stop();
        return false;
    }
    const grim::usize ents = sizeof(EntityState) * kMaxEntities;
    s.prev = static_cast<EntityState*>(grim::mem_alloc(ents, 16, grim::MemTag::Demo));
    s.cur = static_cast<EntityState*>(grim::mem_alloc(ents, 16, grim::MemTag::Demo));
    s.out = static_cast<EntityState*>(grim::mem_alloc(ents, 16, grim::MemTag::Demo));
    s.prev_valid = static_cast<u8*>(grim::mem_alloc(kMaxEntities, 16, grim::MemTag::Demo));
    s.cur_valid = static_cast<u8*>(grim::mem_alloc(kMaxEntities, 16, grim::MemTag::Demo));
    if (!s.prev || !s.cur || !s.out || !s.prev_valid || !s.cur_valid) {
        grim::log_error("demo: out of memory");
        demo_stop();
        return false;
    }
    s.view_slot = -1;
    s.event_count = 0;
    capture(s);  // tick 0 twice: prev = cur
    capture(s);
    s.event_count = 0;
    s.active = true;
    s.finished = false;
    s.quit = false;
    s.timedemo = timedemo;
    s.quit_when_done = quit_when_done;
    s.accumulator = 0.0;
    s.alpha = 1.0f;
    s.frames = 0;
    s.tris = s.draws = 0.0;
    s.mem_peak = 0;
    if (timedemo) {
        // One sample per tick of the demo (plus slack); allocated before the measured frames.
        s.frame_capacity = 64u * 60u * 60u;
        s.frame_ms = static_cast<f64*>(grim::mem_alloc(sizeof(f64) * s.frame_capacity, 16, grim::MemTag::Demo));
        s.saved_vsync = static_cast<u32>(grim::r_vsync.i());
        grim::r_vsync.set_i(0);
        if (grim::Cvar* fps = grim::cvar_find("fps_max")) {
            s.saved_fps_max.assign(fps->view());
            fps->set_i(0);
        }
        s.start_time = grim::time_seconds();
    }
    grim::log_info("%s %s: map %s, %u player(s), watching slot %d", timedemo ? "timedemo" : "playdemo", rel,
                   s.play.header().map_name.c_str(), s.play.header().player_count, s.view_slot);
    return true;
}

void demo_stop() {
    DemoState& s = ds();
    if (s.active && s.timedemo && !s.finished) {
        grim::r_vsync.set_i(static_cast<i32>(s.saved_vsync));
        if (grim::Cvar* fps = grim::cvar_find("fps_max")) fps->set(s.saved_fps_max.view());
    }
    if (s.play.active()) s.play.end();
    if (s.world) {
        cl_demo_world_released(*s.world);
        grim::mem_delete(s.world);
    }
    s.world = nullptr;
    s.bytes.reset();
    free_buffers(s);
    s.active = false;
    s.finished = false;
    s.out_count = 0;
    s.event_count = 0;
    s.has_player = false;
}

bool demo_active() { return ds().active; }
bool demo_quit_requested() { return ds().quit; }

int demo_exit_code() { return ds().failed ? 1 : 0; }

const GameWorld* demo_world() { return ds().active ? ds().world : nullptr; }

void demo_update(f64 dt, bool paused) {
    DemoState& s = ds();
    s.event_count = 0;
    if (!s.active || s.finished) return;
    u32 ticks = 0;
    if (s.timedemo) {
        ticks = 1;
    } else if (!paused) {
        s.accumulator += dt > 0.25 ? 0.25 : (dt > 0.0 ? dt : 0.0);
        while (s.accumulator >= grim::kTickSeconds && ticks < 16) {
            s.accumulator -= grim::kTickSeconds;
            ++ticks;
        }
    }
    for (u32 i = 0; i < ticks; ++i) {
        const DemoPlayback::Step step = s.play.step();
        if (step == DemoPlayback::Step::Tick) {
            capture(s);
            continue;
        }
        if (step == DemoPlayback::Step::Error)
            grim::log_error("demo %s: %s", s.name.c_str(), s.play.error().error().message);
        finish(s);
        break;
    }
    s.alpha = s.timedemo || s.finished ? 1.0f : static_cast<f32>(s.accumulator / grim::kTickSeconds);
}

bool demo_frame(ClientFrame* frame) {
    DemoState& s = ds();
    if (!s.active || !s.world) return false;
    const f32 a = grim::clamp(s.alpha, 0.0f, 1.0f);
    s.out_count = 0;
    for (u32 i = 0; i < kMaxEntities; ++i) {
        if (!s.cur_valid[i] || i == s.view_entity) continue;
        EntityState e = s.cur[i];
        if (s.prev_valid[i] && s.prev[i].handle == e.handle &&
            ((s.prev[i].effect_bits ^ e.effect_bits) & kEfTeleport) == 0) {
            e.origin = grim::lerp(s.prev[i].origin, e.origin, a);
        }
        s.out[s.out_count++] = e;
    }
    const GameWorld& w = *s.world;
    frame->map = &w.bsp();
    frame->cs = &w.config_strings();
    frame->items = &w.items();
    frame->entities = grim::Span<const EntityState>(s.out, s.out_count);
    frame->own_entity = s.view_entity;
    frame->has_player = s.has_player;
    if (s.has_player) {
        const PlayerState& p = s.player_cur;
        frame->player = p;
        // A teleport or respawn moves the player discontinuously: do not interpolate across it.
        const bool snap = p.forced_angles_seq != s.player_prev.forced_angles_seq ||
                          grim::distance_sq(p.pm.origin, s.player_prev.pm.origin) > 128.0f * 128.0f;
        frame->player_origin = snap ? p.pm.origin : grim::lerp(s.player_prev.pm.origin, p.pm.origin, a);
        frame->view_height = grim::lerp(s.player_prev.view_height, p.view_height, a);
        frame->player_velocity = p.pm.velocity;
        // The recorded view: the last command's angles of the watched player.
        if (const PlayerComponent* pc = w.player(static_cast<u32>(s.view_slot))) {
            frame->view_angles = usercmd_angles(pc->last_cmd);
        }
    }
    frame->events = grim::Span<const GameEvent>(s.events, s.event_count);
    frame->server_tick = w.tick();
    frame->server_time = w.time();
    return true;
}

void demo_end_frame(f64 frame_ms) {
    DemoState& s = ds();
    if (!s.active || !s.timedemo || s.finished) return;
    if (s.frames < s.frame_capacity) s.frame_ms[s.frames++] = frame_ms;
    const grim::WorldStats& ws = grim::world_stats();
    s.tris += ws.triangles;
    s.draws += static_cast<f64>(grim::render_stats_last().draw_calls);
    const grim::usize mem = grim::mem_total_current();
    if (mem > s.mem_peak) s.mem_peak = mem;
}

std::string_view demo_status() {
    DemoState& s = ds();
    if (!s.active) return {};
    static grim::FixedString<128> line;
    line.format("^3%s^7 %s  tick %u%s", s.timedemo ? "timedemo" : "demo", s.name.c_str(), s.world ? s.world->tick() : 0,
                s.finished ? "  (end: stopdemo)" : "");
    return line.view();
}

}  // namespace game

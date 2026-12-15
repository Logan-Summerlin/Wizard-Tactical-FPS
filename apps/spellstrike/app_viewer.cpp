// Spike A map viewer and world benchmark (see app_viewer.h).
#include "apps/spellstrike/app_viewer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "apps/spellstrike/app_sysmem.h"
#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/render/draw2d.h"
#include "engine/render/lightmap.h"
#include "engine/render/lights.h"
#include "engine/render/presets.h"
#include "engine/render/render.h"
#include "engine/render/texture.h"
#include "engine/render/view.h"
#include "engine/render/world.h"

namespace app {
namespace {

using namespace grim;

constexpr f32 kEyeAboveOrigin = 28.0f;  // spawn origin is the hull centre (36 above the feet), eye 64
constexpr u32 kMaxTestLights = 8;
constexpr u32 kMaxPathPoints = 256;
constexpr u32 kMaxCounters = 64;
constexpr u32 kWarmupFrames = 30;

Cvar viewer_speed("viewer_speed", "400", CVAR_ARCHIVE, "Free-fly camera speed of the map viewer (units/s)", 10.0f,
                  10000.0f);
Cvar benchmark_speed("benchmark_speed", "400", CVAR_NONE, "Camera speed of benchmark_world (units/s)", 10.0f,
                     10000.0f);
// Render test contract (tests/render/README.md): the status line shows frame
// times, so reference screenshots hide it. The game client keeps the name.
Cvar cl_drawhud("cl_drawhud", "1", CVAR_NONE, "Draw the HUD (map viewer: the status line); 0 hides it", 0.0f, 1.0f);

struct BenchCounter {
    ProfileCounter* counter = nullptr;
    f64 sum_ms = 0.0;
};

struct Bench {
    bool active = false;
    bool from_cmdline = false;
    f64 seconds = 30.0;
    f64 elapsed = 0.0;
    u32 warmup = 0;
    // Path.
    Vec3 points[kMaxPathPoints];
    f32 cumulative[kMaxPathPoints];  // distance at each point
    bool cut[kMaxPathPoints];        // segment i -> i + 1 jumps (a straight flight would cross solid)
    u32 point_count = 0;
    u32 cut_count = 0;
    f32 length = 0.0f;
    f64 distance = 0.0;
    // Samples.
    f64* frame_ms = nullptr;
    u32 capacity = 0;
    u32 frames = 0;
    f64 tris = 0.0, batches = 0.0, leafs = 0.0, draws = 0.0, surfaces = 0.0, allocs = 0.0;
    f64 tris_max = 0.0, draws_max = 0.0, allocs_max = 0.0;  // worst single measured frame
    u32 solid_frames = 0;
    usize mem_peak = 0;  // highest mem_total_current() seen in a measured frame
    BenchCounter counters[kMaxCounters];
    u32 counter_count = 0;
    // Restored afterwards.
    i32 saved_vsync = 1;
    FixedString<32> saved_fps_max;
};

struct ViewerState {
    BspMap map;
    FixedString<64> map_name;
    FontHandle font;
    Vec3 origin;
    Angles angles;
    bool fwd = false, back = false, left = false, right = false, up = false, down = false, walk = false;
    DynamicLight test_lights[kMaxTestLights];
    u32 test_light_count = 0;
    f64 style_time = 0.0;
    f64 fixed_style_time = -1.0;
    f64 map_load_ms = 0.0;         // last load_map: read + validate + world_load
    f64 first_map_frame_s = -1.0;  // time_seconds() at the first frame drawn with a map
    Bench bench;
    bool quit = false;
    Cvar* sensitivity = nullptr;
    Cvar* m_yaw = nullptr;
    Cvar* m_pitch = nullptr;
    Cvar* fov = nullptr;
};

ViewerState& vs() {
    static ViewerState s;
    return s;
}

Cvar* shared_cvar(const char* name, const char* value) {
    if (Cvar* c = cvar_find(name)) return c;
    return cvar_create_user(name, value);
}

f32 cvar_or(Cvar* c, f32 fallback) { return c ? c->f() : fallback; }

// ---------------------------------------------------------------------------
// Map loading
// ---------------------------------------------------------------------------

void unload_map() {
    ViewerState& s = vs();
    world_unload();
    s.map.unload();
    s.map_name.clear();
    s.test_light_count = 0;
}

void spawn_camera() {
    ViewerState& s = vs();
    const EntityList* ents = world_entities();
    s.origin = s.map.world_bounds().center();
    s.angles = Angles();
    if (!ents) return;
    for (const char* cls : {"info_player_start", "info_player_covenant", "info_player_warden", "info_player_deathmatch"}) {
        const i32 e = ents->find_first(cls);
        if (e < 0) continue;
        s.origin = ents->origin(static_cast<u32>(e)) + Vec3(0.0f, 0.0f, kEyeAboveOrigin);
        const Angles a = ents->value_angles(static_cast<u32>(e));
        s.angles = Angles(0.0f, a.yaw, 0.0f);
        return;
    }
}

bool load_map(const char* name) {
    ViewerState& s = vs();
    char base[64];
    std::string_view n(name);
    if (str_starts_with(n, "maps/")) n = n.substr(5);
    if (str_iends_with(n, ".gbsp")) n = n.substr(0, n.size() - 5);
    str_copy(base, sizeof(base), n);
    char path[kFsMaxPath];
    str_format(path, sizeof(path), "maps/%s.gbsp", base);
    const u64 t0 = time_nanoseconds();
    auto blob = fs_read(path, MemTag::Temp);
    if (!blob) {
        log_error("map: %s", blob.error().message);
        return false;
    }
    unload_map();
    if (Status st = s.map.load(blob.value().span(), MemTag::Map, base); !st) {
        log_error("map: %s: %s", path, st.error().message);
        return false;
    }
    blob.value().reset();
    if (Status st = world_load(s.map); !st) {
        log_error("map: %s: %s", path, st.error().message);
        s.map.unload();
        return false;
    }
    s.map_name.assign(base);
    spawn_camera();
    s.map_load_ms = static_cast<f64>(time_nanoseconds() - t0) * 1e-6;
    log_info("map %s: %.1f ms, map data %.2f MB, %u clusters%s", base, s.map_load_ms,
             static_cast<f64>(s.map.memory_bytes()) / (1024.0 * 1024.0), s.map.num_clusters(),
             s.map.has_vis() ? "" : " (no vis)");
    return true;
}

// ---------------------------------------------------------------------------
// Benchmark
// ---------------------------------------------------------------------------

// True when the straight flight a -> b stays out of solid (samples every 8
// units against the BSP leaf contents).
bool segment_clear(const BspMap& map, Vec3 a, Vec3 b) {
    const f32 len = length(b - a);
    const u32 steps = static_cast<u32>(len / 8.0f) + 1u;
    for (u32 i = 0; i <= steps; ++i) {
        const Vec3 p = a + (b - a) * (static_cast<f32>(i) / static_cast<f32>(steps));
        if (map.leaf_contents_for_point(p) & gbsp::kContentsSolid) return false;
    }
    return true;
}

void build_path(Bench& b) {
    ViewerState& s = vs();
    b.point_count = 0;
    b.cut_count = 0;
    Vec3 candidates[kMaxPathPoints];
    u32 n = 0;
    if (const EntityList* ents = world_entities()) {
        // Spawn points first (entity order), then lights; points in solid are skipped.
        for (u32 pass = 0; pass < 2; ++pass) {
            for (u32 e = 0; e < ents->count() && n < kMaxPathPoints; ++e) {
                const std::string_view cls = ents->classname(e);
                const bool spawn = str_starts_with(cls, "info_player_");
                const bool light = cls == "light" || cls == "light_spot";
                if ((pass == 0 && !spawn) || (pass == 1 && !light)) continue;
                Vec3 p = ents->origin(e);
                if (spawn) p.z += kEyeAboveOrigin;
                if (s.map.leaf_contents_for_point(p) & gbsp::kContentsSolid) continue;
                candidates[n++] = p;
            }
        }
    }
    if (n < 2) {
        const Bounds wb = s.map.world_bounds();
        n = 0;
        candidates[n++] = wb.center();
        candidates[n++] = wb.center() + Vec3(wb.extents().x * 0.5f, 0.0f, 0.0f);
    }
    // Greedy nearest-neighbour tour from the first point (ties: lowest
    // index), preferring neighbours reachable in a straight line through
    // open space; when none is, the camera cuts (jumps) to the nearest one.
    bool used[kMaxPathPoints] = {};
    u32 current = 0;
    used[0] = true;
    b.points[b.point_count++] = candidates[0];
    for (u32 k = 1; k < n; ++k) {
        u32 best = n, best_any = n;
        f32 best_d = 0.0f, best_any_d = 0.0f;
        for (u32 i = 0; i < n; ++i) {
            if (used[i]) continue;
            const f32 d = distance_sq(candidates[current], candidates[i]);
            if (best_any == n || d < best_any_d) {
                best_any = i;
                best_any_d = d;
            }
            if ((best == n || d < best_d) && segment_clear(s.map, candidates[current], candidates[i])) {
                best = i;
                best_d = d;
            }
        }
        const bool cut = best == n;
        if (cut) best = best_any;
        b.cut[b.point_count - 1] = cut;
        b.cut_count += cut ? 1u : 0u;
        used[best] = true;
        current = best;
        b.points[b.point_count++] = candidates[best];
    }
    // Close the loop (a cut too when the way back crosses solid).
    const bool closing_cut = !segment_clear(s.map, b.points[b.point_count - 1], b.points[0]);
    b.cut[b.point_count - 1] = closing_cut;
    b.cut_count += closing_cut ? 1u : 0u;
    b.cumulative[0] = 0.0f;
    for (u32 i = 1; i < b.point_count; ++i) {
        b.cumulative[i] = b.cumulative[i - 1] + (b.cut[i - 1] ? 0.0f : length(b.points[i] - b.points[i - 1]));
    }
    b.length = b.cumulative[b.point_count - 1] +
               (closing_cut ? 0.0f : length(b.points[0] - b.points[b.point_count - 1]));
    if (!(b.length > 1.0f)) {
        // Every hop is a cut (or a single point): fly the straight lines anyway.
        for (u32 i = 0; i < b.point_count; ++i) b.cut[i] = false;
        b.cut_count = 0;
        for (u32 i = 1; i < b.point_count; ++i) {
            b.cumulative[i] = b.cumulative[i - 1] + length(b.points[i] - b.points[i - 1]);
        }
        b.length = b.cumulative[b.point_count - 1] + length(b.points[0] - b.points[b.point_count - 1]);
    }
}

Vec3 path_point(const Bench& b, f64 distance) {
    if (b.point_count == 0 || !(b.length > 0.0f)) return Vec3();
    f64 d = std::fmod(distance, static_cast<f64>(b.length));
    if (d < 0.0) d += b.length;
    for (u32 i = 0; i < b.point_count; ++i) {
        if (b.cut[i]) continue;  // zero length: the camera jumps to the next point
        const Vec3 a = b.points[i];
        const Vec3 c = b.points[(i + 1) % b.point_count];
        const f32 start = b.cumulative[i];
        const f32 seg = length(c - a);
        if (d <= static_cast<f64>(start + seg)) {
            const f32 t = seg > 0.0f ? clamp(static_cast<f32>(d - start) / seg, 0.0f, 1.0f) : 0.0f;
            return a + (c - a) * t;
        }
    }
    return b.points[0];
}

void bench_place_camera(Bench& b) {
    ViewerState& s = vs();
    const Vec3 p = path_point(b, b.distance);
    const Vec3 ahead = path_point(b, b.distance + 256.0);
    s.origin = p;
    const Vec3 dir = ahead - p;
    if (length_sq(dir) > 1e-4f) {
        Angles a = vec_to_angles(dir);
        a.pitch = clamp(a.pitch, -30.0f, 30.0f);
        a.roll = 0.0f;
        s.angles = a;
    }
}

void bench_start(f64 seconds) {
    ViewerState& s = vs();
    Bench& b = s.bench;
    if (!world_loaded()) {
        log_warn("benchmark_world: load a map first (map <name>)");
        if (b.from_cmdline) s.quit = true;  // -benchmap with a missing map: do not hang
        return;
    }
    if (b.active) {
        log_warn("benchmark_world: already running");
        return;
    }
    b.seconds = clamp(seconds, 1.0, 3600.0);
    b.elapsed = 0.0;
    b.distance = 0.0;
    b.warmup = kWarmupFrames;
    b.frames = 0;
    b.tris = b.batches = b.leafs = b.draws = b.surfaces = b.allocs = 0.0;
    b.tris_max = b.draws_max = b.allocs_max = 0.0;
    b.solid_frames = 0;
    b.mem_peak = 0;
    b.counter_count = 0;
    for (ProfileCounter* c = profile_counter_first(); c && b.counter_count < kMaxCounters; c = c->next()) {
        b.counters[b.counter_count].counter = c;
        b.counters[b.counter_count].sum_ms = 0.0;
        ++b.counter_count;
    }
    // Up to 2000 fps worth of samples (allocated once, outside the measured frames).
    const f64 cap = b.seconds * 2000.0 + 1024.0;
    b.capacity = static_cast<u32>(cap < 4.0e6 ? cap : 4.0e6);
    b.frame_ms = static_cast<f64*>(mem_alloc(sizeof(f64) * b.capacity, 16, MemTag::Temp));
    if (!b.frame_ms) {
        log_error("benchmark_world: out of memory");
        return;
    }
    build_path(b);
    b.saved_vsync = r_vsync.i();
    r_vsync.set_i(0);
    if (Cvar* fps = cvar_find("fps_max")) {
        b.saved_fps_max.assign(fps->view());
        fps->set_i(0);
    }
    lightmap_stats_reset_timing();
    b.active = true;
    bench_place_camera(b);
    log_info("benchmark_world: %s, %.0f s, path of %u points (%.0f units, %u cuts) at %.0f u/s, vsync off",
             s.map_name.c_str(), b.seconds, b.point_count, static_cast<f64>(b.length), b.cut_count,
             static_cast<f64>(benchmark_speed.f()));
}

f64 percentile_sorted(const f64* sorted, u32 n, f64 p) {
    if (n == 0) return 0.0;
    const f64 rank = p * static_cast<f64>(n - 1);
    const u32 lo = static_cast<u32>(rank);
    const u32 hi = lo + 1 < n ? lo + 1 : lo;
    const f64 t = rank - static_cast<f64>(lo);
    return sorted[lo] + (sorted[hi] - sorted[lo]) * t;
}

void bench_finish() {
    ViewerState& s = vs();
    Bench& b = s.bench;
    b.active = false;
    r_vsync.set_i(b.saved_vsync);
    if (Cvar* fps = cvar_find("fps_max")) fps->set(b.saved_fps_max.view());

    const u32 n = b.frames;
    std::sort(b.frame_ms, b.frame_ms + n);
    f64 total_ms = 0.0;
    for (u32 i = 0; i < n; ++i) total_ms += b.frame_ms[i];
    const f64 seconds = total_ms / 1000.0;
    const f64 avg_fps = seconds > 0.0 ? static_cast<f64>(n) / seconds : 0.0;
    const f64 median = percentile_sorted(b.frame_ms, n, 0.5);
    const f64 p95 = percentile_sorted(b.frame_ms, n, 0.95);
    const f64 p99 = percentile_sorted(b.frame_ms, n, 0.99);
    const f64 max_ms = n ? b.frame_ms[n - 1] : 0.0;
    // 1% low: average frame rate of the slowest 1% of frames.
    const u32 worst = n / 100 > 0 ? n / 100 : (n > 0 ? 1u : 0u);
    f64 worst_ms = 0.0;
    for (u32 i = n - worst; i < n; ++i) worst_ms += b.frame_ms[i];
    const f64 p1_low = worst > 0 && worst_ms > 0.0 ? 1000.0 * static_cast<f64>(worst) / worst_ms : 0.0;
    const f64 inv = n > 0 ? 1.0 / static_cast<f64>(n) : 0.0;
    const f64 mem_mb = static_cast<f64>(mem_total_current()) / (1024.0 * 1024.0);
    const f64 rss_mb = static_cast<f64>(sysmem_peak_resident_bytes()) / (1024.0 * 1024.0);
    const LightmapStats& ls = lightmap_stats();
    GraphicsPreset preset;
    const char* preset_str = preset_from_name(r_preset.view(), &preset) ? preset_name(preset) : r_preset.str();

    TextBuilder j(MemTag::Temp);
    j.append("{\n");
    j.appendf("  \"map\": \"%s\",\n", s.map_name.c_str());
    j.appendf("  \"frames\": %u,\n", n);
    j.appendf("  \"seconds\": %.3f,\n", seconds);
    j.appendf("  \"avg_fps\": %.1f,\n", avg_fps);
    j.appendf("  \"median_ms\": %.3f,\n", median);
    j.appendf("  \"p1_low_fps\": %.1f,\n", p1_low);
    j.appendf("  \"p95_ms\": %.3f,\n", p95);
    j.appendf("  \"p99_ms\": %.3f,\n", p99);
    j.appendf("  \"max_ms\": %.3f,\n", max_ms);
    j.appendf("  \"world_tris_avg\": %.0f,\n", b.tris * inv);
    j.appendf("  \"world_tris_max\": %.0f,\n", b.tris_max);
    j.appendf("  \"batches_avg\": %.1f,\n", b.batches * inv);
    j.appendf("  \"visible_leafs_avg\": %.1f,\n", b.leafs * inv);
    j.appendf("  \"mem_tracked_mb\": %.2f,\n", mem_mb);
    j.appendf("  \"rss_peak_mb\": %.2f,\n", rss_mb);
    j.appendf("  \"peak_mem_mb\": %.2f,\n", static_cast<f64>(b.mem_peak) / (1024.0 * 1024.0));
    j.appendf("  \"renderer\": \"%s\",\n", render_description());
    j.appendf("  \"width\": %d,\n  \"height\": %d,\n", render_width(), render_height());
    j.appendf("  \"preset\": \"%s\",\n", preset_str);
    j.appendf("  \"draw_calls_avg\": %.1f,\n", b.draws * inv);
    j.appendf("  \"draw_calls_max\": %.0f,\n", b.draws_max);
    j.appendf("  \"world_surfaces_avg\": %.1f,\n", b.surfaces * inv);
    j.appendf("  \"camera_in_solid_frames\": %u,\n", b.solid_frames);
    j.appendf("  \"path_points\": %u,\n", b.point_count);
    j.appendf("  \"path_cuts\": %u,\n", b.cut_count);
    j.appendf("  \"path_units\": %.0f,\n", static_cast<f64>(b.length));
    j.appendf("  \"heap_allocs_per_frame\": %.2f,\n", b.allocs * inv);
    j.appendf("  \"heap_allocs_max_frame\": %.0f,\n", b.allocs_max);
    j.appendf("  \"map_load_ms\": %.1f,\n", s.map_load_ms);
    // Engine clock epoch: the first time_* call of the process (during engine init).
    j.appendf("  \"startup_to_first_map_frame_s\": %.3f,\n", s.first_map_frame_s);
    j.appendf("  \"lightstyle_steps\": %llu,\n", static_cast<unsigned long long>(ls.update_count));
    j.appendf("  \"lightstyle_work_frames\": %llu,\n", static_cast<unsigned long long>(ls.work_frames));
    j.appendf("  \"lightstyle_update_avg_ms\": %.4f,\n",
              ls.work_frames ? ls.total_update_ms / static_cast<f64>(ls.work_frames) : 0.0);
    j.appendf("  \"lightstyle_update_max_ms\": %.4f,\n", ls.max_update_ms);
    const f64 work = ls.work_frames ? static_cast<f64>(ls.work_frames) : 1.0;
    j.appendf("  \"lightstyle_composite_avg_ms\": %.4f,\n", ls.total_composite_ms / work);
    j.appendf("  \"lightstyle_luxels_avg\": %.0f,\n", static_cast<f64>(ls.total_luxels) / work);
    j.appendf("  \"lightstyle_upload_kb_avg\": %.1f,\n", static_cast<f64>(ls.total_upload_bytes) / work / 1024.0);
    j.appendf("  \"lightstyle_max_luxels_per_frame\": %u,\n", ls.max_luxels);
    j.appendf("  \"lightstyle_dynamic_luxels\": %u,\n", ls.dynamic_luxels);
    j.append("  \"mem_tags_mb\": {");
    bool first = true;
    for (u32 t = 0; t < kMemTagCount; ++t) {
        const MemStats ms = mem_stats(static_cast<MemTag>(t));
        if (ms.current <= 0) continue;
        j.appendf("%s\"%s\": %.2f", first ? "" : ", ", mem_tag_name(static_cast<MemTag>(t)),
                  static_cast<f64>(ms.current) / (1024.0 * 1024.0));
        first = false;
    }
    j.append("},\n");
    j.append("  \"cpu_ms_avg\": {");
    first = true;
    for (u32 i = 0; i < b.counter_count; ++i) {
        const f64 avg = b.counters[i].sum_ms * inv;
        if (avg < 0.0005) continue;
        j.appendf("%s\"%s\": %.4f", first ? "" : ", ", b.counters[i].counter->name(), avg);
        first = false;
    }
    j.append("}\n}\n");

    char rel[128];
    str_format(rel, sizeof(rel), "benchmarks/%s.json", s.map_name.c_str());
    if (Status st = fs_write_user(rel, j.c_str(), j.size()); !st) {
        log_warn("benchmark_world: cannot write %s: %s", rel, st.error().message);
    } else {
        char real[kFsMaxRealPath];
        log_info("benchmark_world: wrote %s", fs_user_path(rel, real, sizeof(real)) ? real : rel);
    }
    log_info("benchmark_world %s: %u frames in %.2f s: avg %.1f fps, median %.3f ms, 1%% low %.1f fps, p99 %.3f ms, "
             "max %.3f ms; world tris %.0f, batches %.1f, leafs %.1f; mem %.1f MB tracked, %.1f MB peak RSS",
             s.map_name.c_str(), n, seconds, avg_fps, median, p1_low, p99, max_ms, b.tris * inv, b.batches * inv,
             b.leafs * inv, mem_mb, rss_mb);
    log_info("%s", j.c_str());
    mem_free(b.frame_ms);
    b.frame_ms = nullptr;
    if (b.from_cmdline) s.quit = true;
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void cmd_map(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: map <name>   (maps/<name>.gbsp)");
        if (vs().map.loaded()) log_info("current map: %s", vs().map_name.c_str());
        return;
    }
    load_map(args.argv(1));
}

void cmd_disconnect(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (vs().bench.active) bench_finish();
    unload_map();
}

void cmd_viewpos(const CmdArgs& args) {
    GRIM_UNUSED(args);
    const ViewerState& s = vs();
    log_info("viewpos: %.1f %.1f %.1f %.1f %.1f  (leaf %d, contents 0x%x)", static_cast<f64>(s.origin.x),
             static_cast<f64>(s.origin.y), static_cast<f64>(s.origin.z), static_cast<f64>(s.angles.pitch),
             static_cast<f64>(s.angles.yaw), world_camera_leaf(), world_camera_contents());
}

void cmd_setviewpos(const CmdArgs& args) {
    ViewerState& s = vs();
    if (args.argc() < 4) {
        log_info("usage: setviewpos x y z [pitch yaw]");
        return;
    }
    f32 v[5] = {s.origin.x, s.origin.y, s.origin.z, s.angles.pitch, s.angles.yaw};
    for (u32 i = 0; i < 5 && i + 1 < args.argc(); ++i) {
        if (!parse_f32(args.argv(i + 1), &v[i])) {
            log_warn("setviewpos: '%s' is not a number", args.argv(i + 1));
            return;
        }
    }
    s.origin = Vec3(v[0], v[1], v[2]);
    s.angles = Angles(clamp(v[3], -89.0f, 89.0f), v[4], 0.0f);
}

void cmd_testdlight(const CmdArgs& args) {
    ViewerState& s = vs();
    if (args.argc() >= 2 && str_iequal(args.argv(1), "clear")) {
        s.test_light_count = 0;
        log_info("testdlight: cleared");
        return;
    }
    if (s.test_light_count >= kMaxTestLights) {
        log_warn("testdlight: %u lights already (testdlight clear)", kMaxTestLights);
        return;
    }
    DynamicLight l;
    l.color = Vec3(1.0f, 0.55f, 0.2f);
    l.radius = 300.0f;
    f32 v[4] = {l.color.x, l.color.y, l.color.z, l.radius};
    for (u32 i = 0; i < 4 && i + 1 < args.argc(); ++i) parse_f32(args.argv(i + 1), &v[i]);
    l.color = Vec3(v[0], v[1], v[2]);
    l.radius = clamp(v[3], 1.0f, 8192.0f);
    l.origin = s.origin + angles_forward(s.angles) * 64.0f;
    s.test_lights[s.test_light_count++] = l;
    log_info("testdlight %u: (%.0f %.0f %.0f) colour %.2f %.2f %.2f radius %.0f", s.test_light_count,
             static_cast<f64>(l.origin.x), static_cast<f64>(l.origin.y), static_cast<f64>(l.origin.z),
             static_cast<f64>(l.color.x), static_cast<f64>(l.color.y), static_cast<f64>(l.color.z),
             static_cast<f64>(l.radius));
}

void cmd_lightstyle_time(const CmdArgs& args) {
    ViewerState& s = vs();
    if (args.argc() < 2) {
        log_info("lightstyle_time %.2f (%s)", s.style_time, s.fixed_style_time >= 0.0 ? "fixed" : "live");
        return;
    }
    f32 t = -1.0f;
    parse_f32(args.argv(1), &t);
    s.fixed_style_time = t;
}

void cmd_lightstyle(const CmdArgs& args) {
    u32 style = 0;
    if (args.argc() < 2 || !parse_u32(args.argv(1), &style) || style >= kMaxLightStyles) {
        log_info("usage: lightstyle <0..%u> [pattern a..z]", kMaxLightStyles - 1);
        return;
    }
    if (args.argc() >= 3) render_set_lightstyle(style, args.argv(2));
    const std::string_view p = render_lightstyle_pattern(style);
    log_info("lightstyle %u \"%.*s\" (value now %.3f)", style, static_cast<int>(p.size()), p.data(),
             static_cast<f64>(render_lightstyle_value(style)));
}

// Brush entity test (movers are the game's job): model_offset <n> x y z [yaw] [hide]
void cmd_model_offset(const CmdArgs& args) {
    u32 model = 0;
    if (args.argc() < 5 || !parse_u32(args.argv(1), &model) || model == 0) {
        log_info("usage: model_offset <model 1..> <x> <y> <z> [yaw] [hide]");
        return;
    }
    f32 v[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (u32 i = 0; i < 4 && i + 2 < args.argc(); ++i) parse_f32(args.argv(i + 2), &v[i]);
    world_set_model_transform(model, Vec3(v[0], v[1], v[2]), v[3]);
    world_set_model_visible(model, !(args.argc() >= 7 && str_iequal(args.argv(6), "hide")));
}

void cmd_benchmark(const CmdArgs& args) {
    f32 seconds = 30.0f;
    if (args.argc() >= 2) parse_f32(args.argv(1), &seconds);
    bench_start(seconds);
}

// Movement buttons (only registered when nobody else owns the names).
void bt_fwd_down(const CmdArgs&) { vs().fwd = true; }
void bt_fwd_up(const CmdArgs&) { vs().fwd = false; }
void bt_back_down(const CmdArgs&) { vs().back = true; }
void bt_back_up(const CmdArgs&) { vs().back = false; }
void bt_left_down(const CmdArgs&) { vs().left = true; }
void bt_left_up(const CmdArgs&) { vs().left = false; }
void bt_right_down(const CmdArgs&) { vs().right = true; }
void bt_right_up(const CmdArgs&) { vs().right = false; }
void bt_up_down(const CmdArgs&) { vs().up = true; }
void bt_up_up(const CmdArgs&) { vs().up = false; }
void bt_down_down(const CmdArgs&) { vs().down = true; }
void bt_down_up(const CmdArgs&) { vs().down = false; }
void bt_walk_down(const CmdArgs&) { vs().walk = true; }
void bt_walk_up(const CmdArgs&) { vs().walk = false; }

struct ButtonCmd {
    const char* name;
    CmdFn fn;
};
constexpr ButtonCmd kButtons[] = {
    {"+forward", bt_fwd_down},     {"-forward", bt_fwd_up},     {"+back", bt_back_down},
    {"-back", bt_back_up},         {"+moveleft", bt_left_down}, {"-moveleft", bt_left_up},
    {"+moveright", bt_right_down}, {"-moveright", bt_right_up}, {"+jump", bt_up_down},
    {"-jump", bt_up_up},           {"+duck", bt_down_down},     {"-duck", bt_down_up},
    {"+walk", bt_walk_down},       {"-walk", bt_walk_up},
};

void draw_hud(i32 width, i32 height, f64 smoothed_ms) {
    ViewerState& s = vs();
    GRIM_UNUSED(height);
    if (!cl_drawhud.b()) return;
    draw2d_set_canvas_native();
    const f32 lh = font_line_height(s.font, 1.0f);
    char line[256];
    if (s.bench.active) {
        str_format(line, sizeof(line), "^3benchmark_world^7 %s  %.1f / %.0f s  %.2f ms  %.0f fps", s.map_name.c_str(),
                   s.bench.elapsed, s.bench.seconds, smoothed_ms, smoothed_ms > 0.0 ? 1000.0 / smoothed_ms : 0.0);
    } else {
        str_format(line, sizeof(line), "^8%s^7  %.0f %.0f %.0f  pitch %.0f yaw %.0f  |  %.2f ms  %.0f fps  |  r_speeds 1, ` console",
                   s.map_name.c_str(), static_cast<f64>(s.origin.x), static_cast<f64>(s.origin.y),
                   static_cast<f64>(s.origin.z), static_cast<f64>(s.angles.pitch), static_cast<f64>(s.angles.yaw),
                   smoothed_ms, smoothed_ms > 0.0 ? 1000.0 / smoothed_ms : 0.0);
    }
    const f32 w = font_text_width(s.font, line, 1.0f, TEXT_COLOR_CODES);
    draw2d_rect(4.0f, 4.0f, w + 12.0f, lh + 6.0f, rgba8(0, 0, 0, 150));
    draw2d_text(s.font, 10.0f, 7.0f, line, kRgbaWhite, 1.0f, TEXT_COLOR_CODES);
    GRIM_UNUSED(width);
}

}  // namespace

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------

void viewer_init(FontHandle hud_font) {
    ViewerState& s = vs();
    s.font = hud_font;
    static ConCommand map_cmd("map", cmd_map, "Loads a map: map <name> (maps/<name>.gbsp)");
    static ConCommand disconnect_cmd("disconnect", cmd_disconnect, "Unloads the current map");
    static ConCommand viewpos_cmd("viewpos", cmd_viewpos, "Prints the camera position and angles");
    static ConCommand setviewpos_cmd("setviewpos", cmd_setviewpos, "Moves the camera: setviewpos x y z [pitch yaw]");
    static ConCommand testdlight_cmd("testdlight", cmd_testdlight,
                                     "Adds a dynamic light in front of the camera: testdlight [r g b] [radius] | clear");
    static ConCommand styletime_cmd("lightstyle_time", cmd_lightstyle_time,
                                    "Freezes the light style clock at <seconds> (-1 = live)");
    static ConCommand lightstyle_cmd("lightstyle", cmd_lightstyle,
                                     "Shows or sets a light style pattern: lightstyle <n> [pattern]");
    static ConCommand model_cmd("model_offset", cmd_model_offset,
                                "Moves a brush entity: model_offset <n> <x> <y> <z> [yaw] [hide]");
    static ConCommand bench_cmd("benchmark_world", cmd_benchmark,
                                "Flies the benchmark path for [seconds] (30) and writes benchmarks/<map>.json");
    for (const ButtonCmd& b : kButtons) {
        if (!cmd_exists(b.name)) cmd_register(b.name, b.fn, "map viewer movement");
    }
    s.sensitivity = shared_cvar("sensitivity", "2");
    s.m_yaw = shared_cvar("m_yaw", "0.022");
    s.m_pitch = shared_cvar("m_pitch", "0.022");
    s.fov = shared_cvar("fov_desired", "90");
}

void viewer_shutdown() {
    ViewerState& s = vs();
    if (s.bench.frame_ms) {
        mem_free(s.bench.frame_ms);
        s.bench.frame_ms = nullptr;
    }
    s.bench.active = false;
    unload_map();
}

bool viewer_map_loaded() { return vs().map.loaded() && world_loaded(); }

void viewer_mouse_motion(f32 dx, f32 dy) {
    ViewerState& s = vs();
    if (!viewer_map_loaded() || s.bench.active) return;
    const f32 sens = cvar_or(s.sensitivity, 2.0f);
    s.angles.yaw -= dx * sens * cvar_or(s.m_yaw, 0.022f);
    s.angles.pitch = clamp(s.angles.pitch + dy * sens * cvar_or(s.m_pitch, 0.022f), -89.0f, 89.0f);
    s.angles.yaw = std::fmod(s.angles.yaw, 360.0f);
}

void viewer_frame(f32 dt, i32 width, i32 height, f64 smoothed_ms) {
    ViewerState& s = vs();
    if (!viewer_map_loaded() || width <= 0 || height <= 0) return;
    if (s.first_map_frame_s < 0.0) s.first_map_frame_s = time_seconds();

    if (s.bench.active) {
        if (s.bench.warmup == 0) s.bench.distance += static_cast<f64>(benchmark_speed.f()) * dt;
        bench_place_camera(s.bench);
    } else {
        // Free fly (noclip): forward follows the view pitch, strafing stays level.
        Vec3 fwd, right;
        angle_vectors(s.angles, &fwd, &right, nullptr);
        Vec3 move;
        if (s.fwd) move += fwd;
        if (s.back) move -= fwd;
        if (s.right) move += right;
        if (s.left) move -= right;
        if (s.up) move += Vec3(0.0f, 0.0f, 1.0f);
        if (s.down) move -= Vec3(0.0f, 0.0f, 1.0f);
        if (length_sq(move) > 0.0f) {
            const f32 speed = viewer_speed.f() * (s.walk ? 0.35f : 1.0f);
            s.origin += normalize(move) * (speed * dt);
        }
    }

    // Light style clock: frozen by lightstyle_time, else real time.
    s.style_time += dt;
    render_set_lightstyle_time(s.fixed_style_time >= 0.0 ? s.fixed_style_time : s.style_time);

    for (u32 i = 0; i < s.test_light_count; ++i) render_add_dlight(s.test_lights[i]);

    RenderView view;
    view.origin = s.origin;
    view.angles = s.angles;
    view.fov_x_deg = render_fov_x(cvar_or(s.fov, 90.0f), static_cast<f32>(width) / static_cast<f32>(height));
    render_set_view(view);
    draw_hud(width, height, smoothed_ms);
}

void viewer_end_frame(f64 frame_ms) {
    ViewerState& s = vs();
    Bench& b = s.bench;
    if (!b.active) return;
    if (b.warmup > 0) {
        --b.warmup;
        return;
    }
    if (b.frames < b.capacity) b.frame_ms[b.frames++] = frame_ms;
    b.elapsed += frame_ms / 1000.0;
    const WorldStats& ws = world_stats();
    b.tris += ws.triangles;
    b.batches += ws.batches;
    b.leafs += ws.visible_leafs;
    b.surfaces += ws.surfaces;
    const f64 frame_draws = static_cast<f64>(render_stats_last().draw_calls);
    const f64 frame_allocs = static_cast<f64>(mem_frame_alloc_count());
    b.draws += frame_draws;
    b.allocs += frame_allocs;
    if (static_cast<f64>(ws.triangles) > b.tris_max) b.tris_max = static_cast<f64>(ws.triangles);
    if (frame_draws > b.draws_max) b.draws_max = frame_draws;
    if (frame_allocs > b.allocs_max) b.allocs_max = frame_allocs;
    if (ws.draw_all) ++b.solid_frames;
    const usize mem_now = mem_total_current();
    if (mem_now > b.mem_peak) b.mem_peak = mem_now;
    for (u32 i = 0; i < b.counter_count; ++i) b.counters[i].sum_ms += b.counters[i].counter->last_ms();
    if (b.elapsed >= b.seconds || b.frames >= b.capacity) bench_finish();
}

bool viewer_quit_requested() { return vs().quit; }

void viewer_queue_cmdline_benchmark(const char* map, f32 seconds) {
    if (!map || !map[0]) return;
    vs().bench.from_cmdline = true;
    char text[192];
    str_format(text, sizeof(text), "map %s\nbenchmark_world %.1f\n", map, static_cast<f64>(seconds));
    cbuf_add_text(text, CmdSource::CommandLine);
}

}  // namespace app

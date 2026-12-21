// modelview scene (see mv_scene.h).
#include "apps/modelview/mv_scene.h"

#include <cmath>
#include <cstring>

#include "engine/anim/anim.h"
#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/collision/collision.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/rng.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/beam.h"
#include "engine/render/debug_draw.h"
#include "engine/render/draw2d.h"
#include "engine/render/font.h"
#include "engine/render/fx.h"
#include "engine/render/glow.h"
#include "engine/render/lights.h"
#include "engine/render/model.h"
#include "engine/render/particle.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/sprite.h"
#include "engine/render/texture.h"
#include "engine/render/world.h"

namespace mv {
namespace {

using namespace grim;

constexpr u32 kMaxModels = 128;
constexpr u32 kMaxLoops = 32;
constexpr u32 kMaxProjectiles = 32;
constexpr u32 kMaxGlows = 64;
constexpr u32 kMaxStaticLights = 8;

Cvar mv_speed("mv_speed", "320", CVAR_ARCHIVE, "modelview camera speed (units/s)", 10.0f, 4000.0f);
Cvar mv_hud("mv_hud", "1", CVAR_NONE, "modelview: draw the help/status text", 0.0f, 1.0f);
Cvar mv_grid("mv_grid", "1", CVAR_NONE, "modelview: draw the ground grid when no map is loaded", 0.0f, 1.0f);
Cvar mv_mouselook("mv_mouselook", "0", CVAR_ARCHIVE, "modelview: 1 = mouse look without holding MOUSE2", 0.0f, 1.0f);
Cvar mv_fov("mv_fov", "90", CVAR_ARCHIVE, "modelview: horizontal FOV at 4:3 (Hor+)", 10.0f, 150.0f);

struct ViewModel {
    ModelHandle handle;
    i32 clip = -1;
    f32 time = 0.0f;
    bool one_shot = false;  // play `clip` once, then return to idle
    bool mirror = false;
};

struct MvModel {
    ModelHandle handle;
    Vec3 origin;
    f32 yaw = 0.0f;
    f32 scale = 1.0f;
    i32 clip = -1;  // -1 = bind pose
    f32 time = 0.0f;
    Vec4 team;
    Vec3 rim;
    i32 lod = -1;
    u32 flags = MODEL_NONE;
};

struct FxLoop {
    FxId fx = kFxNone;
    FxSpawnParams params;
    f32 interval = 1.0f;
    f32 timer = 0.0f;
};

struct Projectile {
    FxHandle fx;
    Vec3 pos;
    Vec3 vel;
    f32 life = 0.0f;
    FxId impact = kFxNone;
    bool used = false;
};

struct EnvGlow {
    Vec3 origin;
    GlowDesc desc;
};

struct State {
    RenderView view;
    Vec3 origin = Vec3(-160.0f, 0.0f, 56.0f);
    Angles angles = Angles(8.0f, 0.0f, 0.0f);
    bool looking = false;
    MvModel models[kMaxModels];
    u32 model_count = 0;
    ViewModel vm;
    Vec4 team;  // applied to new models
    Vec3 rim;   // applied to new models (with rim_on)
    bool rim_on = false;
    i32 lod = -1;
    bool paused = false;
    f32 time_scale = 1.0f;
    FxLoop loops[kMaxLoops];
    u32 loop_count = 0;
    Projectile projectiles[kMaxProjectiles];
    EnvGlow glows[kMaxGlows];
    u32 glow_count = 0;
    DynamicLight lights[kMaxStaticLights];
    u32 light_count = 0;
    // Map
    BspMap map;
    CollisionWorld collision;
    EntityList entities;
    bool map_loaded = false;
    bool world_loaded = false;
    // Stress
    bool stress = false;
    Vec3 stress_center;
    Rng rng{0x51DEull, 3};
    f64 now = 0.0;
};

State& st() {
    static State s;
    return s;
}

// --- helpers ---------------------------------------------------------------

struct Hit {
    Vec3 pos;
    Vec3 normal;
    bool hit = false;
};

// Crosshair trace from the eye.
Hit crosshair(f32 max_dist = 4096.0f) {
    State& s = st();
    const Vec3 eye = s.origin;
    const Vec3 fwd = angles_forward(s.angles);
    Hit h;
    if (s.map_loaded) {
        const SceneTrace tr = render_scene_trace(eye, eye + fwd * max_dist);
        if (tr.hit) {
            h.pos = tr.end_pos;
            h.normal = tr.normal;
            h.hit = true;
            return h;
        }
    } else if (fwd.z < -0.05f) {
        const f32 t = -eye.z / fwd.z;
        if (t < max_dist) {
            h.pos = eye + fwd * t;
            h.normal = Vec3(0.0f, 0.0f, 1.0f);
            h.hit = true;
            return h;
        }
    }
    h.pos = eye + fwd * 256.0f;
    h.normal = -fwd;
    return h;
}

// Ground point in front of the camera for new models.
Vec3 spawn_point(f32 dist = 128.0f) {
    State& s = st();
    Vec3 fwd = angles_forward(Angles(0.0f, s.angles.yaw, 0.0f));
    Vec3 p = s.origin + fwd * dist;
    if (s.map_loaded) {
        const SceneTrace tr = render_scene_trace(p + Vec3(0, 0, 16), p - Vec3(0.0f, 0.0f, 512.0f));
        if (tr.hit) return tr.end_pos;
        return p;
    }
    p.z = 0.0f;
    return p;
}

Mat4 viewmodel_transform() {
    State& s = st();
    return model_transform(s.origin, s.angles);
}

// World-space staff tip (mapped into the main view, see model_viewmodel_to_world).
Vec3 staff_tip(bool mapped) {
    State& s = st();
    const Model* m = model_data(s.vm.handle);
    Vec3 local(24.0f, -8.0f, -6.0f);
    if (m) {
        const i32 at = m->find_attachment("focus_tip");
        if (at >= 0) {
            Pose pose;
            pose_set_bind(*m, pose);
            if (s.vm.clip >= 0) sample_anim(*m, static_cast<u32>(s.vm.clip), s.vm.time, !s.vm.one_shot, pose);
            Mat4 ms[kMaxBones];
            compute_model_space(*m, pose, std::span<Mat4>(ms, m->bone_count()));
            local = attachment_transform(*m, std::span<const Mat4>(ms, m->bone_count()), static_cast<u32>(at))
                        .translation_part();
        }
    }
    Mat4 t = viewmodel_transform();
    if (s.vm.mirror) t = t * Mat4::scale(Vec3(1.0f, -1.0f, 1.0f));
    const Vec3 p = transform_point(t, local);
    return mapped ? model_viewmodel_to_world(s.view, p, viewmodel_fov.f()) : p;
}

i32 find_clip(const Model* m, std::string_view name) {
    if (!m || name.empty() || name == "bind") return -1;
    i32 c = m->find_anim(name);
    if (c < 0) {
        i32 v = 0;
        if (parse_i32(name, &v) && v >= 0 && static_cast<u32>(v) < m->anim_count()) c = v;
    }
    return c;
}

// Named team colours for mv_team. modelview links no game code, so these
// repeat the game's two team colours (game/client/cl_team_colors.h, decision
// D-40); "ember" and "azure" are the old names, still passed by the
// character preview tool (tools/content_gen/preview.py) and smoke.py.
struct NamedColor {
    const char* name;
    Vec3 rgb;
};
constexpr Vec3 kCrimson = Vec3(0.60f, 0.08f, 0.10f);
constexpr Vec3 kSky = Vec3(0.55f, 0.78f, 0.98f);
constexpr NamedColor kTeamNames[] = {{"crimson", kCrimson}, {"sky", kSky}, {"ember", kCrimson}, {"azure", kSky}};

bool parse_rgb(const CmdArgs& a, u32 first, Vec3* out) {
    return parse_f32(a.argv(first), &out->x) && parse_f32(a.argv(first + 1), &out->y) &&
           parse_f32(a.argv(first + 2), &out->z);
}

bool parse_team(const CmdArgs& a, u32 first, Vec4* out) {
    const char* w = a.argv(first);
    for (const NamedColor& c : kTeamNames) {
        if (str_iequal(w, c.name)) {
            *out = Vec4(c.rgb, 1.0f);
            return true;
        }
    }
    if (str_iequal(w, "none") || !w[0]) {
        *out = Vec4();
        return true;
    }
    Vec3 rgb;
    if (!parse_rgb(a, first, &rgb)) return false;
    *out = Vec4(rgb, 1.0f);
    return true;
}

MvModel* add_model(std::string_view name, Vec3 origin, f32 yaw) {
    State& s = st();
    if (s.model_count >= kMaxModels) {
        log_warn("modelview: model limit (%u) reached", kMaxModels);
        return nullptr;
    }
    const ModelHandle h = model_get(name);
    if (!h.valid()) return nullptr;
    // Keep new models from overlapping existing ones: step to the right.
    Vec3 right;
    angle_vectors(Angles(0.0f, s.angles.yaw, 0.0f), nullptr, &right, nullptr);
    for (u32 tries = 0; tries < 32; ++tries) {
        bool free = true;
        for (u32 i = 0; i < s.model_count && free; ++i) free = length(s.models[i].origin - origin) > 40.0f;
        if (free) break;
        origin += right * 56.0f;
    }
    MvModel& m = s.models[s.model_count++];
    m = MvModel{};
    m.handle = h;
    m.origin = origin;
    m.yaw = yaw;
    m.team = s.team;
    m.rim = s.rim;
    if (s.rim_on) m.flags |= MODEL_MIN_LIGHT;
    m.lod = s.lod;
    const Model* md = model_data(h);
    if (md && md->anim_count() > 0) m.clip = md->find_anim("idle");
    if (str_starts_with(name, "props/") || str_starts_with(name, "models/props/")) m.flags |= MODEL_PROP;
    return &m;
}

void clear_all() {
    State& s = st();
    for (u32 i = 0; i < s.model_count; ++i) model_release(s.models[i].handle);
    s.model_count = 0;
    s.loop_count = 0;
    s.light_count = 0;
    for (Projectile& p : s.projectiles) p.used = false;
    fx_stop_all();
    s.stress = false;
}

void spawn_fx(FxId id, const FxSpawnParams& p) {
    if (id == kFxNone) return;
    fx_spawn(id, p);
}

FxSpawnParams params_at_crosshair() {
    State& s = st();
    const Hit h = crosshair();
    FxSpawnParams p;
    p.origin = h.pos + h.normal * 1.0f;
    p.normal = h.normal;
    p.direction = angles_forward(s.angles);
    p.end = h.pos;
    return p;
}

// --- commands ----------------------------------------------------------------

void cmd_model(const CmdArgs& a) {
    if (a.argc() < 2) {
        log_info("usage: mv_model <name> [count]   e.g. mv_model characters/blockout");
        return;
    }
    State& s = st();
    i32 count = 1;
    if (a.argc() > 2) parse_i32(a.argv(2), &count);
    count = clamp(count, 1, 64);
    const Vec3 base = spawn_point();
    const f32 yaw = s.angles.yaw + 180.0f;
    Vec3 right;
    angle_vectors(Angles(0.0f, s.angles.yaw, 0.0f), nullptr, &right, nullptr);
    for (i32 i = 0; i < count; ++i) {
        const f32 off = (static_cast<f32>(i) - static_cast<f32>(count - 1) * 0.5f) * 56.0f;
        add_model(a.argv(1), base + right * off, yaw);
    }
}

void cmd_anim(const CmdArgs& a) {
    State& s = st();
    if (s.model_count == 0) return;
    const bool all = a.argc() > 2 && str_iequal(a.argv(2), "all");
    const u32 first = all ? 0 : s.model_count - 1;
    for (u32 i = first; i < s.model_count; ++i) {
        MvModel& m = s.models[i];
        const Model* md = model_data(m.handle);
        m.clip = find_clip(md, a.argv(1));
        m.time = 0.0f;
        if (md && a.argc() > 1 && m.clip < 0 && !str_iequal(a.argv(1), "bind")) {
            log_warn("mv_anim: unknown clip '%s'", a.argv(1));
        }
    }
}

void cmd_time(const CmdArgs& a) {
    State& s = st();
    f32 t = 0.0f;
    if (!parse_f32(a.argv(1), &t)) {
        log_info("usage: mv_time <seconds>  (pauses animations at that time; mv_play resumes)");
        return;
    }
    for (u32 i = 0; i < s.model_count; ++i) s.models[i].time = t;
    s.paused = true;
}

void cmd_play(const CmdArgs& a) {
    GRIM_UNUSED(a);
    st().paused = false;
}

// A setting command changes new models; "all" or "last" as its last argument
// also changes the existing models from *begin on. False: no existing model.
bool existing_models(const CmdArgs& a, u32* begin) {
    const State& s = st();
    const char* last_arg = a.argv(a.argc() - 1);
    const bool all = str_iequal(last_arg, "all");
    if (s.model_count == 0 || (!all && !str_iequal(last_arg, "last"))) return false;
    *begin = all ? 0 : s.model_count - 1;
    return true;
}

void cmd_team(const CmdArgs& a) {
    State& s = st();
    Vec4 team;
    if (!parse_team(a, 1, &team)) {
        log_info("usage: mv_team crimson | sky | none | <r g b> [all|last]");
        return;
    }
    s.team = team;
    u32 begin = 0;
    if (!existing_models(a, &begin)) return;
    for (u32 i = begin; i < s.model_count; ++i) s.models[i].team = team;
}

// The game's character look (PREALPHA_PLAN §6): a rim light of this colour
// and the light floor (MODEL_MIN_LIGHT); "0 0 0" is the floor alone.
void cmd_rim(const CmdArgs& a) {
    State& s = st();
    Vec3 rim;
    const bool none = str_iequal(a.argv(1), "none");
    if (!none && !parse_rgb(a, 1, &rim)) {
        log_info("usage: mv_rim none | <r g b> [all|last]");
        return;
    }
    s.rim = none ? Vec3() : rim;
    s.rim_on = !none;
    u32 begin = 0;
    if (!existing_models(a, &begin)) return;
    for (u32 i = begin; i < s.model_count; ++i) {
        MvModel& m = s.models[i];
        m.rim = s.rim;
        m.flags = s.rim_on ? (m.flags | MODEL_MIN_LIGHT) : (m.flags & ~static_cast<u32>(MODEL_MIN_LIGHT));
    }
}

void cmd_lod(const CmdArgs& a) {
    State& s = st();
    i32 lod = -1;
    parse_i32(a.argv(1), &lod);
    s.lod = lod;
    u32 begin = 0;
    if (!existing_models(a, &begin)) return;
    for (u32 i = begin; i < s.model_count; ++i) s.models[i].lod = lod;
}

void cmd_fx(const CmdArgs& a) {
    const FxId id = fx_find(a.argv(1));
    if (id == kFxNone) {
        log_warn("mv_fx: unknown effect '%s'", a.argv(1));
        return;
    }
    FxSpawnParams p = params_at_crosshair();
    if (a.argc() > 2) parse_f32(a.argv(2), &p.scale);
    if (str_iequal(a.argv(1), "storm_bolt") || str_iequal(a.argv(1), "hex_bolt") ||
        str_iequal(a.argv(1), "arcane_bolt")) {
        p.origin = staff_tip(true);
        p.has_end = true;
    }
    spawn_fx(id, p);
}

void cmd_fx_loop(const CmdArgs& a) {
    State& s = st();
    const FxId id = fx_find(a.argv(1));
    if (id == kFxNone || s.loop_count >= kMaxLoops) {
        log_warn("usage: mv_fx_loop <effect> <interval seconds>");
        return;
    }
    FxLoop& l = s.loops[s.loop_count++];
    l.fx = id;
    l.params = params_at_crosshair();
    l.interval = 1.0f;
    parse_f32(a.argv(2), &l.interval);
    l.interval = clamp(l.interval, 0.02f, 60.0f);
    l.timer = 0.0f;
}

void cmd_beam(const CmdArgs& a) {
    State& s = st();
    FxId id = fx_find(a.argc() > 1 ? a.argv(1) : "storm_bolt");
    if (id == kFxNone || s.loop_count >= kMaxLoops) return;
    Vec3 fwd, right, up;
    angle_vectors(s.angles, &fwd, &right, &up);
    const Vec3 center = s.origin + fwd * 220.0f;
    FxLoop& l = s.loops[s.loop_count++];
    l.fx = id;
    l.params = FxSpawnParams{};
    l.params.origin = center - right * 170.0f + up * 20.0f;
    l.params.end = center + right * 170.0f - up * 20.0f;
    l.params.has_end = true;
    l.params.direction = right;
    l.interval = 0.1f;
    l.timer = 0.0f;
}

void cmd_viewmodel(const CmdArgs& a) {
    State& s = st();
    if (s.vm.handle.valid()) model_release(s.vm.handle);
    s.vm = ViewModel{};
    if (a.argc() < 2 || str_iequal(a.argv(1), "none")) return;
    s.vm.handle = model_get(a.argv(1));
    const Model* m = model_data(s.vm.handle);
    s.vm.clip = find_clip(m, a.argc() > 2 ? a.argv(2) : "idle");
    s.vm.mirror = str_iequal(a.argv(3), "left");
}

void cmd_vm_anim(const CmdArgs& a) {
    State& s = st();
    const Model* m = model_data(s.vm.handle);
    if (!m) return;
    s.vm.clip = find_clip(m, a.argv(1));
    s.vm.time = 0.0f;
    s.vm.one_shot = s.vm.clip >= 0 && !m->anim_loops(static_cast<u32>(s.vm.clip));
    if (a.argc() > 2) {
        parse_f32(a.argv(2), &s.vm.time);
        s.vm.one_shot = false;  // frozen pose for screenshots
        s.paused = true;
    }
}

void cmd_fireball(const CmdArgs& a) {
    GRIM_UNUSED(a);
    State& s = st();
    for (Projectile& p : s.projectiles) {
        if (p.used) continue;
        const Vec3 fwd = angles_forward(s.angles);
        p.pos = s.vm.handle.valid() ? staff_tip(true) : s.origin + fwd * 24.0f - Vec3(0.0f, 0.0f, 8.0f);
        p.vel = fwd * 1650.0f;
        p.life = 6.0f;
        p.impact = fx_find("explosion_fire");
        FxSpawnParams fp;
        fp.origin = p.pos;
        fp.direction = fwd;
        fp.velocity = p.vel;
        fp.flags = FX_SPAWN_OWNER;
        p.fx = fx_spawn(fx_find("fireball"), fp);
        p.used = p.fx.valid();
        if (s.vm.handle.valid()) {
            FxSpawnParams cp;
            cp.origin = staff_tip(false);
            cp.direction = fwd;
            cp.flags = FX_SPAWN_VIEWMODEL | FX_SPAWN_OWNER;
            fx_spawn(fx_find("fire_cast"), cp);
            const Model* m = model_data(s.vm.handle);
            if (m && m->find_anim("cast") >= 0) {
                s.vm.clip = m->find_anim("cast");
                s.vm.time = 0.0f;
                s.vm.one_shot = true;
            }
        }
        return;
    }
}

void cmd_storm(const CmdArgs& a) {
    GRIM_UNUSED(a);
    State& s = st();
    const Hit h = crosshair(8192.0f);
    const Vec3 fwd = angles_forward(s.angles);
    const Vec3 start = s.vm.handle.valid() ? staff_tip(true) : s.origin + fwd * 24.0f - Vec3(0.0f, 0.0f, 8.0f);
    FxSpawnParams b;
    b.origin = start;
    b.end = h.pos;
    b.has_end = true;
    b.direction = fwd;
    fx_spawn(fx_find("storm_bolt"), b);
    if (h.hit) {
        FxSpawnParams i;
        i.origin = h.pos + h.normal;
        i.normal = h.normal;
        i.direction = fwd;
        fx_spawn(fx_find("bolt_impact"), i);
    }
    if (s.vm.handle.valid()) {
        FxSpawnParams cp;
        cp.origin = staff_tip(false);
        cp.direction = fwd;
        cp.flags = FX_SPAWN_VIEWMODEL | FX_SPAWN_OWNER;
        fx_spawn(fx_find("storm_cast"), cp);
    }
}

void cmd_dlight(const CmdArgs& a) {
    State& s = st();
    if (s.light_count >= kMaxStaticLights) return;
    DynamicLight l;
    const Hit h = crosshair();
    l.origin = h.pos + h.normal * 24.0f;
    l.color = Vec3(1.0f, 0.6f, 0.3f);
    l.radius = 256.0f;
    f32 v = 0.0f;
    if (parse_f32(a.argv(1), &v)) l.color.x = v;
    if (parse_f32(a.argv(2), &v)) l.color.y = v;
    if (parse_f32(a.argv(3), &v)) l.color.z = v;
    if (parse_f32(a.argv(4), &v)) l.radius = v;
    s.lights[s.light_count++] = l;
}

void cmd_props(const CmdArgs& a) {
    GRIM_UNUSED(a);
    State& s = st();
    const Vec3 base = spawn_point(160.0f);
    Vec3 right;
    angle_vectors(Angles(0.0f, s.angles.yaw, 0.0f), nullptr, &right, nullptr);
    for (i32 i = -2; i <= 2; ++i) {
        MvModel* m = add_model("props/crate", base + right * (static_cast<f32>(i) * 48.0f),
                               s.angles.yaw + static_cast<f32>(i) * 17.0f);
        GRIM_UNUSED(m);
    }
    add_model("props/torch", base + right * -150.0f + Vec3(0, 0, 48.0f), s.angles.yaw + 180.0f);
    add_model("props/torch", base + right * 150.0f + Vec3(0, 0, 48.0f), s.angles.yaw + 180.0f);
}

void cmd_clear_cmd(const CmdArgs& a) {
    GRIM_UNUSED(a);
    clear_all();
}

void cmd_setpos(const CmdArgs& a) {
    State& s = st();
    f32 x = 0, y = 0, z = 0;
    if (!parse_f32(a.argv(1), &x) || !parse_f32(a.argv(2), &y) || !parse_f32(a.argv(3), &z)) {
        log_info("usage: setpos x y z");
        return;
    }
    s.origin = Vec3(x, y, z);
}

void cmd_setang(const CmdArgs& a) {
    State& s = st();
    f32 p = 0, y = 0, r = 0;
    parse_f32(a.argv(1), &p);
    parse_f32(a.argv(2), &y);
    parse_f32(a.argv(3), &r);
    s.angles = Angles(clamp(p, -89.0f, 89.0f), y, r);
}

void cmd_getpos(const CmdArgs& a) {
    GRIM_UNUSED(a);
    const State& s = st();
    log_info("setpos %.1f %.1f %.1f; setang %.1f %.1f %.1f", s.origin.x, s.origin.y, s.origin.z, s.angles.pitch,
             s.angles.yaw, s.angles.roll);
}

void cmd_debug(const CmdArgs& a) {
    GRIM_UNUSED(a);
    const State& s = st();
    scene_print_stats();
    for (u32 i = 0; i < s.glow_count; ++i) {
        const Vec3 o = s.glows[i].origin;
        log_info("env_glow %u at %.0f %.0f %.0f visible %d", i, o.x, o.y, o.z,
                 render_scene_visible(s.origin, o) ? 1 : 0);
    }
    for (u32 i = 0; i < s.model_count; ++i) {
        const MvModel& m = s.models[i];
        log_info("model %u: %s clip %d time %.3f lod %d team %.2f %.2f %.2f %.0f origin %.0f %.0f %.0f", i,
                 model_name(m.handle), m.clip, m.time, m.lod, m.team.x, m.team.y, m.team.z, m.team.w, m.origin.x,
                 m.origin.y, m.origin.z);
        const Model* md = model_data(m.handle);
        if (!md || !md->skinned()) continue;
        Pose pose;
        pose_set_bind(*md, pose);
        if (m.clip >= 0) sample_anim(*md, static_cast<u32>(m.clip), m.time, true, pose);
        Mat4 ms[kMaxBones];
        SkinMatrix sk[kMaxBones];
        compute_model_space(*md, pose, std::span<Mat4>(ms, md->bone_count()));
        compute_skin_matrices(*md, std::span<const Mat4>(ms, md->bone_count()),
                              std::span<SkinMatrix>(sk, md->bone_count()));
        const u32 b = md->bone_count() > 6 ? 6 : 0;
        log_info("  bone %u (%s): %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", b, md->bone_name(b),
                 sk[b].m[0], sk[b].m[1], sk[b].m[2], sk[b].m[3], sk[b].m[4], sk[b].m[5], sk[b].m[6], sk[b].m[7],
                 sk[b].m[8], sk[b].m[9], sk[b].m[10], sk[b].m[11]);
    }
}

void cmd_stress(const CmdArgs& a) {
    GRIM_UNUSED(a);
    scene_setup_stress();
}

ConCommand mv_model_cmd("mv_model", cmd_model, "mv_model <name> [count]: spawns models in front of the camera");
ConCommand mv_anim_cmd("mv_anim", cmd_anim, "mv_anim <clip|index|bind> [all]: animation of the last (or all) models");
ConCommand mv_time_cmd("mv_time", cmd_time, "mv_time <t>: freezes every animation at time t");
ConCommand mv_play_cmd("mv_play", cmd_play, "Resumes animations");
ConCommand mv_team_cmd("mv_team", cmd_team,
                       "mv_team crimson|sky|none|<r g b> [all|last]: team colour of new (and all / the last) models");
ConCommand mv_rim_cmd("mv_rim", cmd_rim,
                      "mv_rim none|<r g b> [all|last]: rim light and light floor of new (and all / the last) models");
ConCommand mv_lod_cmd("mv_lod", cmd_lod,
                      "mv_lod <n|-1> [all|last]: LOD of new (and all / the last) models (-1 = automatic)");
ConCommand mv_fx_cmd("mv_fx", cmd_fx, "mv_fx <effect> [scale]: spawns an effect at the crosshair");
ConCommand mv_fx_loop_cmd("mv_fx_loop", cmd_fx_loop, "mv_fx_loop <effect> <interval>: respawns an effect");
ConCommand mv_beam_cmd("mv_beam", cmd_beam, "mv_beam [effect]: lightning from left to right in front of the camera");
ConCommand mv_viewmodel_cmd("mv_viewmodel", cmd_viewmodel,
                            "mv_viewmodel <name|none> [clip] [left]: first-person model");
ConCommand mv_vm_anim_cmd("mv_vm_anim", cmd_vm_anim, "mv_vm_anim <clip> [t]: viewmodel clip (t freezes)");
ConCommand mv_fireball_cmd("mv_fireball", cmd_fireball, "Casts a Fireball (projectile + explosion on impact)");
ConCommand mv_storm_cmd("mv_storm", cmd_storm, "Casts a Stormcaller bolt at the crosshair");
ConCommand mv_dlight_cmd("mv_dlight", cmd_dlight, "mv_dlight [r g b radius]: static light at the crosshair");
ConCommand mv_props_cmd("mv_props", cmd_props, "Spawns crates and torches (instanced props)");
ConCommand mv_clear_cmd("mv_clear", cmd_clear_cmd, "Removes every model, effect and loop");
ConCommand mv_debug_cmd("mv_debug", cmd_debug, "Prints the modelview models");
ConCommand mv_stress_cmd("mv_stress", cmd_stress, "Builds the -bench stress scene");
ConCommand setpos_cmd("setpos", cmd_setpos, "setpos x y z: camera position");
ConCommand setang_cmd("setang", cmd_setang, "setang pitch yaw roll: camera angles");
ConCommand getpos_cmd("getpos", cmd_getpos, "Prints the camera position and angles");

// --- per-frame ----------------------------------------------------------------

void move_camera(f32 dt) {
    State& s = st();
    Vec3 fwd, right, up;
    angle_vectors(s.angles, &fwd, &right, &up);
    Vec3 wish;
    if (key_is_down(key_from_char('w'))) wish += fwd;
    if (key_is_down(key_from_char('s'))) wish -= fwd;
    if (key_is_down(key_from_char('d'))) wish += right;
    if (key_is_down(key_from_char('a'))) wish -= right;
    if (key_is_down(KEY_SPACE)) wish += Vec3(0.0f, 0.0f, 1.0f);
    if (key_is_down(key_from_char('c')) || key_is_down(KEY_CTRL)) wish -= Vec3(0.0f, 0.0f, 1.0f);
    const f32 speed = mv_speed.f() * (key_is_down(KEY_SHIFT) ? 3.0f : 1.0f);
    s.origin += normalize(wish) * (speed * dt);
}

void update_projectiles(f32 dt) {
    State& s = st();
    for (Projectile& p : s.projectiles) {
        if (!p.used) continue;
        p.life -= dt;
        const Vec3 next = p.pos + p.vel * dt;
        SceneTrace tr;
        if (s.map_loaded) {
            tr = render_scene_trace(p.pos, next);
        } else if (next.z < 0.0f && p.pos.z >= 0.0f) {
            tr.hit = true;
            tr.fraction = p.pos.z / (p.pos.z - next.z);
            tr.end_pos = lerp(p.pos, next, tr.fraction);
            tr.normal = Vec3(0.0f, 0.0f, 1.0f);
        }
        if (tr.hit || p.life <= 0.0f) {
            fx_stop(p.fx, false);
            if (tr.hit) {
                FxSpawnParams ip;
                ip.origin = tr.end_pos + tr.normal * 2.0f;
                ip.normal = tr.normal;
                ip.direction = normalize(p.vel);
                spawn_fx(p.impact, ip);
            }
            p.used = false;
            continue;
        }
        p.pos = next;
        fx_set_motion(p.fx, p.pos, p.vel, p.vel);
    }
}

void stress_particles() {
    State& s = st();
    const SpriteId spark = sprite_find("spark");
    const SpriteId smoke = sprite_find("smoke_puff");
    const ParticlePoolStats ps = particle_pool_stats();
    // Keep about 4000 particles alive: top up every frame.
    i32 want = 4000 - static_cast<i32>(ps.alive);
    if (want > 400) want = 400;
    for (i32 i = 0; i < want; ++i) {
        ParticleSpawn p;
        const f32 a = s.rng.range_f32(0.0f, kTwoPi);
        const f32 r = s.rng.range_f32(0.0f, 300.0f);
        p.origin = s.stress_center + Vec3(std::cos(a) * r, std::sin(a) * r, s.rng.range_f32(0.0f, 40.0f));
        p.sort_origin = s.stress_center;
        p.velocity =
            Vec3(s.rng.range_f32(-60.0f, 60.0f), s.rng.range_f32(-60.0f, 60.0f), s.rng.range_f32(80.0f, 260.0f));
        p.life = s.rng.range_f32(1.0f, 2.5f);
        p.gravity = 0.3f;
        const bool puff = (i & 7) == 0;
        p.sprite = puff ? smoke : spark;
        p.frame = puff ? static_cast<u16>(s.rng.next_below(4)) : 0;
        p.size_start = puff ? 24.0f : 4.0f;
        p.size_end = puff ? 48.0f : 2.0f;
        p.color_start = puff ? Vec4(0.5f, 0.5f, 0.5f, 0.5f) : Vec4(1.0f, 0.7f, 0.3f, 1.0f);
        p.color_end = Vec4(p.color_start.x, p.color_start.y, p.color_start.z, 0.0f);
        particle_spawn(p);
    }
}

void draw_hud() {
    if (!mv_hud.b()) return;
    State& s = st();
    const FontHandle font = font_builtin();
    const SceneStats& ss = render_scene_stats();
    char line[256];
    draw2d_set_canvas_native();
    str_format(line, sizeof(line),
               "modelview  pos %.0f %.0f %.0f  ang %.0f %.0f  models %u  fx %u  particles %u  decals %u", s.origin.x,
               s.origin.y, s.origin.z, s.angles.pitch, s.angles.yaw, s.model_count, fx_active_count(),
               ss.particles_alive, ss.decals);
    draw2d_text(font, 8.0f, 8.0f, line, rgba8(230, 230, 200), 1.0f, TEXT_SHADOW);
    draw2d_text(font, 8.0f, 8.0f + font_line_height(font, 1.0f),
                "` console  WASD/SPACE/C move  MOUSE2 look  F fireball  G storm  mv_model/mv_fx/mv_beam/mv_viewmodel",
                rgba8(170, 170, 170), 1.0f, TEXT_SHADOW);
}

}  // namespace

// ---------------------------------------------------------------------------

bool scene_init(const char* map_name) {
    State& s = st();
    if (map_name && map_name[0]) {
        char path[160];
        str_format(path, sizeof(path), "maps/%s.gbsp", map_name);
        Result<Blob> blob = fs_read(path, MemTag::Temp);
        if (!blob) {
            log_error("modelview: %s", blob.error().message);
            return false;
        }
        if (Status st_load =
                s.map.load(Span<const u8>(blob.value().data(), blob.value().size()), MemTag::Map, map_name);
            !st_load) {
            log_error("modelview: %s", st_load.error().message);
            return false;
        }
        CollisionData cd;
        cd.planes = s.map.planes();
        cd.brushes = s.map.brushes();
        cd.sides = s.map.brush_sides();
        cd.models = s.map.models();
        if (Status st_col = s.collision.build(cd, MemTag::Map); !st_col) {
            log_warn("modelview: collision: %s", st_col.error().message);
        }
        s.map_loaded = true;
        render_scene_set_map(&s.map, s.collision.built() ? &s.collision : nullptr);
        if (Status st_world = world_load(s.map); !st_world) {
            log_warn("modelview: world renderer: %s (models and effects only)", st_world.error().message);
        } else {
            s.world_loaded = true;
        }
        if (s.entities.parse(s.map.entities_text())) {
            bool placed = false;
            for (u32 i = 0; i < s.entities.count(); ++i) {
                const std::string_view cls = s.entities.classname(i);
                if (!placed && cls == "info_player_start") {
                    s.origin = s.entities.value_vec3(i, "origin") + Vec3(0.0f, 0.0f, 56.0f);
                    s.angles = Angles(0.0f, s.entities.value_f32(i, "angle", 0.0f), 0.0f);
                    placed = true;
                }
                if (cls == "env_glow" && s.glow_count < kMaxGlows) {
                    EnvGlow& g = s.glows[s.glow_count++];
                    g.origin = s.entities.value_vec3(i, "origin");
                    std::string_view spr = s.entities.value(i, "model");
                    if (str_starts_with(spr, "sprites/")) spr.remove_prefix(8);
                    g.desc.id = glow_make_id(i, 0x6C0u);
                    g.desc.origin = g.origin;
                    g.desc.sprite = sprite_find(spr.empty() ? std::string_view("glow_soft") : spr);
                    const Vec3 c = s.entities.value_vec3(i, "rendercolor", Vec3(255.0f, 255.0f, 255.0f)) / 255.0f;
                    g.desc.color = Vec4(c, s.entities.value_f32(i, "renderamt", 200.0f) / 255.0f);
                    const SpriteDef* sd = sprite_def(g.desc.sprite);
                    g.desc.size =
                        (sd ? static_cast<f32>(sd->frame_width) : 64.0f) * s.entities.value_f32(i, "scale", 1.0f);
                    g.desc.fade_distance = s.entities.value_f32(i, "fade_distance", 2048.0f);
                    g.desc.min_pixels = 2.0f;
                }
            }
        }
        log_info("modelview: map %s loaded (%u faces, %s, %u env_glow)", map_name,
                 static_cast<u32>(s.map.faces().size()), s.world_loaded ? "world renderer" : "no world renderer",
                 s.glow_count);
    }
    return true;
}

void scene_shutdown() {
    State& s = st();
    clear_all();
    if (s.vm.handle.valid()) model_release(s.vm.handle);
    s.vm = ViewModel{};
    render_scene_set_map(nullptr, nullptr);
    if (s.world_loaded) world_unload();
    s.world_loaded = false;
    s.collision.clear();
    s.map.unload();
    s.map_loaded = false;
}

void scene_handle_event(const Event& e) {
    State& s = st();
    switch (e.type) {
        case EventType::KeyDown:
            if (e.repeat) break;
            if (e.key == KEY_MOUSE2) {
                s.looking = true;
                set_relative_mouse(true);
            } else if (e.key == key_from_char('f')) {
                cbuf_add_text("mv_fireball\n", CmdSource::Console);
            } else if (e.key == key_from_char('g')) {
                cbuf_add_text("mv_storm\n", CmdSource::Console);
            } else if (e.key == key_from_char('p')) {
                s.paused = !s.paused;
            }
            break;
        case EventType::KeyUp:
            if (e.key == KEY_MOUSE2 && !mv_mouselook.b()) {
                s.looking = false;
                set_relative_mouse(false);
            }
            break;
        case EventType::MouseMotion:
            if (s.looking || mv_mouselook.b()) {
                s.angles.yaw -= e.dx * 0.044f;
                s.angles.pitch = clamp(s.angles.pitch + e.dy * 0.044f, -89.0f, 89.0f);
            }
            break;
        default: break;
    }
}

void scene_frame(f32 dt, f64 now) {
    State& s = st();
    s.now = now;
    move_camera(dt);
    // View.
    RenderView& v = s.view;
    v.origin = s.origin;
    v.angles = s.angles;
    const f32 aspect =
        render_height() > 0 ? static_cast<f32>(render_width()) / static_cast<f32>(render_height()) : 1.0f;
    v.fov_x_deg = render_fov_x(mv_fov.f(), aspect);
    render_view_compute(&v, render_width(), render_height(), render_depth_zero_to_one());
    render_set_view(v);
    const f32 adt = s.paused ? 0.0f : dt * s.time_scale;

    // Static lights.
    for (u32 i = 0; i < s.light_count; ++i) render_add_dlight(s.lights[i]);

    // Models.
    SkinMatrix skin[kMaxBones];
    Mat4 model_space[kMaxBones];
    Pose pose;
    for (u32 i = 0; i < s.model_count; ++i) {
        MvModel& m = s.models[i];
        const Model* md = model_data(m.handle);
        if (!md) continue;
        m.time += adt;
        ModelInstance inst;
        inst.model = m.handle;
        inst.transform = model_transform(m.origin, Angles(0.0f, m.yaw, 0.0f), m.scale);
        inst.team_color = m.team;
        inst.rim_color = m.rim;
        inst.force_lod = m.lod;
        inst.flags = m.flags;
        if (md->skinned()) {
            pose_set_bind(*md, pose);
            if (m.clip >= 0)
                sample_anim(*md, static_cast<u32>(m.clip), m.time, md->anim_loops(static_cast<u32>(m.clip)), pose);
            compute_model_space(*md, pose, std::span<Mat4>(model_space, md->bone_count()));
            compute_skin_matrices(*md, std::span<const Mat4>(model_space, md->bone_count()),
                                  std::span<SkinMatrix>(skin, md->bone_count()));
            inst.skin = skin;
            inst.skin_count = md->bone_count();
        }
        render_add_model(inst);
    }

    // Viewmodel.
    if (s.vm.handle.valid()) {
        const Model* md = model_data(s.vm.handle);
        if (md) {
            s.vm.time += adt;
            if (s.vm.one_shot && s.vm.clip >= 0 && s.vm.time >= md->anim_duration(static_cast<u32>(s.vm.clip))) {
                s.vm.clip = md->find_anim("idle");
                s.vm.time = 0.0f;
                s.vm.one_shot = false;
            }
            ModelInstance inst;
            inst.model = s.vm.handle;
            inst.transform = viewmodel_transform();
            inst.flags = MODEL_VIEWMODEL | (s.vm.mirror ? MODEL_MIRROR : 0u);
            if (md->skinned()) {
                pose_set_bind(*md, pose);
                if (s.vm.clip >= 0) {
                    sample_anim(*md, static_cast<u32>(s.vm.clip), s.vm.time,
                                md->anim_loops(static_cast<u32>(s.vm.clip)), pose);
                }
                compute_model_space(*md, pose, std::span<Mat4>(model_space, md->bone_count()));
                compute_skin_matrices(*md, std::span<const Mat4>(model_space, md->bone_count()),
                                      std::span<SkinMatrix>(skin, md->bone_count()));
                inst.skin = skin;
                inst.skin_count = md->bone_count();
            }
            render_add_model(inst);
        }
    }

    // Effect loops and projectiles.
    for (u32 i = 0; i < s.loop_count; ++i) {
        FxLoop& l = s.loops[i];
        l.timer -= dt;
        if (l.timer <= 0.0f) {
            l.timer += l.interval;
            if (l.timer < 0.0f) l.timer = l.interval;
            fx_spawn(l.fx, l.params);
        }
    }
    update_projectiles(dt);
    if (s.stress) stress_particles();

    // Map glows (env_glow).
    for (u32 i = 0; i < s.glow_count; ++i) glow_add(s.glows[i].desc);

    fx_update(dt, v);

    if (!s.map_loaded && mv_grid.b()) {
        debug_grid(Vec3(0.0f, 0.0f, 0.0f), 512.0f, 32.0f, rgba8(70, 75, 85));
        debug_axes(Vec3(0.0f, 0.0f, 0.1f), 48.0f);
    }
    draw_hud();
}

void scene_setup_stress() {
    State& s = st();
    clear_all();
    s.stress = true;
    // 32 skinned characters in an 8 x 4 block in front of the camera.
    Vec3 fwd, right;
    angle_vectors(Angles(0.0f, s.angles.yaw, 0.0f), &fwd, &right, nullptr);
    const Vec3 base = spawn_point(200.0f);
    s.stress_center = base + fwd * 160.0f;
    for (u32 i = 0; i < 32; ++i) {
        const f32 x = static_cast<f32>(i % 8) - 3.5f;
        const u32 row = i / 8;
        const f32 y = static_cast<f32>(row);
        MvModel* m =
            add_model("characters/blockout", base + right * (x * 64.0f) + fwd * (y * 80.0f), s.angles.yaw + 180.0f);
        if (!m) break;
        const Model* md = model_data(m->handle);
        m->clip = md ? md->find_anim(i % 3 == 0 ? "run" : (i % 3 == 1 ? "walk" : "idle")) : -1;
        m->time = static_cast<f32>(i) * 0.13f;
        m->team = Vec4((i & 1) ? kCrimson : kSky, 1.0f);
    }
    // 20 lightning beams above them.
    const FxId bolt = fx_find("storm_bolt");
    for (u32 i = 0; i < 20 && s.loop_count < kMaxLoops; ++i) {
        FxLoop& l = s.loops[s.loop_count++];
        l.fx = bolt;
        l.params = FxSpawnParams{};
        const f32 x = static_cast<f32>(i) - 9.5f;
        l.params.origin = base + right * (x * 28.0f) + Vec3(0.0f, 0.0f, 160.0f);
        l.params.end = base + right * (x * 28.0f) + fwd * 300.0f + Vec3(0.0f, 0.0f, 100.0f);
        l.params.has_end = true;
        l.interval = 0.1f;
        l.timer = static_cast<f32>(i) * 0.005f;
    }
    log_info("modelview: stress scene: %u models, %u beam loops, particle fountain of ~4000", s.model_count,
             s.loop_count);
}

void scene_print_stats() {
    const SceneStats& ss = render_scene_stats();
    const RenderStats& rs = render_stats_last();
    log_info(
        "stats: draws %u tris %u | models %u (draws %u, tris %u, props %u, culled %u) | particles %u alive %u | "
        "beams %u trails %u decals %u glows %u fx %u shadows %u | fx quads %u batches %u | dlights %u",
        rs.draw_calls, rs.triangles, ss.models, ss.model_draws, ss.model_tris, ss.props, ss.culled, ss.particles,
        ss.particles_alive, ss.beams, ss.trails, ss.decals, ss.glows, ss.effects, ss.shadows, ss.quads, ss.batches,
        rs.dlights);
}

}  // namespace mv

// Debug views of the simulation (see cl_debug.h).
#include "game/client/cl_debug.h"

#include "engine/collision/collision.h"
#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/nav/nav_mesh.h"
#include "engine/render/debug_draw.h"
#include "engine/render/draw2d.h"
#include "engine/render/font.h"
#include "game/client/cl_demo.h"
#include "game/server/bot_director.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_main.h"
#include "game/server/sv_spell.h"

namespace game {
namespace {

using grim::Bounds;
using grim::rgba8;
using grim::Rgba8;

constexpr f32 kNavRange = 1500.0f;  // the mesh of a whole map is more lines than debug_draw takes
constexpr u32 kShotTicks = 128;     // shots stay for two seconds
constexpr f32 kPickRange = 4096.0f;

constexpr struct {
    std::string_view name;
    u32 bit;
} kViews[] = {{"hitboxes", kDebugHitboxes}, {"lagcomp", kDebugLagcomp}, {"shots", kDebugShots},
              {"triggers", kDebugTriggers}, {"navmesh", kDebugNavmesh}, {"bots", kDebugBots},
              {"entity", kDebugEntity}};

grim::Cvar cl_debug("cl_debug", "", grim::CVAR_CHEAT,
                    "Debug views in local games and demos: hitboxes lagcomp shots triggers navmesh bots entity");

struct DebugState {
    u32 views = 0;
    grim::FixedString<1024> text;  // of the entity view; "" when nothing is under the crosshair
};

DebugState& dbg() {
    static DebugState s;
    return s;
}

struct CvarHook {
    CvarHook() {
        cl_debug.set_on_change([](grim::Cvar& cvar) {
            std::string_view unknown;
            dbg().views = debug_views_of(cvar.view(), &unknown);
            if (!unknown.empty()) {
                grim::log_warn("cl_debug: unknown view '%.*s' (hitboxes lagcomp shots triggers navmesh bots entity)",
                               static_cast<int>(unknown.size()), unknown.data());
            }
        });
    }
};
CvarHook g_cvar_hook;

// The simulation this process runs, nullptr on a remote server.
const GameWorld* local_world() { return demo_active() ? demo_world() : sv_world(); }

void draw_obb(const grim::Obb& b, Rgba8 color) {
    Vec3 corner[8];
    for (u32 i = 0; i < 8; ++i) {
        corner[i] = b.center + b.axes[0] * ((i & 1u) ? b.half_extents.x : -b.half_extents.x) +
                    b.axes[1] * ((i & 2u) ? b.half_extents.y : -b.half_extents.y) +
                    b.axes[2] * ((i & 4u) ? b.half_extents.z : -b.half_extents.z);
    }
    for (u32 i = 0; i < 8; ++i) {
        for (u32 axis = 1; axis < 8; axis <<= 1) {
            if (!(i & axis)) grim::debug_line(corner[i], corner[i | axis], color, grim::DEBUG_NO_DEPTH);
        }
    }
}

void draw_boxes(const CharacterHitboxSet& set, Rgba8 color) {
    for (u32 i = 0; i < set.count; ++i) draw_obb(set.boxes[i], color);
}

void draw_hitboxes(const GameWorld& w, const SpellWorld& sw, u32 own_entity) {
    CharacterHitboxSet set;
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        if (i != own_entity && ServerSpellTraceWorld::live_boxes(w, *sw.hitboxes, i, set)) {
            draw_boxes(set, rgba8(255, 80, 80));
        }
    }
}

void draw_lagcomp(const GameWorld& w, const SpellWorld& sw) {
    const ShotTrace* shot = sw.shots.newest();
    if (!shot || !shot->rewound) return;
    CharacterHitboxSet set;
    LagCompRecord rec;
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        const u32 handle = w.entities().live(i) ? w.entities().handle_of(i).value : 0u;
        if (i == shot->caster || !sw.history.sample(i, handle, shot->seen_time, &rec) || !rec.alive) continue;
        sw.hitboxes->place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, set);
        draw_boxes(set, rgba8(90, 160, 255));
    }
}

void draw_shots(const GameWorld& w, const SpellWorld& sw) {
    sw.shots.for_each([&](const ShotTrace& s) {
        if (w.tick() - s.tick > kShotTicks) return;
        grim::debug_line(s.from, s.to, rgba8(255, 230, 90), grim::DEBUG_NO_DEPTH);
        grim::debug_cross(s.to, 4.0f, rgba8(255, 255, 255), grim::DEBUG_NO_DEPTH);
    });
}

void draw_triggers(const GameWorld& w) {
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        const TriggerComponent* t = w.triggers().get(i);
        if (!t) continue;
        const Rgba8 color = !t->enabled ? rgba8(120, 120, 120) : t->site ? rgba8(200, 90, 255) : rgba8(90, 255, 140);
        grim::debug_box(w.entities().at(i).abs_bounds(), color);
    }
}

void draw_navmesh(const GameWorld& w, Vec3 eye) {
    const grim::NavMesh& nav = w.nav();
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        if (!nav.poly_usable(i) || grim::distance_sq(nav.poly_center(i), eye) > kNavRange * kNavRange) continue;
        Vec3 corners[grim::NavMesh::kMaxPolyCorners];
        const u32 n = nav.poly_corners(i, corners);
        for (u32 k = 0; k < n; ++k) grim::debug_line(corners[k], corners[(k + 1) % n], rgba8(60, 200, 220));
    }
}

void draw_bots(const GameWorld& w) {
    const BotDirector* bots = demo_active() ? nullptr : sv_bot_director();
    if (!bots) return;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !p->bot || !p->alive) continue;
        const SunderBot& bot = bots->bot(slot);
        Vec3 from = p->pm.origin;
        for (const Vec3& corner : bot.path()) {
            grim::debug_line(from, corner, rgba8(255, 170, 60), grim::DEBUG_NO_DEPTH);
            from = corner;
        }
        grim::debug_cross(bot.goal_pos(), 16.0f, rgba8(255, 90, 60), grim::DEBUG_NO_DEPTH);
    }
}

// The entity whose bounds the line of sight meets first, 0 for none.
u32 entity_under_crosshair(const GameWorld& w, u32 own_entity, Vec3 eye, Vec3 forward) {
    u32 best = 0;
    f32 best_distance = kPickRange;
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        if (!w.entities().live(i) || i == own_entity) continue;
        const EntityCore& e = w.entities().at(i);
        // Points in space (sounds, lights) have no size of their own.
        Bounds b = e.abs_bounds();
        if (e.brush_model < 0 && b.size().x < 8.0f) b = Bounds::from_center_extents(e.origin, Vec3(8.0f, 8.0f, 8.0f));
        f32 distance = 0.0f;
        Vec3 normal;
        if (!grim::ray_vs_aabb(eye, forward, best_distance, b.mins, b.maxs, &distance, &normal)) continue;
        if (distance <= 0.0f) continue;  // the eye is inside: a zone the player stands in
        best = i;
        best_distance = distance;
    }
    return best;
}

void describe_entity(const GameWorld& w, u32 index, grim::TextBuilder& out) {
    const EntityCore& e = w.entities().at(index);
    out.appendf("^3%u %s^7 (%s) team %u spawned at tick %u\n", index, e.classname, entity_type_name(e.type), e.team,
                e.spawn_tick);
    out.appendf("origin %.1f %.1f %.1f  velocity %.1f %.1f %.1f  yaw %.1f\n", static_cast<f64>(e.origin.x),
                static_cast<f64>(e.origin.y), static_cast<f64>(e.origin.z), static_cast<f64>(e.velocity.x),
                static_cast<f64>(e.velocity.y), static_cast<f64>(e.velocity.z), static_cast<f64>(e.angles.yaw));
    out.appendf("flags %04x  effects %04x  mode %04x  model %u  brush %d\n", e.flags, e.effect_bits, e.mode_bits,
                e.model_id, e.brush_model);
    if (const PlayerComponent* p = w.players().get(index)) {
        out.appendf("%s  health %.1f  ward %.1f  gold %u\n", p->name.c_str(), static_cast<f64>(p->health),
                    static_cast<f64>(p->ward), p->gold);
        const BotDirector* bots = demo_active() ? nullptr : sv_bot_director();
        if (bots && p->bot) {
            char line[256];
            bots->bot(p->slot).describe(line, sizeof(line));
            out.appendf("%s\n", line);
        }
    }
    if (const TriggerComponent* t = w.triggers().get(index)) {
        out.appendf("trigger kind %u  %s\n", static_cast<u32>(t->kind), t->enabled ? "on" : "off");
    }
}

}  // namespace

u32 debug_views_of(std::string_view text, std::string_view* unknown) {
    u32 views = 0;
    while (!text.empty()) {
        const grim::usize end = text.find_first_of(" ,");
        const std::string_view word = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        if (word.empty()) continue;
        u32 bit = 0;
        for (const auto& v : kViews) {
            if (grim::str_iequal(v.name, word)) bit = v.bit;
        }
        if (!bit && unknown->empty()) *unknown = word;
        views |= bit;
    }
    return views;
}

void debug_draw_views(const ClientFrame& frame, const grim::RenderView& view) {
    DebugState& s = dbg();
    s.text.clear();
    const GameWorld* w = s.views ? local_world() : nullptr;
    if (!w || !w->loaded()) return;
    const SpellWorld* sw = sv_spell_world(*w);
    if (sw && (s.views & kDebugHitboxes)) draw_hitboxes(*w, *sw, frame.first_person ? frame.own_entity : 0u);
    if (sw && (s.views & kDebugLagcomp)) draw_lagcomp(*w, *sw);
    if (sw && (s.views & kDebugShots)) draw_shots(*w, *sw);
    if (s.views & kDebugTriggers) draw_triggers(*w);
    if (s.views & kDebugNavmesh) draw_navmesh(*w, view.origin);
    if (s.views & kDebugBots) draw_bots(*w);
    if (s.views & kDebugEntity) {
        const u32 index = entity_under_crosshair(*w, frame.first_person ? frame.own_entity : 0u, view.origin,
                                                 grim::angles_forward(view.angles));
        if (!index) return;
        grim::debug_box(w->entities().at(index).abs_bounds(), rgba8(255, 255, 255), grim::DEBUG_NO_DEPTH);
        grim::TextBuilder out(grim::MemTag::Temp);
        describe_entity(*w, index, out);
        s.text.assign(out.view());
    }
}

void debug_draw_text() {
    std::string_view rest = dbg().text.view();
    const grim::FontHandle font = grim::font_builtin();
    f32 y = grim::draw2d_canvas_size().y * 0.55f;
    while (!rest.empty()) {
        const grim::usize end = rest.find('\n');
        grim::draw2d_text(font, 16.0f, y, rest.substr(0, end), grim::kRgbaWhite, 1.0f,
                          grim::TEXT_COLOR_CODES | grim::TEXT_SHADOW);
        y += grim::font_line_height(font);
        rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
    }
}

}  // namespace game

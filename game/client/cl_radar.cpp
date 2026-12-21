// The radar of HUD v1 (PROJECT_PLAN 13.1; MVP M3; see cl_local.h): a square
// in the top-left corner, centred on the viewed player and turned with the
// view (forward is up). It shows what the player's side knows:
//
//   * the Nexus outlines (func_nexus brush bounds from the map's entities),
//   * living teammates (team colour), the seed carrier ringed for the Covenant,
//   * enemies only while spotted by the viewer's side (EntityState::mode_bits,
//     sunder_run_spotting on the server),
//   * the dropped Rift Seed (the Covenant always, the Wardens when spotted),
//   * the planted Rift (everyone, after the announcement).
//
// The outlines are parsed once per map; nothing allocates per frame.
#include <cmath>

#include "engine/bsp/entity_list.h"
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "game/client/cl_local.h"
#include "game/client/cl_team_colors.h"

namespace game {

namespace {

using grim::Rgba8;
using grim::rgba8;
using grim::Vec2;
using grim::Vec3;

constexpr f32 kRadarRange = 1800.0f;  // world units from the centre to the edge
constexpr u32 kMaxNexus = 8;

struct NexusOutline {
    grim::Bounds box;
    char site = 'A';
};

struct RadarState {
    const grim::BspMap* map = nullptr;
    NexusOutline nexus[kMaxNexus];
    u32 nexus_count = 0;
};

RadarState& rs() {
    static RadarState s;
    return s;
}

void load_outlines(const grim::BspMap& map) {
    RadarState& s = rs();
    s.map = &map;
    s.nexus_count = 0;
    grim::EntityList ents;
    if (!ents.parse(map.entities_text(), grim::MemTag::Temp).ok()) return;
    ents.for_each_class("func_nexus", [&](u32 i) {
        const std::string_view model = ents.value(i, "model");
        if (s.nexus_count >= kMaxNexus || model.size() < 2 || model[0] != '*') return;
        u32 index = 0;
        for (char c : model.substr(1)) index = index * 10u + static_cast<u32>(c >= '0' && c <= '9' ? c - '0' : 0);
        if (index == 0 || index >= map.model_count()) return;
        const std::string_view site = ents.value(i, "site");
        s.nexus[s.nexus_count++] =
            NexusOutline{map.model_bounds(index), (!site.empty() && (site[0] | 0x20) == 'b') ? 'B' : 'A'};
    });
}

// World position -> radar canvas position (forward is up).
struct RadarFrame {
    Vec3 centre;
    Vec2 forward;
    Vec2 right;
    f32 cx = 0.0f, cy = 0.0f, half = 0.0f, scale = 0.0f;

    Vec2 to_radar(Vec3 p) const {
        const f32 dx = p.x - centre.x;
        const f32 dy = p.y - centre.y;
        return Vec2(cx + (dx * right.x + dy * right.y) * scale, cy - (dx * forward.x + dy * forward.y) * scale);
    }
    bool inside(Vec2 r) const { return std::fabs(r.x - cx) <= half && std::fabs(r.y - cy) <= half; }
};

void dot(const RadarFrame& rf, Vec3 p, f32 size, Rgba8 c) {
    const Vec2 r = rf.to_radar(p);
    if (!rf.inside(r)) return;
    grim::draw2d_rect(r.x - size * 0.5f, r.y - size * 0.5f, size, size, c);
}

void ring(const RadarFrame& rf, Vec3 p, f32 size, Rgba8 c) {
    const Vec2 r = rf.to_radar(p);
    if (!rf.inside(r)) return;
    grim::draw2d_rect_outline(r.x - size * 0.5f, r.y - size * 0.5f, size, size, 1.0f, c);
}

void draw_outline(const RadarFrame& rf, const NexusOutline& n) {
    const Vec3 a = n.box.mins;
    const Vec3 b = n.box.maxs;
    const Vec2 p[4] = {rf.to_radar(Vec3(a.x, a.y, 0)), rf.to_radar(Vec3(b.x, a.y, 0)), rf.to_radar(Vec3(b.x, b.y, 0)),
                       rf.to_radar(Vec3(a.x, b.y, 0))};
    const Rgba8 c = rgba8(255, 210, 120, 200);
    for (u32 i = 0; i < 4; ++i) grim::draw2d_line(p[i].x, p[i].y, p[(i + 1) % 4].x, p[(i + 1) % 4].y, 1.0f, c);
    const Vec2 mid = rf.to_radar((a + b) * 0.5f);
    if (rf.inside(mid)) {
        const char label[2] = {n.site, '\0'};
        hud_text_center(hud_font_ui(), mid.x, mid.y - 4.0f, label, c);
    }
}

bool is_seed(const ClientFrame& f, u16 item_plus_one) {
    return item_plus_one && f.items && item_plus_one - 1u < f.items->count() &&
           f.items->at(item_plus_one - 1u).slot == ItemSlot::Objective;
}

void draw_entities(const RadarFrame& rf, const ClientFrame& f, u8 team) {
    const u16 spotted = mode_bit_spotted_by(team);
    const Rgba8 seed_color = rgba8(220, 120, 255);
    for (const EntityState& es : f.entities) {
        const EntityType type = static_cast<EntityType>(es.type);
        if (type == EntityType::Player) {
            if (es.number == f.own_entity || es.team == kTeamNone || (es.effect_bits & (kEfDead | kEfHidden))) continue;
            if (es.team == team) {
                dot(rf, es.origin, es.number == f.spectated ? 5.0f : 4.0f, team_ui_color(es.team));
                if ((es.mode_bits & kMbSeedCarrier) && team == kTeamCovenant) ring(rf, es.origin, 8.0f, seed_color);
            } else if (es.mode_bits & mode_bit_marked_by(team)) {
                // A Hex Mark of our team: seen through walls (MVP M8).
                dot(rf, es.origin, 4.0f, rgba8(150, 255, 110));
            } else if (es.mode_bits & spotted) {
                // In the enemy's own team colour: a red enemy dot would look like a crimson team-mate.
                dot(rf, es.origin, 4.0f, team_ui_color(es.team));
            }
        } else if (type == EntityType::DroppedItem && is_seed(f, es.held_item)) {
            if (team == kTeamCovenant || (es.mode_bits & spotted)) dot(rf, es.origin, 5.0f, seed_color);
        } else if (type == EntityType::Minion && !(es.effect_bits & kEfDead)) {
            if (es.team == team || (es.mode_bits & spotted)) dot(rf, es.origin, 3.0f, rgba8(150, 220, 110));
        } else if (type == EntityType::RiftSeed) {
            dot(rf, es.origin, 6.0f, seed_color);
            ring(rf, es.origin, 10.0f, rgba8(255, 255, 255, 200));
        }
    }
}

}  // namespace

void radar_reset() { rs() = RadarState{}; }

void radar_draw(const ClientFrame& frame, f32 x, f32 y, f32 size) {
    if (!frame.map || !frame.has_player) return;
    RadarState& s = rs();
    if (s.map != frame.map) load_outlines(*frame.map);
    RadarFrame rf;
    rf.centre = frame.spectated ? frame.spectate_origin : frame.player_origin;
    const f32 yaw = grim::deg_to_rad(frame.spectated ? frame.spectate_angles.yaw : frame.view_angles.yaw);
    rf.forward = Vec2(std::cos(yaw), std::sin(yaw));
    rf.right = Vec2(std::sin(yaw), -std::cos(yaw));
    rf.half = size * 0.5f;
    rf.cx = x + rf.half;
    rf.cy = y + rf.half;
    rf.scale = rf.half / kRadarRange;
    grim::draw2d_rect(x, y, size, size, rgba8(10, 14, 18, 150));
    grim::draw2d_rect_outline(x, y, size, size, 1.0f, rgba8(200, 200, 200, 120));
    grim::draw2d_set_scissor(x, y, size, size);
    for (u32 i = 0; i < s.nexus_count; ++i) draw_outline(rf, s.nexus[i]);
    // The viewer's side: a spectator sees with their own team.
    draw_entities(rf, frame, frame.player.team);
    grim::draw2d_clear_scissor();
    // The viewer: a small arrow pointing up.
    const Rgba8 me = rgba8(255, 255, 255);
    grim::draw2d_line(rf.cx, rf.cy - 4.0f, rf.cx - 3.0f, rf.cy + 3.0f, 1.0f, me);
    grim::draw2d_line(rf.cx, rf.cy - 4.0f, rf.cx + 3.0f, rf.cy + 3.0f, 1.0f, me);
}

}  // namespace game

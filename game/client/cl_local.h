// Internal interfaces between the game client's files (cl_main.cpp,
// cl_view.cpp, cl_hud.cpp, cl_demo.cpp). Not used outside game/client.
//
// A ClientFrame is what one rendered frame shows, independent of where it
// came from: the NetClient (live game, listen or remote) or a demo playback
// world (playdemo / timedemo). The presentation code (cl_view.cpp) only reads
// ClientFrames, so live play and demos draw through the same path.
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/core/containers.h"
#include "engine/core/math.h"
#include "engine/render/font.h"
#include "engine/render/view.h"
#include "game/shared/config_strings.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/items.h"

namespace game {

struct ClientFrame {
    const grim::BspMap* map = nullptr;
    const ConfigStrings* cs = nullptr;
    const ItemTable* items = nullptr;        // item display names / viewmodels (may be null)
    grim::Span<const EntityState> entities;  // interpolated, own player excluded
    u32 own_entity = 0;                      // the viewed player's entity index (0 = none)
    bool has_player = false;                 // `player` is valid
    PlayerState player;                      // predicted (live) or exact (demo) state
    grim::Vec3 player_origin;                // render origin (interpolated / smoothed)
    f32 view_height = kEyeOffsetStand;
    grim::Angles view_angles;  // the viewed player's view
    grim::Vec3 player_velocity;
    grim::Span<const GameEvent> events;  // events due this frame (tick order)
    f64 server_time = 0.0;               // seconds of world time being shown
    u32 server_tick = 0;
    bool first_person = true;  // draw the viewmodel (not in the free camera)
};

// ---- cl_view.cpp: presentation ------------------------------------------------------------------

void view_init();
void view_shutdown();
// Forgets every per-entity presentation state (map change, demo start/stop).
void view_reset();
// Builds the RenderView for the frame (player eye or free camera).
grim::RenderView view_compute(const ClientFrame& frame, bool free_camera, i32 width, i32 height);
// Plays the frame's events (sounds, effects, lights, decals) and updates the
// HUD feedback (damage, kills). Call once per frame, before view_draw_scene.
void view_play_events(const ClientFrame& frame, const grim::RenderView& view);
// Records the entity models, brush mover transforms, projectile effects and
// the viewmodel; advances effects (fx_update) and the audio listener.
void view_draw_scene(const ClientFrame& frame, const grim::RenderView& view, f32 dt);

// ---- cl_hud.cpp: 2D -----------------------------------------------------------------------------

struct HudNet {
    bool show = false;  // net_graph > 0 and the frame comes from a NetClient
    u32 level = 0;
    f32 ping_ms = 0.0f, jitter_ms = 0.0f, loss_in = 0.0f, loss_out = 0.0f, choke = 0.0f;
    f32 in_rate = 0.0f, out_rate = 0.0f;
    u32 snapshot_bytes = 0;
    u64 prediction_errors = 0;
    f32 last_error = 0.0f;
    f32 server_ms = 0.0f;
    f32 lead_ticks = 0.0f;
    f32 interp_ms = 0.0f;
    bool extrapolating = false;
};

void hud_init(grim::FontHandle ui_font, grim::FontHandle hud_font);
void hud_reset();
// Feedback from events (cl_view.cpp).
void hud_damage_taken(f32 damage, grim::Vec3 direction, bool ward_hit, bool ward_broke);
void hud_hit_confirmed(bool headshot, bool killed);
void hud_kill_message(std::string_view killer, std::string_view victim, std::string_view weapon, bool headshot);
void hud_center_message(std::string_view text, f32 seconds);
// Draws the HUD of `frame` (nothing when cl_drawhud is 0).
void hud_draw(const ClientFrame& frame, const HudNet& net, i32 width, i32 height, f64 smoothed_ms, f32 dt,
              std::string_view status_line);

// Player name of a slot from the config strings ("" when empty).
std::string_view cl_player_name(const ConfigStrings& cs, u32 slot);

// ---- cl_main.cpp: map binding ------------------------------------------------------------------

class GameWorld;

// cl_demo.cpp calls this before it frees a playback world: when the world
// renderer, the scene or the free camera show that world's map, they are
// unbound now (not at the next frame), so nothing reads the freed map and a
// new world at the same address is bound afresh.
void cl_demo_world_released(const GameWorld& world);

}  // namespace game

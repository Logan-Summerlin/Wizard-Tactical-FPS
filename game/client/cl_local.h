// Internal interfaces between the game client's files (cl_main.cpp,
// cl_view.cpp, cl_hud.cpp, cl_hud_sunder.cpp, cl_radar.cpp, cl_buymenu.cpp,
// cl_crosshair.cpp, cl_defs.cpp, cl_demo.cpp; the menus have cl_menu.h).
// Not used outside game/client and its tests.
//
// A ClientFrame is what one rendered frame shows, independent of where it
// came from: the NetClient (live game, listen or remote) or a demo playback
// world (playdemo / timedemo). The presentation code (cl_view.cpp) only reads
// ClientFrames, so live play and demos draw through the same path.
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/core/containers.h"
#include "engine/core/math.h"
#include "engine/net/net_types.h"
#include "engine/platform/keys.h"
#include "engine/render/draw2d.h"
#include "engine/render/font.h"
#include "engine/render/view.h"
#include "game/shared/archetypes.h"
#include "game/shared/config_strings.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/items.h"
#include "game/shared/spell_defs.h"
#include "game/shared/sunder.h"

namespace game {

// Return a diagnostic on failure. Remember the original hostname on success.
const char* cl_resolve_server(std::string_view host, grim::NetAddress& address);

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
    // Dead in Sunder: the camera follows a living teammate in first person
    // (spectated = their entity index, 0 = none; cl_main.cpp chooses).
    u32 spectated = 0;
    grim::Vec3 spectate_origin;  // the teammate's eye
    grim::Angles spectate_angles;
    // The map's collision (live frames; nullptr for demos): the client's previews (the Barrier's ghost).
    const grim::CollisionWorld* collision = nullptr;
};

// The frame's rules module is Sunder (kCsMode "sunder").
bool cl_frame_sunder(const ClientFrame& frame);
// The Sunder HUD state of the frame (kCsModeState); false outside Sunder or when malformed.
bool cl_frame_sunder_hud(const ClientFrame& frame, SunderHud* out);

// ---- cl_defs.cpp: definitions the client reads itself -------------------------------------------

// The spell definitions of `items` (defs/items.gdf through the VFS, else the
// built-in ones), loaded on first use and again when the item table changes:
// zoom levels, buy menu checks. Never null.
const SpellTable& cl_spells(const ItemTable& items);
// The archetype definitions (defs/archetypes.gdf, else built in), loaded on first use. Never null.
const ArchetypeTable& cl_archetypes();
void cl_defs_shutdown();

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
// 0..1: how far the last drawn view is inside a fog cloud (the HUD covers the screen with fog).
f32 view_fog_cover();

// ---- cl_music.cpp: music and the objective's map-wide sounds -----------------------------------

// Once per frame: `frame` is the drawn frame, nullptr when no world is loaded (the menu theme).
void music_update(const ClientFrame* frame);
void music_shutdown();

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
// Drawing helpers shared by the HUD and menu files (canvas units, shadowed
// text with colour codes; `scale` multiplies the font's size).
grim::FontHandle hud_font_ui();
grim::FontHandle hud_font_big();
void hud_text(grim::FontHandle font, f32 x, f32 y, std::string_view text, grim::Rgba8 color, f32 scale = 1.0f);
void hud_text_right(grim::FontHandle font, f32 right, f32 y, std::string_view text, grim::Rgba8 color,
                    f32 scale = 1.0f);
void hud_text_center(grim::FontHandle font, f32 cx, f32 y, std::string_view text, grim::Rgba8 color, f32 scale = 1.0f);
void hud_bar(f32 x, f32 y, f32 w, f32 h, f32 frac, grim::Rgba8 fill);
grim::Rgba8 hud_team_color(u8 team);
void hud_reset();
// Feedback from events (cl_view.cpp).
void hud_damage_taken(f32 damage, grim::Vec3 direction, bool ward_hit, bool ward_broke);
void hud_hit_confirmed(bool headshot, bool killed);
// Kill feed line: names in their team colours, the weapon as a small icon (ItemSlot class and initials).
struct KillFeedEntry {
    std::string_view killer;
    std::string_view victim;
    std::string_view weapon;
    u8 killer_team = 0;
    u8 victim_team = 0;
    ItemSlot weapon_slot = ItemSlot::None;
    bool headshot = false;
};
void hud_kill_message(const KillFeedEntry& entry);
void hud_center_message(std::string_view text, f32 seconds);
// Draws the HUD of `frame` (nothing when cl_drawhud is 0).
void hud_draw(const ClientFrame& frame, const HudNet& net, i32 width, i32 height, f64 smoothed_ms, f32 dt,
              std::string_view status_line);

// Player name of a slot from the config strings ("" when empty).
std::string_view cl_player_name(const ConfigStrings& cs, u32 slot);
// Field `index` of a player config string ("name\team\flags[\kills\deaths\assists\gold\mvps\alive]"):
// 0 = name, 1 = team, ... ("" when missing).
std::string_view cl_player_field(const ConfigStrings& cs, u32 slot, u32 index);
u8 cl_player_team(const ConfigStrings& cs, u32 slot);
// A numeric field of a player config string (the leading digits; 0 when missing).
u32 cl_player_field_u32(const ConfigStrings& cs, u32 slot, u32 index);

// ---- cl_crosshair.cpp: the crosshair (cl_crosshair_* cvars) ------------------------------------

inline constexpr u8 kCrosshairCross = 0;
inline constexpr u8 kCrosshairCrossDot = 1;
inline constexpr u8 kCrosshairDot = 2;
inline constexpr u8 kCrosshairT = 3;  // no top arm

struct Crosshair {
    u8 style = kCrosshairCross;
    f32 size = 4.0f;  // arm length, canvas units
    f32 gap = 2.0f;   // from the centre to the arms
    f32 thickness = 1.0f;
    grim::Rgba8 color = grim::rgba8(120, 255, 140, 230);
    bool outline = false;
};
// The crosshair the cvars describe now.
Crosshair crosshair_from_cvars();
// "r g b" or "r g b a" (0..255 each; alpha defaults to 230); false when malformed.
bool crosshair_parse_color(std::string_view text, grim::Rgba8* out);
// Draws `c` centred on (cx, cy), canvas units.
void crosshair_draw(const Crosshair& c, f32 cx, f32 cy);

// ---- cl_hud_archetype.cpp: archetypes (MVP M8) ----------------------------------------------------
// The archetype (ArchetypeTable id + 1, 0 none) and signature charges of player `slot` from
// kCsArchetypes; false while archetypes are off or the string is malformed.
bool cl_archetype_state(const ConfigStrings& cs, u32 slot, u8* archetype, u8* charges);
// Sends the player's pick (cl_archetype) once per gamestate with archetypes on.
void archetype_frame(const ClientFrame& frame);
void hud_archetype_event(const ClientFrame& frame, const GameEvent& e);
void hud_archetype_draw(const ClientFrame& frame, f32 cw, f32 ch, f32 dt);

// ---- cl_hud_sunder.cpp: HUD v1 of Sunder (PROJECT_PLAN 13.1) ------------------------------------

// GameEventType::Mode events (messages, sounds, gold and banner feedback).
void hud_sunder_event(const ClientFrame& frame, const GameEvent& e);
// The mode HUD: score and timers, gold, item slots, channel bars, banners,
// spectating, the radar and the scoreboard (Tab). On the 640x360 canvas.
void hud_sunder_draw(const ClientFrame& frame, const SunderHud& hud, f32 cw, f32 ch, f32 dt);
void hud_sunder_reset();
// The scoreboard (Tab), also outside Sunder.
void hud_scoreboard_draw(const ClientFrame& frame, const SunderHud* hud, f32 cw, f32 ch);

// ---- cl_radar.cpp -------------------------------------------------------------------------------

// Forgets the map's Nexus outlines (map change).
void radar_reset();
// Draws the radar at (x, y) with `size` canvas units: teammates, spotted
// enemies, the seed, the planted Rift and the Nexus outlines.
void radar_draw(const ClientFrame& frame, f32 x, f32 y, f32 size);

// ---- cl_buymenu.cpp: the buy menu (B, number keys, mouse) ---------------------------------------

void buymenu_init();
bool buymenu_is_open();
void buymenu_close();
// A key while the menu is open: digits, Esc and the left mouse button belong to
// the menu. Returns true when consumed. `x`, `y`: cursor in drawable pixels.
bool buymenu_key(grim::Key key, bool down, f32 x, f32 y);
void buymenu_mouse(f32 x, f32 y);
// Draws the menu (canvas units; `scale` = drawable pixels per canvas unit) and
// closes it when buying is no longer possible.
void buymenu_draw(const ClientFrame& frame, f32 ch, f32 scale);

// ---- cl_main.cpp: map binding ------------------------------------------------------------------

class GameWorld;

// cl_demo.cpp calls this before it frees a playback world: when the world
// renderer, the scene or the free camera show that world's map, they are
// unbound now (not at the next frame), so nothing reads the freed map and a
// new world at the same address is bound afresh.
void cl_demo_world_released(const GameWorld& world);

}  // namespace game

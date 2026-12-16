// The server host: one GameWorld per process plus everything around it that
// reads cvars or console commands (docs/design/game.md 12).
//
// Used by the dedicated server (apps/spellstrike_ds) and the listen server
// (the client app). The host owns the world, builds MoveVars/GameRules from
// cvars each tick, drives bot brains, records demos and calls the network
// hook. It never sleeps: the application paces the ticks.
//
//   game::ServerConfig cfg;  cfg.dedicated = true;
//   game::sv_init(cfg);                      // loads defs/items.gdf, surfaces.gdf, materials.gdf (VFS)
//   game::sv_set_net_hook(&my_net);          // Spike C (optional)
//   grim::cbuf_add_text("map ashford_gb\n"); // or game::sv_map("ashford_gb")
//   loop at 64 Hz:  grim::cbuf_execute();  if (game::sv_running()) game::sv_frame();
//   game::sv_shutdown();
//
// sv_frame() order: net hook before_tick (receive, queue client commands) ->
// bot brains think (queue bot commands) -> MoveVars/GameRules from cvars
// (recorded if changed) -> GameWorld::run_tick() -> demo bookkeeping -> net
// hook after_tick (snapshots from world.events(), fill_entity_state,
// fill_player_state).
#pragma once

#include <string_view>

#include "game/server/bot.h"
#include "game/server/game_world.h"
#include "game/server/sv_demo.h"
#include "game/shared/buy_menu.h"
#include "game/shared/route.h"

namespace game {

// The netcode's seam (Spike C implements it in its own files and installs it
// with sv_set_net_hook). Every call happens on the main thread.
class ServerNetHook {
public:
    virtual ~ServerNetHook() = default;
    // A map was (re)loaded: send the new gamestate (config strings, baselines).
    virtual void on_map_loaded(GameWorld& world) { GRIM_UNUSED(world); }
    // The world is about to be unloaded or restarted (map change, record).
    virtual void on_map_unloading(GameWorld& world) { GRIM_UNUSED(world); }
    // Before run_tick: poll the transport, add/remove players, queue their
    // commands (world.set_player_cmd).
    virtual void before_tick(GameWorld& world) { GRIM_UNUSED(world); }
    // After run_tick: build and send snapshots.
    virtual void after_tick(GameWorld& world) { GRIM_UNUSED(world); }
    // Appends lines to the `status` command output.
    virtual void print_status() {}
};

struct ServerConfig {
    bool dedicated = true;
};

struct ServerTiming {
    u64 ticks = 0;       // ticks run since the map loaded
    f64 last_ms = 0.0;   // sv_frame() duration of the last tick
    f64 total_ms = 0.0;  // sum since the map loaded (average = total / ticks)
    f64 max_ms = 0.0;
    u32 last_allocs = 0;  // mem_frame_alloc_count() seen by the last tick (the app calls mem_begin_frame)
};

// Loads the item, surface and material definitions through the VFS (falls
// back to built-ins when missing). Call after fs_init.
bool sv_init(const ServerConfig& config);
void sv_shutdown();

// Loads maps/<name>.gbsp (+ maps/<name>.route.gdf when present) and starts a
// fresh world. Bots are kept (re-added with the same behaviours); other
// players are dropped.
grim::Status sv_map(std::string_view name);
// Respawns the current map at tick 0 keeping the players and bots.
grim::Status sv_restart();
bool sv_running();
GameWorld* sv_world();

// One server tick (see the top of the file).
void sv_frame();
const ServerTiming& sv_timing();
void sv_reset_timing();

void sv_set_net_hook(ServerNetHook* hook);
ServerNetHook* sv_net_hook();

// The settings the cvars describe right now.
GameRules sv_rules_from_cvars();
GameWorldConfig sv_world_config();
const ItemTable& sv_items();

// Bots. `behavior` is "sunder" (the Sunder bot of docs/design/bots.md: a
// Sunder map with a navmesh), "idle", "wander" or a route name of the
// current map ("" = the first route, else wander). `difficulty` 0-2 (Sunder
// bots; -1 = the bot_difficulty cvar). Returns the slot or -1.
i32 sv_add_bot(std::string_view name, std::string_view behavior, u8 team, i32 difficulty = -1);
bool sv_remove_player(u32 slot);
BotBrain* sv_bot(u32 slot);  // nullptr when the slot is not a bot
// The Sunder bots of the running server (never nullptr after sv_init).
class BotDirector;
const BotDirector* sv_bot_director();
// The behaviour `bot_fill` and `mp_bots` give new bots ("sunder" on a Sunder
// map with a navmesh, else "wander"), and the next unused bot name.
std::string_view sv_default_bot_behavior();
std::string_view sv_next_bot_name();

// Bot population (game/server/sv_bots.cpp). `mp_bots 1`: sv_frame keeps both
// Sunder teams at `mp_team_size` players with bots (sv_bots_balance), and a
// joining human takes a bot's place (sv_bots_make_room: removes a bot of
// `team`, else of the other team; false when there is none or mp_bots is 0).
bool sv_bots_auto();
void sv_bots_balance();
bool sv_bots_make_room(u8 team);

// Demos (<userdir>/demos/<name>.gdem). Recording restarts the map at tick 0
// keeping the players (a demo always starts from a fresh map).
grim::Status sv_record(std::string_view name);
bool sv_stop_record();
bool sv_recording();
// Re-simulates a demo in a separate world and reports determinism (the
// `demo_verify` command; `playdemo` too unless a demo viewer is installed).
grim::Status sv_playdemo(std::string_view name, DemoPlaybackReport* report);
// The game client installs a viewer that plays demos visually: `playdemo`
// then calls it instead of the headless verification (`demo_verify` always
// verifies). Returns false when the demo could not start. nullptr uninstalls.
using DemoViewerFn = bool (*)(std::string_view name, bool from_command_line);
void sv_set_demo_viewer(DemoViewerFn viewer);
DemoViewerFn sv_demo_viewer();
// map + bot + record + run `seconds` of game time back-to-back + stop +
// verify by playback. The headless way to produce timedemo demos.
grim::Status sv_demo_bot(std::string_view map, std::string_view route, f32 seconds, std::string_view demo_name);

// Forces the cvar-backed console commands and cvars of game/server into the
// link (static libraries drop unreferenced objects). sv_init calls it.
void sv_commands_link();
void sv_player_commands_link();

// Player commands (game/server/sv_player_cmds.cpp): "give <item>", "drop",
// "buy <item>", "sell <item>", "ready", "unready" for the player in `slot`
// (a network client's command, kClcCommand). False when unknown or refused.
bool sv_player_command(u32 slot, std::string_view line);
// The game client of a remote server installs a forwarder: the player
// commands typed in its console go to the server instead of a local world.
using PlayerCommandForwarder = void (*)(const char* line);
void sv_set_player_command_forwarder(PlayerCommandForwarder forwarder);

// ---- Game modes (game/server/sv_mode.cpp) -------------------------------------------------
// Reads defs/modes.gdf and defs/economy.gdf (sv_init does; again after fs changes).
void sv_mode_load_definitions();
// The buy menu of defs/modes.gdf (`mode sunder { buy_menu { ... } }`); sv_world_config passes it to the world.
const BuyMenu& sv_buy_menu();
// The mode cvar (mp_mode) and the Sunder rules: definitions, then the mp_* cvars a user changed.
GameMode sv_mode_from_cvar();
void sv_mode_apply_cvars(GameRules& rules);
u32 sv_mode_cvars_modified();
// The side a joining human gets in Sunder (mp_humanteam; auto = the smaller team), kTeamNone otherwise.
u8 sv_join_team();
// The side with fewer players (ties: the Covenant).
u8 sv_smaller_team();

// Re-reads defs/items.gdf into the running game (`reload_defs`, cheat):
// the item list must be unchanged (names and order); costs, speeds and the
// cast numbers take effect at once. Refused while recording a demo.
grim::Status sv_reload_definitions();

}  // namespace game

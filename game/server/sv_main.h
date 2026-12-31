// The server host: one GameWorld per process plus everything around it that reads cvars or console commands. The host
// owns the world, builds MoveVars/GameRules from cvars each tick, drives bot brains, records demos and calls the
// network hook. It never sleeps: the application paces the ticks.
#pragma once

#include <string_view>

#include "game/server/bot.h"
#include "game/server/game_world.h"
#include "game/server/sv_demo.h"
#include "game/shared/buy_menu.h"
#include "game/shared/route.h"

namespace game {

// The netcode's seam. Every call happens on the main thread.
class ServerNetHook {
public:
    virtual ~ServerNetHook() = default;
    // A map was (re)loaded: send the new gamestate (config strings, baselines).
    virtual void on_map_loaded(GameWorld& world) { GRIM_UNUSED(world); }
    // The world is about to be unloaded or restarted (map change, record).
    virtual void on_map_unloading(GameWorld& world) { GRIM_UNUSED(world); }
    // The world was unloaded and another map is about to load: let go of the old one, so that two are never in memory.
    virtual void on_map_released() {}
    // Before run_tick: poll the transport, add/remove players, queue their
    // commands (world.set_player_cmd).
    virtual void before_tick(GameWorld& world) { GRIM_UNUSED(world); }
    // After run_tick: build and send snapshots.
    virtual void after_tick(GameWorld& world) { GRIM_UNUSED(world); }
    // Disconnects the client that plays in `slot`. A server whose players are all local has nobody to disconnect.
    virtual void kick_player(u32 slot, const char* reason) {
        GRIM_UNUSED(slot);
        GRIM_UNUSED(reason);
    }
    // Appends lines to the `status` command output.
    virtual void print_status() {}
};

class ConductMonitor;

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

// Loads the definitions through the VFS (falls back to built-ins when missing). Call after fs_init.
bool sv_init(const ServerConfig& config);
void sv_shutdown();

// Loads maps/<name>.gbsp (+ maps/<name>.route.gdf when present) and starts a fresh world. Bots are kept (re-added with
// the same behaviours); other players are dropped. The definition files are read again, except surfaces and materials.
grim::Status sv_map(std::string_view name);
// Respawns the current map at tick 0 keeping the players and bots. Reads the definition files again, as sv_map does.
grim::Status sv_restart();
bool sv_running();
GameWorld* sv_world();

// One server tick (see the top of the file).
void sv_frame();
const ServerTiming& sv_timing();
// The slot of the player with this name or slot number; -1 when there is none.
i32 sv_find_player(const GameWorld& w, std::string_view name);
// How the players of the running world aim (sv_conduct.h).
const ConductMonitor& sv_conduct();
void sv_reset_timing();

void sv_set_net_hook(ServerNetHook* hook);
ServerNetHook* sv_net_hook();

// The settings the cvars describe right now.
GameRules sv_rules_from_cvars();
GameWorldConfig sv_world_config();
const ItemTable& sv_items();
// Changes whenever the definitions were read again (for copies that depend on them).
u32 sv_definitions_version();

// Bots. `behavior` is "sunder", "idle", "wander" or a route name of the current map ("" = the first route, else
// wander). `difficulty` 0-2 (Sunder bots; -1 = the bot_difficulty cvar). Returns the slot or -1.
i32 sv_add_bot(std::string_view name, std::string_view behavior, u8 team, i32 difficulty = -1);
bool sv_remove_player(u32 slot);
BotBrain* sv_bot(u32 slot);  // nullptr when the slot is not a bot
// The brain of a bot that takes orders from the console (bot_goto, bot_use): a Sunder bot stops playing until
// sv_release_bot() or a restart. nullptr when the slot is not a bot.
BotBrain* sv_order_bot(u32 slot);
void sv_release_bot(u32 slot);
// The Sunder bots of the running server (never nullptr after sv_init).
class BotDirector;
const BotDirector* sv_bot_director();
// The behaviour `bot_fill` and `mp_bots` give new bots ("sunder" on a Sunder
// map with a navmesh, else "wander"), and the next unused bot name.
std::string_view sv_default_bot_behavior();
std::string_view sv_next_bot_name();

// Bot population (game/server/sv_bots.cpp).
bool sv_bots_auto();
void sv_bots_balance();
bool sv_bots_make_room(u8 team);

// Demos (<userdir>/demos/<name>.gdem). Recording restarts the map at tick 0
// keeping the players (a demo always starts from a fresh map).
grim::Status sv_record(std::string_view name);
bool sv_stop_record();
bool sv_recording();
bool sv_auto_recording();  // the recording is one of sv_autorecord
// Re-simulates a demo in a separate world and reports determinism (the
// `demo_verify` command; `playdemo` too unless a demo viewer is installed).
grim::Status sv_playdemo(std::string_view name, DemoPlaybackReport* report);
// The game client installs a viewer that plays demos visually: `playdemo` then calls it instead of the headless
// verification (`demo_verify` always verifies). Returns false when the demo could not start. nullptr uninstalls.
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

// Player commands (game/server/sv_player_cmds.cpp): "give <item>", "drop", "buy <item>", "sell <item>", "ready",
// "unready" for the player in `slot` (a network client's command, kClcCommand). False when unknown or refused.
bool sv_player_command(u32 slot, std::string_view line);
// The game client of a remote server installs a forwarder: the player
// commands typed in its console go to the server instead of a local world.
using PlayerCommandForwarder = void (*)(const char* line);
void sv_set_player_command_forwarder(PlayerCommandForwarder forwarder);

// ---- Game modes (game/server/sv_mode.cpp) ----
// Reads defs/modes.gdf and defs/economy.gdf. After an error the rules and the buy menu are the ones from before.
grim::Status sv_mode_load_definitions();
// The buy menu of defs/modes.gdf (`mode sunder { buy_menu { ... } }`); sv_world_config passes it to the world.
const BuyMenu& sv_buy_menu();
// The mode cvar (mp_mode) and the Sunder rules: definitions, then the mp_* cvars somebody set.
GameMode sv_mode_from_cvar();
void sv_mode_apply_cvars(GameRules& rules);
u32 sv_mode_cvars_modified();
// The side a joining human gets in Sunder (mp_humanteam; auto = the smaller team), kTeamNone otherwise.
u8 sv_join_team();
// The side with fewer players (ties: the Covenant).
u8 sv_smaller_team();

// Re-reads the definition files into the running game (`reload_defs`, cheat): items, minions, modes, economy,
// archetypes and bots. New numbers take effect at once (times of a phase that runs: at its next start). The lists of
// items, minions and archetypes must be unchanged (names and order). Refused while recording a demo. After an error
// the running game is as it was.
grim::Status sv_reload_definitions();

}  // namespace game

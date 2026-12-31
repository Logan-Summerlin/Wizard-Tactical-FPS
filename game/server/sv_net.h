// NetServer: the server side of the game protocol. A ServerNetHook (game/server/sv_main.h) over any grim::Transport
// (ENet for the dedicated server, Loopback for a listen server or tests, either wrapped in FakeNetConditions).
#pragma once

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"
#include "game/server/sv_main.h"
#include "game/shared/net_protocol.h"

namespace grim {
class Transport;
}

namespace game {

struct NetServerConfig {
    u32 max_clients = 0;                    // 0 = the sv_maxclients cvar (read at start)
    const grim::NetClock* clock = nullptr;  // nullptr = the real clock
    f32 timeout_seconds = 0.0f;             // 0 = net_timeout cvar
    bool use_cvars = true;  // read sv_snapshotrate, sv_maxrate, sv_cmd_*, sv_pvs, sv_occlusion every tick
    // Used when use_cvars is false (tests):
    u32 snapshot_rate = 64;             // snapshots per second (<= tick rate)
    u32 max_rate = 0;                   // server cap of a client's rate (0 = none)
    u32 cmd_max_buffer = 16;            // queued commands beyond this are dropped (oldest first)
    u32 cmd_prebuffer = 2;              // commands to wait for before the first one runs
    bool pvs = true;                    // PVS relevancy (false: every entity is relevant)
    bool occlusion = true;              // enemies behind a wall are not sent (sv_occlusion)
    u32 max_players = 0;                // 0 = sv_maxplayers cvar; humans + bots in the world
    grim::FixedString<64> server_info;  // Welcome text ("" = the hostname cvar)
};

// Per-client numbers (net_clients, spike_netsim).
struct NetServerClientInfo {
    bool connected = false;  // NetConnection connected
    bool active = false;     // begin received, snapshots flowing
    grim::FixedString<32> name;
    i32 slot = -1;  // world player slot
    grim::PeerId peer = 0;
    grim::NetStats net;  // NetConnection statistics (rtt, loss, rates)
    u32 rate = 0;        // effective rate (bytes/s)
    u64 snapshots_sent = 0;
    u64 snapshot_bytes = 0;
    u64 snapshots_choked = 0;
    u64 snapshots_from_baseline = 0;  // no acknowledged base available
    u32 last_snapshot_bytes = 0;
    u32 max_snapshot_bytes = 0;
    u64 entities_deferred = 0;  // entity updates postponed by the budget
    u64 snapshot_entities = 0;  // sum of entities in the sent snapshots (relevant set sizes)
    u64 events_sent = 0;
    u64 events_dropped = 0;
    u64 cmd_packets = 0;
    u64 cmd_packets_malformed = 0;
    u64 cmds_received = 0;   // new commands accepted into the buffer
    u64 cmds_redundant = 0;  // copies of already known commands (3 per packet)
    u64 cmds_executed = 0;
    u64 cmds_starved = 0;       // ticks that ran a repeated command
    u64 cmds_lost = 0;          // command numbers skipped (never received in time)
    u64 cmds_overflow = 0;      // dropped because the buffer exceeded sv_cmd_maxbuffer
    u64 cmds_rejected = 0;      // time travel (tick in the future) or stale gamestate
    u64 cmds_clamped = 0;       // values sanitised, or a view time going backwards
    u64 cmds_view_clamped = 0;  // view times and interpolation delays the client cannot have had
    u64 messages_flooded = 0;   // beyond what a client may send (dropped)
    u32 cmd_buffer = 0;         // current buffer depth
    f64 cmd_buffer_avg = 0.0;   // average depth after the tick's command was taken
};

struct NetServerStats {
    u64 connects = 0;         // handshakes accepted
    u64 rejects = 0;          // handshakes refused (full, ...)
    u64 disconnects = 0;      // every client disconnect
    u64 timeouts = 0;         // ... of which timeouts
    u64 protocol_errors = 0;  // ... of which malformed reliable traffic
    u64 gamestates_sent = 0;
    u64 gamestate_bytes = 0;
    u64 snapshots_sent = 0;
    u64 snapshot_bytes = 0;
    u64 events_history_dropped = 0;  // events beyond the per-tick history capacity
    f64 last_frame_ms = 0.0;         // before_tick start .. after_tick end of the previous tick
    f64 snapshot_ms_total = 0.0;     // time spent building/sending snapshots
    u64 ticks = 0;
};

struct NetServerState;

class NetServer final : public ServerNetHook {
public:
    NetServer();
    ~NetServer() override;
    NetServer(const NetServer&) = delete;
    NetServer& operator=(const NetServer&) = delete;

    // `transport` must already listen (listen(port, max_peers)); it is
    // borrowed until stop(). Allocates the client tables.
    grim::Status start(grim::Transport& transport, const NetServerConfig& config);
    // Disconnects every client (kNetDisconnectShutdown, `reason`) and removes their players from the current world.
    // Keep polling the transport a few frames (poll_idle) before shutting it down so the notices go out.
    void stop(const char* reason);
    bool running() const;
    // Handles connections, messages and timeouts while no map is running
    // (clients wait for a gamestate). Also flushes the transport.
    void poll_idle();

    // ServerNetHook.
    void on_map_loaded(GameWorld& world) override;
    void on_map_unloading(GameWorld& world) override;
    void before_tick(GameWorld& world) override;
    void after_tick(GameWorld& world) override;
    void kick_player(u32 slot, const char* reason) override;
    void print_status() override;

    // Clients are numbered 0..max_clients-1 (stable while connected).
    u32 max_clients() const;
    u32 active_count() const;     // clients receiving snapshots
    u32 connected_count() const;  // clients past the handshake, also while they load the map
    bool client_info(u32 index, NetServerClientInfo* out) const;
    // Disconnects a client with kNetDisconnectKicked.
    bool kick(u32 index, const char* reason);
    const NetServerStats& stats() const;
    u16 gamestate_id() const;
    grim::Transport* transport() const;

private:
    NetServerState* s_ = nullptr;
};

// sv_port cvar (default 27500): the UDP port of the dedicated server.
u16 sv_net_port();

// Forces the net console commands and cvars into the link.
void sv_net_link();

}  // namespace game

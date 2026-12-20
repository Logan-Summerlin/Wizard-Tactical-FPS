// NetClient: render-free client netcode (PROJECT_PLAN 5.4, 8.1-8.6, 8.11;
// docs/design/netcode.md 6-8).
//
// One NetClient is one connection to a server over a caller-owned
// grim::Transport (EnetTransport, LoopbackTransport, optionally wrapped in
// FakeNetConditions). It runs the connection state machine, loads the map of
// each gamestate (BspMap + CollisionWorld through a MapProvider), keeps the
// last 32 snapshots, times user commands with grim::ClockSync plus feedback
// from the server's command buffer, predicts the local player and reconciles
// it with every snapshot, smooths visual corrections, interpolates remote
// entities, releases game events in time with the interpolation and collects
// net_graph numbers. Several NetClients can live in one process (headless
// bots, tests); none has global state except the cl_* cvars it reads when
// NetClientConfig::use_cvars is set.
//
// The rendering client (game/client) drives it like this:
//
//   game::NetClient net;   net.init(cfg);
//   grim::EnetTransport udp;  grim::FakeNetConditions fake(udp);   // or LoopbackTransport
//   net.connect(fake, address);
//   per frame:
//     mouse look -> view angles (every frame)
//     net.update(now, &input);       // input.build_cmd() is called once per command tick
//     const LocalView& me = net.local_view();      // predicted local player, smoothed, interpolated (alpha)
//     for (u32 i = 0; i < net.entity_count(); ++i) draw(net.entity(i));   // interpolated remote entities
//     for (const GameEvent& e : net.events()) play(e);                    // server events due now
//     for (u32 i = 0; i < net.predicted_event_count(); ++i) play_local(net.predicted_event(i));
//     hud(net.net_graph());
//
// update(now) order: poll transport (handshake, gamestate -> map load -> begin,
// snapshots -> frame ring + clock samples) -> reconcile with the newest
// snapshot -> clock sync -> generate due commands (predict each, send each
// with the two previous) -> interpolate -> local view -> stats -> flush.
//
// Allocation: init() and map loads allocate; update() does not.
#pragma once

#include <string_view>

#include "engine/bsp/bsp_map.h"
#include "engine/collision/collision.h"
#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"
#include "game/client_net/cl_predict.h"
#include "game/shared/config_strings.h"
#include "game/shared/net_snapshot.h"

namespace grim {
class Transport;
}

namespace game {

class NetClient;

enum class NetClientState : u8 {
    Disconnected,  // not connected (initial, refused, timed out, closed)
    Connecting,    // transport + NetConnection handshake
    Loading,       // welcomed; waiting for / loading the gamestate's map
    Primed,        // begin sent; waiting for the first snapshot
    Active,        // snapshots flowing, commands sent
};
const char* net_client_state_name(NetClientState state);

// Builds the input part of each user command (input sampling callback).
class CmdSource {
public:
    virtual ~CmdSource() = default;
    // Fill angles (usercmd_set_angles), forward/side/up, buttons,
    // fire_fraction and item_select. command_number, tick and interp_ticks
    // are set by the client. Called once per command tick, in order.
    virtual void build_cmd(const NetClient& client, UserCmd& cmd) = 0;
};

// Loads a map for the client.
class MapProvider {
public:
    virtual ~MapProvider() = default;
    virtual grim::Status load(std::string_view name, u64 checksum, grim::BspMap& map) = 0;
};

// Reads maps/<name>.gbsp through the VFS (engine/fs must be initialised).
class VfsMapProvider final : public MapProvider {
public:
    grim::Status load(std::string_view name, u64 checksum, grim::BspMap& map) override;
};

struct NetClientConfig {
    grim::FixedString<64> password;
    grim::FixedString<32> build_id = GAME_BUILD_ID;
    grim::FixedString<32> name = "player";
    const grim::NetClock* clock = nullptr;  // nullptr = real clock (time_seconds)
    MapProvider* maps = nullptr;            // nullptr = VfsMapProvider
    f32 timeout_seconds = 0.0f;             // 0 = net_timeout cvar
    bool use_cvars = true;                  // read the cl_* cvars every frame (else the fields below)
    u32 rate = kDefaultRate;                // `rate`
    u8 interp_ticks = 2;                    // cl_interp_ratio (1..3)
    u8 snapshot_rate = 64;                  // cl_snapshotrate
    f32 smooth_time = 0.1f;                 // cl_smooth_time (0 = snap)
    u32 show_error = 0;                     // cl_showerror (1: log mispredictions, 2: also field details)
    f32 cmd_margin_ticks = 1.0f;            // cl_cmd_margin: target minimum depth of the server's command
                                            // buffer in ticks (the command lead is steered towards it)
    bool predict = true;                    // cl_predict
    bool adaptive_lead = true;              // adjust the command lead from the server's buffer reports
};

// Prediction error categories (spike_netsim, net_graph).
enum PredictionErrorKind : u8 {
    kPredErrCharacter = 0,  // near another player/dummy (player-player collisions; excluded from the gate)
    kPredErrMover,          // near or riding a brush mover
    kPredErrServerInput,    // the server starved/lost commands in the window
    kPredErrTeleport,       // spawn, teleport, death (forced state change)
    kPredErrOther,          // unexplained
    kPredErrKinds
};
const char* prediction_error_kind_name(u32 kind);

// Snapshot size histogram buckets (16 bytes each up to the payload limit).
inline constexpr u32 kSnapshotSizeBuckets = kNetGamePayloadBytes / 16 + 1;

struct NetClientStats {
    // Snapshots.
    u64 snapshots_received = 0;
    u64 snapshot_bytes = 0;
    u32 last_snapshot_bytes = 0;
    u32 max_snapshot_bytes = 0;
    u64 snapshot_size_hist[kSnapshotSizeBuckets] = {};
    u64 snapshots_stale = 0;  // older than the newest one (dropped)
    u64 snapshots_wrong_gamestate = 0;
    u64 snapshots_no_base = 0;  // delta base missing (full snapshot requested)
    u64 snapshots_malformed = 0;
    u64 snapshots_from_baseline = 0;
    u64 gamestates = 0;
    u64 map_loads = 0;
    // Commands.
    u64 cmds_generated = 0;
    u64 cmd_packets = 0;
    u64 cmd_bytes = 0;
    u64 cmd_bursts = 0;   // frames that generated more than one command
    u64 cmd_resnaps = 0;  // command clock re-synchronisations
    // Prediction.
    u64 pred_checked = 0;  // commands whose prediction was compared with the server
    u64 pred_errors = 0;   // ... that differed by more than the threshold
    u64 pred_errors_kind[kPredErrKinds] = {};
    f64 pred_error_sum[kPredErrKinds] = {};
    f32 pred_error_max[kPredErrKinds] = {};
    u64 pred_exact_mismatch = 0;  // pmove state not bit-identical (any difference)
    u64 reconciles = 0;
    u64 replays = 0;  // commands re-simulated in reconciliations
    u32 replays_max = 0;
    u64 smoothing_snaps = 0;  // corrections too large to smooth
    // Interpolation.
    u64 interp_frames = 0;
    u64 interp_extrapolated = 0;  // frames past the newest snapshot (<= 2 ticks: extrapolated)
    u64 interp_frozen = 0;        // frames more than 2 ticks past it (frozen): buffer underruns
    u64 interp_underflow = 0;     // interpolation time older than every snapshot
    u64 interp_backwards = 0;     // interpolation time went backwards (must stay 0)
    // Events.
    u64 events_received = 0;
    u64 events_released = 0;
    u64 events_duplicate = 0;
    // Server feedback.
    u64 server_starved = 0;  // the server repeated a command for us (from snapshot counters)
    u64 server_lost = 0;     // commands the server never received
    u64 server_choked = 0;   // snapshots the server skipped because of our rate
};

// net_graph 1-3 data (PROJECT_PLAN 8.11). fps is the renderer's.
struct NetGraph {
    f32 ping_ms = 0.0f;
    f32 jitter_ms = 0.0f;
    f32 loss_in_pct = 0.0f;
    f32 loss_out_pct = 0.0f;
    f32 choke_pct = 0.0f;  // snapshots the server skipped for our rate (last ~64 snapshots)
    f32 in_bytes_per_sec = 0.0f;
    f32 out_bytes_per_sec = 0.0f;
    u32 snapshot_bytes = 0;  // last snapshot
    f32 snapshot_bytes_avg = 0.0f;
    u64 prediction_errors = 0;
    f32 last_prediction_error = 0.0f;  // units
    f32 server_frame_ms = 0.0f;        // from the snapshot header
    u32 server_cmd_buffer = 0;         // commands queued at the server
    f32 command_lead_ticks = 0.0f;     // adaptive lead
    f32 interp_ms = 0.0f;
    bool extrapolating = false;
    u32 snapshot_tick = 0;
};

// The predicted local player for rendering.
struct LocalView {
    bool valid = false;      // a player exists (alive or dead)
    bool predicted = false;  // origin comes from prediction (false: server state)
    PlayerState state;       // newest predicted (or server) state
    Vec3 origin;             // render origin: interpolated between ticks (alpha) + smoothing
    Vec3 velocity;
    f32 view_offset = kEyeOffsetStand;  // eye height above origin (interpolated)
    Vec3 correction;                    // smoothing offset currently applied
    f32 alpha = 0.0f;                   // fraction between the previous and the newest predicted tick
    u32 command_number = 0;             // newest predicted command
};

struct PredictedEvent {
    u32 command_number = 0;
    PmoveEvents events;
};

class NetClient {
public:
    static constexpr u32 kCmdRing = 128;  // commands kept for prediction (power of two)
    static constexpr u32 kEntityRingSize = kSnapshotBackup * kMaxSnapshotEntities;
    static constexpr u32 kEventQueue = 512;
    static constexpr u32 kMaxPredictedEvents = 16;
    static constexpr f32 kErrorThreshold = 0.01f;  // units of origin (or u/s of velocity x 10)

    NetClient();
    ~NetClient();
    NetClient(const NetClient&) = delete;
    NetClient& operator=(const NetClient&) = delete;

    // Allocates rings and tables. Call once.
    grim::Status init(const NetClientConfig& config);
    void set_config(const NetClientConfig& config);
    const NetClientConfig& config() const { return config_; }

    // Starts connecting over `transport` (borrowed until disconnect).
    grim::Status connect(grim::Transport& transport, const grim::NetAddress& address);
    // Polite disconnect (reason text to the server). The state becomes Disconnected.
    void disconnect(const char* reason = "disconnect");
    // Forgets the borrowed transport: call before destroying it. A disconnected
    // client keeps polling its transport (so the disconnect notice still goes
    // out) until this or the next connect(). Disconnects first if needed.
    void release_transport();
    // One client frame at local time `now` (seconds, from config.clock or
    // time_seconds). `input` may be null (no commands are generated).
    void update(f64 now, CmdSource* input);
    // Sends a player command line to the server ("buy fog_scroll"; kClcCommand,
    // reliable). False when not in the game or the line is invalid.
    bool send_rcon(std::string_view secret, std::string_view line);
    bool send_command(std::string_view line);

    // -- State --------------------------------------------------------------------------------------
    NetClientState state() const { return state_; }
    bool active() const { return state_ == NetClientState::Active; }
    u32 disconnect_reason() const { return disconnect_reason_; }
    const char* disconnect_text() const { return disconnect_text_.c_str(); }
    const char* server_name() const { return server_name_.c_str(); }
    u64 unexpected_disconnects() const { return unexpected_disconnects_; }
    const NetGamestateInfo& gamestate() const { return gamestate_; }
    const ConfigStrings& config_strings() const { return cs_; }
    const MoveVars& move_vars() const { return move_vars_; }
    const GameRules& rules() const { return rules_; }
    // The loaded map (valid from Primed on).
    const grim::BspMap& map() const { return map_; }
    const grim::CollisionWorld& collision() const { return collision_; }
    bool map_loaded() const { return map_.loaded() && collision_.built(); }

    // -- Local player ---------------------------------------------------------------------------------
    const LocalView& local_view() const { return view_; }
    // The newest server state of the local player (valid when has_server_player()).
    const PlayerState& server_player() const { return server_player_; }
    bool has_server_player() const { return has_server_player_; }
    u32 own_entity() const { return own_entity_; }
    // Newest generated command and its number.
    const UserCmd& last_cmd() const { return last_cmd_; }
    u32 pending_cmds() const { return last_cmd_number_ - last_ack_; }

    // -- Remote entities (interpolated, sorted by number, own player excluded) ----------------------------
    u32 entity_count() const { return interp_count_; }
    const EntityState& entity(u32 i) const { return interp_[i]; }
    // Server time (ticks) at which remote entities are rendered.
    f64 interpolation_tick() const { return interp_tick_; }
    // Newest snapshot's entities (not interpolated), own player included.
    grim::Span<const SnapshotEntity> latest_entities() const;
    u32 latest_snapshot_tick() const { return newest_tick_; }

    // -- Events -------------------------------------------------------------------------------------------
    // Server events released this frame (in tick order; interpolation time reached their tick).
    grim::Span<const GameEvent> events() const { return grim::Span<const GameEvent>(released_, released_count_); }
    // pmove events of commands predicted for the first time this frame (local sounds).
    u32 predicted_event_count() const { return predicted_event_count_; }
    const PredictedEvent& predicted_event(u32 i) const { return predicted_events_[i]; }

    // The server's world stood still while the local clock ran on (a paused
    // listen server): forgets the clock estimate and restarts the command
    // clock, so both start again from the next snapshot instead of producing
    // the commands of the gap in a burst. Call when the pause ends.
    void resync_clock();

    // -- Statistics -------------------------------------------------------------------------------------
    const NetClientStats& stats() const { return stats_; }
    void reset_stats();
    const NetGraph& net_graph() const { return graph_; }
    const grim::NetStats& connection_stats() const;
    // ClockSync estimates (seconds / ticks).
    f64 server_time_estimate() const;
    f32 command_lead() const { return lead_adjust_; }

private:
    struct Frame;
    struct CmdSlot;
    struct Impl;

    void handle_message(const void* msg);
    void handle_gamestate(const u8* data, u32 size);
    void handle_config_strings(const u8* data, u32 size);
    void handle_snapshot(const u8* data, u32 size, f64 now);
    void apply_config_string(u32 index, u32 serial, std::string_view text);
    void reconcile(const Frame& frame);
    void generate_commands(f64 now, f64 dt, CmdSource* input);
    void send_cmd_packet();
    void interpolate(f64 now);
    void update_local_view(f64 now);
    void release_events();
    void update_graph();
    void close(u32 reason, const char* text, bool expected);
    const Frame* find_frame(u32 tick) const;
    void reset_game_state();
    f64 now_seconds() const;

    NetClientConfig config_;
    Impl* impl_ = nullptr;  // transport, connection, clock sync, rings (heap)
    NetClientState state_ = NetClientState::Disconnected;
    u32 disconnect_reason_ = 0;
    grim::FixedString<128> disconnect_text_;
    grim::FixedString<256> server_name_;
    u64 unexpected_disconnects_ = 0;

    // Gamestate.
    NetGamestateInfo gamestate_;
    ConfigStrings cs_;
    u32 cs_serials_[kCsCount] = {};
    MoveVars move_vars_ = move_vars_default();
    GameRules rules_;
    grim::BspMap map_;
    grim::CollisionWorld collision_;
    grim::FixedString<64> loaded_map_;
    u64 loaded_checksum_ = 0;

    // Snapshots.
    u32 newest_tick_ = 0;
    bool have_snapshot_ = false;
    bool need_full_ = false;
    u16 last_server_starved_ = 0;
    u16 last_server_lost_ = 0;
    u16 last_server_choked_ = 0;
    u32 choke_window_choked_ = 0;
    u32 choke_window_received_ = 0;
    bool server_counters_valid_ = false;
    u32 events_played_tick_ = 0;
    bool events_tick_valid_ = false;
    bool reconcile_pending_ = false;

    // Prediction.
    PredictionWorld pworld_;
    PlayerState server_player_;
    bool has_server_player_ = false;
    u32 own_entity_ = 0;
    u32 last_ack_ = 0;
    u32 last_cmd_number_ = 0;
    UserCmd last_cmd_{};
    PlayerState predicted_;       // after the newest command
    PlayerState predicted_prev_;  // after the command before it
    bool have_prediction_ = false;
    u32 next_exec_tick_ = 0;
    u32 prev_forced_seq_ = 0;
    u8 prev_alive_ = 0;
    u8 window_flags_ = 0;  // PredictFlags OR'ed over commands not yet compared
    bool window_server_input_ = false;

    // Command clock.
    bool cmd_clock_valid_ = false;
    f64 cmd_clock_ = 0.0;
    i64 next_cmd_clock_tick_ = 0;
    f32 lead_adjust_ = 0.0f;
    u32 lead_window_count_ = 0;
    u32 lead_window_min_ = 0xFFFFFFFFu;
    u32 lead_window_high_ = 0;
    bool lead_window_starved_ = false;
    f64 last_update_ = -1.0;

    // Smoothing.
    Vec3 correction_start_;
    f64 correction_time_ = 0.0;

    // Interpolation output.
    EntityState interp_[kMaxSnapshotEntities];
    u32 interp_count_ = 0;
    f64 interp_tick_ = 0.0;
    f64 last_interp_tick_ = -1.0;
    bool extrapolating_ = false;

    // Events.
    GameEvent released_[kEventQueue];
    u32 released_count_ = 0;
    PredictedEvent predicted_events_[kMaxPredictedEvents];
    u32 predicted_event_count_ = 0;

    LocalView view_;
    NetClientStats stats_;
    NetGraph graph_;
};

}  // namespace game

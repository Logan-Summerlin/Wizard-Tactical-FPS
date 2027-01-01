// NetClient: render-free client netcode. One NetClient is one connection to a server over a caller-owned
// grim::Transport (EnetTransport, LoopbackTransport, optionally wrapped in FakeNetConditions).
#pragma once

#include <string_view>

#include "engine/bsp/shared_bsp_map.h"
#include "engine/collision/collision.h"
#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"
#include "game/client_net/cl_own_shots.h"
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
    // Fill angles (usercmd_set_angles), forward/side/up, buttons, fire_fraction and item_select. command_number and the
    // view time are set by the client. Called once per command tick, in order.
    virtual void build_cmd(const NetClient& client, UserCmd& cmd) = 0;
};

// Loads a map for the client.
class MapProvider {
public:
    virtual ~MapProvider() = default;
    virtual grim::Result<grim::SharedBspMap> load(std::string_view name) = 0;
    // The map in use by a server of this process, or none: the client then shares its copy.
    virtual grim::SharedBspMap in_use(std::string_view name, u64 map_hash) {
        GRIM_UNUSED(name);
        GRIM_UNUSED(map_hash);
        return {};
    }
};

// Reads maps/<name>.gbsp through the VFS (engine/fs must be initialised).
class VfsMapProvider : public MapProvider {
public:
    grim::Result<grim::SharedBspMap> load(std::string_view name) override;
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
    bool predict = true;                    // cl_predict (movement and casts)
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
    u64 pred_errors = 0;   // times it differed by more than the threshold, from its beginning to its correction
    u64 pred_errors_kind[kPredErrKinds] = {};
    f64 pred_error_sum[kPredErrKinds] = {};
    f32 pred_error_max[kPredErrKinds] = {};
    u64 pred_exact_mismatch = 0;  // pmove state not bit-identical (any difference)
    u64 reconciles = 0;
    u64 replays = 0;  // commands re-simulated in reconciliations
    u32 replays_max = 0;
    u64 smoothing_snaps = 0;  // corrections too large to smooth
    // Casts.
    u64 casts_shown = 0;   // shown at the command, before the server knew of it
    u64 casts_told = 0;    // the server told of a cast that had not been shown
    u64 cast_checked = 0;  // commands whose cast step was compared with the server's
    u64 cast_errors = 0;   // times it differed (charges, times), from its beginning to its correction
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

// net_graph 1-3 data. fps is the renderer's.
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
    u32 tick = 0;                       // the server tick `state` stands at: what its cast times compare with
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
    // The spell definitions of the item table the server uses: with them the client predicts its casts, as long as they
    // are the server's (NetGamestateInfo::spells_hash). Borrowed until the next call.
    void set_spells(const SpellTable* spells) { spells_ = spells; }
    const NetClientConfig& config() const { return config_; }

    // Starts connecting over `transport` (borrowed until disconnect).
    grim::Status connect(grim::Transport& transport, const grim::NetAddress& address);
    // Polite disconnect (reason text to the server). The state becomes Disconnected.
    void disconnect(const char* reason = "disconnect");
    // Forgets the borrowed transport: call before destroying it. A disconnected client keeps polling its transport (so
    // the disconnect notice still goes out) until this or the next connect(). Disconnects first if needed.
    void release_transport();
    // One client frame at local time `now` (seconds, from config.clock or
    // time_seconds). `input` may be null (no commands are generated).
    void update(f64 now, CmdSource* input);
    // Sends a player command line to the server ("buy fog_scroll"; kClcCommand,
    // reliable). False when not in the game or the line is invalid.
    bool send_rcon(std::string_view secret, std::string_view line);
    bool send_command(std::string_view line);

    // ---- State ----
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
    const grim::SharedBspMap& map() const { return map_; }
    const grim::CollisionWorld& collision() const { return collision_; }
    // Lets go of the map before the server of this process loads another; the next gamestate brings that one.
    void release_map();
    bool map_loaded() const { return map_->loaded() && collision_.built(); }

    // ---- Local player ----
    const LocalView& local_view() const { return view_; }
    // The newest server state of the local player (valid when has_server_player()).
    const PlayerState& server_player() const { return server_player_; }
    bool has_server_player() const { return has_server_player_; }
    u32 own_entity() const { return own_entity_; }
    // Newest generated command and its number.
    const UserCmd& last_cmd() const { return last_cmd_; }
    u32 pending_cmds() const { return last_cmd_number_ - last_ack_; }

    // ---- Remote entities (interpolated, sorted by number, own player excluded). The own player's projectiles have
    // numbers from kOwnShotEntityBase on while they are shown ahead of the others ----
    u32 entity_count() const { return interp_count_; }
    const EntityState& entity(u32 i) const { return interp_[i]; }
    // Server time (ticks) at which remote entities are rendered.
    f64 interpolation_tick() const { return interp_tick_; }
    // Newest snapshot's entities (not interpolated), own player excluded.
    grim::Span<const SnapshotEntity> latest_entities() const;
    u32 latest_snapshot_tick() const { return newest_tick_; }

    // ---- Events ----
    // The events of this frame: those of the own player's new casts, then the server's (in tick order; interpolation time
    // reached their tick) without the ones that have been shown already.
    grim::Span<const GameEvent> events() const { return grim::Span<const GameEvent>(released_, released_count_); }
    // pmove events of commands predicted for the first time this frame (local sounds).
    u32 predicted_event_count() const { return predicted_event_count_; }
    const PredictedEvent& predicted_event(u32 i) const { return predicted_events_[i]; }

    // The server's world stood still while the local clock ran on (a paused listen server): forgets the clock estimate
    // and restarts the command clock, so both start again from the next snapshot instead of producing the commands of
    // the gap in a burst.
    void resync_clock();

    // ---- Statistics ----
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
    grim::Status load_gamestate_map();
    void handle_config_strings(const u8* data, u32 size);
    void handle_snapshot(const u8* data, u32 size, f64 now);
    void queue_events(const SnapshotDecodeOutput& out);
    void apply_config_string(const NetConfigString& string);
    void reconcile(const Frame& frame);
    void note_prediction_error(u32 ack, u32 kind, f32 err);
    void generate_commands(f64 now, f64 dt, CmdSource* input);
    void send_cmd_packet();
    PredictParams predict_params() const;
    bool channelling() const;
    void show_cast_step(CmdSlot& slot, const SpellStepResult& step, bool was_channelling);
    bool already_shown(const GameEvent& event) const;
    void interpolate(f64 now);
    f64 own_tick() const;
    void update_local_view(f64 now);
    void release_events();
    void update_graph();
    void close(u32 reason, const char* text, bool expected);
    const Frame* find_frame(u32 tick) const;
    void reset_game_state();
    f64 now_seconds() const;

    NetClientConfig config_;
    const SpellTable* spells_ = nullptr;
    bool spells_match_ = false;  // they are the server's
    Impl* impl_ = nullptr;       // transport, connection, clock sync, rings (heap)
    NetClientState state_ = NetClientState::Disconnected;
    u32 disconnect_reason_ = 0;
    grim::FixedString<128> disconnect_text_;
    grim::FixedString<256> server_name_;
    u64 unexpected_disconnects_ = 0;

    // Gamestate.
    NetGamestateInfo gamestate_;
    ConfigStrings cs_;
    u32 cs_ticks_[kCsCount] = {};  // the server tick each string is from
    MoveVars move_vars_ = move_vars_default();
    GameRules rules_;
    grim::SharedBspMap map_;
    grim::CollisionWorld collision_;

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
    // The last counted prediction error: it covers the commands up to error_last_cmd_.
    bool error_open_ = false;
    u32 error_kind_ = 0;
    u32 error_last_cmd_ = 0;
    f32 error_size_ = 0.0f;
    bool window_server_input_ = false;
    bool cast_error_open_ = false;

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
    EntityState interp_[kMaxSnapshotEntities + kMaxOwnShots];
    u32 interp_count_ = 0;
    f64 interp_tick_ = 0.0;
    f64 last_interp_tick_ = -1.0;
    f64 shown_tick_ = 0.0;  // the moment of the world the last frame showed: what the player aims at
    OwnShots own_shots_;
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

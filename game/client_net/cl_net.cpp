// NetClient (see cl_net.h).
#include "game/client_net/cl_net.h"

#include <cmath>
#include <cstring>
#include <new>

#include "engine/core/bit_equal.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "engine/net/clock_sync.h"
#include "engine/net/connection.h"
#include "engine/net/transport.h"
#include "game/client_net/cl_cvars.h"
#include "game/shared/entity.h"
#include "game/shared/game_types.h"
#include "game/shared/net_fields.h"
#include "game/shared/world_collision.h"

namespace game {

namespace {

constexpr u32 kMaxCmdsPerFrame = 8;  // command burst cap (after a clock jump)
constexpr f64 kResnapTicks = 16.0;   // command clock farther than this from its target: snap
constexpr f64 kMaxFrameSeconds = 0.25;
constexpr f32 kMaxSmoothDistance = 64.0f;  // larger corrections snap
constexpr f32 kMaxExtrapolateTicks = 2.0f;
constexpr u32 kLeadWindow = 64;  // snapshots per command-lead evaluation (1 s)
constexpr f32 kLeadMax = 32.0f;  // command lead bounds (ticks relative to the received server time)
constexpr f32 kLeadMin = -32.0f;
constexpr f32 kLeadMaxStep = 2.0f;     // largest lead reduction per window
constexpr f64 kClockSlew = 0.05;       // command clock rate within 1 +- this
constexpr f64 kClockCorrection = 2.0;  // fraction of the lead error corrected per second

f32 lerp_angle(f32 a, f32 b, f32 t) {
    f32 d = std::fmod(b - a, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return a + d * t;
}

u16 wrap_diff(u16 now, u16 before) { return static_cast<u16>(now - before); }

}  // namespace

const char* net_client_state_name(NetClientState state) {
    switch (state) {
        case NetClientState::Disconnected: return "disconnected";
        case NetClientState::Connecting: return "connecting";
        case NetClientState::Loading: return "loading";
        case NetClientState::Primed: return "primed";
        case NetClientState::Active: return "active";
    }
    return "?";
}

const char* prediction_error_kind_name(u32 kind) {
    switch (kind) {
        case kPredErrCharacter: return "character";
        case kPredErrMover: return "mover";
        case kPredErrServerInput: return "server-input";
        case kPredErrTeleport: return "teleport";
        case kPredErrOther: return "other";
        default: return "?";
    }
}

grim::Result<grim::SharedBspMap> VfsMapProvider::load(std::string_view name) {
    char path[128];
    grim::str_format(path, sizeof(path), "maps/%.*s.gbsp", static_cast<int>(name.size()), name.data());
    grim::Result<grim::Blob> bytes = grim::fs_read(path, grim::MemTag::Temp);
    if (!bytes) return grim::error_with_context(bytes.error(), "client map");
    return grim::SharedBspMap::load(bytes->span(), name);
}

// ---- Internal state ----

struct NetClient::Frame {
    bool valid = false;
    bool has_player = false;
    u16 gamestate_id = 0;
    u32 tick = 0;
    u64 entity_pos = 0;
    u32 entity_count = 0;
    f64 receive_time = 0.0;
    SnapshotHeader header;
    PlayerState player;
};

struct NetClient::CmdSlot {
    bool valid = false;
    u8 flags = 0;
    u32 exec_tick = 0;
    UserCmd cmd{};
    PlayerState state;  // as predicted when the command was made: what the player saw, never overwritten by a replay
};

struct NetClient::Impl {
    grim::Transport* transport = nullptr;
    grim::NetConnection conn;
    grim::ClockSync sync;
    Frame frames[kSnapshotBackup];
    u32 next_frame = 0;
    SnapshotEntity* ring = nullptr;
    u64 ring_head = 0;
    CmdSlot cmds[kCmdRing];
    SnapshotDecodeOutput decoded;
    NetBaselines* baselines = nullptr;
    GameEvent pending[kEventQueue];
    u32 pending_head = 0;
    u32 pending_count = 0;
    u8 packet[256] = {};
    u8 reliable[64] = {};
    VfsMapProvider vfs;
    f64 now = 0.0;
};

// ---- Lifetime ----

NetClient::NetClient() = default;

NetClient::~NetClient() {
    if (impl_) {
        if (state_ != NetClientState::Disconnected) impl_->conn.reset();
        grim::mem_free(impl_->ring);
        grim::mem_free(impl_->baselines);
        grim::mem_delete(impl_);
        impl_ = nullptr;
    }
    collision_.clear();
}

grim::Status NetClient::init(const NetClientConfig& config) {
    config_ = config;
    if (impl_) return {};
    impl_ = grim::mem_new<Impl>(grim::MemTag::Network);
    impl_->ring = static_cast<SnapshotEntity*>(
        grim::mem_alloc(sizeof(SnapshotEntity) * kEntityRingSize, 16, grim::MemTag::Network));
    for (u32 i = 0; i < kEntityRingSize; ++i) new (&impl_->ring[i]) SnapshotEntity();
    impl_->baselines =
        static_cast<NetBaselines*>(grim::mem_alloc(sizeof(NetBaselines), alignof(NetBaselines), grim::MemTag::Network));
    new (impl_->baselines) NetBaselines();
    impl_->baselines->clear();
    pworld_.set_collision(&collision_);
    return {};
}

void NetClient::set_config(const NetClientConfig& config) { config_ = config; }

f64 NetClient::now_seconds() const { return config_.clock ? config_.clock->now() : grim::time_seconds(); }

const grim::NetStats& NetClient::connection_stats() const {
    static const grim::NetStats kEmpty;
    return impl_ ? impl_->conn.stats() : kEmpty;
}

f64 NetClient::server_time_estimate() const { return impl_ ? impl_->sync.server_time() : 0.0; }

grim::Span<const SnapshotEntity> NetClient::latest_entities() const {
    if (!impl_ || !have_snapshot_) return {};
    const Frame* f = find_frame(newest_tick_);
    if (!f) return {};
    return grim::Span<const SnapshotEntity>(impl_->ring + f->entity_pos % kEntityRingSize, f->entity_count);
}

void NetClient::reset_stats() { stats_ = NetClientStats{}; }

// ---- Connection ----

grim::Status NetClient::connect(grim::Transport& transport, const grim::NetAddress& address) {
    if (!impl_) return grim::make_error(grim::ErrorCode::InvalidArgument, "NetClient::connect before init");
    if (state_ != NetClientState::Disconnected) disconnect("reconnecting");
    char auth[64];
    if (config_.build_id.size() + config_.password.size() + 5 > 63)
        return grim::make_error(grim::ErrorCode::InvalidArgument, "password too long");
    grim::str_format(auth, sizeof(auth), "b=%s&p=%s", config_.build_id.c_str(), config_.password.c_str());
    grim::PeerId peer = grim::kInvalidPeerId;
    GRIM_TRY(transport.connect(address, &peer));
    grim::NetConnectionConfig cfg;
    cfg.protocol_version = kNetGameProtocol;
    cfg.timeout_seconds = config_.timeout_seconds;
    cfg.clock = config_.clock;
    impl_->transport = &transport;
    impl_->conn.init_client(transport, peer, cfg, config_.name.view(), false, auth);
    state_ = NetClientState::Connecting;
    disconnect_reason_ = 0;
    disconnect_text_.clear();
    gamestate_ = NetGamestateInfo{};
    last_cmd_number_ = 0;
    last_ack_ = 0;
    last_update_ = -1.0;
    reset_game_state();
    return {};
}

void NetClient::disconnect(const char* reason) {
    if (!impl_ || state_ == NetClientState::Disconnected) return;
    impl_->conn.disconnect(kNetGameDisconnectUser, reason ? reason : "disconnect");
    if (impl_->transport) impl_->transport->flush();
    close(kNetGameDisconnectUser, reason ? reason : "disconnect", true);
}

void NetClient::release_transport() {
    if (!impl_) return;
    disconnect("transport released");
    if (impl_->transport) impl_->transport->flush();
    impl_->transport = nullptr;
}

void NetClient::close(u32 reason, const char* text, bool expected) {
    if (state_ == NetClientState::Disconnected) return;
    // No answer at all: a wrong address, a closed port, or the other transport (net_transport), which
    // only differs between builds. A timeout later in the game keeps the connection's own text.
    const bool no_answer = state_ == NetClientState::Connecting && reason == grim::kNetDisconnectTimeout;
    state_ = NetClientState::Disconnected;
    disconnect_reason_ = reason;
    disconnect_text_.assign(no_answer ? "no answer: check the address; is the server running the same build?"
                                      : (text ? text : ""));
    if (!expected) {
        ++unexpected_disconnects_;
        grim::log_warn("client %s: disconnected: %s (%s)", config_.name.c_str(), disconnect_text_.c_str(),
                       grim::net_disconnect_reason_name(reason));
    }
    have_snapshot_ = false;
    has_server_player_ = false;
    have_prediction_ = false;
    view_.valid = false;
}

void NetClient::resync_clock() {
    if (!impl_) return;
    impl_->sync.reset();
    cmd_clock_valid_ = false;
}

void NetClient::reset_game_state() {
    if (!impl_) return;
    for (Frame& f : impl_->frames) f = Frame{};
    impl_->next_frame = 0;
    impl_->ring_head = 0;
    for (CmdSlot& c : impl_->cmds) c.valid = false;
    impl_->pending_head = 0;
    impl_->pending_count = 0;
    impl_->sync.reset();
    newest_tick_ = 0;
    have_snapshot_ = false;
    need_full_ = false;
    server_counters_valid_ = false;
    choke_window_choked_ = 0;
    choke_window_received_ = 0;
    events_tick_valid_ = false;
    reconcile_pending_ = false;
    has_server_player_ = false;
    have_prediction_ = false;
    own_entity_ = 0;
    last_ack_ = last_cmd_number_;
    cmd_clock_valid_ = false;
    lead_adjust_ = 0.0f;
    lead_window_count_ = 0;
    lead_window_min_ = 0xFFFFFFFFu;
    lead_window_high_ = 0;
    lead_window_starved_ = false;
    window_flags_ = 0;
    error_open_ = false;
    window_server_input_ = false;
    correction_start_ = Vec3();
    correction_time_ = 0.0;
    interp_count_ = 0;
    last_interp_tick_ = -1.0;
    view_ = LocalView{};
}

// ---- Frame ----

void NetClient::update(f64 now, CmdSource* input) {
    GRIM_PROFILE_SCOPE("client network");
    released_count_ = 0;
    predicted_event_count_ = 0;
    if (!impl_) return;
    if (state_ == NetClientState::Disconnected) {
        // Keep servicing the transport so a queued (or delayed) disconnect
        // notice still goes out; events of the closed connection are ignored.
        if (impl_->transport) {
            grim::NetEvent ev;
            while (impl_->transport->poll(&ev)) {
            }
            impl_->transport->flush();
        }
        return;
    }
    if (config_.use_cvars) cl_net_config_from_cvars(config_);
    f64 dt = last_update_ < 0.0 ? 0.0 : now - last_update_;
    if (dt < 0.0) dt = 0.0;
    if (dt > kMaxFrameSeconds) dt = kMaxFrameSeconds;
    last_update_ = now;
    impl_->now = now;

    grim::ClockSyncConfig sc = impl_->sync.config();
    const f64 interp =
        static_cast<f64>(config_.interp_ticks < 1 ? 1 : (config_.interp_ticks > 3 ? 3 : config_.interp_ticks));
    if (sc.interp_ticks != interp || sc.tick_rate != gamestate_.tick_rate) {
        sc.interp_ticks = interp;
        sc.tick_rate = gamestate_.tick_rate ? gamestate_.tick_rate : 64;
        impl_->sync.set_config(sc);
    }

    grim::NetEvent ev;
    while (state_ != NetClientState::Disconnected && impl_->transport->poll(&ev)) {
        grim::NetMessage m;
        if (impl_->conn.process(ev, &m)) handle_message(&m);
    }
    if (state_ != NetClientState::Disconnected) {
        grim::NetMessage m;
        if (impl_->conn.update(&m)) handle_message(&m);
    }
    if (state_ == NetClientState::Disconnected) return;

    if (reconcile_pending_) {
        reconcile_pending_ = false;
        if (const Frame* f = find_frame(newest_tick_)) reconcile(*f);
    }
    if (state_ == NetClientState::Active) {
        const grim::NetStats& ns = impl_->conn.stats();
        impl_->sync.set_rtt(static_cast<f64>(ns.rtt_ms) / 1000.0);
        impl_->sync.update(now);
        generate_commands(now, dt, input);
        interpolate(now);
        release_events();
    }
    update_local_view(now);
    update_graph();
    impl_->transport->flush();
}

void NetClient::handle_message(const void* msg_ptr) {
    const grim::NetMessage& m = *static_cast<const grim::NetMessage*>(msg_ptr);
    switch (m.type) {
        case grim::NetMessageType::Connected:
            state_ = NetClientState::Loading;
            server_name_.assign(m.text);
            gamestate_.tick_rate = impl_->conn.welcome().tick_rate ? impl_->conn.welcome().tick_rate : 64;
            grim::log_debug("client %s: connected (%s)", config_.name.c_str(), m.text);
            return;
        case grim::NetMessageType::Rejected:
        case grim::NetMessageType::Disconnected: close(m.reason, m.text, false); return;
        case grim::NetMessageType::Reliable:
            if (m.size == 0) return;
            if (m.data[0] == kSvcGamestate) {
                handle_gamestate(m.data, m.size);
            } else if (m.data[0] == kSvcPrint) {
                NetConsoleMessage msg;
                if (net_read_console(kSvcPrint, m.data, m.size, &msg)) grim::log_info("%s", msg.text.c_str());
            } else if (m.data[0] == kSvcConfigStrings) {
                handle_config_strings(m.data, m.size);
            } else {
                impl_->conn.disconnect(kNetGameDisconnectBadMessage, "unexpected message");
                close(kNetGameDisconnectBadMessage, "unexpected reliable message from the server", false);
            }
            return;
        case grim::NetMessageType::Unreliable:
            if (m.size > 0 && m.data[0] == kSvcSnapshot) {
                handle_snapshot(m.data, m.size, impl_->now);
            } else {
                ++stats_.snapshots_malformed;
            }
            return;
        default: return;
    }
}

void NetClient::release_map() {
    collision_.clear();
    map_.reset();
}

// Makes map_ and collision_ those of the gamestate's map: the copy of a server in this process, else the one loaded
// before, else the file. A file that differs in what the simulation reads would give another world than the server's.
grim::Status NetClient::load_gamestate_map() {
    const std::string_view name = gamestate_.map_name.view();
    const u64 hash = gamestate_.map_hash;
    MapProvider& provider = config_.maps ? *config_.maps : impl_->vfs;
    grim::SharedBspMap map = provider.in_use(name, hash);
    const bool same = map ? &*map == &*map_ : map_->name() == name && map_->simulation_hash() == hash;
    if (map_loaded() && same) return {};
    collision_.clear();
    map_.reset();
    if (!map) {
        grim::Result<grim::SharedBspMap> loaded = provider.load(name);
        if (!loaded) return loaded.error();
        map = std::move(*loaded);
    }
    if (map->simulation_hash() != hash) {
        return grim::make_error(grim::ErrorCode::Corrupt,
                                "map %s differs from the server's: hash %016llx, the server has %016llx",
                                gamestate_.map_name.c_str(), static_cast<unsigned long long>(map->simulation_hash()),
                                static_cast<unsigned long long>(hash));
    }
    map_ = std::move(map);
    GRIM_TRY(build_world_collision(*map_, collision_));
    ++stats_.map_loads;
    return {};
}

void NetClient::handle_gamestate(const u8* data, u32 size) {
    NetGamestateInfo info;
    if (!net_read_gamestate(data, size, &info, &cs_, impl_->baselines)) {
        impl_->conn.disconnect(kNetGameDisconnectBadMessage, "malformed gamestate");
        close(kNetGameDisconnectBadMessage, "malformed gamestate", false);
        return;
    }
    if (info.sim_version != kGameSimVersion || info.build_id.view() != config_.build_id.view()) {
        char reason[160];
        grim::str_format(reason, sizeof(reason), "the server runs build %s, you have %s (sim %u vs %u)",
                         info.build_id.c_str(), config_.build_id.c_str(), info.sim_version, kGameSimVersion);
        impl_->conn.disconnect(kNetGameDisconnectVersion, reason);
        close(kNetGameDisconnectVersion, reason, false);
        return;
    }
    ++stats_.gamestates;
    gamestate_ = info;
    for (u32 i = 0; i < kCsCount; ++i) cs_serials_[i] = cs_.get(i).empty() ? 0u : info.cs_serial;
    move_vars_ = info.move_vars;
    rules_ = info.rules;
    if (grim::Status st = load_gamestate_map(); !st) {
        grim::log_error("client %s: %s", config_.name.c_str(), st.error().message);
        collision_.clear();
        map_.reset();
        impl_->conn.disconnect(kNetGameDisconnectMapLoad, "cannot load the map");
        close(kNetGameDisconnectMapLoad, "cannot load the map", false);
        return;
    }
    pworld_.set_collision(&collision_);
    reset_game_state();
    NetBegin b;
    b.gamestate_id = info.gamestate_id;
    b.rate = config_.rate;
    b.interp_ticks = config_.interp_ticks;
    b.snapshot_rate = config_.snapshot_rate;
    const u32 n = net_write_begin(b, impl_->reliable, sizeof(impl_->reliable));
    if (n == 0 || !impl_->conn.send_reliable(impl_->reliable, n)) {
        close(grim::kNetDisconnectProtocolError, "cannot send begin", false);
        return;
    }
    state_ = NetClientState::Primed;
    grim::log_debug("client %s: gamestate %u, map %s, sent begin", config_.name.c_str(), info.gamestate_id,
                    info.map_name.c_str());
}

bool NetClient::send_rcon(std::string_view secret, std::string_view line) {
    if (!active() || secret.empty() || secret.size() > 63 || line.size() > 511) return false;
    if (!impl_->transport->encrypted()) {
        const auto* unsafe = grim::cvar_find("sv_rcon_unsafe");
        if (!unsafe || !unsafe->b()) return false;
    }
    NetConsoleMessage msg;
    msg.password.assign(secret);
    msg.text.assign(line);
    u8 bytes[600];
    const u32 n = net_write_console(kClcRcon, msg, bytes, sizeof(bytes));
    return n && impl_->conn.send_reliable(bytes, n);
}

bool NetClient::send_command(std::string_view line) {
    if (state_ != NetClientState::Active || line.empty() || line.size() > kNetMaxClientCommand) return false;
    NetClientCommand c;
    c.gamestate_id = gamestate_.gamestate_id;
    c.text.assign(line);
    u8 buffer[kNetMaxClientCommand + 8];
    const u32 n = net_write_client_command(c, buffer, sizeof(buffer));
    return n != 0 && impl_->conn.send_reliable(buffer, n);
}

void NetClient::apply_config_string(u32 index, u32 serial, std::string_view text) {
    if (index >= kCsCount || serial <= cs_serials_[index]) return;
    cs_serials_[index] = serial;
    cs_.set(index, text);
}

void NetClient::handle_config_strings(const u8* data, u32 size) {
    u16 id = 0;
    u32 serial = 0;
    struct Ctx {
        NetClient* self;
    } ctx{this};
    const bool ok = net_read_config_strings(
        data, size, &id, &serial,
        [](void* user, const NetConfigString& e) {
            static_cast<Ctx*>(user)->self->apply_config_string(e.index, e.serial, e.text);
        },
        &ctx);
    if (!ok) {
        impl_->conn.disconnect(kNetGameDisconnectBadMessage, "malformed config strings");
        close(kNetGameDisconnectBadMessage, "malformed config strings", false);
    }
    GRIM_UNUSED(id);
}

const NetClient::Frame* NetClient::find_frame(u32 tick) const {
    if (!impl_) return nullptr;
    for (const Frame& f : impl_->frames) {
        if (f.valid && f.tick == tick && f.gamestate_id == gamestate_.gamestate_id) return &f;
    }
    return nullptr;
}

void NetClient::handle_snapshot(const u8* data, u32 size, f64 now) {
    SnapshotHeader h;
    if (!net_read_snapshot_header(data, size, &h)) {
        ++stats_.snapshots_malformed;
        return;
    }
    if (state_ != NetClientState::Primed && state_ != NetClientState::Active) return;
    if (h.gamestate_id != gamestate_.gamestate_id) {
        ++stats_.snapshots_wrong_gamestate;
        return;
    }
    if (have_snapshot_ && h.tick <= newest_tick_) {
        ++stats_.snapshots_stale;
        return;
    }
    // Storage for the new frame's entities (contiguous in the ring).
    u64 pos = impl_->ring_head;
    if (pos % kEntityRingSize + kMaxSnapshotEntities > kEntityRingSize) pos += kEntityRingSize - pos % kEntityRingSize;
    const Frame* base = nullptr;
    if (h.delta_tick != 0) {
        base = find_frame(h.delta_tick);
        if (base && pos + kMaxSnapshotEntities > base->entity_pos + kEntityRingSize) base = nullptr;
        if (!base) {
            ++stats_.snapshots_no_base;
            need_full_ = true;
            return;
        }
    } else {
        ++stats_.snapshots_from_baseline;
        need_full_ = false;
    }
    SnapshotDecodeInput in;
    in.base_player = base && base->has_player ? &base->player : nullptr;
    if (base)
        in.base_entities =
            grim::Span<const SnapshotEntity>(impl_->ring + base->entity_pos % kEntityRingSize, base->entity_count);
    in.baselines = impl_->baselines;
    SnapshotDecodeOutput& out = impl_->decoded;
    SnapshotEntity* dest = impl_->ring + pos % kEntityRingSize;
    if (!net_read_snapshot(data, size, in, &out, dest, kMaxSnapshotEntities)) {
        ++stats_.snapshots_malformed;
        need_full_ = true;
        return;
    }
    // Store the frame.
    Frame& f = impl_->frames[impl_->next_frame];
    impl_->next_frame = (impl_->next_frame + 1) % kSnapshotBackup;
    f.valid = true;
    f.has_player = (out.header.flags & kSnapNoPlayer) == 0;
    f.gamestate_id = h.gamestate_id;
    f.tick = h.tick;
    f.entity_pos = pos;
    f.entity_count = out.entity_count;
    f.receive_time = now;
    f.header = out.header;
    f.player = out.player;
    impl_->ring_head = pos + out.entity_count;
    newest_tick_ = h.tick;
    have_snapshot_ = true;

    ++stats_.snapshots_received;
    stats_.snapshot_bytes += size;
    stats_.last_snapshot_bytes = size;
    if (size > stats_.max_snapshot_bytes) stats_.max_snapshot_bytes = size;
    const u32 bucket = size / 16 < kSnapshotSizeBuckets ? size / 16 : kSnapshotSizeBuckets - 1;
    ++stats_.snapshot_size_hist[bucket];

    for (u32 i = 0; i < out.cs_count; ++i) apply_config_string(out.cs[i].index, out.cs[i].serial, out.cs[i].text);
    if (out.has_move_vars) move_vars_ = out.move_vars;
    if (out.has_rules) rules_ = out.rules;

    // Events: each once (tick after the last complete tick seen).
    for (u32 i = 0; i < out.event_count; ++i) {
        const GameEvent& e = out.events[i];
        ++stats_.events_received;
        if (events_tick_valid_ && e.tick <= events_played_tick_) {
            ++stats_.events_duplicate;
            continue;
        }
        if (impl_->pending_count == kEventQueue) {  // full: drop the oldest
            impl_->pending_head = (impl_->pending_head + 1) % kEventQueue;
            --impl_->pending_count;
        }
        impl_->pending[(impl_->pending_head + impl_->pending_count) % kEventQueue] = e;
        ++impl_->pending_count;
    }
    if (!events_tick_valid_ || out.header.events_complete_tick > events_played_tick_) {
        events_played_tick_ = out.header.events_complete_tick;
        events_tick_valid_ = true;
    }

    // Server feedback: command buffer depth and starvation/loss counters.
    if (server_counters_valid_) {
        const u16 starved = wrap_diff(out.header.cmd_starved, last_server_starved_);
        const u16 lost = wrap_diff(out.header.cmd_lost, last_server_lost_);
        const u16 choked = wrap_diff(out.header.choked, last_server_choked_);
        stats_.server_starved += starved;
        stats_.server_lost += lost;
        stats_.server_choked += choked;
        choke_window_choked_ += choked;
        if (++choke_window_received_ >= kLeadWindow) {
            graph_.choke_pct = 100.0f * static_cast<f32>(choke_window_choked_) /
                               static_cast<f32>(choke_window_choked_ + choke_window_received_);
            choke_window_choked_ = 0;
            choke_window_received_ = 0;
        }
        if (starved || lost) {
            window_server_input_ = true;
            lead_window_starved_ = true;
        }
    }
    last_server_starved_ = out.header.cmd_starved;
    last_server_lost_ = out.header.cmd_lost;
    last_server_choked_ = out.header.choked;
    server_counters_valid_ = true;
    if (state_ == NetClientState::Active && cmd_clock_valid_ && config_.adaptive_lead) {
        const u32 depth = out.header.cmd_buffer;
        if (depth < lead_window_min_) lead_window_min_ = depth;
        if (depth > lead_window_high_) lead_window_high_ = depth;
        if (++lead_window_count_ >= kLeadWindow) {
            // Closed loop on the server's playout buffer: keep its minimum depth over the window at cl_cmd_margin
            // commands (jitter and loss slack) and not more (every buffered command is a tick of input latency).
            const f32 target = config_.cmd_margin_ticks < 0.0f ? 0.0f : config_.cmd_margin_ticks;
            const f32 min_depth = static_cast<f32>(lead_window_min_);
            if (lead_window_starved_) {
                lead_adjust_ += 2.0f;
            } else if (min_depth < target) {
                lead_adjust_ += 1.0f;
            } else if (min_depth > target + 0.5f) {
                f32 step = 0.5f * (min_depth - target);
                if (step > kLeadMaxStep) step = kLeadMaxStep;
                lead_adjust_ -= step;
            }
            lead_adjust_ = lead_adjust_ > kLeadMax ? kLeadMax : (lead_adjust_ < kLeadMin ? kLeadMin : lead_adjust_);
            lead_window_count_ = 0;
            lead_window_min_ = 0xFFFFFFFFu;
            lead_window_high_ = 0;
            lead_window_starved_ = false;
        }
    }

    impl_->sync.add_sample(h.tick, now);
    if (f.has_player) own_entity_ = f.player.entity;
    if (state_ == NetClientState::Primed) state_ = NetClientState::Active;
    reconcile_pending_ = true;
}

// ---- Prediction ----

// Counts a difference of `err` units found at command `ack`. The commands made before a correction reached the screen
// all carry the same mistake: they are one error, as large as the largest of them.
void NetClient::note_prediction_error(u32 ack, u32 kind, f32 err) {
    if (error_open_ && static_cast<i32>(ack - error_last_cmd_) <= 0) {
        kind = error_kind_;
        if (err <= error_size_) return;
        stats_.pred_error_sum[kind] += err - error_size_;
    } else {
        ++stats_.pred_errors;
        ++stats_.pred_errors_kind[kind];
        stats_.pred_error_sum[kind] += err;
        error_open_ = true;
        error_kind_ = kind;
        error_last_cmd_ = last_cmd_number_;
    }
    error_size_ = err;
    if (err > stats_.pred_error_max[kind]) stats_.pred_error_max[kind] = err;
}

void NetClient::reconcile(const Frame& frame) {
    ++stats_.reconciles;
    if (!frame.has_player) {
        has_server_player_ = false;
        have_prediction_ = false;
        return;
    }
    const PlayerState& sp = frame.player;
    const bool first = !has_server_player_;
    server_player_ = sp;
    has_server_player_ = true;
    u32 ack = sp.command_number;
    // A server acknowledging a command we never sent (hostile or confused)
    // gets no comparison and nothing to replay.
    if (static_cast<i32>(ack - last_cmd_number_) > 0) ack = last_cmd_number_;
    const bool ack_advanced = static_cast<i32>(ack - last_ack_) > 0;
    PredictParams params;
    params.move_vars = &move_vars_;
    params.rules = &rules_;
    params.items = gamestate_.items;
    params.item_count = gamestate_.item_count;

    // Compare the prediction of the acknowledged command with the server's result.
    if (have_prediction_ && config_.predict && ack_advanced && ack - last_ack_ <= kCmdRing) {
        for (u32 n = last_ack_ + 1; n != ack + 1; ++n) {
            const CmdSlot& s = impl_->cmds[n % kCmdRing];
            if (s.valid && s.cmd.command_number == n) window_flags_ |= s.flags;
        }
        const CmdSlot& s = impl_->cmds[ack % kCmdRing];
        if (s.valid && s.cmd.command_number == ack && s.state.alive && sp.alive) {
            ++stats_.pred_checked;
            if (!grim::bit_equal(s.state.pm, sp.pm)) ++stats_.pred_exact_mismatch;
            const f32 err = grim::length(s.state.pm.origin - sp.pm.origin);
            const f32 verr = grim::length(s.state.pm.velocity - sp.pm.velocity);
            if (err > kErrorThreshold || verr > kErrorThreshold * 10.0f) {
                u32 kind = kPredErrOther;
                if (sp.forced_angles_seq != prev_forced_seq_ || sp.alive != prev_alive_) {
                    kind = kPredErrTeleport;
                } else if (window_flags_ & kPredNearCharacter) {
                    kind = kPredErrCharacter;
                } else if (window_flags_ & kPredNearMover) {
                    kind = kPredErrMover;
                } else if (window_server_input_ || (frame.header.flags & kSnapCmdStarved)) {
                    kind = kPredErrServerInput;
                }
                note_prediction_error(ack, kind, err);
                graph_.last_prediction_error = err;
                if (config_.show_error) {
                    const NetField* field = net_first_difference(player_state_fields(), &s.state, &sp);
                    grim::log_info("client %s: prediction error on cmd %u (tick %u): %.3f units, %.2f u/s (%s)%s%s",
                                   config_.name.c_str(), ack, frame.tick, static_cast<double>(err),
                                   static_cast<double>(verr), prediction_error_kind_name(kind),
                                   config_.show_error >= 2 && field ? ", first field " : "",
                                   config_.show_error >= 2 && field ? field->name : "");
                    if (config_.show_error >= 2) {
                        const PmoveState& a = s.state.pm;
                        const PmoveState& b = sp.pm;
                        grim::log_info(
                            "  predicted (%.3f %.3f %.3f) vel (%.2f %.2f %.2f) ground %d; server (%.3f %.3f %.3f) "
                            "vel (%.2f %.2f %.2f) ground %d",
                            static_cast<double>(a.origin.x), static_cast<double>(a.origin.y),
                            static_cast<double>(a.origin.z), static_cast<double>(a.velocity.x),
                            static_cast<double>(a.velocity.y), static_cast<double>(a.velocity.z),
                            static_cast<int>(a.ground_model), static_cast<double>(b.origin.x),
                            static_cast<double>(b.origin.y), static_cast<double>(b.origin.z),
                            static_cast<double>(b.velocity.x), static_cast<double>(b.velocity.y),
                            static_cast<double>(b.velocity.z), static_cast<int>(b.ground_model));
                    }
                }
            }
        }
        window_flags_ = 0;
        window_server_input_ = false;
    }
    if (ack_advanced || first) last_ack_ = ack;
    prev_forced_seq_ = sp.forced_angles_seq;
    prev_alive_ = sp.alive;

    // Replay the commands the server has not run yet.
    const bool had = have_prediction_;
    const PlayerState old_latest = predicted_;
    const u32 old_latest_cmd = last_cmd_number_;
    pworld_.prepare(
        grim::Span<const SnapshotEntity>(impl_->ring + frame.entity_pos % kEntityRingSize, frame.entity_count),
        sp.entity, frame.tick);
    PlayerState st = sp;
    PlayerState prev = sp;
    u32 replayed = 0;
    if (config_.predict) {
        u32 budget = kCmdRing;
        for (u32 n = last_ack_ + 1; static_cast<i32>(n - last_cmd_number_) <= 0 && budget > 0; ++n, --budget) {
            CmdSlot& s = impl_->cmds[n % kCmdRing];
            if (!s.valid || s.cmd.command_number != n) break;
            const u32 exec = frame.tick - 1 + (n - last_ack_);
            prev = st;
            s.flags |= predict_player_cmd(st, s.cmd, exec, pworld_, params, nullptr);
            s.exec_tick = exec;
            ++replayed;
        }
    }
    stats_.replays += replayed;
    if (replayed > stats_.replays_max) stats_.replays_max = replayed;
    predicted_ = st;
    predicted_prev_ = prev;
    next_exec_tick_ = frame.tick + (last_cmd_number_ - last_ack_);
    have_prediction_ = true;

    // Visual smoothing of the correction of the newest predicted position.
    if (had && config_.predict && old_latest_cmd == last_cmd_number_) {
        const Vec3 d = old_latest.pm.origin - predicted_.pm.origin;
        if (d.x != 0.0f || d.y != 0.0f || d.z != 0.0f) {
            const f64 now = impl_->now;
            f32 keep = 0.0f;
            if (config_.smooth_time > 0.0f) {
                keep = 1.0f - static_cast<f32>((now - correction_time_) / static_cast<f64>(config_.smooth_time));
                if (keep < 0.0f) keep = 0.0f;
            }
            const Vec3 total = correction_start_ * keep + d;
            const bool teleport = sp.forced_angles_seq != old_latest.forced_angles_seq || sp.alive != old_latest.alive;
            if (config_.smooth_time <= 0.0f || teleport || grim::length(total) > kMaxSmoothDistance) {
                correction_start_ = Vec3();
                ++stats_.smoothing_snaps;
            } else {
                correction_start_ = total;
            }
            correction_time_ = now;
        }
    }
}

void NetClient::send_cmd_packet() {
    NetCmdPacket p;
    p.gamestate_id = gamestate_.gamestate_id;
    p.need_full_snapshot = need_full_;
    p.newest_snapshot_tick = newest_tick_;
    u32 first = last_cmd_number_;
    for (u32 k = 1; k < kCmdsPerPacket; ++k) {
        const u32 n = last_cmd_number_ - k;
        if (n == 0) break;
        const CmdSlot& s = impl_->cmds[n % kCmdRing];
        if (!s.valid || s.cmd.command_number != n) break;
        first = n;
    }
    p.count = last_cmd_number_ - first + 1;
    for (u32 i = 0; i < p.count; ++i) p.cmds[i] = impl_->cmds[(first + i) % kCmdRing].cmd;
    const u32 n = net_write_cmd_packet(p, impl_->packet, sizeof(impl_->packet));
    if (n == 0) return;
    if (impl_->conn.send_unreliable(impl_->packet, n)) {
        ++stats_.cmd_packets;
        stats_.cmd_bytes += n;
    }
}

void NetClient::generate_commands(f64 now, f64 dt, CmdSource* input) {
    GRIM_UNUSED(now);
    grim::ClockSync& sync = impl_->sync;
    if (!input || !sync.synced() || !have_snapshot_) return;
    // The command clock runs at the server's tick rate (the received server time, drift-corrected by ClockSync) plus a
    // lead that the server's command buffer reports steer (see handle_snapshot): only the number of commands produced
    // matters to the server, which runs one per tick.
    const f64 rate = static_cast<f64>(gamestate_.tick_rate ? gamestate_.tick_rate : 64);
    const f64 target = sync.received_server_time() * rate + static_cast<f64>(lead_adjust_);
    if (!cmd_clock_valid_) {
        cmd_clock_ = target;
        next_cmd_clock_tick_ = static_cast<i64>(std::floor(cmd_clock_)) + 1;
        cmd_clock_valid_ = true;
        return;
    }
    f64 correction = (target - cmd_clock_) * kClockCorrection / rate;
    correction = correction > kClockSlew ? kClockSlew : (correction < -kClockSlew ? -kClockSlew : correction);
    cmd_clock_ += dt * rate * (1.0 + correction);
    if (std::fabs(target - cmd_clock_) > kResnapTicks) {
        cmd_clock_ = target;
        ++stats_.cmd_resnaps;
        const i64 floor_tick = static_cast<i64>(std::floor(cmd_clock_));
        if (next_cmd_clock_tick_ > floor_tick + 1) next_cmd_clock_tick_ = floor_tick + 1;
    }
    PredictParams params;
    params.move_vars = &move_vars_;
    params.rules = &rules_;
    params.items = gamestate_.items;
    params.item_count = gamestate_.item_count;
    const i64 due = static_cast<i64>(std::floor(cmd_clock_));
    u32 generated = 0;
    while (next_cmd_clock_tick_ <= due) {
        if (generated == kMaxCmdsPerFrame) {
            next_cmd_clock_tick_ = due + 1;
            break;
        }
        UserCmd c{};
        input->build_cmd(*this, c);
        c.command_number = ++last_cmd_number_;
        if (c.command_number == 0) c.command_number = ++last_cmd_number_;  // 0 means "none"
        const f64 view_tick = std::floor(sync.received_server_time() * static_cast<f64>(gamestate_.tick_rate));
        c.tick = view_tick > 0.0 ? static_cast<u32>(view_tick) : 0u;
        if (c.tick > newest_tick_) c.tick = newest_tick_;
        c.interp_ticks = config_.interp_ticks;
        usercmd_sanitize(c);
        CmdSlot& s = impl_->cmds[c.command_number % kCmdRing];
        s.valid = true;
        s.cmd = c;
        s.flags = 0;
        s.exec_tick = next_exec_tick_;
        if (have_prediction_ && config_.predict) {
            predicted_prev_ = predicted_;
            PmoveEvents ev;
            s.flags = predict_player_cmd(predicted_, c, next_exec_tick_, pworld_, params, &ev);
            s.state = predicted_;
            if (ev.flags && predicted_event_count_ < kMaxPredictedEvents) {
                predicted_events_[predicted_event_count_].command_number = c.command_number;
                predicted_events_[predicted_event_count_].events = ev;
                ++predicted_event_count_;
            }
        } else if (has_server_player_) {
            predicted_prev_ = predicted_;
            s.state = server_player_;
        }
        ++next_exec_tick_;
        last_cmd_ = c;
        ++stats_.cmds_generated;
        send_cmd_packet();
        ++next_cmd_clock_tick_;
        ++generated;
    }
    if (generated > 1) ++stats_.cmd_bursts;
}

// ---- Interpolation ----

void NetClient::interpolate(f64 now) {
    GRIM_UNUSED(now);
    grim::ClockSync& sync = impl_->sync;
    interp_count_ = 0;
    extrapolating_ = false;
    if (!sync.synced()) return;
    const f64 t = sync.interpolation_tick();
    if (last_interp_tick_ >= 0.0 && t < last_interp_tick_ - 1e-9) ++stats_.interp_backwards;
    last_interp_tick_ = t;
    interp_tick_ = t;
    ++stats_.interp_frames;

    // Frames of this gamestate around t.
    const Frame* newest = nullptr;
    const Frame* oldest = nullptr;
    const Frame* a = nullptr;  // newest with tick <= t
    const Frame* b = nullptr;  // oldest with tick > t
    for (const Frame& f : impl_->frames) {
        if (!f.valid || f.gamestate_id != gamestate_.gamestate_id) continue;
        if (!newest || f.tick > newest->tick) newest = &f;
        if (!oldest || f.tick < oldest->tick) oldest = &f;
        const f64 ft = static_cast<f64>(f.tick);
        if (ft <= t && (!a || f.tick > a->tick)) a = &f;
        if (ft > t && (!b || f.tick < b->tick)) b = &f;
    }
    if (!newest) return;
    const Frame* from = nullptr;
    const Frame* to = nullptr;
    f32 frac = 0.0f;
    f64 extra_ticks = 0.0;
    if (!b) {
        to = newest;
        const f64 over = t - static_cast<f64>(newest->tick);
        if (over > static_cast<f64>(kMaxExtrapolateTicks)) {
            ++stats_.interp_frozen;
            extra_ticks = static_cast<f64>(kMaxExtrapolateTicks);
        } else if (over > 0.0) {
            ++stats_.interp_extrapolated;
            extra_ticks = over;
        }
        extrapolating_ = over > 0.0;
    } else if (!a) {
        ++stats_.interp_underflow;
        to = oldest;
    } else {
        from = a;
        to = b;
        frac = static_cast<f32>((t - static_cast<f64>(a->tick)) / static_cast<f64>(b->tick - a->tick));
    }
    const SnapshotEntity* te = impl_->ring + to->entity_pos % kEntityRingSize;
    const SnapshotEntity* fe = from ? impl_->ring + from->entity_pos % kEntityRingSize : nullptr;
    u32 fi = 0;
    const f64 eval_tick = from ? t : static_cast<f64>(to->tick) + extra_ticks;
    for (u32 i = 0; i < to->entity_count && interp_count_ < kMaxSnapshotEntities; ++i) {
        const SnapshotEntity& e = te[i];
        if (e.number == own_entity_ && own_entity_ != 0) continue;
        EntityState s = e.state;
        if (s.pos.type != TrajectoryType::Stationary) {
            s.origin = trajectory_position_at(s.pos, static_cast<f32>(eval_tick));
        } else if (fe) {
            while (fi < from->entity_count && fe[fi].number < e.number) ++fi;
            if (fi < from->entity_count && fe[fi].number == e.number) {
                const EntityState& p = fe[fi].state;
                const bool continuous = p.handle == s.handle && ((p.effect_bits ^ s.effect_bits) & kEfTeleport) == 0;
                if (continuous) {
                    s.origin = p.origin + (s.origin - p.origin) * frac;
                    s.velocity = p.velocity + (s.velocity - p.velocity) * frac;
                    for (int k = 0; k < 3; ++k) s.angles[k] = lerp_angle(p.angles[k], s.angles[k], frac);
                }
            }
        } else if (extra_ticks > 0.0) {
            s.origin = s.origin + s.velocity * static_cast<f32>(extra_ticks / static_cast<f64>(grim::kTickRate));
        }
        interp_[interp_count_++] = s;
    }
}

void NetClient::release_events() {
    const f64 t = interp_tick_;
    while (impl_->pending_count > 0 && released_count_ < kEventQueue) {
        const GameEvent& e = impl_->pending[impl_->pending_head];
        // An event of tick T shows in the snapshot of tick T + 1.
        if (static_cast<f64>(e.tick) + 1.0 > t) break;
        released_[released_count_++] = e;
        impl_->pending_head = (impl_->pending_head + 1) % kEventQueue;
        --impl_->pending_count;
        ++stats_.events_released;
    }
}

// ---- Local view and statistics ----

void NetClient::update_local_view(f64 now) {
    if (!has_server_player_) {
        view_.valid = false;
        return;
    }
    view_.valid = true;
    if (have_prediction_ && config_.predict) {
        view_.predicted = true;
        view_.state = predicted_;
        f32 alpha = 1.0f;
        if (cmd_clock_valid_) {
            const f64 a = cmd_clock_ - static_cast<f64>(next_cmd_clock_tick_ - 1);
            alpha = static_cast<f32>(a < 0.0 ? 0.0 : (a > 1.0 ? 1.0 : a));
        }
        const Vec3 p0 = predicted_prev_.pm.origin;
        const Vec3 p1 = predicted_.pm.origin;
        const bool jump = grim::length(p1 - p0) > kMaxSmoothDistance;
        view_.alpha = alpha;
        view_.origin = jump ? p1 : p0 + (p1 - p0) * alpha;
        view_.view_offset =
            predicted_prev_.pm.view_offset + (predicted_.pm.view_offset - predicted_prev_.pm.view_offset) * alpha;
        view_.velocity = predicted_.pm.velocity;
        f32 keep = 0.0f;
        if (config_.smooth_time > 0.0f) {
            keep = 1.0f - static_cast<f32>((now - correction_time_) / static_cast<f64>(config_.smooth_time));
            if (keep < 0.0f) keep = 0.0f;
        }
        view_.correction = correction_start_ * keep;
        view_.origin += view_.correction;
        view_.command_number = last_cmd_number_;
    } else {
        view_.predicted = false;
        view_.state = server_player_;
        view_.origin = server_player_.pm.origin;
        view_.velocity = server_player_.pm.velocity;
        view_.view_offset = server_player_.pm.view_offset;
        view_.correction = Vec3();
        view_.alpha = 1.0f;
        view_.command_number = server_player_.command_number;
    }
}

void NetClient::update_graph() {
    const grim::NetStats& n = impl_->conn.stats();
    graph_.ping_ms = n.rtt_ms;
    graph_.jitter_ms = n.jitter_ms;
    graph_.loss_in_pct = n.loss_in_pct;
    graph_.loss_out_pct = n.loss_out_pct;
    graph_.in_bytes_per_sec = n.bytes_in_per_sec;
    graph_.out_bytes_per_sec = n.bytes_out_per_sec;
    graph_.snapshot_bytes = stats_.last_snapshot_bytes;
    graph_.snapshot_bytes_avg =
        stats_.snapshots_received
            ? static_cast<f32>(static_cast<f64>(stats_.snapshot_bytes) / static_cast<f64>(stats_.snapshots_received))
            : 0.0f;
    graph_.prediction_errors = stats_.pred_errors;
    graph_.command_lead_ticks = lead_adjust_;
    graph_.interp_ms = static_cast<f32>(config_.interp_ticks) * 1000.0f / static_cast<f32>(grim::kTickRate);
    graph_.extrapolating = extrapolating_;
    graph_.snapshot_tick = newest_tick_;
    if (const Frame* f = find_frame(newest_tick_)) {
        graph_.server_frame_ms = static_cast<f32>(f->header.server_frame_us10) / 100.0f;
        graph_.server_cmd_buffer = f->header.cmd_buffer;
    }
}

}  // namespace game

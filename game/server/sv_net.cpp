// NetServer (see sv_net.h).
#include "game/server/sv_net.h"

#include <cstring>
#include <new>

#include "engine/bsp/cluster_cache.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/net/connection.h"
#include "engine/net/transport.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_spell.h"
#include "game/shared/game_types.h"
#include "game/shared/net_snapshot.h"

namespace game {

// ---- Cvars ----

namespace {

grim::Cvar rcon_password("rcon_password", "", grim::CVAR_SECRET, "Remote administration password (empty disables)");
grim::Cvar sv_rcon_unsafe("sv_rcon_unsafe", "0", grim::CVAR_SERVER | grim::CVAR_DEVELOPER,
                          "Permit plaintext rcon on development servers");
grim::Cvar sv_password("sv_password", "", grim::CVAR_SERVER | grim::CVAR_SECRET, "Server access password");
grim::Cvar sv_maxclients("sv_maxclients", "16", grim::CVAR_SERVER,
                         "Network clients accepted by the server (humans; bots count against sv_maxplayers)", 1.0f,
                         static_cast<f32>(kMaxPlayers));
grim::Cvar sv_port("sv_port", "27500", grim::CVAR_SERVER, "UDP port of the dedicated server (-port overrides)", 0.0f,
                   65535.0f);
grim::Cvar sv_snapshotrate("sv_snapshotrate", "64", grim::CVAR_SERVER,
                           "Snapshots per second sent to each client (at most the tick rate)", 1.0f, 128.0f);
grim::Cvar sv_maxrate("sv_maxrate", "0", grim::CVAR_SERVER,
                      "Upper bound of a client's rate in bytes/s (0 = the client's own rate)", 0.0f,
                      static_cast<f32>(kMaxRate));
grim::Cvar sv_cmd_maxbuffer("sv_cmd_maxbuffer", "16", grim::CVAR_SERVER,
                            "User commands buffered per client; older ones are dropped beyond this", 2.0f, 60.0f);
grim::Cvar sv_cmd_prebuffer("sv_cmd_prebuffer", "2", grim::CVAR_SERVER,
                            "Commands a client must have buffered before its first one runs", 0.0f, 8.0f);
grim::Cvar sv_pvs(
    "sv_pvs", "1", grim::CVAR_SERVER,
    "Send only entities in the PVS of a client's eye (dead: of its living teammates' eyes too), teammates and movers",
    0.0f, 1.0f);

NetServer* g_current = nullptr;

// ---- Constants ----

constexpr u32 kCmdBufferCapacity = 64;     // hard cap of the per-client command buffer
constexpr u32 kEntityRingSize = 2048;      // per-client snapshot entity storage (frames are contiguous; ~250 KB)
constexpr u32 kEventHistoryTicks = 32;     // ticks of events kept for re-sending
constexpr u32 kEventsPerTickStored = 128;  // events kept per tick (beyond: dropped, counted)
constexpr u32 kMaxEventCandidates = 256;   // per-client candidate events for one snapshot
constexpr u32 kRankedEventReserve = 32;    // of both, kept free for events that are more than sound and light
constexpr u32 kGamestateBufferBytes = kNetGameReliableBytes;
constexpr u32 kCmdFutureSlackTicks = 2;    // a command may claim to view at most this far ahead of the server
constexpr u32 kCmdMaxViewAgeTicks = 128;   // ... and at most this far behind (2 s) before being clamped
constexpr u32 kMaxMalformedPackets = 256;  // disconnect a client after this many malformed packets
constexpr u32 kMaxRepeatedCmds = 16;  // a client that sends nothing keeps its last input this many ticks, then stands
constexpr u32 kMaxHandshakesPerAddress = 4;  // connections of one address that have not said Hello yet ...
constexpr f64 kHandshakeSeconds = 3.0;       // ... and how long one may take
constexpr f32 kEventAudibleRadius = 2048.0f;
constexpr f64 kRateBurstSeconds = 0.25;

// ---- Per-client state ----

struct SvFrame {
    bool valid = false;
    bool acked = false;
    bool has_player = false;
    u16 gamestate_id = 0;
    u16 sequence = 0;
    u32 tick = 0;
    u64 entity_pos = 0;  // running position in the client's entity ring
    u32 entity_count = 0;
    u32 cs_serial = 0;
    u32 events_complete_tick = 0;
    u64 move_vars_hash = 0;
    u64 rules_hash = 0;
    PlayerState player;
};

enum class ClientState : u8 {
    Free,
    Handshaking,  // NetConnection handshake in progress
    Connected,    // welcomed; waiting for a map (gamestate)
    Primed,       // gamestate sent; waiting for begin
    Active,       // in the world, receiving snapshots
};

struct SvClient {
    ClientState state = ClientState::Free;
    grim::NetConnection conn;
    grim::PeerId peer = grim::kInvalidPeerId;
    u32 index = 0;
    f64 connect_time = 0.0;      // when the transport connection opened
    grim::FixedString<32> name;  // as the world spells it once the client has a player
    i32 slot = -1;
    u16 gamestate_id = 0;  // id of the last gamestate sent
    // Begin parameters.
    u32 rate = kDefaultRate;
    u8 interp_ticks = 2;
    u32 snapshot_interval = 1;
    f64 rate_tokens = 0.0;
    // Commands.
    UserCmd cmds[kCmdBufferCapacity];
    u32 cmd_count = 0;
    bool have_executed = false;
    bool started = false;
    u32 last_executed = 0;
    UserCmd last_cmd{};
    u32 last_cmd_tick = 0;
    bool starved_this_tick = false;
    u32 repeated_cmds = 0;  // ticks in a row without a new command
    u64 buffer_depth_sum = 0;
    u64 buffer_depth_samples = 0;
    // Snapshots.
    SvFrame frames[kSnapshotBackup];
    u32 next_frame = 0;
    SnapshotEntity* ring = nullptr;
    u64 ring_head = 0;  // running end of the newest frame
    u32 last_snapshot_tick = 0;
    bool sent_any_snapshot = false;
    u32 events_acked_tick = 0;
    u32 cs_reliable_serial = 0;  // config strings delivered by kSvcConfigStrings up to this serial
    bool need_full = false;
    u32 malformed = 0;
    NetServerClientInfo info;  // counters (net fields filled on query)
};

struct EventTickSlot {
    bool valid = false;
    u32 tick = 0;
    u32 count = 0;
    GameEvent events[kEventsPerTickStored];
};

bool replicated_type(const EntityState& s) {
    switch (static_cast<EntityType>(s.type)) {
        case EntityType::Info:
        case EntityType::Trigger:
        case EntityType::Light: return s.model_id != 0;
        // Glows and flames: the client draws them from the map (cl_map_fx.h). One with a brush model (a fog
        // volume) is sent, because prediction must know that it is not solid.
        case EntityType::Effect: return s.brush_model >= 0;
        case EntityType::Sound: return s.loop_sound != 0;  // silent, or a loop the client plays from the map
        default: return true;
    }
}

bool global_event(GameEventType type) {
    switch (type) {
        case GameEventType::Kill:
        case GameEventType::Message:
        case GameEventType::LightStyle: return true;
        default: return false;
    }
}

f64 now_seconds(const grim::NetClock* clock) { return clock ? clock->now() : grim::time_seconds(); }

}  // namespace

// ---- Server state ----

struct NetServerState {
    struct Attempts {
        u32 ip = 0;
        f64 failures[5]{};
        u32 count = 0;
        f64 blocked = 0;
    };
    Attempts joins[256]{}, admins[256]{};

    grim::Transport* transport = nullptr;
    NetServerConfig config;
    u32 max_clients = 0;
    SvClient clients[kMaxPlayers];
    GameWorld* world = nullptr;
    u16 gamestate_id = 0;
    u64 gamestate_move_vars_hash = 0;
    u64 gamestate_rules_hash = 0;
    u32 gamestate_cs_serial = 0;
    NetBaselines* baselines = nullptr;
    u8* gamestate_buffer = nullptr;
    // Per tick.
    EntityState* states = nullptr;  // [kMaxEntities] filled once per tick
    u8* state_valid = nullptr;      // [kMaxEntities]
    u32 state_high = 0;
    grim::ClusterCache clusters[kMaxEntities];  // where each entity can be seen from
    EventTickSlot* event_history = nullptr;     // [kEventHistoryTicks]
    SnapshotEntity relevant[kMaxSnapshotEntities];
    GameEvent candidates[kMaxEventCandidates];
    u8 relevant_bits[kMaxEntities / 8] = {};
    u8 packet[kNetGamePayloadBytes + 16] = {};
    f64 frame_start = 0.0;
    NetServerStats stats;
    bool running = false;

    // Effective settings for this tick.
    u32 snapshot_rate() const {
        const u32 r = config.use_cvars ? static_cast<u32>(sv_snapshotrate.i()) : config.snapshot_rate;
        return r < 1 ? 1 : r;
    }
    u32 max_rate() const { return config.use_cvars ? static_cast<u32>(sv_maxrate.i()) : config.max_rate; }
    // Bytes per second this client's snapshots may use: its own `rate`, limited by the server's cap (sv_maxrate, 0 =
    // none).
    u32 effective_rate(u32 client_rate) const {
        u32 cap = max_rate();
        if (cap == 0) return client_rate;
        if (cap < kMinRate) cap = kMinRate;
        return client_rate < cap ? client_rate : cap;
    }
    u32 cmd_max_buffer() const {
        u32 v = config.use_cvars ? static_cast<u32>(sv_cmd_maxbuffer.i()) : config.cmd_max_buffer;
        if (v < 2) v = 2;
        return v > kCmdBufferCapacity - 4 ? kCmdBufferCapacity - 4 : v;
    }
    u32 cmd_prebuffer() const {
        return config.use_cvars ? static_cast<u32>(sv_cmd_prebuffer.i()) : config.cmd_prebuffer;
    }
    bool pvs() const { return config.use_cvars ? sv_pvs.b() : config.pvs; }
    u32 max_players() const {
        const u32 v = config.max_players ? config.max_players : static_cast<u32>(sv_maxplayers.i());
        return v > kMaxPlayers ? kMaxPlayers : v;
    }
    f64 now() const { return now_seconds(config.clock); }
};

namespace {

// ---- Helpers ----

SvClient* find_client(NetServerState& s, grim::PeerId peer) {
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        if (c.state != ClientState::Free && c.peer == peer) return &c;
    }
    return nullptr;
}

// Clients whose player is in the world (counted by world.player_count()).
u32 count_in_world(const NetServerState& s) {
    u32 n = 0;
    for (u32 i = 0; i < s.max_clients; ++i) {
        const SvClient& c = s.clients[i];
        n += (c.state != ClientState::Free && c.slot >= 0) ? 1u : 0u;
    }
    return n;
}

u32 connected_clients(const NetServerState& s) {
    u32 n = 0;
    for (u32 i = 0; i < s.max_clients; ++i) {
        const ClientState st = s.clients[i].state;
        n += (st == ClientState::Connected || st == ClientState::Primed || st == ClientState::Active) ? 1u : 0u;
    }
    return n;
}

void reset_snapshots(SvClient& c) {
    for (SvFrame& f : c.frames) f = SvFrame{};
    c.next_frame = 0;
    c.ring_head = 0;
    c.sent_any_snapshot = false;
    c.need_full = false;
}

void reset_commands(SvClient& c) {
    c.cmd_count = 0;
    c.have_executed = false;
    c.started = false;
    c.last_executed = 0;
    c.last_cmd = UserCmd{};
    c.last_cmd_tick = 0;
    c.starved_this_tick = false;
    c.repeated_cmds = 0;
}

void on_delivery(void* user, u16 sequence, bool delivered) {
    SvClient* c = static_cast<SvClient*>(user);
    if (!delivered) return;
    for (SvFrame& f : c->frames) {
        if (!f.valid || f.acked || f.sequence != sequence) continue;
        f.acked = true;
        if (f.gamestate_id == c->gamestate_id && f.events_complete_tick > c->events_acked_tick) {
            c->events_acked_tick = f.events_complete_tick;
        }
        break;
    }
}

// Removes the client's player from the world (when it is ours).
void remove_player(NetServerState& s, SvClient& c) {
    if (c.slot >= 0 && s.world && s.world->loaded()) {
        const PlayerComponent* p = s.world->player(static_cast<u32>(c.slot));
        if (p && !p->bot) s.world->remove_player(static_cast<u32>(c.slot));
    }
    c.slot = -1;
}

void free_client(NetServerState& s, SvClient& c) {
    remove_player(s, c);
    c.conn.reset();
    c.state = ClientState::Free;
    c.peer = grim::kInvalidPeerId;
    reset_commands(c);
    reset_snapshots(c);
}

void drop_client(NetServerState& s, SvClient& c, u32 reason, const char* text) {
    if (c.state == ClientState::Free) return;
    grim::log_info("net: dropping client %u '%s': %s", c.index, c.name.c_str(), text);
    c.conn.disconnect(reason, text);
    ++s.stats.disconnects;
    if (reason == grim::kNetDisconnectProtocolError || reason == kNetGameDisconnectBadMessage)
        ++s.stats.protocol_errors;
    free_client(s, c);
}

// ---- Gamestate ----

void build_baselines(NetServerState& s, const GameWorld& world) {
    s.baselines->clear();
    const u32 hw = world.entities().high_water();
    for (u32 i = 1; i < hw && i < kMaxEntities; ++i) {
        EntityState st;
        if (!world.fill_entity_state(i, st) || !replicated_type(st)) continue;
        // Players come and go: no baselines for player slots.
        if (static_cast<EntityType>(st.type) == EntityType::Player) continue;
        s.baselines->states[i] = st;
        s.baselines->valid[i] = 1;
    }
}

void send_gamestate(NetServerState& s, SvClient& c) {
    if (!s.world || !s.world->loaded() || !c.conn.is_connected()) return;
    const GameWorld& w = *s.world;
    NetGamestateInfo info;
    info.sim_version = kGameSimVersion;
    info.gamestate_id = s.gamestate_id;
    info.tick_rate = static_cast<u16>(grim::kTickRate);
    info.server_tick = w.tick();
    const u32 rate = s.snapshot_rate();
    const u32 interval =
        rate >= static_cast<u32>(grim::kTickRate) ? 1u : (static_cast<u32>(grim::kTickRate) + rate - 1) / rate;
    info.snapshot_interval = static_cast<u16>(interval);
    info.client_slot = c.slot >= 0 ? static_cast<u8>(c.slot) : 0xFF;
    info.map_name.assign(w.map_name());
    info.map_hash = w.map_hash();
    info.move_vars = w.move_vars();
    info.rules = w.rules();
    info.cs_serial = w.config_strings().serial();
    info.item_count = w.items().count() < kCsMaxItems ? w.items().count() : kCsMaxItems;
    const SpellWorld* spells = sv_spell_world(w);
    for (u32 i = 0; i < info.item_count && i < kCsMaxItems; ++i) {
        const ItemDef& def = w.items().at(i);
        const ItemSpellDef* spell = spells ? spells->spells.item(static_cast<u16>(i)) : nullptr;
        PlayerItem& item = info.items[i];
        item.move_speed = def.move_speed;
        item.move_speed_zoomed = def.move_speed_zoomed;
        item.slot = def.slot;
        item.zoom_levels = spell ? static_cast<u8>(spell_zoom_levels(*spell)) : u8{0};
    }
    const u32 n =
        net_write_gamestate(info, w.config_strings(), *s.baselines, s.gamestate_buffer, kGamestateBufferBytes);
    if (n == 0) {
        grim::log_error("net: gamestate of %.*s does not fit %u bytes", static_cast<int>(w.map_name().size()),
                        w.map_name().data(), kGamestateBufferBytes);
        drop_client(s, c, kNetGameDisconnectBadMessage, "gamestate too large");
        return;
    }
    if (!c.conn.send_reliable(s.gamestate_buffer, n)) {
        drop_client(s, c, grim::kNetDisconnectProtocolError, "cannot send the gamestate");
        return;
    }
    c.gamestate_id = s.gamestate_id;
    c.state = ClientState::Primed;
    reset_snapshots(c);
    reset_commands(c);
    ++s.stats.gamestates_sent;
    s.stats.gamestate_bytes += n;
    grim::log_debug("net: gamestate %u (%u bytes) to client %u", s.gamestate_id, n, c.index);
}

// ---- Incoming messages ----

void handle_begin(NetServerState& s, SvClient& c, const u8* data, u32 size) {
    NetBegin b;
    if (!net_read_begin(data, size, &b)) {
        drop_client(s, c, kNetGameDisconnectBadMessage, "malformed begin");
        return;
    }
    if (c.state != ClientState::Primed || b.gamestate_id != c.gamestate_id || !s.world || !s.world->loaded()) {
        return;  // stale begin (a newer gamestate is on its way)
    }
    GameWorld& w = *s.world;
    if (c.slot >= 0) {
        const PlayerComponent* p = w.player(static_cast<u32>(c.slot));
        if (!p || p->bot || p->name.view() != c.name.view()) c.slot = -1;
    }
    if (c.slot < 0) {
        const u8 team = sv_join_team();
        if (w.player_count() >= s.max_players()) sv_bots_make_room(team);
        if (w.player_count() >= s.max_players()) {
            drop_client(s, c, kNetGameDisconnectWorldFull, "server is full (sv_maxplayers)");
            return;
        }
        c.slot = w.add_player(c.name.view(), sv_join_team(), false);
        if (c.slot < 0) {
            drop_client(s, c, kNetGameDisconnectWorldFull, "no free player slot");
            return;
        }
        // The world cleans names: keep its spelling, by which a restart finds the player again.
        c.name.assign(w.player(static_cast<u32>(c.slot))->name.view());
    }
    c.rate = b.rate < kMinRate ? kMinRate : (b.rate > kMaxRate ? kMaxRate : b.rate);
    c.interp_ticks = b.interp_ticks > 8 ? 8 : b.interp_ticks;
    const u32 server_rate = s.snapshot_rate();
    u32 want = b.snapshot_rate == 0 ? server_rate : b.snapshot_rate;
    if (want > server_rate) want = server_rate;
    c.snapshot_interval =
        want >= static_cast<u32>(grim::kTickRate) ? 1u : (static_cast<u32>(grim::kTickRate) + want - 1) / want;
    c.rate_tokens = 0.0;
    reset_commands(c);
    reset_snapshots(c);
    c.events_acked_tick = w.tick() > 0 ? w.tick() - 1 : 0;
    c.cs_reliable_serial = s.gamestate_cs_serial;
    c.state = ClientState::Active;
    grim::log_info("net: client %u '%s' entered the game in slot %d (rate %u, %u snapshots/s)", c.index, c.name.c_str(),
                   c.slot, s.effective_rate(c.rate), static_cast<u32>(grim::kTickRate) / c.snapshot_interval);
}

// Inserts a validated command into the sorted buffer.
void insert_cmd(NetServerState& s, SvClient& c, UserCmd cmd, u32 world_tick) {
    NetServerClientInfo& st = c.info;
    if (c.have_executed && static_cast<i32>(cmd.command_number - c.last_executed) <= 0) {
        ++st.cmds_redundant;
        return;
    }
    for (u32 i = 0; i < c.cmd_count; ++i) {
        if (c.cmds[i].command_number == cmd.command_number) {
            ++st.cmds_redundant;
            return;
        }
    }
    // Time travel: a command cannot have been sampled while viewing a tick the
    // server has not produced yet.
    if (cmd.tick > world_tick + kCmdFutureSlackTicks) {
        ++st.cmds_rejected;
        return;
    }
    bool clamped = usercmd_sanitize(cmd);
    if (cmd.interp_ticks > 8) {
        cmd.interp_ticks = 8;
        clamped = true;
    }
    if (world_tick > kCmdMaxViewAgeTicks && cmd.tick + kCmdMaxViewAgeTicks < world_tick) {
        cmd.tick = world_tick - kCmdMaxViewAgeTicks;
        clamped = true;
    }
    if (clamped) ++st.cmds_clamped;
    ++st.cmds_received;
    // Sorted insert (the buffer is small).
    u32 pos = c.cmd_count;
    while (pos > 0 && static_cast<i32>(c.cmds[pos - 1].command_number - cmd.command_number) > 0) --pos;
    if (c.cmd_count == kCmdBufferCapacity) {
        // Hard cap: drop the oldest.
        if (pos == 0) {
            ++st.cmds_overflow;
            return;
        }
        std::memmove(&c.cmds[0], &c.cmds[1], sizeof(UserCmd) * (c.cmd_count - 1));
        --c.cmd_count;
        --pos;
        ++st.cmds_overflow;
    }
    std::memmove(&c.cmds[pos + 1], &c.cmds[pos], sizeof(UserCmd) * (c.cmd_count - pos));
    c.cmds[pos] = cmd;
    ++c.cmd_count;
    GRIM_UNUSED(s);
}

void handle_move(NetServerState& s, SvClient& c, const u8* data, u32 size) {
    NetCmdPacket p;
    if (!net_read_cmd_packet(data, size, &p)) {
        ++c.info.cmd_packets_malformed;
        if (++c.malformed > kMaxMalformedPackets)
            drop_client(s, c, grim::kNetDisconnectProtocolError, "malformed packets");
        return;
    }
    ++c.info.cmd_packets;
    if (c.state != ClientState::Active || p.gamestate_id != c.gamestate_id || !s.world) {
        c.info.cmds_rejected += p.count;  // previous map or not in the game yet
        return;
    }
    if (p.need_full_snapshot) c.need_full = true;
    const u32 tick = s.world->tick();
    for (u32 i = 0; i < p.count; ++i) insert_cmd(s, c, p.cmds[i], tick);
}

// A player command (kClcCommand: buy, sell, drop, give, ready) for the client's own player.
void print_to(SvClient& c, std::string_view text) {
    NetConsoleMessage msg;
    msg.text.assign(text);
    u8 bytes[600];
    const u32 n = net_write_console(kSvcPrint, msg, bytes, sizeof(bytes));
    if (n) c.conn.send_reliable(bytes, n);
}

void handle_command(NetServerState& s, SvClient& c, const u8* data, u32 size) {
    NetClientCommand cmd;
    if (!net_read_client_command(data, size, &cmd)) {
        drop_client(s, c, kNetGameDisconnectBadMessage, "malformed command");
        return;
    }
    if (c.state != ClientState::Active || cmd.gamestate_id != c.gamestate_id || c.slot < 0 || !s.world) return;
    if (!sv_player_command(static_cast<u32>(c.slot), cmd.text.view())) {
        if (cmd.text.view().starts_with("jointeam"))
            print_to(c, "jointeam refused: choose an available side during warmup");
        grim::log_debug("net: client %u command refused", c.index);
    }
}

bool authenticate(NetServerState::Attempts (&table)[256], u32 ip, f64 now, std::string_view expected,
                  std::string_view supplied) {
    auto* entry = &table[0];
    for (auto& a : table) {
        if (a.count && a.ip == ip) {
            entry = &a;
            break;
        }
        if (!a.count || a.failures[a.count - 1] < (entry->count ? entry->failures[entry->count - 1] : -1)) entry = &a;
    }
    auto& a = *entry;
    if (a.ip != ip) a = {};
    if (now < a.blocked) return false;
    volatile unsigned diff = static_cast<unsigned>(expected.size() ^ supplied.size());
    for (grim::usize i = 0; i < 63; ++i) {
        const unsigned x = i < expected.size() ? static_cast<unsigned char>(expected[i]) : 0u;
        const unsigned y = i < supplied.size() ? static_cast<unsigned char>(supplied[i]) : 0u;
        diff = diff | (x ^ y);
    }
    if (!diff && expected.size() <= 63) return true;
    a.ip = ip;
    u32 n = 0;
    for (u32 i = 0; i < a.count; ++i)
        if (now - a.failures[i] < 60) a.failures[n++] = a.failures[i];
    a.failures[n++] = now;
    a.count = n;
    if (n == 5) a.blocked = now + 60;
    return false;
}

// Log sinks run under the logger lock. Collect only this thread's output,
// and send after execution (a command can itself kick the caller).
struct RconOutput {
    grim::FixedString<512> lines[64];
    u32 count = 0;
};
thread_local RconOutput* capture = nullptr;
void collect_line(grim::LogLevel, const char* line, void*) {
    if (!capture || capture->count >= 64) return;
    auto& dst = capture->lines[capture->count++];
    for (; *line; ++line)
        if (*line >= 32 && *line < 127) dst.append_char(*line);
}
void handle_rcon(NetServerState& s, SvClient& c, const grim::NetMessage& m) {
    NetConsoleMessage msg;
    if (c.state != ClientState::Active || !net_read_console(kClcRcon, m.data, m.size, &msg)) return;
    const auto address = c.conn.address();
    if (!s.transport->encrypted() && !sv_rcon_unsafe.b()) {
        print_to(c, "rcon requires encryption");
        return;
    }
    if (rcon_password.view().empty() ||
        !authenticate(s.admins, address.ipv4, s.now(), rcon_password.view(), msg.password.view())) {
        grim::log_warn("rcon: %s denied", address.to_string().c_str());
        print_to(c, "rcon denied");
        return;
    }
    const auto line = msg.text.view();
    const bool sensitive = grim::str_icontains(line, "password") || grim::str_icontains(line, "connect") ||
                           grim::str_icontains(line, "rcon");
    grim::log_info("rcon: %s %s", address.to_string().c_str(), sensitive ? "[redacted]" : msg.text.c_str());
    RconOutput output;
    if (!grim::log_add_sink(collect_line, nullptr)) return;
    capture = &output;
    grim::cmd_execute_string(line, grim::CmdSource::Console);
    capture = nullptr;
    grim::log_remove_sink(collect_line, nullptr);
    for (u32 i = 0; i < output.count && c.conn.is_connected(); ++i) print_to(c, output.lines[i].view());
}

void handle_message(NetServerState& s, SvClient& c, const grim::NetMessage& m) {
    switch (m.type) {
        case grim::NetMessageType::ClientHello: {
            const auto auth = c.conn.hello().connect_data.view();
            const auto split = auth.find("&p=");
            grim::FixedString<32> build;
            if (auth.starts_with("b=") && split != std::string_view::npos && split > 2 && split <= 33)
                build.assign(auth.substr(2, split - 2));
            const auto password = split == std::string_view::npos ? std::string_view{} : auth.substr(split + 3);
            if (!sv_password.view().empty() &&
                !authenticate(s.joins, c.conn.address().ipv4, s.now(), sv_password.view(), password)) {
                grim::log_warn("net: %s bad password", c.conn.address().to_string().c_str());
                c.conn.reject(kNetGameDisconnectBadPassword, "wrong password");
                ++s.stats.rejects;
                free_client(s, c);
                return;
            }
            if (build.view() != GAME_BUILD_ID) {
                char reason[160];
                grim::str_format(reason, sizeof(reason), "the server runs build %s, you have %.*s", GAME_BUILD_ID,
                                 static_cast<int>(build.size()), build.c_str());
                grim::log_warn("net: client build %.*s", static_cast<int>(build.size()), build.c_str());
                c.conn.reject(kNetGameDisconnectVersion, reason);
                ++s.stats.rejects;
                free_client(s, c);
                return;
            }

            if (connected_clients(s) >= s.max_clients) {
                c.conn.reject(grim::kNetDisconnectServerFull, "server is full");
                ++s.stats.rejects;
                free_client(s, c);
                return;
            }
            u32 replaceable = 0;
            if (s.world && sv_bots_auto())
                for (u32 i = 0; i < kMaxPlayers; ++i) {
                    const auto* player = s.world->player(i);
                    if (player && player->bot) ++replaceable;
                }
            // Room in the world: its players plus connected clients still
            // without one, plus this client.
            if (s.world && s.world->loaded() &&
                s.world->player_count() + (connected_clients(s) - count_in_world(s)) + 1 >
                    s.max_players() + replaceable) {
                c.conn.reject(grim::kNetDisconnectServerFull, "server is full (sv_maxplayers)");
                ++s.stats.rejects;
                free_client(s, c);
                return;
            }
            const char* info = s.config.server_info.empty() ? hostname.str() : s.config.server_info.c_str();
            if (!c.conn.accept(c.index + 1, static_cast<u16>(grim::kTickRate), info)) {
                free_client(s, c);
                return;
            }
            c.name.assign(c.conn.hello().client_name.view());
            if (c.name.empty()) c.name.assign("player");
            c.state = ClientState::Connected;
            c.slot = -1;
            c.malformed = 0;
            c.info = NetServerClientInfo{};
            ++s.stats.connects;
            grim::log_info("net: client %u '%s' connected from %s", c.index, c.name.c_str(),
                           c.conn.address().to_string().c_str());
            if (s.world && s.world->loaded()) send_gamestate(s, c);
            return;
        }
        case grim::NetMessageType::Reliable: {
            if (m.size == 0) return;
            switch (m.data[0]) {
                case kClcRcon: handle_rcon(s, c, m); return;
                case kClcBegin: handle_begin(s, c, m.data, m.size); return;
                case kClcCommand: handle_command(s, c, m.data, m.size); return;
                default: drop_client(s, c, kNetGameDisconnectBadMessage, "unexpected reliable message"); return;
            }
        }
        case grim::NetMessageType::Unreliable: {
            if (m.size == 0) return;
            if (m.data[0] == kClcMove) {
                handle_move(s, c, m.data, m.size);
            } else {
                ++c.info.cmd_packets_malformed;
                if (++c.malformed > kMaxMalformedPackets) {
                    drop_client(s, c, grim::kNetDisconnectProtocolError, "malformed packets");
                }
            }
            return;
        }
        case grim::NetMessageType::Disconnected: {
            grim::log_info("net: client %u '%s' disconnected: %s (%s)", c.index, c.name.c_str(), m.text,
                           grim::net_disconnect_reason_name(m.reason));
            ++s.stats.disconnects;
            if (m.reason == grim::kNetDisconnectTimeout) ++s.stats.timeouts;
            if (m.reason == grim::kNetDisconnectProtocolError) ++s.stats.protocol_errors;
            free_client(s, c);
            return;
        }
        default: return;
    }
}

// Connections from the address of `address` that have not completed the handshake. This machine is trusted.
u32 waiting_handshakes(const NetServerState& s, const grim::NetAddress& address) {
    if (!address.is_ipv4() || (address.ipv4 >> 24) == 127u) return 0;
    u32 n = 0;
    for (u32 i = 0; i < s.max_clients; ++i) {
        const SvClient& c = s.clients[i];
        if (c.state == ClientState::Handshaking && c.conn.address().ipv4 == address.ipv4) ++n;
    }
    return n;
}

void poll_transport(NetServerState& s) {
    grim::NetEvent ev;
    while (s.transport->poll(&ev)) {
        if (ev.type == grim::NetEventType::Connected) {
            SvClient* c = nullptr;
            for (u32 i = 0; i < s.max_clients; ++i) {
                if (s.clients[i].state == ClientState::Free) {
                    c = &s.clients[i];
                    break;
                }
            }
            if (!c || waiting_handshakes(s, ev.address) >= kMaxHandshakesPerAddress) {
                s.transport->disconnect(ev.peer, grim::kNetDisconnectServerFull);
                ++s.stats.rejects;
                continue;
            }
            grim::NetConnectionConfig cfg;
            cfg.protocol_version = kNetGameProtocol;
            cfg.timeout_seconds = s.config.timeout_seconds;
            cfg.clock = s.config.clock;
            c->conn.init_server(*s.transport, ev.peer, ev.address, cfg);
            c->conn.set_delivery_callback(&on_delivery, c);
            c->peer = ev.peer;
            c->state = ClientState::Handshaking;
            c->connect_time = s.now();
            c->slot = -1;
            reset_commands(*c);
            reset_snapshots(*c);
            continue;
        }
        SvClient* c = find_client(s, ev.peer);
        if (!c) continue;  // unknown or stale peer: ignored
        grim::NetMessage m;
        if (c->conn.process(ev, &m)) handle_message(s, *c, m);
    }
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        if (c.state == ClientState::Free) continue;
        grim::NetMessage m;
        if (c.conn.update(&m)) handle_message(s, c, m);
        if (c.state == ClientState::Handshaking && s.now() - c.connect_time > kHandshakeSeconds) {
            drop_client(s, c, grim::kNetDisconnectTimeout, "no handshake");
        }
    }
}

// ---- Commands ----

void feed_commands(NetServerState& s, GameWorld& w) {
    const u32 max_buffer = s.cmd_max_buffer();
    const u32 prebuffer = s.cmd_prebuffer();
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        c.starved_this_tick = false;
        if (c.state != ClientState::Active || c.slot < 0) continue;
        const PlayerComponent* p = w.player(static_cast<u32>(c.slot));
        if (!p || p->bot) {
            // The host removed the player (kick, map change): back into the game on the next gamestate.
            c.slot = -1;
            continue;
        }
        NetServerClientInfo& st = c.info;
        // Too far ahead (client clock running fast, or a burst after a stall):
        // drop the oldest commands beyond the buffer size.
        while (c.cmd_count > max_buffer) {
            const u32 n = c.cmds[0].command_number;
            std::memmove(&c.cmds[0], &c.cmds[1], sizeof(UserCmd) * (c.cmd_count - 1));
            --c.cmd_count;
            ++st.cmds_overflow;
            if (!c.have_executed || static_cast<i32>(n - c.last_executed) > 0) {
                c.last_executed = n;
                c.have_executed = true;
            }
        }
        if (!c.started) {
            if (c.cmd_count == 0 || c.cmd_count < prebuffer) continue;  // the world idles the player
            c.started = true;
        }
        if (c.cmd_count > 0) {
            UserCmd cmd = c.cmds[0];
            std::memmove(&c.cmds[0], &c.cmds[1], sizeof(UserCmd) * (c.cmd_count - 1));
            --c.cmd_count;
            if (c.have_executed && cmd.command_number != c.last_executed + 1) {
                st.cmds_lost += cmd.command_number - c.last_executed - 1;
            }
            if (c.have_executed && cmd.tick < c.last_cmd_tick) {
                cmd.tick = c.last_cmd_tick;  // view time never goes backwards
                ++st.cmds_clamped;
            }
            c.last_executed = cmd.command_number;
            c.have_executed = true;
            c.last_cmd = cmd;
            c.last_cmd_tick = cmd.tick;
            ++st.cmds_executed;
            c.repeated_cmds = 0;
            w.set_player_cmd(static_cast<u32>(c.slot), cmd);
        } else {
            ++st.cmds_starved;
            c.starved_this_tick = true;
            // A client that is gone for longer stands still: the world idles a player without a command.
            if (++c.repeated_cmds > kMaxRepeatedCmds) continue;
            // Starved: repeat the last command (movement and held buttons; no one-shot actions). It keeps the last
            // command number, so the acknowledgement does not advance.
            UserCmd dup = c.last_cmd;
            dup.item_select = 0;
            dup.buttons = static_cast<u16>(dup.buttons & ~(kButtonDrop | kButtonInspect));
            w.set_player_cmd(static_cast<u32>(c.slot), dup);
        }
        c.buffer_depth_sum += c.cmd_count;
        ++c.buffer_depth_samples;
    }
}

// ---- Snapshots ----

void record_events(NetServerState& s, const GameWorld& w) {
    if (w.tick() == 0) return;
    const u32 tick = w.tick() - 1;
    EventTickSlot& slot = s.event_history[tick % kEventHistoryTicks];
    slot.valid = true;
    slot.tick = tick;
    slot.count = 0;
    for (const GameEvent& e : w.events()) {
        const u32 room = kEventsPerTickStored - (event_is_cosmetic(e.type) ? kRankedEventReserve : 0u);
        if (slot.count >= room) {
            ++s.stats.events_history_dropped;
            continue;
        }
        GameEvent& d = slot.events[slot.count++];
        d = e;
        d.tick = tick;
    }
}

void fill_states(NetServerState& s, const GameWorld& w) {
    const u32 hw = w.entities().high_water();
    s.state_high = hw < kMaxEntities ? hw : kMaxEntities;
    for (u32 i = 0; i < s.state_high; ++i) {
        s.state_valid[i] = 0;
        if (i == 0) continue;
        if (!w.fill_entity_state(i, s.states[i])) continue;
        if (!replicated_type(s.states[i])) continue;
        s.state_valid[i] = 1;
    }
}

grim::Bounds entity_bounds(const EntityState& e) {
    Vec3 mins(static_cast<f32>(e.mins[0]), static_cast<f32>(e.mins[1]), static_cast<f32>(e.mins[2]));
    Vec3 maxs(static_cast<f32>(e.maxs[0]), static_cast<f32>(e.maxs[1]), static_cast<f32>(e.maxs[2]));
    if (!(maxs.x > mins.x) || !(maxs.y > mins.y) || !(maxs.z > mins.z)) {
        mins = Vec3(-16.0f);
        maxs = Vec3(16.0f);
    }
    return grim::Bounds(e.origin + mins, e.origin + maxs);
}

// The places a client looks from, with their PVS clusters: its own eye and, for a dead player of a team, the eye of
// every living teammate (it may spectate any of them, and changes between them without asking the server).
struct ClientEyes {
    Vec3 eye[kMaxPlayers + 1];
    i32 cluster[kMaxPlayers + 1] = {};
    u32 count = 0;
    bool pvs = false;  // cull by the PVS (off with sv_pvs 0 and when an eye is outside the world)

    void add(const GameWorld& w, Vec3 position) {
        eye[count] = position;
        cluster[count] = w.bsp().cluster_for_point(position);
        pvs = (count == 0 || pvs) && cluster[count] >= 0;
        ++count;
    }
    bool bounds_visible(const GameWorld& w, grim::ClusterCache& clusters, const grim::Bounds& bounds) const {
        return !pvs || clusters.visible_from(w.bsp(), cluster, count, bounds);
    }
    bool point_visible(const GameWorld& w, Vec3 point) const {
        const i32 target = pvs ? w.bsp().cluster_for_point(point) : -1;
        for (u32 i = 0; pvs && i < count; ++i) {
            if (w.bsp().cluster_visible(cluster[i], target)) return true;
        }
        return !pvs;
    }
    bool within(Vec3 point, f32 radius) const {
        for (u32 i = 0; i < count; ++i) {
            if (grim::length_sq(point - eye[i]) <= radius * radius) return true;
        }
        return false;
    }
};

ClientEyes client_eyes(const NetServerState& s, const GameWorld& w, const PlayerState* ps) {
    ClientEyes eyes;
    if (!ps) return eyes;
    eyes.add(w, ps->pm.origin + Vec3(0.0f, 0.0f, pmove_hull_eye_offset(ps->pm)));
    if (!ps->alive && ps->team != kTeamNone) {
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const u32 i = GameWorld::player_entity_index(slot);
            if (i >= s.state_high || !s.state_valid[i] || slot == ps->slot) continue;
            const EntityState& e = s.states[i];
            if (e.team != ps->team || (e.effect_bits & (kEfDead | kEfHidden))) continue;
            eyes.add(w, e.origin + Vec3(0.0f, 0.0f, e.duck_frac > 127 ? kEyeOffsetDuck : kEyeOffsetStand));
        }
    }
    eyes.pvs = eyes.pvs && s.pvs();
    return eyes;
}

// Builds the relevant entity set of a client (sorted by number) into s.relevant.
u32 select_entities(NetServerState& s, const GameWorld& w, const SvClient& c, const PlayerState* ps,
                    const ClientEyes& eyes) {
    std::memset(s.relevant_bits, 0, sizeof(s.relevant_bits));
    const u32 own = c.slot >= 0 ? GameWorld::player_entity_index(static_cast<u32>(c.slot)) : 0;
    const u8 team = ps ? ps->team : static_cast<u8>(kTeamNone);
    u32 n = 0;
    for (u32 i = 1; i < s.state_high && n < kMaxSnapshotEntities; ++i) {
        if (!s.state_valid[i]) continue;
        const EntityState& e = s.states[i];
        const bool relevant =
            i == own ||
            // collision for prediction (movers, walls, breakables)
            (e.brush_model >= 0 && e.solid == static_cast<u8>(SolidKind::BrushModel)) ||
            // teammates: HUD and radar
            (static_cast<EntityType>(e.type) == EntityType::Player && team != kTeamNone && e.team == team) ||
            // a Hex Mark of the client's team shows its target through walls; Barriers are walls to predict
            (e.mode_bits & mode_bit_marked_by(team)) != 0 || static_cast<EntityType>(e.type) == EntityType::Barrier ||
            eyes.bounds_visible(w, s.clusters[i], entity_bounds(e));
        if (!relevant) continue;
        s.relevant[n].number = static_cast<u16>(i);
        s.relevant[n].state = e;
        ++n;
        s.relevant_bits[i >> 3] = static_cast<u8>(s.relevant_bits[i >> 3] | (1u << (i & 7)));
    }
    return n;
}

bool event_relevant(const NetServerState& s, const GameWorld& w, const GameEvent& e, u32 own, const ClientEyes& eyes) {
    const u32 index = e.entity.index();
    if (own != 0 && index == own) return true;
    if (global_event(e.type)) return true;
    if (index != 0 && index < kMaxEntities && (s.relevant_bits[index >> 3] & (1u << (index & 7)))) return true;
    if (e.type == GameEventType::Footstep && e.iparam == 0) return false;  // silent: nothing to tell
    // An event of no entity and no place (RoundLive, RoundEnd) is for everyone; one of an entity the
    // client does not see, at no place, for nobody.
    const bool placeless = e.position.x == 0.0f && e.position.y == 0.0f && e.position.z == 0.0f;
    if (placeless) return !e.entity.valid();
    return eyes.within(e.position, kEventAudibleRadius) || eyes.point_visible(w, e.position);
}

// Whether the client may know where event `e` happened: it sees the place, or could hear it.
bool event_place_known(const NetServerState& s, const GameWorld& w, const GameEvent& e, u32 own,
                       const ClientEyes& eyes) {
    const u32 index = e.entity.index();
    if (own != 0 && (index == own || e.other.index() == own)) return true;
    if (index != 0 && index < kMaxEntities && (s.relevant_bits[index >> 3] & (1u << (index & 7)))) return true;
    return eyes.within(e.position, kEventAudibleRadius) || eyes.point_visible(w, e.position);
}

// The events of the ticks (from, tick) that the client may know, oldest first, into s.candidates. When there are more
// than fit, the oldest go first; the last places are for events that are more than sound and light.
grim::Span<const GameEvent> collect_events(NetServerState& s, const GameWorld& w, u32 from, u32 own,
                                           const ClientEyes& eyes) {
    u32 begin = kMaxEventCandidates;
    for (u32 t = w.tick(); --t > from && begin > 0;) {
        const EventTickSlot& slot = s.event_history[t % kEventHistoryTicks];
        if (!slot.valid || slot.tick != t) continue;
        for (u32 k = slot.count; k-- > 0 && begin > 0;) {
            const GameEvent& e = slot.events[k];
            if (begin <= kRankedEventReserve && event_is_cosmetic(e.type)) continue;
            if (!event_relevant(s, w, e, own, eyes)) continue;
            GameEvent& out = s.candidates[--begin];
            out = e;
            if (e.type == GameEventType::Kill && !event_place_known(s, w, e, own, eyes)) out.position = Vec3();
        }
    }
    return grim::Span<const GameEvent>(s.candidates + begin, kMaxEventCandidates - begin);
}

const SvFrame* choose_base(const SvClient& c, u32 tick, u64 new_pos) {
    if (c.need_full) return nullptr;
    const SvFrame* best = nullptr;
    for (const SvFrame& f : c.frames) {
        if (!f.valid || !f.acked || f.gamestate_id != c.gamestate_id || f.tick >= tick) continue;
        if (tick - f.tick >= kSnapshotBackup) continue;
        // Its entities must still be in the ring, also after the new frame is written.
        if (new_pos + kMaxSnapshotEntities > f.entity_pos + kEntityRingSize) continue;
        if (!best || f.tick > best->tick) best = &f;
    }
    return best;
}

void send_snapshot(NetServerState& s, GameWorld& w, SvClient& c) {
    GRIM_PROFILE_SCOPE("send snapshot");
    const u32 tick = w.tick();
    NetServerClientInfo& st = c.info;
    // Rate (token bucket refilled every tick in after_tick).
    if (c.rate_tokens < 0.0) {
        ++st.snapshots_choked;
        c.conn.note_choked(1);
        return;
    }
    PlayerState ps;
    const bool has_player = c.slot >= 0 && w.fill_player_state(static_cast<u32>(c.slot), ps);
    const u32 own = has_player ? GameWorld::player_entity_index(static_cast<u32>(c.slot)) : 0;
    const ClientEyes eyes = client_eyes(s, w, has_player ? &ps : nullptr);
    const u32 count = select_entities(s, w, c, has_player ? &ps : nullptr, eyes);

    // Ring position of the new frame (contiguous).
    u64 pos = c.ring_head;
    if (pos % kEntityRingSize + kMaxSnapshotEntities > kEntityRingSize) pos += kEntityRingSize - pos % kEntityRingSize;
    const SvFrame* base = choose_base(c, tick, pos);
    if (!base) ++st.snapshots_from_baseline;
    c.need_full = false;

    // Events of the unacknowledged ticks.
    u32 from = base ? base->events_complete_tick : c.events_acked_tick;
    if (tick > kMaxEventBackTicks + 1 && from + kMaxEventBackTicks + 1 < tick) from = tick - kMaxEventBackTicks - 1;

    const u64 mv_hash = move_vars_hash(w.move_vars());
    const u64 rules_hash = game_rules_hash(w.rules());
    const u64 base_mv = base ? base->move_vars_hash : s.gamestate_move_vars_hash;
    const u64 base_rules = base ? base->rules_hash : s.gamestate_rules_hash;
    u32 cs_from = base ? base->cs_serial : s.gamestate_cs_serial;
    if (c.cs_reliable_serial > cs_from) cs_from = c.cs_reliable_serial;

    SnapshotEncodeInput in;
    in.header.gamestate_id = c.gamestate_id;
    in.header.tick = tick;
    in.header.delta_tick = base ? base->tick : 0;
    in.header.flags = c.starved_this_tick ? kSnapCmdStarved : 0;
    in.header.cmd_buffer = static_cast<u8>(c.cmd_count > 255 ? 255 : c.cmd_count);
    in.header.cmd_starved = static_cast<u16>(st.cmds_starved);
    in.header.cmd_lost = static_cast<u16>(st.cmds_lost);
    in.header.choked = static_cast<u16>(st.snapshots_choked);
    const f64 us10 = s.stats.last_frame_ms * 100.0;
    in.header.server_frame_us10 = static_cast<u16>(us10 > 65535.0 ? 65535.0 : (us10 < 0.0 ? 0.0 : us10));
    in.header.cs_serial = w.config_strings().serial();
    in.move_vars = mv_hash != base_mv ? &w.move_vars() : nullptr;
    in.rules = rules_hash != base_rules ? &w.rules() : nullptr;
    in.config_strings = &w.config_strings();
    in.cs_from_serial = cs_from;
    in.base_player = base && base->has_player ? &base->player : nullptr;
    in.player = has_player ? &ps : nullptr;
    in.events = collect_events(s, w, from, own, eyes);
    in.events_from_tick = from;
    in.events_through_tick = tick - 1;
    if (base) {
        in.base_entities =
            grim::Span<const SnapshotEntity>(c.ring + base->entity_pos % kEntityRingSize, base->entity_count);
    }
    in.entities = grim::Span<const SnapshotEntity>(s.relevant, count);
    in.baselines = s.baselines;
    in.budget_bytes = kNetGamePayloadBytes;
    SnapshotEntity* frame_out = c.ring + pos % kEntityRingSize;
    const SnapshotEncodeResult res =
        net_write_snapshot(in, s.packet, kNetGamePayloadBytes, frame_out, kMaxSnapshotEntities);
    if (res.bytes == 0) {
        grim::log_warn("net: snapshot for client %u does not fit", c.index);
        return;
    }
    if (res.cs_overflow) {
        // Too many config string changes for a snapshot: send them reliably.
        const u32 n = net_write_config_strings(c.gamestate_id, w.config_strings(), cs_from,
                                               has_player ? ps.team : static_cast<u8>(kTeamNone), s.gamestate_buffer,
                                               kGamestateBufferBytes);
        if (n == 0 || !c.conn.send_reliable(s.gamestate_buffer, n)) {
            drop_client(s, c, grim::kNetDisconnectProtocolError, "cannot send config strings");
            return;
        }
        c.cs_reliable_serial = w.config_strings().serial();
    }
    u16 sequence = 0;
    if (!c.conn.send_unreliable(s.packet, res.bytes, &sequence)) return;
    SvFrame& f = c.frames[c.next_frame];
    c.next_frame = (c.next_frame + 1) % kSnapshotBackup;
    f.valid = true;
    f.acked = false;
    f.has_player = has_player;
    f.gamestate_id = c.gamestate_id;
    f.sequence = sequence;
    f.tick = tick;
    f.entity_pos = pos;
    f.entity_count = res.frame_count;
    f.cs_serial = w.config_strings().serial();
    f.events_complete_tick = res.events_complete_tick;
    f.move_vars_hash = mv_hash;
    f.rules_hash = rules_hash;
    if (has_player) f.player = ps;
    c.ring_head = pos + res.frame_count;
    c.last_snapshot_tick = tick;
    c.sent_any_snapshot = true;
    c.rate_tokens -= static_cast<f64>(res.bytes + grim::kNetUnreliableHeaderSize);
    ++st.snapshots_sent;
    st.snapshot_bytes += res.bytes;
    st.last_snapshot_bytes = res.bytes;
    if (res.bytes > st.max_snapshot_bytes) st.max_snapshot_bytes = res.bytes;
    st.entities_deferred += res.entities_deferred;
    st.snapshot_entities += res.frame_count;
    st.events_sent += res.events_written;
    st.events_dropped += res.events_dropped;
    ++s.stats.snapshots_sent;
    s.stats.snapshot_bytes += res.bytes;
}

// ---- Console ----

const char* client_state_name(ClientState st) {
    switch (st) {
        case ClientState::Free: return "free";
        case ClientState::Handshaking: return "handshake";
        case ClientState::Connected: return "connected";
        case ClientState::Primed: return "loading";
        case ClientState::Active: return "active";
    }
    return "?";
}

void cmd_net_clients(const grim::CmdArgs&) {
    if (!g_current) {
        grim::log_info("net_clients: no network server");
        return;
    }
    g_current->print_status();
}

void cmd_kick(const grim::CmdArgs& args) {
    if (!g_current || args.argc() < 2) {
        grim::log_info("usage: kick <client number|name>");
        return;
    }
    const std::string_view who = args.argv(1);
    u32 index = 0;
    bool by_index = grim::parse_u32(who, &index);
    for (u32 i = 0; i < g_current->max_clients(); ++i) {
        NetServerClientInfo info;
        if (!g_current->client_info(i, &info) || !info.connected) continue;
        if ((by_index && i == index) || (!by_index && info.name.view() == who)) {
            g_current->kick(i, "kicked by the server");
            return;
        }
    }
    grim::log_warn("kick: no client '%.*s'", static_cast<int>(who.size()), who.data());
}

grim::ConCommand g_net_clients_cmd("net_clients", cmd_net_clients, "Lists the network clients of the server");
grim::ConCommand g_kick_cmd("kick", cmd_kick, "Disconnects a network client: kick <number|name>");

}  // namespace

// ---- NetServer ----

NetServer::NetServer() = default;

NetServer::~NetServer() {
    if (s_) {
        if (g_current == this) g_current = nullptr;
        for (SvClient& client : s_->clients) {
            if (client.ring) grim::mem_free(client.ring);
        }
        grim::mem_free(s_->baselines);
        grim::mem_free(s_->gamestate_buffer);
        grim::mem_free(s_->states);
        grim::mem_free(s_->state_valid);
        grim::mem_free(s_->event_history);
        grim::mem_delete(s_);
    }
}

grim::Status NetServer::start(grim::Transport& transport, const NetServerConfig& config) {
    if (s_ && s_->running) return grim::make_error(grim::ErrorCode::InvalidArgument, "net server already running");
    if (!transport.is_server()) {
        return grim::make_error(grim::ErrorCode::InvalidArgument, "net server: the transport does not listen");
    }
    if (!s_) {
        s_ = grim::mem_new<NetServerState>(grim::MemTag::Network);
        s_->baselines = static_cast<NetBaselines*>(
            grim::mem_alloc(sizeof(NetBaselines), alignof(NetBaselines), grim::MemTag::Network));
        new (s_->baselines) NetBaselines();
        s_->baselines->clear();
        s_->gamestate_buffer = static_cast<u8*>(grim::mem_alloc(kGamestateBufferBytes, 16, grim::MemTag::Network));
        s_->states =
            static_cast<EntityState*>(grim::mem_alloc(sizeof(EntityState) * kMaxEntities, 16, grim::MemTag::Network));
        for (u32 i = 0; i < kMaxEntities; ++i) new (&s_->states[i]) EntityState();
        s_->state_valid = static_cast<u8*>(grim::mem_alloc(kMaxEntities, 16, grim::MemTag::Network));
        std::memset(s_->state_valid, 0, kMaxEntities);
        s_->event_history = static_cast<EventTickSlot*>(
            grim::mem_alloc(sizeof(EventTickSlot) * kEventHistoryTicks, 16, grim::MemTag::Network));
        for (u32 i = 0; i < kEventHistoryTicks; ++i) new (&s_->event_history[i]) EventTickSlot();
    }
    NetServerState& s = *s_;
    s.config = config;
    s.transport = &transport;
    u32 max = config.max_clients ? config.max_clients : static_cast<u32>(sv_maxclients.i());
    if (max < 1) max = 1;
    if (max > kMaxPlayers) max = kMaxPlayers;
    s.max_clients = max;
    for (u32 i = 0; i < kMaxPlayers; ++i) {
        SvClient& c = s.clients[i];
        c.index = i;
        if (i < max && !c.ring) {
            c.ring = static_cast<SnapshotEntity*>(
                grim::mem_alloc(sizeof(SnapshotEntity) * kEntityRingSize, 16, grim::MemTag::Network));
            for (u32 k = 0; k < kEntityRingSize; ++k) new (&c.ring[k]) SnapshotEntity();
        }
    }
    s.stats = NetServerStats{};
    s.running = true;
    g_current = this;
    char addr[64];
    transport.local_address().format(addr, sizeof(addr));
    grim::log_info("net: server listening on %s (%s), up to %u clients", addr, transport.name(), max);
    return {};
}

void NetServer::stop(const char* reason) {
    if (!s_ || !s_->running) return;
    NetServerState& s = *s_;
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        if (c.state == ClientState::Free) continue;
        c.conn.disconnect(grim::kNetDisconnectShutdown, reason ? reason : "server shutting down");
        ++s.stats.disconnects;
        free_client(s, c);
    }
    s.transport->flush();
    s.running = false;
}

bool NetServer::running() const { return s_ && s_->running; }

void NetServer::poll_idle() {
    if (!s_ || !s_->transport) return;
    poll_transport(*s_);
    s_->transport->flush();
}

void NetServer::on_map_loaded(GameWorld& world) {
    if (!s_ || !s_->running) return;
    NetServerState& s = *s_;
    s.world = &world;
    if (++s.gamestate_id == 0) s.gamestate_id = 1;
    build_baselines(s, world);
    s.gamestate_move_vars_hash = move_vars_hash(world.move_vars());
    s.gamestate_rules_hash = game_rules_hash(world.rules());
    s.gamestate_cs_serial = world.config_strings().serial();
    for (u32 i = 0; i < kEventHistoryTicks; ++i) s.event_history[i].valid = false;
    for (grim::ClusterCache& clusters : s.clusters) clusters.clear();
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        if (c.state != ClientState::Connected && c.state != ClientState::Primed && c.state != ClientState::Active)
            continue;
        // A restart keeps the players (same slots); a map change drops them.
        if (c.slot >= 0) {
            const PlayerComponent* p = world.player(static_cast<u32>(c.slot));
            if (!p || p->bot || p->name.view() != c.name.view()) c.slot = -1;
        }
        send_gamestate(s, c);
    }
}

void NetServer::on_map_unloading(GameWorld& world) {
    GRIM_UNUSED(world);
    if (!s_) return;
    NetServerState& s = *s_;
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        if (c.state == ClientState::Primed || c.state == ClientState::Active) {
            c.state = ClientState::Connected;
            reset_snapshots(c);
            reset_commands(c);
        }
    }
    s.world = nullptr;
}

void NetServer::before_tick(GameWorld& world) {
    GRIM_PROFILE_SCOPE("receive commands");
    if (!s_ || !s_->running) return;
    NetServerState& s = *s_;
    s.frame_start = grim::time_seconds();
    if (s.world != &world || s.gamestate_id == 0) on_map_loaded(world);
    poll_transport(s);
    feed_commands(s, world);
}

void NetServer::after_tick(GameWorld& world) {
    GRIM_PROFILE_SCOPE("send snapshots");
    if (!s_ || !s_->running) return;
    NetServerState& s = *s_;
    const f64 t0 = grim::time_seconds();
    record_events(s, world);
    fill_states(s, world);
    const u32 tick = world.tick();
    for (u32 i = 0; i < s.max_clients; ++i) {
        SvClient& c = s.clients[i];
        if (c.state != ClientState::Active) continue;
        // Refill the rate bucket.
        const f64 rate = static_cast<f64>(s.effective_rate(c.rate));
        c.rate_tokens += rate * grim::kTickSeconds;
        const f64 burst = rate * kRateBurstSeconds;
        if (c.rate_tokens > burst) c.rate_tokens = burst;
        if (c.sent_any_snapshot && tick - c.last_snapshot_tick < c.snapshot_interval) continue;
        send_snapshot(s, world, c);
    }
    s.transport->flush();
    const f64 t1 = grim::time_seconds();
    s.stats.snapshot_ms_total += (t1 - t0) * 1000.0;
    s.stats.last_frame_ms = (t1 - s.frame_start) * 1000.0;
    ++s.stats.ticks;
}

void NetServer::print_status() {
    if (!s_) return;
    const NetServerState& s = *s_;
    grim::log_info("net: %u/%u clients, gamestate %u, %llu snapshots (%.1f KB)", connected_clients(s), s.max_clients,
                   s.gamestate_id, static_cast<unsigned long long>(s.stats.snapshots_sent),
                   static_cast<double>(s.stats.snapshot_bytes) / 1024.0);
    for (u32 i = 0; i < s.max_clients; ++i) {
        const SvClient& c = s.clients[i];
        if (c.state == ClientState::Free) continue;
        const grim::NetStats& n = c.conn.stats();
        grim::log_info(
            "  #%u %-16s %-9s slot %2d  rtt %5.1f ms  loss %4.1f%%/%4.1f%%  in %5.1f out %5.1f KB/s  choke %4.1f%%  "
            "cmds %llu (starved %llu, lost %llu, buffer %u)",
            i, c.name.c_str(), client_state_name(c.state), c.slot, static_cast<double>(n.rtt_ms),
            static_cast<double>(n.loss_in_pct), static_cast<double>(n.loss_out_pct),
            static_cast<double>(n.bytes_in_per_sec) / 1024.0, static_cast<double>(n.bytes_out_per_sec) / 1024.0,
            static_cast<double>(n.choke_pct), static_cast<unsigned long long>(c.info.cmds_executed),
            static_cast<unsigned long long>(c.info.cmds_starved), static_cast<unsigned long long>(c.info.cmds_lost),
            c.cmd_count);
    }
}

u32 NetServer::max_clients() const { return s_ ? s_->max_clients : 0; }

u32 NetServer::active_count() const {
    if (!s_) return 0;
    u32 n = 0;
    for (u32 i = 0; i < s_->max_clients; ++i) n += s_->clients[i].state == ClientState::Active ? 1u : 0u;
    return n;
}

u32 NetServer::connected_count() const { return s_ ? connected_clients(*s_) : 0; }

bool NetServer::client_info(u32 index, NetServerClientInfo* out) const {
    if (!s_ || index >= s_->max_clients || !out) return false;
    const SvClient& c = s_->clients[index];
    *out = c.info;
    out->connected =
        c.state == ClientState::Connected || c.state == ClientState::Primed || c.state == ClientState::Active;
    out->active = c.state == ClientState::Active;
    out->name = c.name;
    out->slot = c.slot;
    out->peer = c.peer;
    out->net = c.conn.stats();
    out->rate = s_->effective_rate(c.rate);
    out->cmd_buffer = c.cmd_count;
    out->cmd_buffer_avg =
        c.buffer_depth_samples ? static_cast<f64>(c.buffer_depth_sum) / static_cast<f64>(c.buffer_depth_samples) : 0.0;
    return true;
}

bool NetServer::kick(u32 index, const char* reason) {
    if (!s_ || index >= s_->max_clients) return false;
    SvClient& c = s_->clients[index];
    if (c.state == ClientState::Free) return false;
    drop_client(*s_, c, grim::kNetDisconnectKicked, reason ? reason : "kicked");
    return true;
}

const NetServerStats& NetServer::stats() const {
    static const NetServerStats kEmpty;
    return s_ ? s_->stats : kEmpty;
}

u16 NetServer::gamestate_id() const { return s_ ? s_->gamestate_id : 0; }
grim::Transport* NetServer::transport() const { return s_ ? s_->transport : nullptr; }

u16 sv_net_port() { return static_cast<u16>(sv_port.i()); }

void sv_net_link() {}

}  // namespace game

// The game network protocol above engine/net's NetConnection (PROJECT_PLAN
// 8.2-8.4; docs/design/netcode.md).
//
// Every game payload starts with a one-byte message id. Reliable messages go
// through NetConnection::send_reliable, unreliable ones through
// send_unreliable (sequenced, acknowledged). All messages are bit-packed with
// grim::BitWriter (LSB first) and parsed with bounds-checked BitReaders; a
// decoder returns false on any malformed input (truncation, out-of-range
// index, count above its cap, non-finite float, wrong id) and never reads
// out of bounds.
//
// Flow (8.2):
//   client                                   server
//   NetConnection Hello(name) ------------->
//                             <------------- Welcome (NetConnection)
//                             <------------- kSvcGamestate        (reliable)
//   load map, build collision
//   kClcBegin(gamestate id, rate) -------->  add the player
//                             <------------- kSvcSnapshot         (unreliable, every snapshot interval)
//   kClcMove (3 newest cmds) ------------->  (unreliable, every client tick)
//                             <------------- kSvcConfigStrings    (reliable, rarely)
//   A map change or restart sends a new kSvcGamestate (new id); the client
//   reloads if needed and answers with a new kClcBegin. Snapshots and command
//   packets carry the gamestate id; stale ones are ignored.
//
// game/shared never includes engine/net: these codecs only produce and parse
// byte buffers.
#pragma once

#include <string_view>

#include "engine/core/bitstream.h"
#include "engine/core/fixed_string.h"
#include "game/shared/config_strings.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_rules.h"
#include "game/shared/move_vars.h"
#include "game/shared/usercmd.h"

namespace game {

// ---- Versions and limits ------------------------------------------------------------------------

// NetConnectionConfig::protocol_version of the game protocol (Hello/Welcome
// reject other values). Bump on any wire change.
inline constexpr u32 kNetGameProtocol = 0x53500003u;  // "SP" v3: connect data, build checks and remote console

// Unreliable payload budget (engine/net kNetMaxUnreliablePayload = 1,200 - 10 header bytes).
inline constexpr u32 kNetGamePayloadBytes = 1190;
// Largest reliable game message (engine/net kNetMaxReliablePayload).
inline constexpr u32 kNetGameReliableBytes = 256u * 1024u - 1u;

inline constexpr u32 kSnapshotBackup = 32;            // snapshots kept per client on both ends (ring)
inline constexpr u32 kMaxSnapshotEntities = 256;      // entities in one snapshot (relevant set cap)
inline constexpr u32 kMaxSnapshotEvents = 64;         // events in one snapshot
inline constexpr u32 kMaxSnapshotConfigStrings = 32;  // config string changes in one snapshot
inline constexpr u32 kMaxEventBackTicks = 31;         // events older than this many ticks are not re-sent
inline constexpr u32 kCmdsPerPacket = 3;              // newest + 2 previous (PROJECT_PLAN 3.6)
inline constexpr u32 kMaxRate = 1000000;              // bytes/s
inline constexpr u32 kMinRate = 4000;
inline constexpr u32 kDefaultRate = 96000;  // PROJECT_PLAN Appendix A `rate`

// Message ids (first byte of every game payload).
enum NetMessageId : u8 {
    kSvcPrint = 4,
    kClcRcon = 19,
    kSvcGamestate = 1,      // reliable: everything a client needs to load the map and decode snapshots
    kSvcConfigStrings = 2,  // reliable: config string changes too large for a snapshot
    kSvcSnapshot = 3,       // unreliable
    kClcBegin = 16,         // reliable: the client loaded the gamestate's map
    kClcMove = 17,          // unreliable: user commands
    kClcCommand = 18,       // reliable: a console command for the server (buy, sell, drop, give, ready)
};

const char* net_message_name(u8 id);

// Game-level disconnect reasons (engine/net reserves values below kNetDisconnectUser = 256).
enum NetGameDisconnect : u32 {
    kNetGameDisconnectBadPassword = 261,
    kNetGameDisconnectVersion = 262,
    kNetGameDisconnectMapLoad = 256 + 1,     // the client could not load the map (missing / checksum mismatch)
    kNetGameDisconnectBadMessage = 256 + 2,  // a malformed or unexpected reliable game message
    kNetGameDisconnectWorldFull = 256 + 3,   // no free player slot in the world
    kNetGameDisconnectUser = 256 + 4,        // the user quit
};

// ---- Small messages ---------------------------------------------------------------------------------

// kClcBegin: the client loaded the map of gamestate `gamestate_id`.
struct NetBegin {
    u16 gamestate_id = 0;
    u32 rate = kDefaultRate;  // client `rate` cvar (bytes/s; the server clamps)
    u8 interp_ticks = 2;      // cl_interp_ratio
    u8 snapshot_rate = 64;    // requested snapshots per second (the server clamps to sv_snapshotrate)
};
u32 net_write_begin(const NetBegin& msg, u8* out, u32 capacity);
bool net_read_begin(const u8* data, u32 size, NetBegin* out);

// kClcCommand: one console command line for the server ("buy fog_scroll").
// At most kNetMaxClientCommand printable characters; the server parses and
// validates it (game/server/sv_net.cpp: whitelist of player commands).
inline constexpr u32 kNetMaxClientCommand = 127;
struct NetConsoleMessage {
    grim::FixedString<64> password;
    grim::FixedString<512> text;
};
u32 net_write_console(NetMessageId id, const NetConsoleMessage& msg, u8* out, u32 capacity);
bool net_read_console(NetMessageId id, const u8* data, u32 size, NetConsoleMessage* out);

struct NetClientCommand {
    u16 gamestate_id = 0;
    grim::FixedString<kNetMaxClientCommand + 1> text;
};
u32 net_write_client_command(const NetClientCommand& msg, u8* out, u32 capacity);
// Rejects empty, over-long or non-printable text.
bool net_read_client_command(const u8* data, u32 size, NetClientCommand* out);

// kClcMove: up to kCmdsPerPacket commands, oldest first, consecutive command
// numbers. The first is delta-encoded against a zero UserCmd, each next one
// against its predecessor.
struct NetCmdPacket {
    u16 gamestate_id = 0;
    bool need_full_snapshot = false;  // the client failed to decode a delta (missing base)
    u32 newest_snapshot_tick = 0;     // newest snapshot the client decoded (diagnostics)
    u32 count = 0;                    // 1..kCmdsPerPacket
    UserCmd cmds[kCmdsPerPacket];
};
u32 net_write_cmd_packet(const NetCmdPacket& msg, u8* out, u32 capacity);
// Rejects counts outside 1..3 and command numbers that do not increase by 1.
bool net_read_cmd_packet(const u8* data, u32 size, NetCmdPacket* out);

// One config string update: text of string `index` as of server serial `serial`.
struct NetConfigString {
    u16 index = 0;
    u32 serial = 0;
    std::string_view text;  // borrowed (encoder: the ConfigStrings table; decoder: the message buffer copy)
};

// kSvcConfigStrings (reliable): entries in ascending index order.
// Encoder: every string of `cs` whose modified_serial is in (from_serial, cs.serial()].
u32 net_write_config_strings(u16 gamestate_id, const ConfigStrings& cs, u32 from_serial, u8* out, u32 capacity);
// Decoder: calls fn(user, entry) per string (entry.text is valid during the
// call only; control characters are replaced with '?'). Returns false on
// malformed input (out-of-range or non-ascending index, serial newer than the
// message's, over-long string).
using NetConfigStringFn = void (*)(void* user, const NetConfigString& entry);
bool net_read_config_strings(const u8* data, u32 size, u16* gamestate_id, u32* cs_serial, NetConfigStringFn fn,
                             void* user);

// ---- Gamestate ------------------------------------------------------------------------------------------

struct NetGamestateInfo {
    grim::FixedString<32> build_id = GAME_BUILD_ID;
    u32 protocol = kNetGameProtocol;
    u32 sim_version = 0;   // kGameSimVersion of the server
    u16 gamestate_id = 0;  // never 0 on the wire; increments per map load / restart
    u16 tick_rate = 64;
    u32 server_tick = 0;        // world tick when the gamestate was built
    u16 snapshot_interval = 1;  // ticks between snapshots to this client
    u8 client_slot = 0xFF;      // the client's player slot (0xFF: not in the world yet)
    grim::FixedString<64> map_name;
    u64 map_checksum = 0;  // .gbsp source checksum (BspMap header)
    MoveVars move_vars = move_vars_default();
    GameRules rules;
    u32 cs_serial = 0;                 // ConfigStrings::serial() of the strings below
    u32 item_count = 0;                // ItemTable entries (ids 0..count-1)
    f32 item_speed[kCsMaxItems] = {};  // ItemDef::move_speed per item id (prediction of item switches)
};

// Baselines: the state of every entity at map load. Entities that appear in a
// snapshot without a delta base are delta-encoded against their baseline (or
// a default EntityState when there is none).
struct NetBaselines {
    EntityState states[kMaxEntities];
    u8 valid[kMaxEntities] = {};
    void clear();
    const EntityState& base_for(u32 number) const;  // baseline or the default state
};
const EntityState& net_default_entity_state();
const PlayerState& net_default_player_state();

// Writes a kSvcGamestate message. Returns the byte size, or 0 when it does not fit.
u32 net_write_gamestate(const NetGamestateInfo& info, const ConfigStrings& cs, const NetBaselines& baselines, u8* out,
                        u32 capacity);
// Parses a kSvcGamestate message. `cs` is cleared and filled; `baselines`
// replaced. Returns false on malformed input or a protocol mismatch.
bool net_read_gamestate(const u8* data, u32 size, NetGamestateInfo* info, ConfigStrings* cs, NetBaselines* baselines);

// ---- Helpers ----------------------------------------------------------------------------------------------

// Writes/reads MoveVars and GameRules as a field count plus raw 32-bit
// patterns (readers require the exact count and finite values, then sanitise).
void net_write_move_vars(grim::BitWriter& w, const MoveVars& v);
bool net_read_move_vars(grim::BitReader& r, MoveVars* out);
void net_write_rules(grim::BitWriter& w, const GameRules& rules);
bool net_read_rules(grim::BitReader& r, GameRules* out);

// Bytes of a BitWriter's output rounded up (what goes on the wire).
inline u32 net_bytes(const grim::BitWriter& w) { return static_cast<u32>(w.bytes_written()); }

}  // namespace game

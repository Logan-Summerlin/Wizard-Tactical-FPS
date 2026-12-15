// Snapshot codec (PROJECT_PLAN 8.4; docs/design/netcode.md 4).
//
// A snapshot is one unreliable message (<= kNetGamePayloadBytes) that tells
// a client the world state after server tick `tick`, delta-encoded against
// the newest snapshot the client acknowledged (its "delta base", identified
// by its tick) or, when there is none, against the gamestate baselines.
//
// Layout (bit-packed, in this order):
//   u8   kSvcSnapshot
//   header       gamestate id, tick, delta tick back (0 = baselines), flags,
//                command buffer depth, cumulative starved/lost command counters,
//                cumulative choked snapshots, server frame time, config string serial
//   [MoveVars]   when flags & kSnapMoveVars (the server's values changed since the base)
//   [GameRules]  when flags & kSnapRules
//   config strings  { 1, index, serial back, text }* 0
//   player state    PlayerState delta vs the base's (or the default PlayerState)
//   events          { 1, tick back, GameEvent delta vs a zero event }* 0, events-complete back
//   entities        { 1, number gap, removed bit, [EntityState delta] }* 0
//
// Entities: the client keeps every entity of the base that the snapshot does
// not mention (unchanged). An update of an entity that is not in the base is
// delta-encoded against its baseline. A removed entity is no longer relevant
// (or was freed). Entity numbers strictly increase.
//
// Events: every relevant event of the ticks (events_from, events_through] is
// sent in each snapshot until a snapshot is acknowledged, so a lost snapshot
// does not lose events; a tick's events are all sent or none
// (events_complete_tick = the newest tick whose events are complete). The
// client plays an event once: tick in (last played, events_complete_tick].
//
// Budget: the encoder never exceeds the given byte budget. Entities that do
// not fit are left at their base state (or left out when new); the frame
// record it returns says exactly what the client will hold, so later deltas
// stay consistent.
#pragma once

#include "engine/core/containers.h"
#include "game/shared/game_events.h"
#include "game/shared/net_fields.h"
#include "game/shared/net_protocol.h"

namespace game {

enum SnapshotFlags : u16 {
    kSnapMoveVars = 1u << 0,     // a MoveVars block follows the header
    kSnapRules = 1u << 1,        // a GameRules block follows
    kSnapCmdStarved = 1u << 2,   // the server duplicated this client's last command on the newest tick
    kSnapNoPlayer = 1u << 3,     // the client has no player in the world (player state is the default)
};

struct SnapshotHeader {
    u16 gamestate_id = 0;
    u32 tick = 0;                 // world ticks simulated (= PlayerState::server_tick)
    u32 delta_tick = 0;           // tick of the delta base; 0 = baselines
    u16 flags = 0;                // SnapshotFlags
    u8 cmd_buffer = 0;            // commands queued at the server for this client after this tick
    u16 cmd_starved = 0;          // cumulative ticks the server ran a duplicated command (wraps)
    u16 cmd_lost = 0;             // cumulative command numbers never received (wraps)
    u16 choked = 0;               // cumulative snapshots skipped by the client's rate (wraps)
    u16 server_frame_us10 = 0;    // server frame time of the previous tick in 10 us units (saturates)
    u32 cs_serial = 0;            // ConfigStrings::serial() on the server
    u32 events_complete_tick = 0; // newest tick whose events the client now has completely
};

// An entity of a snapshot frame (sorted by number in frames).
struct SnapshotEntity {
    u16 number = 0;
    EntityState state;
};

// One event with its tick (GameEvent::tick is the authority).
using SnapshotEvent = GameEvent;

// ---- Encoder (server) ----------------------------------------------------------------------------------

struct SnapshotEncodeInput {
    SnapshotHeader header;                         // events_complete_tick is computed by the encoder
    const MoveVars* move_vars = nullptr;           // non-null: written (sets kSnapMoveVars)
    const GameRules* rules = nullptr;              // non-null: written (sets kSnapRules)
    const ConfigStrings* config_strings = nullptr; // with cs_from_serial: strings modified in (from, header.cs_serial]
    u32 cs_from_serial = 0;
    const PlayerState* base_player = nullptr;      // nullptr: the default PlayerState
    const PlayerState* player = nullptr;           // nullptr: the default (kSnapNoPlayer is set)
    grim::Span<const SnapshotEvent> events;        // candidates, ascending tick, ticks in (events_from, events_through]
    u32 events_from_tick = 0;                      // exclusive
    u32 events_through_tick = 0;                   // inclusive (normally tick - 1)
    grim::Span<const SnapshotEntity> base_entities;// the delta base's frame (sorted), empty without a base
    grim::Span<const SnapshotEntity> entities;     // the new relevant set (sorted, <= kMaxSnapshotEntities)
    const NetBaselines* baselines = nullptr;       // nullptr: default states
    u32 budget_bytes = kNetGamePayloadBytes;
    u32 entity_reserve_bytes = 64;                 // kept free for removals
};

struct SnapshotEncodeResult {
    u32 bytes = 0;                  // message size (0 = failure: the fixed part did not fit)
    u32 events_written = 0;
    u32 events_complete_tick = 0;
    u32 events_dropped = 0;         // candidate events not sent (budget/cap; re-sent next time)
    u32 cs_written = 0;
    bool cs_overflow = false;       // too many config string changes: send kSvcConfigStrings
    u32 entities_written = 0;       // updates + adds + removals
    u32 entities_deferred = 0;      // changes/adds left out by the budget
    u32 frame_count = 0;            // entities in frame_out
};

// Encodes into `out` (capacity >= budget_bytes). `frame_out` (capacity
// kMaxSnapshotEntities) receives the client's entity set after decoding.
SnapshotEncodeResult net_write_snapshot(const SnapshotEncodeInput& in, u8* out, u32 capacity,
                                        SnapshotEntity* frame_out, u32 frame_capacity);

// ---- Decoder (client) ---------------------------------------------------------------------------------------

// Reads only the id and header (to find the gamestate id and the delta base).
bool net_read_snapshot_header(const u8* data, u32 size, SnapshotHeader* out);

struct SnapshotDecodeInput {
    const PlayerState* base_player = nullptr;       // nullptr: the default
    grim::Span<const SnapshotEntity> base_entities; // the frame of header.delta_tick (empty for baselines)
    const NetBaselines* baselines = nullptr;
};

struct SnapshotDecodeOutput {
    SnapshotHeader header;
    bool has_move_vars = false;
    MoveVars move_vars;
    bool has_rules = false;
    GameRules rules;
    u32 cs_count = 0;
    NetConfigString cs[kMaxSnapshotConfigStrings];  // text points into cs_text
    char cs_text[kMaxSnapshotConfigStrings][kConfigStringLength] = {};
    PlayerState player;
    u32 event_count = 0;
    SnapshotEvent events[kMaxSnapshotEvents];
    u32 entity_count = 0;                            // into the caller's entity array
    u32 entity_updates = 0;                          // entities mentioned (changed/added/removed)
};

// Decodes a whole snapshot. `entities_out` (capacity >= kMaxSnapshotEntities)
// receives the merged, sorted entity set. Returns false on malformed input
// (the output must then be discarded).
bool net_read_snapshot(const u8* data, u32 size, const SnapshotDecodeInput& in, SnapshotDecodeOutput* out,
                       SnapshotEntity* entities_out, u32 entities_capacity);

}  // namespace game

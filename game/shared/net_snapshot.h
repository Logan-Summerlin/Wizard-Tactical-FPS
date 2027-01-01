// Snapshot codec. A snapshot is one unreliable message (<= kNetGamePayloadBytes) that tells a client the world state
// after server tick `tick`, delta-encoded against the newest snapshot the client acknowledged (its "delta base",
// identified by its tick) or, when there is none, against the gamestate baselines.
#pragma once

#include "engine/core/containers.h"
#include "game/shared/game_events.h"
#include "game/shared/net_fields.h"
#include "game/shared/net_protocol.h"

namespace game {

enum SnapshotFlags : u16 {
    kSnapMoveVars = 1u << 0,    // a MoveVars block follows the header
    kSnapRules = 1u << 1,       // a GameRules block follows
    kSnapCmdStarved = 1u << 2,  // the server duplicated this client's last command on the newest tick
    kSnapNoPlayer = 1u << 3,    // the client has no player in the world (player state is the default)
};

struct SnapshotHeader {
    u16 gamestate_id = 0;          // its low byte travels
    u32 tick = 0;                  // world ticks simulated (= PlayerState::server_tick); its low 16 bits travel
    u32 delta_tick = 0;            // tick of the delta base; 0 = baselines
    u16 flags = 0;                 // SnapshotFlags
    u8 cmd_buffer = 0;             // commands queued at the server for this client after this tick
    u16 cmd_starved = 0;           // cumulative ticks the server ran a duplicated command (wraps)
    u16 cmd_lost = 0;              // cumulative command numbers never received (wraps)
    u16 choked = 0;                // cumulative snapshots skipped by the client's rate (wraps)
    u16 server_frame_us10 = 0;     // server frame time of a recent tick in 10 us units (saturates)
    u32 events_complete_tick = 0;  // newest tick whose events the client now has completely
};

// Whether a snapshot with this header brings a new server_frame_us10: the first ones of each half second do, the others
// take the delta base's. The ticks decide and not the value, so that no packet's size depends on a measured time.
inline constexpr u32 kFrameTimeTicks = 32;
inline bool snapshot_has_frame_time(const SnapshotHeader& h) {
    return h.delta_tick == 0 || h.delta_tick / kFrameTimeTicks != h.tick / kFrameTimeTicks;
}

// An entity of a snapshot frame (sorted by number in frames).
struct SnapshotEntity {
    u16 number = 0;
    EntityState state;
};

// One event with its tick (GameEvent::tick is the authority).
using SnapshotEvent = GameEvent;

// What to keep first when not every event can be stored or sent: 0 kills, 1 hits and round events, 2 what only sounds
// or glows.
inline constexpr u32 kEventRanks = 3;
u32 event_rank(GameEventType type);
inline bool event_is_cosmetic(GameEventType type) { return event_rank(type) + 1 == kEventRanks; }

// ---- Encoder (server) ----

struct SnapshotEncodeInput {
    SnapshotHeader header;                        // events_complete_tick is computed by the encoder
    const SnapshotHeader* base_header = nullptr;  // the delta base's: counters that are the same are not sent again
    const MoveVars* move_vars = nullptr;          // non-null: written (sets kSnapMoveVars)
    const GameRules* rules = nullptr;             // non-null: written (sets kSnapRules)
    // The strings in the words of the player's team: those modified after cs_from_serial are written, and the secret
    // ones also while no acknowledged snapshot shows the player in this team.
    const TeamStrings* config_strings = nullptr;
    u32 cs_from_serial = 0;
    const PlayerState* base_player = nullptr;  // nullptr: the default PlayerState
    const PlayerState* player = nullptr;       // nullptr: the default (kSnapNoPlayer is set)
    grim::Span<const SnapshotEvent> events;    // candidates, ascending tick, ticks in (events_from, events_through]
    u32 events_from_tick = 0;                  // exclusive
    u32 events_through_tick = 0;               // inclusive (normally tick - 1)
    grim::Span<const SnapshotEntity> base_entities;  // the delta base's frame (sorted), empty without a base
    grim::Span<const SnapshotEntity> entities;       // the new relevant set (sorted, <= kMaxSnapshotEntities)
    const NetBaselines* baselines = nullptr;         // nullptr: default states
    u32 budget_bytes = kNetGamePayloadBytes;
    u32 entity_reserve_bytes = 64;  // kept free for removals
};

struct SnapshotEncodeResult {
    u32 bytes = 0;  // message size (0 = failure: the fixed part did not fit)
    u32 events_written = 0;
    u32 events_complete_tick = 0;
    u32 events_dropped = 0;  // candidate events left out for good (budget/cap), lowest rank first
    u32 cs_written = 0;
    bool cs_overflow = false;   // too many config string changes: send kSvcConfigStrings
    u32 entities_written = 0;   // updates + adds + removals
    u32 entities_deferred = 0;  // changes/adds left out by the budget
    u32 frame_count = 0;        // entities in frame_out
};

// Encodes into `out` (capacity >= budget_bytes). `frame_out` (capacity
// kMaxSnapshotEntities) receives the client's entity set after decoding.
SnapshotEncodeResult net_write_snapshot(const SnapshotEncodeInput& in, u8* out, u32 capacity, SnapshotEntity* frame_out,
                                        u32 frame_capacity);

// ---- Decoder (client) ----

// Reads the start of the header: gamestate_id (low byte), tick and delta_tick, to find the delta base. `near_tick`: a tick
// less than 32768 (8 minutes) from the snapshot's, as the newest one received.
bool net_read_snapshot_header(const u8* data, u32 size, u32 near_tick, SnapshotHeader* out);

struct SnapshotDecodeInput {
    u32 near_tick = 0;                               // as for net_read_snapshot_header
    const SnapshotHeader* base_header = nullptr;     // nullptr: zeros
    const PlayerState* base_player = nullptr;        // nullptr: the default
    grim::Span<const SnapshotEntity> base_entities;  // the frame of header.delta_tick (empty for baselines)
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
    u32 entity_count = 0;    // into the caller's entity array
    u32 entity_updates = 0;  // entities mentioned (changed/added/removed)
};

// Decodes a whole snapshot. `entities_out` (capacity >= kMaxSnapshotEntities) receives the merged, sorted entity set.
// Returns false on malformed input (the output must then be discarded).
bool net_read_snapshot(const u8* data, u32 size, const SnapshotDecodeInput& in, SnapshotDecodeOutput* out,
                       SnapshotEntity* entities_out, u32 entities_capacity);

}  // namespace game

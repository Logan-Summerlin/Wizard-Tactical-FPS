// What the server sends of its world: SnapshotSource is the part that all clients share, SnapshotStream the series of
// snapshots to one client, each a delta against the newest one that arrived. The NetServer sends them (sv_net.cpp);
// spike_netsim counts their bytes for the players of a bot match.
#pragma once

#include "game/server/sv_relevancy.h"
#include "game/shared/net_protocol.h"
#include "game/shared/net_snapshot.h"

namespace game {

// The events of the last ticks, to repeat them until they arrive.
class EventHistory {
public:
    EventHistory();
    ~EventHistory();
    EventHistory(const EventHistory&) = delete;
    EventHistory& operator=(const EventHistory&) = delete;

    void clear();
    // Keeps the events of the tick that just ran; returns how many did not fit.
    u32 record(const GameWorld& w);
    // The events of the ticks (from, tick) that the client of `relevancy` may know, oldest first, valid until the next
    // call. When there are more than fit, the oldest go first; the last places are for events that are more than sound
    // and light.
    grim::Span<const GameEvent> collect(const GameWorld& w, const Relevancy& relevancy, u32 from);

private:
    static constexpr u32 kTicks = 32;           // ticks of events kept for re-sending
    static constexpr u32 kPerTick = 128;        // events kept per tick
    static constexpr u32 kMaxCandidates = 256;  // events for one snapshot
    static constexpr u32 kRankedReserve = 32;   // of both, kept free for events that are more than sound and light

    struct Slot {
        bool valid = false;
        u32 tick = 0;
        u32 count = 0;
        PlacedEvent events[kPerTick];
    };
    Slot* slots_ = nullptr;  // [kTicks]
    GameEvent candidates_[kMaxCandidates];
};

class SnapshotSource {
public:
    SnapshotSource();
    ~SnapshotSource();
    SnapshotSource(const SnapshotSource&) = delete;
    SnapshotSource& operator=(const SnapshotSource&) = delete;

    // A map was loaded or restarted: a new gamestate begins.
    void begin_gamestate(const GameWorld& w);
    // After a tick of the world, before the snapshots of this tick. Returns how many events did not fit the history.
    u32 after_tick(const GameWorld& w, bool pvs, bool occlusion);

    u16 gamestate_id() const { return gamestate_id_; }
    const NetBaselines& baselines() const { return *baselines_; }
    u32 first_cs_serial() const { return cs_serial_; }  // of the config strings in the gamestate
    const TeamStrings& strings(u8 team) const { return strings_[team]; }
    Relevancy& relevancy() { return relevancy_; }

private:
    friend class SnapshotStream;

    u16 gamestate_id_ = 0;
    u64 move_vars_hash_ = 0;  // of the gamestate
    u64 rules_hash_ = 0;
    u32 cs_serial_ = 0;
    NetBaselines* baselines_ = nullptr;
    Relevancy relevancy_;              // what each client is told
    TeamStrings strings_[kTeamCount];  // the world's config strings in the words of each team
    EventHistory events_;
};

class SnapshotStream {
public:
    SnapshotStream() = default;
    ~SnapshotStream();
    SnapshotStream(const SnapshotStream&) = delete;
    SnapshotStream& operator=(const SnapshotStream&) = delete;

    // Allocates the storage. Call before the first write(); again does nothing.
    void init();
    // Forgets what was sent: the next snapshot is a whole one.
    void reset();
    // Starts a client that has the gamestate of `source` and knows nothing of its events.
    void begin(const SnapshotSource& source, u32 tick);
    // The client could not decode a delta.
    void request_full() { need_full_ = true; }

    // Writes the snapshot of the tick that just ran for the player in `slot` (-1: a client without one) into `out`,
    // kNetGamePayloadBytes long. `feedback`: the header's flag kSnapCmdStarved, its command buffer and counters. 0 bytes
    // mean that it does not fit, cs_overflow that the strings go out with write_strings().
    SnapshotEncodeResult write(SnapshotSource& source, const GameWorld& w, i32 slot, const SnapshotHeader& feedback,
                               u8* out);
    // The config strings that did not fit the snapshot written last, as a kSvcConfigStrings message: its size, 0 when it
    // does not fit `capacity`.
    u32 write_strings(const SnapshotSource& source, const GameWorld& w, u8* out, u32 capacity);
    // The snapshot written last went out as packet `sequence`.
    void sent(u16 sequence);
    // Packet `sequence` arrived. Returns the tick of its snapshot, 0 when it is not one of this gamestate.
    u32 delivered(u16 sequence);

    bool has_sent() const { return has_sent_; }
    u32 last_tick() const { return last_tick_; }                       // of the newest snapshot that went out
    bool had_base() const { return written_.header.delta_tick != 0; }  // the snapshot written last is a delta

private:
    static constexpr u32 kEntityRingSize = 2048;  // entity storage (the frames are contiguous; ~250 KB)

    // A snapshot as the client has it once it arrives.
    struct Frame {
        bool valid = false;
        bool acked = false;
        bool has_player = false;
        u16 gamestate_id = 0;
        u16 sequence = 0;
        SnapshotHeader header;
        u64 entity_pos = 0;  // running position in the entity ring
        u32 entity_count = 0;
        u32 cs_serial = 0;
        u64 move_vars_hash = 0;
        u64 rules_hash = 0;
        PlayerState player;
    };

    const Frame* choose_base(u32 tick, u64 new_pos) const;

    Frame frames_[kSnapshotBackup];
    u32 next_frame_ = 0;
    Frame written_;  // the snapshot written last
    SnapshotEntity* ring_ = nullptr;
    u64 ring_head_ = 0;  // running end of the newest frame
    u32 last_tick_ = 0;
    bool has_sent_ = false;
    bool need_full_ = false;
    u16 gamestate_id_ = 0;
    u32 events_acked_tick_ = 0;
    u32 cs_reliable_serial_ = 0;  // config strings delivered by kSvcConfigStrings up to this serial
    u32 cs_from_ = 0;             // the snapshot written last has the strings changed after this serial
};

}  // namespace game

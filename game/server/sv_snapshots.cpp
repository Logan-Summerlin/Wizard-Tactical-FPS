// SnapshotSource and SnapshotStream (see sv_snapshots.h).
#include "game/server/sv_snapshots.h"

#include <new>

#include "engine/core/memory.h"
#include "game/server/game_world.h"
#include "game/shared/game_types.h"

namespace game {

// ---- EventHistory ----

EventHistory::EventHistory() {
    slots_ = static_cast<Slot*>(grim::mem_alloc(sizeof(Slot) * kTicks, 16, grim::MemTag::Network));
    for (u32 i = 0; i < kTicks; ++i) new (&slots_[i]) Slot();
}

EventHistory::~EventHistory() { grim::mem_free(slots_); }

void EventHistory::clear() {
    for (u32 i = 0; i < kTicks; ++i) slots_[i].valid = false;
}

u32 EventHistory::record(const GameWorld& w) {
    if (w.tick() == 0) return 0;
    const u32 tick = w.tick() - 1;
    u32 dropped = 0;
    Slot& slot = slots_[tick % kTicks];
    slot.valid = true;
    slot.tick = tick;
    slot.count = 0;
    for (const GameEvent& e : w.events()) {
        const u32 room = kPerTick - (event_is_cosmetic(e.type) ? kRankedReserve : 0u);
        if (slot.count >= room) {
            ++dropped;
            continue;
        }
        PlacedEvent& placed = slot.events[slot.count++];
        placed.event = e;
        placed.event.tick = tick;
        placed.cluster = w.bsp().cluster_for_point(e.position);
    }
    return dropped;
}

grim::Span<const GameEvent> EventHistory::collect(const GameWorld& w, const Relevancy& relevancy, u32 from) {
    u32 begin = kMaxCandidates;
    for (u32 t = w.tick(); --t > from && begin > 0;) {
        const Slot& slot = slots_[t % kTicks];
        if (!slot.valid || slot.tick != t) continue;
        for (u32 k = slot.count; k-- > 0 && begin > 0;) {
            const PlacedEvent& placed = slot.events[k];
            if (begin <= kRankedReserve && event_is_cosmetic(placed.event.type)) continue;
            if (relevancy.tell_event(w, placed, &candidates_[begin - 1])) --begin;
        }
    }
    return grim::Span<const GameEvent>(candidates_ + begin, kMaxCandidates - begin);
}

// ---- SnapshotSource ----

SnapshotSource::SnapshotSource() {
    baselines_ =
        static_cast<NetBaselines*>(grim::mem_alloc(sizeof(NetBaselines), alignof(NetBaselines), grim::MemTag::Network));
    new (baselines_) NetBaselines();
    baselines_->clear();
}

SnapshotSource::~SnapshotSource() { grim::mem_free(baselines_); }

void SnapshotSource::begin_gamestate(const GameWorld& w) {
    if (++gamestate_id_ == 0) gamestate_id_ = 1;
    baselines_->clear();
    const u32 high_water = w.entities().high_water();
    for (u32 i = 1; i < high_water && i < kMaxEntities; ++i) {
        EntityState st;
        if (!w.fill_entity_state(i, st) || !replicated_type(st)) continue;
        // Players come and go: no baselines for player slots.
        if (static_cast<EntityType>(st.type) == EntityType::Player) continue;
        baselines_->states[i] = st;
        baselines_->valid[i] = 1;
    }
    move_vars_hash_ = move_vars_hash(w.move_vars());
    rules_hash_ = game_rules_hash(w.rules());
    cs_serial_ = w.config_strings().serial();
    events_.clear();
    relevancy_.reset(w);
    for (u32 team = 0; team < kTeamCount; ++team) strings_[team].reset(static_cast<u8>(team));
}

u32 SnapshotSource::after_tick(const GameWorld& w, bool pvs, bool occlusion) {
    const u32 dropped = events_.record(w);
    relevancy_.begin_tick(w, pvs, occlusion);
    u8 slot_team[kMaxPlayers];
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        slot_team[slot] = p ? p->team : static_cast<u8>(kTeamNone);
    }
    for (TeamStrings& strings : strings_) strings.refresh(w.config_strings(), slot_team);
    return dropped;
}

// ---- SnapshotStream ----

SnapshotStream::~SnapshotStream() {
    if (ring_) grim::mem_free(ring_);
}

void SnapshotStream::init() {
    if (ring_) return;
    ring_ = static_cast<SnapshotEntity*>(
        grim::mem_alloc(sizeof(SnapshotEntity) * kEntityRingSize, 16, grim::MemTag::Network));
    for (u32 i = 0; i < kEntityRingSize; ++i) new (&ring_[i]) SnapshotEntity();
}

void SnapshotStream::reset() {
    for (Frame& f : frames_) f = Frame{};
    next_frame_ = 0;
    ring_head_ = 0;
    has_sent_ = false;
    need_full_ = false;
}

void SnapshotStream::begin(const SnapshotSource& source, u32 tick) {
    reset();
    gamestate_id_ = source.gamestate_id();
    events_acked_tick_ = tick > 0 ? tick - 1 : 0;
    cs_reliable_serial_ = source.first_cs_serial();
}

const SnapshotStream::Frame* SnapshotStream::choose_base(u32 tick, u64 new_pos) const {
    if (need_full_) return nullptr;
    const Frame* best = nullptr;
    for (const Frame& f : frames_) {
        if (!f.valid || !f.acked || f.gamestate_id != gamestate_id_ || f.header.tick >= tick) continue;
        if (tick - f.header.tick >= kSnapshotBackup) continue;
        // Its entities must still be in the ring, also after the new frame is written.
        if (new_pos + kMaxSnapshotEntities > f.entity_pos + kEntityRingSize) continue;
        if (!best || f.header.tick > best->header.tick) best = &f;
    }
    return best;
}

SnapshotEncodeResult SnapshotStream::write(SnapshotSource& source, const GameWorld& w, i32 slot,
                                           const SnapshotHeader& feedback, u8* out) {
    GRIM_ASSERT(ring_);
    const u32 tick = w.tick();
    Frame& f = written_;
    f = Frame{};
    f.valid = true;
    f.has_player = slot >= 0 && w.fill_player_state(static_cast<u32>(slot), f.player);
    source.relevancy_.view_as(w, f.has_player ? &f.player : nullptr);
    const TeamStrings& strings = source.strings_[f.has_player ? f.player.team : static_cast<u8>(kTeamNone)];

    // Ring position of the new frame (contiguous).
    f.entity_pos = ring_head_;
    const u64 left = kEntityRingSize - f.entity_pos % kEntityRingSize;
    if (left < kMaxSnapshotEntities) f.entity_pos += left;
    const Frame* base = choose_base(tick, f.entity_pos);
    need_full_ = false;

    // Events of the unacknowledged ticks.
    u32 from = base ? base->header.events_complete_tick : events_acked_tick_;
    if (tick > kMaxEventBackTicks + 1 && from + kMaxEventBackTicks + 1 < tick) from = tick - kMaxEventBackTicks - 1;

    f.gamestate_id = gamestate_id_;
    f.cs_serial = w.config_strings().serial();
    f.move_vars_hash = move_vars_hash(w.move_vars());
    f.rules_hash = game_rules_hash(w.rules());
    cs_from_ = grim::max(base ? base->cs_serial : source.cs_serial_, cs_reliable_serial_);
    f.header = feedback;
    f.header.gamestate_id = gamestate_id_;
    f.header.tick = tick;
    f.header.delta_tick = base ? base->header.tick : 0;
    if (!snapshot_has_frame_time(f.header)) f.header.server_frame_us10 = base->header.server_frame_us10;

    SnapshotEncodeInput in;
    in.header = f.header;
    in.base_header = base ? &base->header : nullptr;
    in.move_vars =
        f.move_vars_hash != (base ? base->move_vars_hash : source.move_vars_hash_) ? &w.move_vars() : nullptr;
    in.rules = f.rules_hash != (base ? base->rules_hash : source.rules_hash_) ? &w.rules() : nullptr;
    in.config_strings = &strings;
    in.cs_from_serial = cs_from_;
    in.base_player = base && base->has_player ? &base->player : nullptr;
    in.player = f.has_player ? &f.player : nullptr;
    in.events = source.events_.collect(w, source.relevancy_, from);
    in.events_from_tick = from;
    in.events_through_tick = tick - 1;
    if (base) {
        in.base_entities =
            grim::Span<const SnapshotEntity>(ring_ + base->entity_pos % kEntityRingSize, base->entity_count);
    }
    in.entities = source.relevancy_.entities();
    in.baselines = source.baselines_;
    in.budget_bytes = kNetGamePayloadBytes;
    const SnapshotEncodeResult res =
        net_write_snapshot(in, out, kNetGamePayloadBytes, ring_ + f.entity_pos % kEntityRingSize, kMaxSnapshotEntities);
    f.entity_count = res.frame_count;
    f.header.events_complete_tick = res.events_complete_tick;
    return res;
}

u32 SnapshotStream::write_strings(const SnapshotSource& source, const GameWorld& w, u8* out, u32 capacity) {
    const TeamStrings& strings =
        source.strings_[written_.has_player ? written_.player.team : static_cast<u8>(kTeamNone)];
    const u32 size = net_write_config_strings(gamestate_id_, w.tick(), strings, cs_from_, out, capacity);
    cs_reliable_serial_ = w.config_strings().serial();
    return size;
}

void SnapshotStream::sent(u16 sequence) {
    written_.sequence = sequence;
    frames_[next_frame_] = written_;
    next_frame_ = (next_frame_ + 1) % kSnapshotBackup;
    ring_head_ = written_.entity_pos + written_.entity_count;
    last_tick_ = written_.header.tick;
    has_sent_ = true;
}

u32 SnapshotStream::delivered(u16 sequence) {
    for (Frame& f : frames_) {
        if (!f.valid || f.acked || f.sequence != sequence) continue;
        f.acked = true;
        if (f.gamestate_id != gamestate_id_) return 0;
        events_acked_tick_ = grim::max(events_acked_tick_, f.header.events_complete_tick);
        return f.header.tick;
    }
    return 0;
}

}  // namespace game

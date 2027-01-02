// Snapshot encoder and decoder (see net_snapshot.h).
#include "game/shared/net_snapshot.h"

#include <algorithm>
#include <cstring>

#include "engine/core/bit_equal.h"
#include "engine/core/math.h"

namespace game {

namespace {

constexpr u32 kMaxCsText = kConfigStringLength - 1;
// Events may use the message up to this many bytes before the end, leaving
// room for entity updates.
constexpr u32 kEntityRoomBytes = 256;
// Config string changes larger than this go to a reliable kSvcConfigStrings.
constexpr u32 kSnapshotCsBudgetBytes = 384;
// Worst-case bits of one entity removal: more bit, gap (var_u32 < 2048: 16 bits), removed bit.
constexpr u32 kRemovalBits = 1 + 16 + 1;
// Largest delta-base distance and accepted event age (ticks).
constexpr u32 kDeltaBackBits = 5;
constexpr u32 kMaxDeltaBack = (1u << kDeltaBackBits) - 1;
static_assert(kMaxDeltaBack + 1 == kSnapshotBackup, "every frame a client keeps can be a delta base");
constexpr u32 kMaxEventBack = kMaxEventBackTicks + 2;

const GameEvent kZeroEvent{};

constexpr u32 kFlagBits = 4;
constexpr u32 kSentFlags = kSnapMoveVars | kSnapRules | kSnapCmdStarved | kSnapNoPlayer;
static_assert(kSentFlags == (1u << kFlagBits) - 1, "every flag is sent");
constexpr u32 kCmdBufferBits = 4;  // all ones: 8 bits with the number follow
constexpr u32 kManyCmds = (1u << kCmdBufferBits) - 1;

// What changes in few snapshots: sent when it differs from the delta base's.
constexpr u16 SnapshotHeader::*kHeaderCounters[] = {&SnapshotHeader::cmd_starved, &SnapshotHeader::cmd_lost,
                                                    &SnapshotHeader::choked};
const SnapshotHeader kZeroHeader{};

void write_header(grim::BitWriter& w, const SnapshotHeader& h, const SnapshotHeader& base) {
    w.write_u8(kSvcSnapshot);
    w.write_u8(static_cast<u8>(h.gamestate_id & 0xFFu));
    w.write_u16(static_cast<u16>(h.tick & 0xFFFFu));
    w.write_bits(h.delta_tick ? h.tick - h.delta_tick : 0u, kDeltaBackBits);
    w.write_bool(h.flags != 0);
    if (h.flags) w.write_bits(h.flags, kFlagBits);
    w.write_bits(h.cmd_buffer < kManyCmds ? h.cmd_buffer : kManyCmds, kCmdBufferBits);
    if (h.cmd_buffer >= kManyCmds) w.write_u8(h.cmd_buffer);
    bool changed = false;
    for (const auto counter : kHeaderCounters) changed = changed || h.*counter != base.*counter;
    w.write_bool(changed);
    for (const auto counter : kHeaderCounters) {
        if (!changed) break;
        w.write_bool(h.*counter != base.*counter);
        if (h.*counter != base.*counter) w.write_u16(h.*counter);
    }
    if (snapshot_has_frame_time(h)) w.write_u16(h.server_frame_us10);
}

// gamestate_id, tick and delta_tick.
bool read_header_start(grim::BitReader& r, u32 near_tick, SnapshotHeader* h) {
    if (r.read_u8() != kSvcSnapshot || r.has_error()) {
        r.set_error();
        return false;
    }
    h->gamestate_id = r.read_u8();
    const u16 low = r.read_u16();
    h->tick =
        near_tick + static_cast<u32>(static_cast<i32>(static_cast<i16>(static_cast<u16>(low - (near_tick & 0xFFFFu)))));
    const u32 back = r.read_bits(kDeltaBackBits);
    if (r.has_error()) return false;
    if (back > h->tick) {
        r.set_error();
        return false;
    }
    h->delta_tick = back ? h->tick - back : 0u;
    return true;
}

bool read_header(grim::BitReader& r, u32 near_tick, const SnapshotHeader& base, SnapshotHeader* h) {
    if (!read_header_start(r, near_tick, h)) return false;
    h->flags = r.read_bool() ? static_cast<u16>(r.read_bits(kFlagBits)) : u16{0};
    h->cmd_buffer = static_cast<u8>(r.read_bits(kCmdBufferBits));
    if (h->cmd_buffer == kManyCmds) h->cmd_buffer = r.read_u8();
    const bool changed = r.read_bool();
    for (const auto counter : kHeaderCounters) h->*counter = changed && r.read_bool() ? r.read_u16() : base.*counter;
    h->server_frame_us10 = snapshot_has_frame_time(*h) ? r.read_u16() : base.server_frame_us10;
    return !r.has_error();
}

// Bytes of one config string entry (upper bound).
u32 cs_entry_bytes(u32 text_len) { return 1 + 3 + 2 + text_len; }

}  // namespace

u32 event_rank(GameEventType type) {
    switch (type) {
        case GameEventType::Kill: return 0;
        case GameEventType::DamageTaken:
        case GameEventType::Mode: return 1;
        default: return 2;
    }
}

// ---- Encoder ----

namespace {

// The header as it is sent: the block flags say which optional blocks follow, and a delta base that is not older than
// the tick, or more than kMaxDeltaBack ticks old, becomes 0 (delta against the baselines).
SnapshotHeader header_to_send(const SnapshotEncodeInput& in) {
    SnapshotHeader h = in.header;
    h.flags = static_cast<u16>(h.flags & kSnapCmdStarved);
    if (in.move_vars) h.flags |= kSnapMoveVars;
    if (in.rules) h.flags |= kSnapRules;
    if (!in.player) h.flags |= kSnapNoPlayer;
    if (h.delta_tick >= h.tick || h.tick - h.delta_tick > kMaxDeltaBack) h.delta_tick = 0;
    return h;
}

// Number of entities of the frame `base` that are missing in the set `next`
// (both sorted by number).
u32 count_removals(grim::Span<const SnapshotEntity> base, grim::Span<const SnapshotEntity> next) {
    u32 removals = 0;
    usize bi = 0, ni = 0;
    while (bi < base.size()) {
        while (ni < next.size() && next[ni].number < base[bi].number) ++ni;
        if (ni >= next.size() || next[ni].number != base[bi].number) ++removals;
        ++bi;
    }
    return removals;
}

// One snapshot being encoded: what the steps of net_write_snapshot share. The
// steps write the sections of the message in order and fill in `res`.
struct SnapshotEncoder {
    const SnapshotEncodeInput& in;
    u8* out;     // start of the message (a BitMark rewinds in this buffer)
    u32 budget;  // bytes the message may use
    grim::BitWriter w;
    SnapshotHeader h;  // the header as sent
    SnapshotEncodeResult res;

    SnapshotEncoder(const SnapshotEncodeInput& input, u8* buffer, u32 budget_bytes)
        : in(input), out(buffer), budget(budget_bytes), w(buffer, budget_bytes), h(header_to_send(input)) {}

    void write_fixed_part();
    void write_config_strings();
    bool client_reads_as_team() const;
    bool config_strings_changed() const;
    bool config_string_due(u32 index) const;
    bool write_event(const GameEvent& e, usize limit_bits);
    u32 write_best_events(u32 first, u32 last, usize limit_bits);
    void write_events();
    u32 write_entities(SnapshotEntity* frame_out, u32 frame_capacity);
};

// The part every snapshot has: header, the settings blocks that are present, config string changes and the local
// player. When it does not fit, the writer has overflowed.
void SnapshotEncoder::write_fixed_part() {
    write_header(w, h, in.base_header ? *in.base_header : kZeroHeader);
    if (in.move_vars) net_write_move_vars(w, *in.move_vars);
    if (in.rules) net_write_rules(w, *in.rules);
    write_config_strings();

    // Local player.
    net_delta_write(w, in.base_player ? *in.base_player : net_default_player_state(),
                    in.player ? *in.player : net_default_player_state());
}

// Whether the client has the secret strings in the words of the player's team: not without an acknowledged snapshot, nor
// with one from before the player changed sides.
bool SnapshotEncoder::client_reads_as_team() const {
    const u8 team = in.player ? in.player->team : static_cast<u8>(kTeamNone);
    return in.base_player && in.base_player->team == team;
}

// Whether any string can be due. In nearly every tick none is, and the serial of the table tells without a look at each.
bool SnapshotEncoder::config_strings_changed() const {
    return in.config_strings->serial() > in.cs_from_serial || !client_reads_as_team();
}

// Whether string `index` goes into this snapshot.
bool SnapshotEncoder::config_string_due(u32 index) const {
    if (in.config_strings->modified_serial(index) > in.cs_from_serial) return true;
    return config_string_secret(index) && !client_reads_as_team();
}

// Writes the changed config strings and the end marker. More changes than a snapshot may carry are not written at all:
// res.cs_overflow then tells the server to send them in a reliable kSvcConfigStrings.
void SnapshotEncoder::write_config_strings() {
    if (in.config_strings && config_strings_changed()) {
        const TeamStrings& cs = *in.config_strings;
        u32 count = 0;
        u32 bytes = 0;
        for (u32 i = 0; i < kCsCount; ++i) {
            if (!config_string_due(i)) continue;
            ++count;
            bytes += cs_entry_bytes(static_cast<u32>(cs.get(i).size()));
        }
        if (count > kMaxSnapshotConfigStrings || bytes > kSnapshotCsBudgetBytes) {
            res.cs_overflow = true;
        } else {
            for (u32 i = 0; i < kCsCount; ++i) {
                if (!config_string_due(i)) continue;
                w.write_bool(true);
                w.write_var_u32(i);
                w.write_string(cs.get(i), kMaxCsText);
                ++res.cs_written;
            }
        }
    }
    w.write_bool(false);
}

// One event with its marker bit; false (nothing written) when it would pass `limit_bits`.
bool SnapshotEncoder::write_event(const GameEvent& e, usize limit_bits) {
    const BitMark mark(w, out);
    w.write_bool(true);
    w.write_var_u32(h.tick - e.tick);
    net_delta_write(w, game_event_fields(), &kZeroEvent, &e);
    if (!w.overflowed() && w.bits_written() <= limit_bits) return true;
    mark.restore(w);
    return false;
}

// Writes the most important of the events [first, last): by rank, then the newest ticks first, until the space or
// kMaxSnapshotEvents is used up. They go out in their old order. Returns how many were written.
u32 SnapshotEncoder::write_best_events(u32 first, u32 last, usize limit_bits) {
    u32 kept[kMaxSnapshotEvents];
    u32 n = 0;
    usize bits = w.bits_written();
    for (u32 rank = 0; rank < kEventRanks; ++rank) {
        for (u32 end = last; end > first;) {
            u32 begin = end - 1;
            while (begin > first && in.events[begin - 1].tick == in.events[end - 1].tick) --begin;
            for (u32 k = begin; k < end && n < kMaxSnapshotEvents; ++k) {
                if (event_rank(in.events[k].type) != rank) continue;
                const BitMark mark(w, out);
                const usize before = w.bits_written();
                if (!write_event(in.events[k], limit_bits)) continue;
                const usize size = w.bits_written() - before;
                mark.restore(w);
                if (bits + size > limit_bits) continue;
                bits += size;
                kept[n++] = k;
            }
            end = begin;
        }
    }
    std::sort(kept, kept + n);
    for (u32 i = 0; i < n; ++i) write_event(in.events[kept[i]], limit_bits);
    return n;
}

// Writes the candidate events of the window (events_from_tick, events_through_tick], then the end marker and the newest
// tick the client is done with. When they do not all fit (the budget minus room for entities, or kMaxSnapshotEvents),
// the most important ones go and the others are given up: holding ticks back would delay every later kill.
void SnapshotEncoder::write_events() {
    const usize limit_bits =
        budget * 8u > (kEntityRoomBytes + 8u) * 8u ? budget * 8u - (kEntityRoomBytes + 8u) * 8u : 0u;
    const auto in_window = [&](u32 t) {
        return t > in.events_from_tick && t <= in.events_through_tick && t < h.tick && h.tick - t <= kMaxEventBack;
    };
    u32 first = 0;
    u32 last = static_cast<u32>(in.events.size());
    while (first < last && !in_window(in.events[first].tick)) ++first;
    while (last > first && !in_window(in.events[last - 1].tick)) --last;

    const BitMark mark(w, out);
    u32 written = 0;
    bool all = last - first <= kMaxSnapshotEvents;
    for (u32 k = first; all && k < last; ++k) all = write_event(in.events[k], limit_bits);
    if (all) {
        written = last - first;
    } else {
        mark.restore(w);
        written = write_best_events(first, last, limit_bits);
    }
    u32 complete = in.events_through_tick;
    if (complete < in.events_from_tick) complete = in.events_from_tick;
    if (complete >= h.tick) complete = h.tick - 1;
    w.write_bool(false);
    w.write_bool(complete + 1 != h.tick);  // nearly always the tick before
    if (complete + 1 != h.tick) w.write_var_u32(h.tick - complete);
    res.events_written = written;
    res.events_dropped = last - first - written;
    res.events_complete_tick = complete;
}

// Writes the entity section: the merge of the base frame and the new set (changes, additions, removals), then the end
// marker. Changes and additions that do not fit the budget are left out; room is kept for every removal.
u32 SnapshotEncoder::write_entities(SnapshotEntity* frame_out, u32 frame_capacity) {
    const grim::Span<const SnapshotEntity> base = in.base_entities;
    const grim::Span<const SnapshotEntity> next = in.entities;
    const u32 removals = count_removals(base, next);
    const usize reserve_bits = static_cast<usize>(removals) * kRemovalBits + 1 + 8;
    const usize limit_bits = budget * 8u > reserve_bits ? budget * 8u - reserve_bits : 0u;
    i32 prev_written = -1;
    u32 frame_count = 0;
    auto push_frame = [&](const SnapshotEntity& e) {
        if (frame_count < frame_capacity) frame_out[frame_count++] = e;
    };
    auto write_entity = [&](u16 number, const EntityState& from, const EntityState& to) -> bool {
        const BitMark mark(w, out);
        w.write_bool(true);
        w.write_var_u32(static_cast<u32>(static_cast<i32>(number) - prev_written - 1));
        w.write_bool(false);
        net_delta_write(w, from, to);
        if (w.overflowed() || w.bits_written() > limit_bits) {
            mark.restore(w);
            return false;
        }
        prev_written = number;
        return true;
    };
    usize bi = 0, ni = 0;
    while (bi < base.size() || ni < next.size()) {
        const bool have_b = bi < base.size();
        const bool have_n = ni < next.size();
        if (have_b && have_n && base[bi].number == next[ni].number) {
            const SnapshotEntity& b = base[bi++];
            const SnapshotEntity& e = next[ni++];
            if (grim::bit_equal(b.state, e.state) ||
                net_delta_last_changed(entity_state_fields(), &b.state, &e.state) == 0) {
                push_frame(e);
            } else if (write_entity(e.number, b.state, e.state)) {
                ++res.entities_written;
                push_frame(e);
            } else {
                ++res.entities_deferred;
                push_frame(b);  // the client keeps the base version
            }
        } else if (have_n && (!have_b || next[ni].number < base[bi].number)) {
            const SnapshotEntity& e = next[ni++];
            const EntityState& from = in.baselines ? in.baselines->base_for(e.number) : net_default_entity_state();
            if (write_entity(e.number, from, e.state)) {
                ++res.entities_written;
                push_frame(e);
            } else {
                ++res.entities_deferred;
            }
        } else {
            const SnapshotEntity& b = base[bi++];
            w.write_bool(true);
            w.write_var_u32(static_cast<u32>(static_cast<i32>(b.number) - prev_written - 1));
            w.write_bool(true);
            prev_written = b.number;
            ++res.entities_written;
        }
    }
    w.write_bool(false);
    return frame_count;
}

}  // namespace

SnapshotEncodeResult net_write_snapshot(const SnapshotEncodeInput& in, u8* out, u32 capacity, SnapshotEntity* frame_out,
                                        u32 frame_capacity) {
    const u32 budget = in.budget_bytes < capacity ? in.budget_bytes : capacity;
    SnapshotEncoder enc(in, out, budget);
    enc.write_fixed_part();
    if (enc.w.overflowed()) return enc.res;  // the fixed part does not fit: caller error

    enc.write_events();
    if (enc.w.overflowed()) return enc.res;

    const u32 frame_count = enc.write_entities(frame_out, frame_capacity);
    if (enc.w.overflowed()) return enc.res;
    enc.res.frame_count = frame_count;
    enc.res.bytes = net_bytes(enc.w);
    return enc.res;
}

// ---- Decoder ----

bool net_read_snapshot_header(const u8* data, u32 size, u32 near_tick, SnapshotHeader* out) {
    grim::BitReader r(data, size);
    SnapshotHeader h;
    if (!read_header_start(r, near_tick, &h)) return false;
    *out = h;
    return true;
}

bool net_read_snapshot(const u8* data, u32 size, const SnapshotDecodeInput& in, SnapshotDecodeOutput* out,
                       SnapshotEntity* entities_out, u32 entities_capacity) {
    grim::BitReader r(data, size);
    SnapshotHeader& h = out->header;
    h = SnapshotHeader{};
    out->has_move_vars = false;
    out->has_rules = false;
    out->cs_count = 0;
    out->event_count = 0;
    out->entity_count = 0;
    out->entity_updates = 0;
    if (!read_header(r, in.near_tick, in.base_header ? *in.base_header : kZeroHeader, &h)) return false;
    if (h.flags & kSnapMoveVars) {
        if (!net_read_move_vars(r, &out->move_vars)) return false;
        out->has_move_vars = true;
    }
    if (h.flags & kSnapRules) {
        if (!net_read_rules(r, &out->rules)) return false;
        out->has_rules = true;
    }

    // Config strings.
    i32 prev_index = -1;
    while (r.read_bool()) {
        if (out->cs_count >= kMaxSnapshotConfigStrings) return false;
        const u32 index = r.read_var_u32();
        char* text = out->cs_text[out->cs_count];
        if (!r.read_string(text, kConfigStringLength, kMaxCsText)) return false;
        if (r.has_error() || index >= kCsCount || static_cast<i32>(index) <= prev_index) return false;
        prev_index = static_cast<i32>(index);
        for (char* c = text; *c; ++c) {
            const unsigned char u = static_cast<unsigned char>(*c);
            if (u < 0x20 || u >= 0x7F) *c = '?';
        }
        NetConfigString& e = out->cs[out->cs_count++];
        e.index = static_cast<u16>(index);
        e.tick = h.tick;
        e.text = std::string_view(text);
    }
    if (r.has_error()) return false;

    // Player state.
    const PlayerState& base_player = in.base_player ? *in.base_player : net_default_player_state();
    if (!net_delta_read(r, base_player, out->player)) return false;
    out->player.server_tick = h.tick;

    // Events.
    while (r.read_bool()) {
        if (out->event_count >= kMaxSnapshotEvents) return false;
        const u32 back = r.read_var_u32();
        if (r.has_error() || back == 0 || back > kMaxEventBack || back > h.tick) return false;
        GameEvent& ev = out->events[out->event_count];
        if (!net_delta_read(r, game_event_fields(), &kZeroEvent, &ev)) return false;
        if (static_cast<u8>(ev.type) >= static_cast<u8>(GameEventType::Count)) return false;
        ev.tick = h.tick - back;
        ++out->event_count;
    }
    const u32 complete_back = r.read_bool() ? r.read_var_u32() : 1u;
    if (r.has_error() || complete_back == 0 || complete_back > h.tick) return false;
    h.events_complete_tick = h.tick - complete_back;

    // Entities.
    const grim::Span<const SnapshotEntity> base = in.base_entities;
    usize bi = 0;
    i32 prev = -1;
    u32 count = 0;
    auto emit = [&](const SnapshotEntity& e) -> bool {
        if (count >= entities_capacity) return false;
        entities_out[count++] = e;
        return true;
    };
    while (r.read_bool()) {
        if (++out->entity_updates > kMaxEntities) return false;
        const u32 gap = r.read_var_u32();
        if (r.has_error() || gap >= kMaxEntities) return false;
        const i64 number = static_cast<i64>(prev) + 1 + gap;
        if (number >= kMaxEntities) return false;
        prev = static_cast<i32>(number);
        // Base entities before this number are unchanged.
        while (bi < base.size() && base[bi].number < number) {
            if (!emit(base[bi++])) return false;
        }
        const bool in_base = bi < base.size() && base[bi].number == number;
        const bool removed = r.read_bool();
        if (r.has_error()) return false;
        if (removed) {
            if (in_base) ++bi;
            continue;
        }
        const EntityState& from =
            in_base ? base[bi].state
                    : (in.baselines ? in.baselines->base_for(static_cast<u32>(number)) : net_default_entity_state());
        SnapshotEntity e;
        e.number = static_cast<u16>(number);
        if (!net_delta_read(r, from, e.state)) return false;
        e.state.number = static_cast<u16>(number);
        if (in_base) ++bi;
        if (!emit(e)) return false;
    }
    while (bi < base.size()) {
        if (!emit(base[bi++])) return false;
    }
    if (r.has_error()) return false;
    out->entity_count = count;
    return true;
}

}  // namespace game

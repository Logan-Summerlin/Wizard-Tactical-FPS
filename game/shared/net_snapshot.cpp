// Snapshot encoder and decoder (see net_snapshot.h).
#include "game/shared/net_snapshot.h"

#include <cstring>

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
// Largest accepted delta-base distance and event age (ticks).
constexpr u32 kMaxDeltaBack = 255;
constexpr u32 kMaxEventBack = kMaxEventBackTicks + 2;

const GameEvent kZeroEvent{};

void write_header(grim::BitWriter& w, const SnapshotHeader& h) {
    w.write_u8(kSvcSnapshot);
    w.write_u16(h.gamestate_id);
    w.write_u32(h.tick);
    w.write_var_u32(h.delta_tick ? h.tick - h.delta_tick : 0u);
    w.write_bits(h.flags, 8);
    w.write_u8(h.cmd_buffer);
    w.write_u16(h.cmd_starved);
    w.write_u16(h.cmd_lost);
    w.write_u16(h.choked);
    w.write_u16(h.server_frame_us10);
    w.write_var_u32(h.cs_serial);
}

bool read_header(grim::BitReader& r, SnapshotHeader* h) {
    if (r.read_u8() != kSvcSnapshot || r.has_error()) {
        r.set_error();
        return false;
    }
    h->gamestate_id = r.read_u16();
    h->tick = r.read_u32();
    const u32 back = r.read_var_u32();
    h->flags = static_cast<u16>(r.read_bits(8));
    h->cmd_buffer = r.read_u8();
    h->cmd_starved = r.read_u16();
    h->cmd_lost = r.read_u16();
    h->choked = r.read_u16();
    h->server_frame_us10 = r.read_u16();
    h->cs_serial = r.read_var_u32();
    if (r.has_error()) return false;
    if (back > kMaxDeltaBack || back > h->tick || h->gamestate_id == 0) {
        r.set_error();
        return false;
    }
    h->delta_tick = back ? h->tick - back : 0u;
    return true;
}

// Bytes of one config string entry (upper bound).
u32 cs_entry_bytes(u32 text_len) { return 1 + 3 + 5 + 2 + text_len; }

}  // namespace

// ---- Encoder --------------------------------------------------------------------------------------------------

namespace {

// The header as it is sent: the block flags say which optional blocks follow,
// and a delta base that is not older than the tick, or more than kMaxDeltaBack
// ticks old, becomes 0 (delta against the baselines).
SnapshotHeader header_to_send(const SnapshotEncodeInput& in) {
    SnapshotHeader h = in.header;
    h.flags = static_cast<u16>(h.flags & ~(kSnapMoveVars | kSnapRules | kSnapNoPlayer));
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
    void write_events();
    u32 write_entities(SnapshotEntity* frame_out, u32 frame_capacity);
};

// The part every snapshot has: header, the settings blocks that are present,
// config string changes and the local player. When it does not fit, the writer
// has overflowed.
void SnapshotEncoder::write_fixed_part() {
    write_header(w, h);
    if (in.move_vars) net_write_move_vars(w, *in.move_vars);
    if (in.rules) net_write_rules(w, *in.rules);
    write_config_strings();

    // Local player.
    net_delta_write(w, in.base_player ? *in.base_player : net_default_player_state(),
                    in.player ? *in.player : net_default_player_state());
}

// Writes the changed config strings and the end marker. More changes than a
// snapshot may carry are not written at all: res.cs_overflow then tells the
// server to send them in a reliable kSvcConfigStrings.
void SnapshotEncoder::write_config_strings() {
    // Config strings modified in (cs_from_serial, cs_serial].
    if (in.config_strings && h.cs_serial > in.cs_from_serial) {
        const ConfigStrings& cs = *in.config_strings;
        u32 count = 0;
        u32 bytes = 0;
        for (u32 i = 0; i < kCsCount; ++i) {
            const u32 serial = cs.modified_serial(i);
            if (serial <= in.cs_from_serial || serial > h.cs_serial) continue;
            ++count;
            bytes += cs_entry_bytes(static_cast<u32>(cs.get(i).size()));
        }
        if (count > kMaxSnapshotConfigStrings || bytes > kSnapshotCsBudgetBytes) {
            res.cs_overflow = true;
        } else {
            for (u32 i = 0; i < kCsCount; ++i) {
                const u32 serial = cs.modified_serial(i);
                if (serial <= in.cs_from_serial || serial > h.cs_serial) continue;
                w.write_bool(true);
                w.write_var_u32(i);
                w.write_var_u32(h.cs_serial - serial);
                w.write_string(cs.get(i), kMaxCsText);
                ++res.cs_written;
            }
        }
    }
    w.write_bool(false);
}

// Writes the candidate events of the window (events_from_tick,
// events_through_tick], whole ticks at a time, until a tick does not fit (the
// budget minus room for entities, or kMaxSnapshotEvents); then the end marker
// and the newest tick whose events are complete.
void SnapshotEncoder::write_events() {
    const usize limit_bits =
        budget * 8u > (kEntityRoomBytes + 8u) * 8u ? budget * 8u - (kEntityRoomBytes + 8u) * 8u : 0u;
    u32 complete = in.events_through_tick;
    const u32 n = static_cast<u32>(in.events.size());
    u32 i = 0;
    u32 written = 0;
    while (i < n) {
        const u32 t = in.events[i].tick;
        u32 j = i;
        while (j < n && in.events[j].tick == t) ++j;
        const bool in_window =
            t > in.events_from_tick && t <= in.events_through_tick && t < h.tick && h.tick - t <= kMaxEventBack;
        if (!in_window) {
            i = j;
            continue;
        }
        const BitMark mark(w, out);
        bool fits = written + (j - i) <= kMaxSnapshotEvents;
        for (u32 k = i; fits && k < j; ++k) {
            w.write_bool(true);
            w.write_var_u32(h.tick - t);
            net_delta_write(w, game_event_fields(), &kZeroEvent, &in.events[k]);
            if (w.overflowed() || w.bits_written() > limit_bits) fits = false;
        }
        if (!fits) {
            mark.restore(w);
            complete = t - 1;
            for (u32 k = i; k < n; ++k) {
                if (in.events[k].tick > in.events_from_tick && in.events[k].tick <= in.events_through_tick) {
                    ++res.events_dropped;
                }
            }
            break;
        }
        written += j - i;
        i = j;
    }
    if (complete < in.events_from_tick) complete = in.events_from_tick;
    if (complete >= h.tick) complete = h.tick - 1;
    w.write_bool(false);
    w.write_var_u32(h.tick - complete);
    res.events_written = written;
    res.events_complete_tick = complete;
}

// Writes the entity section: the merge of the base frame and the new set
// (changes, additions, removals), then the end marker. Changes and additions
// that do not fit the budget are left out; room is kept for every removal.
// `frame_out` receives the entity set the client holds after decoding; returns
// its size.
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
            if (net_delta_last_changed(entity_state_fields(), &b.state, &e.state) == 0) {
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

// ---- Decoder --------------------------------------------------------------------------------------------------------

bool net_read_snapshot_header(const u8* data, u32 size, SnapshotHeader* out) {
    grim::BitReader r(data, size);
    SnapshotHeader h;
    if (!read_header(r, &h)) return false;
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
    if (!read_header(r, &h)) return false;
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
        const u32 back = r.read_var_u32();
        char* text = out->cs_text[out->cs_count];
        if (!r.read_string(text, kConfigStringLength, kMaxCsText)) return false;
        if (r.has_error() || index >= kCsCount || back > h.cs_serial || static_cast<i32>(index) <= prev_index) {
            return false;
        }
        prev_index = static_cast<i32>(index);
        for (char* c = text; *c; ++c) {
            const unsigned char u = static_cast<unsigned char>(*c);
            if (u < 0x20 || u >= 0x7F) *c = '?';
        }
        NetConfigString& e = out->cs[out->cs_count++];
        e.index = static_cast<u16>(index);
        e.serial = h.cs_serial - back;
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
    const u32 complete_back = r.read_var_u32();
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

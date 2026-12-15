// Fuzz target: the snapshot codec (game/shared/net_snapshot.h):
// net_read_snapshot_header, net_read_snapshot and net_write_snapshot. The
// server is hostile: every snapshot byte comes from the input; the client's
// side of the delta (base frame, base player state, gamestate baselines) is
// generated from the input too.
//
// Input: byte 0 picks the form (bit 7), then a base description: flags (bit
// 0 base frame, bit 1 base player, bit 2 baselines), a u32 PCG seed and two
// counts (base frame entities, baselines); the base states are random
// quantised states from that seed.
//   raw (bit 7 clear)  the rest of the input is a kSvcSnapshot message,
//                      decoded against the base;
//   generated (set)    the rest describes an encoder input (header fields,
//                      MoveVars/GameRules edits, config string changes, a
//                      player state edit, events, per-base-entity keep /
//                      change / remove decisions plus new entities, a byte
//                      budget). net_write_snapshot encodes it; the message
//                      must decode to exactly what the encoder's result and
//                      frame say (header, sanitised settings, config strings,
//                      player, the events of whole ticks with
//                      events_complete_tick, the reported frame), then the
//                      message is mutated and decoded as a raw one.
// Checks on every successful decode: header limits (gamestate id, delta
// distance, events_complete_tick < tick), sanitised settings, config strings
// ascending/printable/bounded, event types and ticks in range, entities
// strictly ascending with matching numbers, every float field finite, the
// header-only reader agrees; and re-encoding the decoded player and entity set
// against the same base (no budget pressure) decodes to the same frame.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "engine/core/rng.h"
#include "game/shared/config_strings.h"
#include "game/shared/net_fields.h"
#include "game/shared/net_protocol.h"
#include "game/shared/net_snapshot.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using game_fuzz::check;

constexpr u32 kMsgBytes = 128u * 1024u;
constexpr u32 kMaxGenEvents = kMaxSnapshotEvents + 16;
constexpr u32 kMaxEventBack = kMaxEventBackTicks + 2;  // net_snapshot.cpp: oldest event a decoder accepts

// The client's side of the delta.
struct Base {
    SnapshotEntity frame[kMaxSnapshotEntities];
    u32 count = 0;
    bool has_player = false;
    PlayerState player;
    bool use_baselines = false;
};

// Large state lives in statics (rebuilt for every input).
Base g_base;
NetBaselines g_baselines;
SnapshotDecodeOutput g_out;
SnapshotDecodeOutput g_out2;
SnapshotEntity g_ents[kMaxSnapshotEntities];
SnapshotEntity g_ents2[kMaxSnapshotEntities];
SnapshotEntity g_frame[kMaxSnapshotEntities];
SnapshotEntity g_next[kMaxSnapshotEntities + 32];
SnapshotEvent g_events[kMaxGenEvents];
ConfigStrings g_cs;
u8 g_msg[kMsgBytes];
u8 g_msg2[kMsgBytes];

void build_base(grim_fuzz::Reader& in) {
    const u8 flags = in.u8();
    grim::Rng rng(in.u32());
    const u32 frame_count = in.u8();
    const u32 baseline_count = in.u8();
    g_base.count = 0;
    if ((flags & 1u) != 0) {
        u32 number = rng.next_below(4);
        for (u32 i = 0; i < frame_count && number < kMaxEntities; ++i) {
            SnapshotEntity& e = g_base.frame[g_base.count++];
            e.number = static_cast<u16>(number);
            e.state = EntityState{};
            game_fuzz::random_fields(rng, entity_state_fields(), &e.state);
            e.state.number = e.number;
            number += 1 + rng.next_below(8);
        }
    }
    g_base.has_player = (flags & 2u) != 0;
    g_base.player = PlayerState{};
    if (g_base.has_player) game_fuzz::random_fields(rng, player_state_fields(), &g_base.player);
    g_base.use_baselines = (flags & 4u) != 0;
    g_baselines.clear();
    if (g_base.use_baselines) {
        for (u32 i = 0; i < baseline_count; ++i) {
            const u32 number = rng.next_below(512);
            EntityState& s = g_baselines.states[number];
            s = EntityState{};
            game_fuzz::random_fields(rng, entity_state_fields(), &s);
            s.number = static_cast<u16>(number);
            g_baselines.valid[number] = 1;
        }
    }
}

const PlayerState* base_player() { return g_base.has_player ? &g_base.player : nullptr; }
const PlayerState& base_player_or_default() { return g_base.has_player ? g_base.player : net_default_player_state(); }
const NetBaselines* baselines() { return g_base.use_baselines ? &g_baselines : nullptr; }
grim::Span<const SnapshotEntity> base_frame() { return grim::Span<const SnapshotEntity>(g_base.frame, g_base.count); }

bool decode(const u8* data, u32 size, SnapshotDecodeOutput* out, SnapshotEntity* ents) {
    SnapshotDecodeInput di;
    di.base_player = base_player();
    di.base_entities = base_frame();
    di.baselines = baselines();
    return net_read_snapshot(data, size, di, out, ents, kMaxSnapshotEntities);
}

bool headers_equal(const SnapshotHeader& a, const SnapshotHeader& b) {
    return a.gamestate_id == b.gamestate_id && a.tick == b.tick && a.delta_tick == b.delta_tick && a.flags == b.flags &&
           a.cmd_buffer == b.cmd_buffer && a.cmd_starved == b.cmd_starved && a.cmd_lost == b.cmd_lost &&
           a.choked == b.choked && a.server_frame_us10 == b.server_frame_us10 && a.cs_serial == b.cs_serial;
}

void check_decoded(const u8* data, u32 size, const SnapshotDecodeOutput& o, const SnapshotEntity* ents) {
    const SnapshotHeader& h = o.header;
    check(h.gamestate_id != 0 && h.flags <= 0xFFu);
    check(h.delta_tick == 0 || (h.delta_tick < h.tick && h.tick - h.delta_tick <= 255));
    check(h.events_complete_tick < h.tick);
    SnapshotHeader only;
    check(net_read_snapshot_header(data, size, &only) && headers_equal(only, h));
    if (o.has_move_vars) check(game_fuzz::move_vars_sane(o.move_vars));
    if (o.has_rules) check(game_fuzz::rules_sane(o.rules));
    check(o.cs_count <= kMaxSnapshotConfigStrings);
    for (u32 i = 0; i < o.cs_count; ++i) {
        const NetConfigString& e = o.cs[i];
        check(e.index < kCsCount && e.serial <= h.cs_serial);
        if (i > 0) check(e.index > o.cs[i - 1].index);
        check(e.text.data() == o.cs_text[i] && e.text.size() == std::strlen(o.cs_text[i]));
        check(e.text.size() < kConfigStringLength && game_fuzz::printable(e.text));
    }
    check(o.player.server_tick == h.tick);
    check(game_fuzz::float_fields_finite(player_state_fields(), &o.player));
    check(o.event_count <= kMaxSnapshotEvents);
    for (u32 i = 0; i < o.event_count; ++i) {
        const GameEvent& ev = o.events[i];
        check(static_cast<u8>(ev.type) < static_cast<u8>(GameEventType::Count));
        check(ev.tick < h.tick && h.tick - ev.tick <= kMaxEventBack);
        check(game_fuzz::float_fields_finite(game_event_fields(), &ev));
    }
    check(o.entity_count <= kMaxSnapshotEntities && o.entity_updates <= kMaxEntities);
    for (u32 i = 0; i < o.entity_count; ++i) {
        const SnapshotEntity& e = ents[i];
        check(e.number < kMaxEntities && e.state.number == e.number);
        if (i > 0) check(e.number > ents[i - 1].number);
        check(game_fuzz::float_fields_finite(entity_state_fields(), &e.state));
    }
}

bool frames_equal(const SnapshotEntity* a, const SnapshotEntity* b, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        if (a[i].number != b[i].number) return false;
        if (!game_fuzz::wire_equal(entity_state_fields(), &a[i].state, &b[i].state)) return false;
    }
    return true;
}

// Re-encodes a decoded player and entity set against the same base with a
// budget that never defers anything; the result must decode to the same frame.
void check_reencode(const SnapshotDecodeOutput& o, const SnapshotEntity* ents) {
    SnapshotEncodeInput e;
    e.header = o.header;
    e.base_player = base_player();
    e.player = &o.player;
    e.base_entities = base_frame();
    e.entities = grim::Span<const SnapshotEntity>(ents, o.entity_count);
    e.baselines = baselines();
    e.budget_bytes = kMsgBytes;
    const SnapshotEncodeResult res = net_write_snapshot(e, g_msg2, kMsgBytes, g_frame, kMaxSnapshotEntities);
    check(res.bytes > 0 && res.entities_deferred == 0 && res.frame_count == o.entity_count);
    check(frames_equal(g_frame, ents, o.entity_count));
    check(decode(g_msg2, res.bytes, &g_out2, g_ents2));
    const SnapshotHeader& a = o.header;
    const SnapshotHeader& b = g_out2.header;
    check(a.gamestate_id == b.gamestate_id && a.tick == b.tick && a.delta_tick == b.delta_tick &&
          a.cmd_buffer == b.cmd_buffer && a.cmd_starved == b.cmd_starved && a.cmd_lost == b.cmd_lost &&
          a.choked == b.choked && a.server_frame_us10 == b.server_frame_us10 && a.cs_serial == b.cs_serial);
    check(g_out2.entity_count == o.entity_count && frames_equal(g_ents2, ents, o.entity_count));
    check(game_fuzz::wire_equal(player_state_fields(), &g_out2.player, &o.player));
    check(g_out2.event_count == 0 && g_out2.cs_count == 0);
}

void raw_snapshot(const u8* data, u32 size) {
    if (!decode(data, size, &g_out, g_ents)) return;
    check_decoded(data, size, g_out, g_ents);
    check_reencode(g_out, g_ents);
}

// ---- Generated snapshots ----------------------------------------------------------------------------------

void sort_events(SnapshotEvent* ev, u32 n) {
    for (u32 i = 1; i < n; ++i) {  // stable insertion sort by tick
        const SnapshotEvent x = ev[i];
        u32 j = i;
        while (j > 0 && ev[j - 1].tick > x.tick) {
            ev[j] = ev[j - 1];
            --j;
        }
        ev[j] = x;
    }
}

// Sorts by number and drops duplicates (the first occurrence wins); returns the new count.
u32 sort_entities(SnapshotEntity* e, u32 n) {
    for (u32 i = 1; i < n; ++i) {
        const SnapshotEntity x = e[i];
        u32 j = i;
        while (j > 0 && e[j - 1].number > x.number) {
            e[j] = e[j - 1];
            --j;
        }
        e[j] = x;
    }
    u32 out = 0;
    for (u32 i = 0; i < n; ++i) {
        if (out > 0 && e[out - 1].number == e[i].number) continue;
        e[out++] = e[i];
    }
    return out;
}

const SnapshotEntity* find(const SnapshotEntity* e, u32 n, u16 number) {
    for (u32 i = 0; i < n; ++i) {
        if (e[i].number == number) return &e[i];
    }
    return nullptr;
}

// An encoder input made from the fuzz input, together with the storage `e`
// points to (so it is never copied). The events are in g_events, the new entity
// set in g_next, the config strings in g_cs. The read_* steps consume the input
// in the order they are called; the check_* steps compare the decoded message
// (g_out, g_ents) with what was asked for.
struct GeneratedInput {
    SnapshotEncodeInput e;
    // Option bits: 1 MoveVars, 2 GameRules, 4 config strings, 8 fuzzed config string serial,
    // 16 no player, 32 fuzzed events_through_tick, 64 fuzzed byte budget.
    u8 opts = 0;
    MoveVars mv;
    GameRules rules;
    PlayerState player;
    u32 event_count = 0;
    u32 next_count = 0;

    void read_header(grim_fuzz::Reader& in);
    void read_settings(grim_fuzz::Reader& in);
    void read_player(grim_fuzz::Reader& in);
    void read_events(grim_fuzz::Reader& in);
    void read_entities(grim_fuzz::Reader& in);

    void check_fixed_part(const SnapshotEncodeResult& res) const;
    void check_events(const SnapshotEncodeResult& res) const;
    void check_entities(const SnapshotEncodeResult& res) const;
};

// The header fields (never gamestate 0 or tick 0), then the option bits.
void GeneratedInput::read_header(grim_fuzz::Reader& in) {
    SnapshotHeader& h = e.header;
    h.gamestate_id = in.u16();
    if (h.gamestate_id == 0) h.gamestate_id = 1;
    h.tick = in.u32();
    if (h.tick == 0) h.tick = 1;
    const u32 back = in.u8();
    h.delta_tick = back ? h.tick - back : 0u;
    h.flags = in.u16();
    h.cmd_buffer = in.u8();
    h.cmd_starved = in.u16();
    h.cmd_lost = in.u16();
    h.choked = in.u16();
    h.server_frame_us10 = in.u16();
    opts = in.u8();
}

// The optional blocks: MoveVars, GameRules, and config string changes with the
// serial the header reports.
void GeneratedInput::read_settings(grim_fuzz::Reader& in) {
    SnapshotHeader& h = e.header;
    if ((opts & 1u) != 0) {
        game_fuzz::edit_move_vars(in, mv);
        e.move_vars = &mv;
    }
    if ((opts & 2u) != 0) {
        game_fuzz::edit_rules(in, rules);
        e.rules = &rules;
    }
    g_cs.clear();
    if ((opts & 4u) != 0) {
        const u32 sets = in.u8() % 40;
        for (u32 i = 0; i < sets; ++i) {
            const u32 index = in.u16() % kCsCount;
            g_cs.set(index, in.chunk8());
        }
        e.config_strings = &g_cs;
        e.cs_from_serial = in.u8() % (g_cs.serial() + 1);
    }
    h.cs_serial = (opts & 8u) != 0 ? in.u8() : g_cs.serial();
}

// The player state: the base's with a few fields edited, or no player.
void GeneratedInput::read_player(grim_fuzz::Reader& in) {
    e.base_player = base_player();
    player = base_player_or_default();
    if ((opts & 16u) == 0) {
        game_fuzz::edit_fields(in, player_state_fields(), &player, 8);
        game_fuzz::finitize(player_state_fields(), &player);
        e.player = &player;
    }
}

// Events, ascending tick.
void GeneratedInput::read_events(grim_fuzz::Reader& in) {
    const SnapshotHeader& h = e.header;
    event_count = in.u8() % (kMaxGenEvents + 1);
    for (u32 i = 0; i < event_count; ++i) {
        GameEvent& ev = g_events[i];
        ev = GameEvent{};
        ev.tick = h.tick - 1u - in.u8() % 40u;
        game_fuzz::edit_fields(in, game_event_fields(), &ev, 4);
        ev.type = static_cast<GameEventType>(static_cast<u8>(ev.type) % static_cast<u8>(GameEventType::Count));
        game_fuzz::finitize(game_event_fields(), &ev);
    }
    sort_events(g_events, event_count);
    e.events = grim::Span<const SnapshotEvent>(g_events, event_count);
    e.events_from_tick = h.tick - 1u - in.u8();
    e.events_through_tick = (opts & 32u) != 0 ? h.tick - 1u - in.u8() % 4u : h.tick - 1u;
}

// The new entity set: base entities kept / changed / removed, plus new ones.
void GeneratedInput::read_entities(grim_fuzz::Reader& in) {
    for (u32 i = 0; i < g_base.count; ++i) {
        const u8 op = in.u8();
        if (op % 4u == 2u) continue;  // removed
        SnapshotEntity& n = g_next[next_count++];
        n = g_base.frame[i];
        if (op % 4u != 0u) {
            game_fuzz::edit_fields(in, entity_state_fields(), &n.state, 4);
            game_fuzz::finitize(entity_state_fields(), &n.state);
        }
    }
    const u32 adds = in.u8() % 32;
    for (u32 i = 0; i < adds; ++i) {
        SnapshotEntity& n = g_next[next_count++];
        n.number = static_cast<u16>(in.u16() % kMaxEntities);
        n.state = g_baselines.base_for(n.number);
        game_fuzz::edit_fields(in, entity_state_fields(), &n.state, 6);
        game_fuzz::finitize(entity_state_fields(), &n.state);
        n.state.number = n.number;
    }
    next_count = sort_entities(g_next, next_count);
    if (next_count > kMaxSnapshotEntities) next_count = kMaxSnapshotEntities;
    e.base_entities = base_frame();
    e.entities = grim::Span<const SnapshotEntity>(g_next, next_count);
    e.baselines = baselines();
}

// The decoded header, settings blocks, config strings and player are the ones
// the encoder was given.
void GeneratedInput::check_fixed_part(const SnapshotEncodeResult& res) const {
    const SnapshotHeader& h = e.header;
    const SnapshotHeader& d = g_out.header;

    // Header.
    const bool delta_ok = h.delta_tick < h.tick && h.tick - h.delta_tick <= 255;
    u32 flags = h.flags & ~static_cast<u32>(kSnapMoveVars | kSnapRules | kSnapNoPlayer);
    if (e.move_vars) flags |= kSnapMoveVars;
    if (e.rules) flags |= kSnapRules;
    if (!e.player) flags |= kSnapNoPlayer;
    check(d.gamestate_id == h.gamestate_id && d.tick == h.tick && d.delta_tick == (delta_ok ? h.delta_tick : 0u) &&
          d.flags == (flags & 0xFFu) && d.cmd_buffer == h.cmd_buffer && d.cmd_starved == h.cmd_starved &&
          d.cmd_lost == h.cmd_lost && d.choked == h.choked && d.server_frame_us10 == h.server_frame_us10 &&
          d.cs_serial == h.cs_serial && d.events_complete_tick == res.events_complete_tick);

    // Settings blocks: written raw, delivered sanitised.
    check(g_out.has_move_vars == (e.move_vars != nullptr) && g_out.has_rules == (e.rules != nullptr));
    if (e.move_vars) {
        MoveVars want = mv;
        move_vars_sanitize(want);
        check(move_vars_equal(want, g_out.move_vars));
    }
    if (e.rules) {
        GameRules want = rules;
        game_rules_sanitize(want);
        check(game_fuzz::rules_bits_equal(want, g_out.rules));
    }

    // Config strings: every string modified in (from, cs_serial], unless they overflowed.
    check(g_out.cs_count == res.cs_written);
    if (res.cs_overflow || !e.config_strings || h.cs_serial <= e.cs_from_serial) {
        check(res.cs_written == 0);
    } else {
        u32 k = 0;
        for (u32 i = 0; i < kCsCount; ++i) {
            const u32 ms = g_cs.modified_serial(i);
            if (ms <= e.cs_from_serial || ms > h.cs_serial) continue;
            check(k < g_out.cs_count);
            const NetConfigString& c = g_out.cs[k++];
            check(c.index == i && c.serial == ms && c.text == game_fuzz::net_text(g_cs.get(i)));
        }
        check(k == g_out.cs_count);
    }

    // Player.
    check(
        game_fuzz::wire_equal(player_state_fields(), &g_out.player, e.player ? e.player : &net_default_player_state()));
}

// Events: a prefix of the in-window candidates, whole ticks only.
void GeneratedInput::check_events(const SnapshotEncodeResult& res) const {
    const SnapshotHeader& h = e.header;
    const SnapshotHeader& d = g_out.header;
    check(g_out.event_count == res.events_written);
    u32 k = 0;
    for (u32 i = 0; i < event_count; ++i) {
        const GameEvent& ev = g_events[i];
        const bool in_window = ev.tick > e.events_from_tick && ev.tick <= e.events_through_tick && ev.tick < h.tick &&
                               h.tick - ev.tick <= kMaxEventBack;
        if (!in_window) continue;
        if (k < g_out.event_count) {
            check(g_out.events[k].tick == ev.tick);
            check(game_fuzz::wire_equal(game_event_fields(), &g_out.events[k], &ev));
        } else {
            // Not sent: its tick must not be reported complete.
            check(ev.tick > d.events_complete_tick);
        }
        ++k;
    }
    check(g_out.event_count <= k);
}

// Entities: exactly the frame the encoder reported.
void GeneratedInput::check_entities(const SnapshotEncodeResult& res) const {
    check(g_out.entity_count == res.frame_count && g_out.entity_updates == res.entities_written);
    check(frames_equal(g_ents, g_frame, res.frame_count));
    for (u32 i = 0; i < res.frame_count; ++i) {
        const SnapshotEntity* want = find(g_next, next_count, g_frame[i].number);
        check(want != nullptr);
        const SnapshotEntity* old = find(g_base.frame, g_base.count, g_frame[i].number);
        check(game_fuzz::wire_equal(entity_state_fields(), &g_frame[i].state, &want->state) ||
              (old && game_fuzz::wire_equal(entity_state_fields(), &g_frame[i].state, &old->state)));
    }
    if (res.entities_deferred == 0) check(res.frame_count == next_count);
}

void generate(grim_fuzz::Reader& in) {
    GeneratedInput gen;
    gen.read_header(in);
    gen.read_settings(in);
    gen.read_player(in);
    gen.read_events(in);
    gen.read_entities(in);
    const u32 budget = (gen.opts & 64u) != 0 ? 32u + in.u16() % 2048u : kNetGamePayloadBytes;
    gen.e.budget_bytes = budget;

    const SnapshotEncodeResult res = net_write_snapshot(gen.e, g_msg, kMsgBytes, g_frame, kMaxSnapshotEntities);
    check(res.bytes <= budget);
    u32 size = res.bytes;
    if (size > 0) {
        check(decode(g_msg, size, &g_out, g_ents));
        check_decoded(g_msg, size, g_out, g_ents);
        gen.check_fixed_part(res);
        gen.check_events(res);
        gen.check_entities(res);
        check_reencode(g_out, g_ents);
    }

    // The same message, damaged.
    if (size == 0) return;
    game_fuzz::mutate(in, g_msg, &size);
    raw_snapshot(g_msg, size);
}

// ---- Seeds ------------------------------------------------------------------------------------------------------

game_fuzz::SeedBytes base_spec(u32 flags, u32 seed, u32 frame_count, u32 baseline_count) {
    game_fuzz::SeedBytes b;
    b.u8(flags);
    b.u32(seed);
    b.u8(frame_count);
    b.u8(baseline_count);
    return b;
}

void seed_snapshot(const char* dir, const char* name, u32 flags, u32 seed, bool full) {
    game_fuzz::SeedBytes b = base_spec(flags, seed, 24, 16);
    grim_fuzz::Reader spec(b.v.data(), b.v.size());
    build_base(spec);
    b.v.insert(b.v.begin(), static_cast<u8>(0));  // raw form

    grim::Rng rng(seed + 1);
    SnapshotEncodeInput e;
    e.header.gamestate_id = 3;
    e.header.tick = 1000;
    e.header.delta_tick = full ? 0 : 996;
    e.header.cmd_buffer = 2;
    e.header.server_frame_us10 = 120;
    PlayerState player = base_player_or_default();
    player.pm.origin.x += 3.5f;
    player.command_number += 4;
    player.health = 87;
    e.base_player = base_player();
    e.player = &player;
    MoveVars mv;
    if (full) e.move_vars = &mv;
    g_cs.clear();
    g_cs.model_index("*1");
    g_cs.sound_index("world/door_move");
    e.config_strings = &g_cs;
    e.header.cs_serial = g_cs.serial();
    u32 n = 0;
    for (u32 t = 995; t < 1000; ++t) {
        GameEvent& ev = g_events[n++];
        ev = GameEvent{};
        ev.type = t % 2 ? GameEventType::Footstep : GameEventType::Sound;
        ev.tick = t;
        ev.position = grim::Vec3(16.0f * static_cast<f32>(t % 7), -8.0f, 24.5f);
        ev.id = t % 5;
        ev.fparam = 0.75f;
    }
    e.events = grim::Span<const SnapshotEvent>(g_events, n);
    e.events_from_tick = 994;
    e.events_through_tick = 999;
    u32 next = 0;
    for (u32 i = 0; i < g_base.count; ++i) {
        if (i % 7 == 3) continue;  // removed
        SnapshotEntity& s = g_next[next++];
        s = g_base.frame[i];
        if (i % 3 == 0) s.state.origin.x += 8.0f;
        if (i % 5 == 0) s.state.event_seq = static_cast<u8>(s.state.event_seq + 1);
    }
    for (u32 i = 0; i < 3; ++i) {
        SnapshotEntity& s = g_next[next++];
        s.number = static_cast<u16>(600 + i * 9);
        s.state = EntityState{};
        game_fuzz::random_fields(rng, entity_state_fields(), &s.state);
        s.state.number = s.number;
    }
    next = sort_entities(g_next, next);
    e.base_entities = base_frame();
    e.entities = grim::Span<const SnapshotEntity>(g_next, next);
    e.baselines = baselines();
    const SnapshotEncodeResult res = net_write_snapshot(e, g_msg, kMsgBytes, g_frame, kMaxSnapshotEntities);
    check(res.bytes > 0);
    b.bytes(g_msg, res.bytes);
    game_fuzz::write_seed(dir, name, b);
}

void write_seeds(const char* dir) {
    seed_snapshot(dir, "delta", 7, 11, false);
    seed_snapshot(dir, "full_from_baselines", 6, 12, true);
    seed_snapshot(dir, "no_base", 0, 13, true);

    // Generated form: base frame + player, a little of everything, no mutation.
    game_fuzz::SeedBytes b = base_spec(3, 21, 12, 0);
    b.v.insert(b.v.begin(), static_cast<u8>(0x80));
    b.u16(3);
    b.u32(1000);
    b.u8(4);
    b.u16(0);
    b.u8(1);
    b.u16(0);
    b.u16(0);
    b.u16(0);
    b.u16(100);
    b.u8(1 | 4);  // MoveVars + config strings
    b.u8(1);
    b.u8(3);
    b.f32(800.0f);
    b.u8(2);
    b.u16(kCsModels + 1);
    b.chunk8("*1");
    b.u16(kCsSounds + 1);
    b.chunk8("world/door_move");
    b.u8(0);
    b.u8(2);  // player edits
    b.u8(0x80 | 0);
    b.u8(12);
    b.u8(0x80 | 6);
    b.u8(4);
    b.u8(2);  // events
    b.u8(1);
    b.u8(1);
    b.u8(0x80 | 0);
    b.u8(1);
    b.u8(2);
    b.u8(0);
    b.u8(3);  // events_from = tick - 4
    for (u32 i = 0; i < 12; ++i) {
        b.u8(i % 4);
        if (i % 4 == 1 || i % 4 == 3) {
            b.u8(1);
            b.u8(0x80 | 1);
            b.u8(static_cast<u8>(i));
        }
    }
    b.u8(1);  // one new entity
    b.u16(700);
    b.u8(1);
    b.u8(0x80 | 2);
    b.u8(40);
    b.u8(0);  // no mutations
    game_fuzz::write_seed(dir, "gen_delta", b);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    check(net_fields_self_check());
    if (const char* dir = game_fuzz::seed_dir()) {
        write_seeds(dir);
        game_fuzz::seeds_written();
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > kMsgBytes) return 0;
    grim_fuzz::Reader in(data, size);
    const u8 form = in.u8();
    build_base(in);
    if ((form & 0x80u) == 0) {
        const std::string_view msg = in.rest();
        raw_snapshot(reinterpret_cast<const u8*>(msg.data()), static_cast<u32>(msg.size()));
    } else {
        generate(in);
    }
    return 0;
}

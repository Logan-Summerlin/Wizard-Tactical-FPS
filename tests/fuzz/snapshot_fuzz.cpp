// Fuzz target: the snapshot codec (game/shared/net_snapshot.h). Input: a form byte, the client's side of the delta (base
// frame, base player, baselines: a flags byte, a seed and two counts), then either the bytes of a hostile snapshot or
// (form & 0x80) an encoder input whose snapshot is checked, damaged and decoded again.
#include "game/shared/net_snapshot.h"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

constexpr u32 kMsgBytes = 128u * 1024u;
constexpr u32 kMaxGenEvents = kMaxSnapshotEvents + 16;
constexpr u32 kMaxEventBack = kMaxEventBackTicks + 2;  // net_snapshot.cpp: oldest event a decoder accepts

// The client's side of the delta.
struct Base {
    SnapshotEntity frame[kMaxSnapshotEntities];
    u32 count = 0;
    PlayerState player_state;
    const PlayerState* player = nullptr;  // null: no base player
    NetBaselines baseline_states;
    const NetBaselines* baselines = nullptr;
    SnapshotHeader header;  // its counters
    u32 near_tick = 0;      // the client's newest snapshot

    grim::Span<const SnapshotEntity> entities() const { return {frame, count}; }
};

// Large state lives in statics (rebuilt for every input).
Base g_base;
SnapshotDecodeOutput g_out;
SnapshotDecodeOutput g_out2;
SnapshotEntity g_ents[kMaxSnapshotEntities];
SnapshotEntity g_ents2[kMaxSnapshotEntities];
SnapshotEntity g_frame[kMaxSnapshotEntities];
SnapshotEntity g_next[kMaxSnapshotEntities + 32];
SnapshotEvent g_events[kMaxGenEvents];
ConfigStrings g_cs;
TeamStrings g_strings;
MoveVars g_move_vars;
GameRules g_rules;
PlayerState g_player;
u8 g_msg[kMsgBytes];
u8 g_msg2[kMsgBytes];

void build_base(Reader& in) {
    const u8 flags = in.u8();
    grim::Rng rng(in.u32());
    const u32 frame_count = in.u8();
    const u32 baseline_count = in.u8();
    g_base.header = SnapshotHeader{};
    g_base.near_tick = 100000;
    if ((flags & 8u) != 0) {
        g_base.header.cmd_starved = static_cast<u16>(rng.next_below(3));
        g_base.header.server_frame_us10 = static_cast<u16>(rng.next_below(0x10000));
    }
    g_base.count = 0;
    if ((flags & 1u) != 0) {
        u32 number = rng.next_below(4);
        for (u32 i = 0; i < frame_count && number < kMaxEntities; ++i) {
            SnapshotEntity& e = g_base.frame[g_base.count++];
            e.number = static_cast<u16>(number);
            random_entity(rng, number, &e.state);
            number += 1 + rng.next_below(8);
        }
    }
    g_base.player_state = PlayerState{};
    g_base.player = (flags & 2u) != 0 ? &g_base.player_state : nullptr;
    if (g_base.player) random_fields(rng, player_state_fields(), &g_base.player_state);
    g_base.baseline_states.clear();
    g_base.baselines = (flags & 4u) != 0 ? &g_base.baseline_states : nullptr;
    for (u32 i = 0; g_base.baselines && i < baseline_count; ++i) {
        const u32 number = rng.next_below(512);
        random_entity(rng, number, &g_base.baseline_states.states[number]);
        g_base.baseline_states.valid[number] = 1;
    }
}

bool decode(const u8* data, u32 size, SnapshotDecodeOutput* out, SnapshotEntity* ents) {
    const SnapshotDecodeInput di{g_base.near_tick, &g_base.header, g_base.player, g_base.entities(), g_base.baselines};
    return net_read_snapshot(data, size, di, out, ents, kMaxSnapshotEntities);
}

// Every field but events_complete_tick (net_read_snapshot computes it from the event block); of gamestate_id the byte that
// travels.
bool headers_equal(const SnapshotHeader& a, const SnapshotHeader& b) {
    return (a.gamestate_id & 0xFFu) == (b.gamestate_id & 0xFFu) && a.tick == b.tick && a.delta_tick == b.delta_tick &&
           a.flags == b.flags && a.cmd_buffer == b.cmd_buffer && a.cmd_starved == b.cmd_starved &&
           a.cmd_lost == b.cmd_lost && a.choked == b.choked && a.server_frame_us10 == b.server_frame_us10;
}

bool frames_equal(const SnapshotEntity* a, const SnapshotEntity* b, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        if (a[i].number != b[i].number) return false;
        if (!wire_equal(entity_state_fields(), &a[i].state, &b[i].state)) return false;
    }
    return true;
}

// The invariants of a snapshot the decoder accepted.
void check_decoded(const u8* data, u32 size, const SnapshotDecodeOutput& o, const SnapshotEntity* ents) {
    const SnapshotHeader& h = o.header;
    check(h.gamestate_id <= 0xFFu && h.flags <= 0xFu);
    check(h.delta_tick == 0 || (h.delta_tick < h.tick && h.tick - h.delta_tick < kSnapshotBackup));
    check(h.events_complete_tick < h.tick);
    SnapshotHeader only;
    check(net_read_snapshot_header(data, size, g_base.near_tick, &only));
    check(only.gamestate_id == h.gamestate_id && only.tick == h.tick && only.delta_tick == h.delta_tick);
    check(!o.has_move_vars || move_vars_sane(o.move_vars));
    check(!o.has_rules || rules_sane(o.rules));
    check(o.cs_count <= kMaxSnapshotConfigStrings);
    for (u32 i = 0; i < o.cs_count; ++i) {
        const NetConfigString& e = o.cs[i];
        check(e.index < kCsCount && e.tick == h.tick);
        check(i == 0 || e.index > o.cs[i - 1].index);
        check(e.text.data() == o.cs_text[i] && e.text.size() == std::strlen(o.cs_text[i]) && printable(e.text));
    }
    check(o.player.server_tick == h.tick && float_fields_finite(player_state_fields(), &o.player));
    check(o.event_count <= kMaxSnapshotEvents);
    for (u32 i = 0; i < o.event_count; ++i) {
        const GameEvent& ev = o.events[i];
        check(ev.type < GameEventType::Count && ev.tick < h.tick && h.tick - ev.tick <= kMaxEventBack);
        check(float_fields_finite(game_event_fields(), &ev));
    }
    check(o.entity_count <= kMaxSnapshotEntities && o.entity_updates <= kMaxEntities);
    for (u32 i = 0; i < o.entity_count; ++i) {
        const SnapshotEntity& e = ents[i];
        check(e.number < kMaxEntities && e.state.number == e.number);
        check(i == 0 || e.number > ents[i - 1].number);
        check(float_fields_finite(entity_state_fields(), &e.state));
    }
}

// Re-encodes a decoded player and entity set against the same base with a budget that never defers anything; the result
// must decode to the same frame.
void check_reencode(const SnapshotDecodeOutput& o, const SnapshotEntity* ents) {
    SnapshotEncodeInput e;
    e.header = o.header;
    e.base_header = &g_base.header;
    e.base_player = g_base.player;
    e.player = &o.player;
    e.base_entities = g_base.entities();
    e.entities = grim::Span<const SnapshotEntity>(ents, o.entity_count);
    e.baselines = g_base.baselines;
    e.budget_bytes = kMsgBytes;
    const SnapshotEncodeResult res = net_write_snapshot(e, g_msg2, kMsgBytes, g_frame, kMaxSnapshotEntities);
    check(res.bytes > 0 && res.entities_deferred == 0 && res.frame_count == o.entity_count);
    check(frames_equal(g_frame, ents, o.entity_count));
    check(decode(g_msg2, res.bytes, &g_out2, g_ents2));
    g_out2.header.flags = o.header.flags;  // this message has no settings blocks
    check(headers_equal(g_out2.header, o.header));
    check(g_out2.entity_count == o.entity_count && frames_equal(g_ents2, ents, o.entity_count));
    check(wire_equal(player_state_fields(), &g_out2.player, &o.player));
    check(g_out2.event_count == 0 && g_out2.cs_count == 0);
}

void raw_snapshot(const u8* data, u32 size) {
    if (!decode(data, size, &g_out, g_ents)) return;
    check_decoded(data, size, g_out, g_ents);
    check_reencode(g_out, g_ents);
}

// ---- Generated snapshots ----

// Option bits of a generated snapshot.
enum GenOptions : u8 {
    kGenMoveVars = 1,
    kGenRules = 2,
    kGenStrings = 4,
    kGenNoPlayer = 16,
    kGenEventsThrough = 32,  // fuzzed events_through_tick
    kGenBudget = 64,         // fuzzed byte budget
};

// The header fields (never gamestate 0 or tick 0).
SnapshotHeader read_header(Reader& in) {
    SnapshotHeader h;
    h.gamestate_id = std::max<u16>(in.u16(), 1);
    h.tick = std::max(in.u32(), 1u);
    const u32 back = in.u8() % 40u;  // also further than a base can be
    h.delta_tick = back ? h.tick - back : 0u;
    h.flags = in.u16();
    h.cmd_buffer = in.u8();
    h.cmd_starved = in.u16();
    h.cmd_lost = in.u16();
    h.choked = in.u16();
    h.server_frame_us10 = in.u16();
    return h;
}

// Events, ascending tick (in g_events).
void read_events(Reader& in, bool fuzz_through, SnapshotEncodeInput& e) {
    const u32 newest = e.header.tick - 1u;
    const u32 count = in.u8() % (kMaxGenEvents + 1);
    for (u32 i = 0; i < count; ++i) {
        GameEvent& ev = g_events[i];
        ev = GameEvent{};
        ev.tick = newest - in.u8() % 40u;
        edit_fields(in, game_event_fields(), &ev, 4);
        ev.type = static_cast<GameEventType>(static_cast<u8>(ev.type) % static_cast<u8>(GameEventType::Count));
        finitize(game_event_fields(), &ev);
    }
    std::stable_sort(g_events, g_events + count,
                     [](const SnapshotEvent& a, const SnapshotEvent& b) { return a.tick < b.tick; });
    e.events = grim::Span<const SnapshotEvent>(g_events, count);
    e.events_from_tick = newest - in.u8();
    e.events_through_tick = fuzz_through ? newest - in.u8() % 4u : newest;
}

// The new entity set (in g_next): base entities kept / changed / removed, plus new ones (the first of each number counts).
grim::Span<const SnapshotEntity> read_entities(Reader& in) {
    u32 count = 0;
    for (const SnapshotEntity& old : g_base.entities()) {
        const u8 op = in.u8() % 4u;
        if (op == 2u) continue;  // removed
        SnapshotEntity& n = g_next[count++];
        n = old;
        if (op == 0u) continue;
        edit_fields(in, entity_state_fields(), &n.state, 4);
        finitize(entity_state_fields(), &n.state);
    }
    const u32 adds = in.u8() % 32;
    for (u32 i = 0; i < adds; ++i) {
        SnapshotEntity& n = g_next[count++];
        n.number = static_cast<u16>(in.u16() % kMaxEntities);
        n.state = g_base.baseline_states.base_for(n.number);
        edit_fields(in, entity_state_fields(), &n.state, 6);
        finitize(entity_state_fields(), &n.state);
        n.state.number = n.number;
    }
    std::stable_sort(g_next, g_next + count,
                     [](const SnapshotEntity& a, const SnapshotEntity& b) { return a.number < b.number; });
    const SnapshotEntity* end = std::unique(
        g_next, g_next + count, [](const SnapshotEntity& a, const SnapshotEntity& b) { return a.number == b.number; });
    count = std::min(static_cast<u32>(end - g_next), kMaxSnapshotEntities);
    return {g_next, count};
}

// An encoder input made from the fuzz input, with its storage in the statics above.
SnapshotEncodeInput read_encoder_input(Reader& in) {
    SnapshotEncodeInput e;
    e.header = read_header(in);
    g_base.near_tick = e.header.tick - 1000u + in.u16() % 2000u;
    e.base_header = &g_base.header;
    const u8 opts = in.u8();
    g_move_vars = MoveVars{};
    if ((opts & kGenMoveVars) != 0) {
        edit_move_vars(in, g_move_vars);
        e.move_vars = &g_move_vars;
    }
    g_rules = GameRules{};
    if ((opts & kGenRules) != 0) {
        edit_rules(in, g_rules);
        e.rules = &g_rules;
    }
    g_cs.clear();
    if ((opts & kGenStrings) != 0) {
        read_config_strings(in, 40, kCsCount, &g_cs);
        u8 slot_team[kMaxPlayers];
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) slot_team[slot] = static_cast<u8>(slot % kTeamCount);
        g_strings.reset(static_cast<u8>(in.u8() % kTeamCount));
        g_strings.refresh(g_cs, slot_team);
        e.config_strings = &g_strings;
        e.cs_from_serial = in.u8() % (g_cs.serial() + 1);
    }
    e.base_player = g_base.player;
    if ((opts & kGenNoPlayer) == 0) {
        g_player = g_base.player ? *g_base.player : net_default_player_state();
        edit_fields(in, player_state_fields(), &g_player, 8);
        finitize(player_state_fields(), &g_player);
        e.player = &g_player;
    }
    read_events(in, (opts & kGenEventsThrough) != 0, e);
    e.base_entities = g_base.entities();
    e.entities = read_entities(in);
    e.baselines = g_base.baselines;
    e.budget_bytes = (opts & kGenBudget) != 0 ? 32u + in.u16() % 2048u : kNetGamePayloadBytes;
    return e;
}

// The decoded header, settings blocks, config strings and player are the ones the encoder was given.
void check_fixed_part(const SnapshotEncodeInput& e, const SnapshotEncodeResult& res) {
    SnapshotHeader want = e.header;
    if (!(want.delta_tick < want.tick && want.tick - want.delta_tick < kSnapshotBackup)) want.delta_tick = 0;
    u32 flags = want.flags & static_cast<u32>(kSnapCmdStarved);
    if (e.move_vars) flags |= kSnapMoveVars;
    if (e.rules) flags |= kSnapRules;
    if (!e.player) flags |= kSnapNoPlayer;
    want.flags = static_cast<u16>(flags);
    if (!snapshot_has_frame_time(want)) want.server_frame_us10 = g_base.header.server_frame_us10;
    check(headers_equal(want, g_out.header) && g_out.header.events_complete_tick == res.events_complete_tick);

    // Settings blocks are written raw and delivered sanitised.
    check(g_out.has_move_vars == (e.move_vars != nullptr) && g_out.has_rules == (e.rules != nullptr));
    move_vars_sanitize(g_move_vars);
    game_rules_sanitize(g_rules);
    check(!e.move_vars || move_vars_equal(g_move_vars, g_out.move_vars));
    check(!e.rules || rules_bits_equal(g_rules, g_out.rules));

    // Every config string modified after `from`, and the secret ones when the base does not show the player in this
    // team, unless they overflowed.
    u32 k = 0;
    const u8 team = e.player ? e.player->team : static_cast<u8>(kTeamNone);
    const bool joined = !e.base_player || e.base_player->team != team;
    for (u32 i = 0; i < kCsCount && e.config_strings && !res.cs_overflow; ++i) {
        if (g_strings.modified_serial(i) <= e.cs_from_serial && !(joined && config_string_secret(i))) continue;
        check(k < g_out.cs_count);
        const NetConfigString& c = g_out.cs[k++];
        check(c.index == i && c.tick == want.tick && c.text == net_text(g_strings.get(i)));
    }
    check(k == g_out.cs_count && k == res.cs_written);
    check(wire_equal(player_state_fields(), &g_out.player, e.player ? e.player : &net_default_player_state()));
}

// Events: the in-window candidates in their order. When some are missing, no kill gave way to something else.
void check_events(const SnapshotEncodeInput& e, const SnapshotEncodeResult& res) {
    const SnapshotHeader& h = e.header;
    u32 k = 0;
    u32 candidates = 0;
    bool lost_kill = false;
    for (const SnapshotEvent& ev : e.events) {
        const bool in_window = ev.tick > e.events_from_tick && ev.tick <= e.events_through_tick && ev.tick < h.tick &&
                               h.tick - ev.tick <= kMaxEventBack;
        if (!in_window) continue;
        ++candidates;
        if (k < g_out.event_count && g_out.events[k].tick == ev.tick &&
            wire_equal(game_event_fields(), &g_out.events[k], &ev)) {
            ++k;
        } else if (event_rank(ev.type) == 0) {
            lost_kill = true;
        }
    }
    check(k == g_out.event_count && res.events_dropped == candidates - k);
    if (!lost_kill || g_out.event_count < kMaxSnapshotEvents) return;
    for (u32 i = 0; i < g_out.event_count; ++i) check(event_rank(g_out.events[i].type) == 0);
}

const EntityState* find(grim::Span<const SnapshotEntity> ents, u16 number) {
    for (const SnapshotEntity& e : ents) {
        if (e.number == number) return &e.state;
    }
    return nullptr;
}

// Entities: exactly the frame the encoder reported, each one in its new state or (deferred) its old one.
void check_entities(const SnapshotEncodeInput& e, const SnapshotEncodeResult& res) {
    check(g_out.entity_count == res.frame_count && g_out.entity_updates == res.entities_written);
    check(frames_equal(g_ents, g_frame, res.frame_count));
    for (u32 i = 0; i < res.frame_count; ++i) {
        const EntityState* want = find(e.entities, g_frame[i].number);
        const EntityState* old = find(e.base_entities, g_frame[i].number);
        check(want != nullptr);
        check(wire_equal(entity_state_fields(), &g_frame[i].state, want) ||
              (old && wire_equal(entity_state_fields(), &g_frame[i].state, old)));
    }
    check(res.entities_deferred != 0 || res.frame_count == e.entities.size());
}

void generated_snapshot(Reader& in) {
    const SnapshotEncodeInput e = read_encoder_input(in);
    const SnapshotEncodeResult res = net_write_snapshot(e, g_msg, kMsgBytes, g_frame, kMaxSnapshotEntities);
    check(res.bytes <= e.budget_bytes);
    u32 size = res.bytes;
    if (size == 0) return;
    check(decode(g_msg, size, &g_out, g_ents));
    check_decoded(g_msg, size, g_out, g_ents);
    check(g_out.event_count == res.events_written);
    check_fixed_part(e, res);
    check_events(e, res);
    check_entities(e, res);
    check_reencode(g_out, g_ents);

    mutate(in, g_msg, &size);
    raw_snapshot(g_msg, size);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    check(net_fields_self_check());
    return init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > kMsgBytes) return 0;
    Reader in(data, size);
    const u8 form = in.u8();
    build_base(in);
    if ((form & 0x80u) != 0) {
        generated_snapshot(in);
    } else {
        const std::string_view msg = in.rest();
        raw_snapshot(reinterpret_cast<const u8*>(msg.data()), static_cast<u32>(msg.size()));
    }
    return 0;
}

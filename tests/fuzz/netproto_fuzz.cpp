// Fuzz target: the messages of game/shared/net_protocol.h. Input: one message, which every decoder gets; with the top
// bit of the first byte set also the description of a message (kind = low 2 bits) that our encoder writes and that is
// decoded, damaged and decoded again.
#include "game/shared/net_protocol.h"

#include <string>
#include <string_view>

#include "engine/core/project.h"
#include "game/shared/spell_defs.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

constexpr u32 kBufBytes = 512u * 1024u;  // > kNetGameReliableBytes: re-encoding never runs out of room

struct Gamestate {
    NetGamestateInfo info;
    ConfigStrings cs;
    NetBaselines baselines;
};

// Large state lives in statics (every use starts by clearing or overwriting it).
u8 g_encoded[kBufBytes];
u8 g_reencoded[2][kBufBytes];
ConfigStrings g_cs;
Gamestate g_sent;

// ---- Decoders ----

// A message the decoder accepts survives write -> read -> write byte for byte; one of our own encoder (`ours`) already
// equals its first rewrite.
template <typename Message, typename Read, typename Write>
bool check_round_trip(const u8* data, u32 size, bool ours, Read read, Write write) {
    static Message msg;
    if (!read(data, size, &msg)) return false;
    u8* out = g_reencoded[ours ? 1 : 0];
    const u32 n = write(msg, out, kBufBytes);
    check(n > 0);
    if (ours) {
        check(n == size && std::memcmp(out, data, n) == 0);
    } else {
        check(check_round_trip<Message>(out, n, true, read, write));
    }
    return true;
}

bool decode_begin(const u8* data, u32 size, bool ours) {
    return check_round_trip<NetBegin>(data, size, ours, net_read_begin, net_write_begin);
}

bool read_cmd_packet(const u8* data, u32 size, NetCmdPacket* m) {
    if (!net_read_cmd_packet(data, size, m)) return false;
    check(m->count >= 1 && m->count <= kCmdsPerPacket);
    for (u32 i = 1; i < m->count; ++i) check(m->cmds[i].command_number == m->cmds[i - 1].command_number + 1);
    return true;
}

bool decode_cmd_packet(const u8* data, u32 size, bool ours) {
    return check_round_trip<NetCmdPacket>(data, size, ours, read_cmd_packet, net_write_cmd_packet);
}

bool read_client_command(const u8* data, u32 size, NetClientCommand* m) {
    if (!net_read_client_command(data, size, m)) return false;
    check(!m->text.empty() && m->text.size() <= kNetMaxClientCommand && printable(m->text.view()));
    return true;
}

bool decode_console(NetMessageId id, const u8* data, u32 size) {
    return check_round_trip<NetConsoleMessage>(
        data, size, false, [id](const u8* p, u32 n, NetConsoleMessage* m) { return net_read_console(id, p, n, m); },
        [id](const NetConsoleMessage& m, u8* p, u32 n) { return net_write_console(id, m, p, n); });
}

// The decoder's callback: entries in range, ascending, sanitised; the strings go into a table.
struct StringSink {
    ConfigStrings* table;
    i32 last = -1;
};

void on_config_string(void* user, const NetConfigString& e) {
    StringSink& s = *static_cast<StringSink*>(user);
    check(e.index < kCsCount && e.index > s.last);
    check(e.text.size() < kConfigStringLength && printable(e.text));
    s.last = e.index;
    check(s.table->set(e.index, e.text));
}

struct ConfigStringsMessage {
    u16 id = 0;
    u32 tick = 0;
    ConfigStrings table;
};

// `table` in the words of the Covenant, whose players have the even slots.
const TeamStrings& covenant_strings(const ConfigStrings& table) {
    static TeamStrings strings;
    u8 slot_team[kMaxPlayers];
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) slot_team[slot] = slot % 2 ? kTeamWardens : kTeamCovenant;
    strings.reset(kTeamCovenant);
    strings.refresh(table, slot_team);
    return strings;
}

bool read_strings(const u8* data, u32 size, ConfigStringsMessage* m) {
    m->table.clear();
    StringSink sink{&m->table};
    const bool ok = net_read_config_strings(data, size, &m->id, &m->tick, &on_config_string, &sink);
    check(net_read_config_strings(data, size, nullptr, nullptr, nullptr, nullptr) == ok);  // all optional
    return ok;
}

bool decode_config_strings(const u8* data, u32 size, bool ours) {
    return check_round_trip<ConfigStringsMessage>(
        data, size, ours, read_strings, [](const ConfigStringsMessage& m, u8* out, u32 capacity) {
            return net_write_config_strings(m.id, m.tick, covenant_strings(m.table), 0, out, capacity);
        });
}

bool read_gamestate(const u8* data, u32 size, Gamestate* m) {
    if (!net_read_gamestate(data, size, &m->info, &m->cs, &m->baselines)) return false;
    const NetGamestateInfo& g = m->info;
    check(g.protocol == kNetGameProtocol && g.gamestate_id != 0 && g.tick_rate != 0 && g.snapshot_interval != 0);
    check(g.client_slot == 0xFF || g.client_slot < kMaxPlayers);
    check(grim::project_is_map_name(g.map_name.view(), 63));
    check(g.item_count <= kCsMaxItems);
    for (u32 i = 0; i < g.item_count; ++i) {
        const PlayerItem& item = g.items[i];
        check(std::isfinite(item.move_speed) && item.move_speed >= 0.0f && item.slot < ItemSlot::Count);
        check(std::isfinite(item.move_speed_zoomed) && item.move_speed_zoomed >= 0.0f);
        check(item.zoom_levels <= kMaxZoomLevels);
    }
    check(move_vars_sane(g.move_vars) && rules_sane(g.rules));
    for (u32 i = 0; i < kCsCount; ++i) check(printable(m->cs.get(i)));
    for (u32 n = 0; n < kMaxEntities; ++n) {
        if (m->baselines.valid[n]) {
            const EntityState& s = m->baselines.states[n];
            check(s.number == n && float_fields_finite(entity_state_fields(), &s));
        } else {
            check(&m->baselines.base_for(n) == &net_default_entity_state());
        }
    }
    return true;
}

bool decode_gamestate(const u8* data, u32 size, bool ours) {
    return check_round_trip<Gamestate>(data, size, ours, read_gamestate, [](const Gamestate& m, u8* out, u32 capacity) {
        return net_write_gamestate(m.info, m.cs, m.baselines, out, capacity);
    });
}

// Every decoder gets the message; only the one its first byte names may accept it.
void decode_all(const u8* data, u32 size) {
    const int id = size ? data[0] : -1;
    check(!decode_console(kClcRcon, data, size) || id == kClcRcon);
    check(!decode_console(kSvcPrint, data, size) || id == kSvcPrint);
    check(!decode_begin(data, size, false) || id == kClcBegin);
    check(!check_round_trip<NetClientCommand>(data, size, false, read_client_command, net_write_client_command) ||
          id == kClcCommand);
    check(!decode_cmd_packet(data, size, false) || id == kClcMove);
    check(!decode_config_strings(data, size, false) || id == kSvcConfigStrings);
    check(!decode_gamestate(data, size, false) || id == kSvcGamestate);
}

// ---- Generated messages: encoded into g_encoded, accepted exactly when valid ----

u32 gen_begin(Reader& in) {
    NetBegin m;
    m.gamestate_id = in.u16();
    m.rate = in.u32();
    m.snapshot_rate = in.u8();
    const u32 n = net_write_begin(m, g_encoded, kBufBytes);
    check(decode_begin(g_encoded, n, true) == (m.gamestate_id != 0));
    return n;
}

u32 gen_cmd_packet(Reader& in) {
    NetCmdPacket m;
    m.gamestate_id = in.u16();
    m.need_full_snapshot = in.boolean();
    m.newest_snapshot_tick = in.u32();
    m.count = 1u + in.u8() % kCmdsPerPacket;
    m.cmds[0] = read_cmd(in);
    bool consecutive = true;
    for (u32 i = 1; i < m.count; ++i) {
        m.cmds[i] = m.cmds[i - 1];
        ++m.cmds[i].command_number;
        edit_fields(in, usercmd_fields(), &m.cmds[i], 3);
        consecutive = consecutive && m.cmds[i].command_number == m.cmds[i - 1].command_number + 1;
    }
    const u32 n = net_write_cmd_packet(m, g_encoded, kBufBytes);
    check(decode_cmd_packet(g_encoded, n, true) == consecutive);
    NetCmdPacket out;
    if (!net_read_cmd_packet(g_encoded, n, &out)) return n;
    check(out.count == m.count && out.newest_snapshot_tick == m.newest_snapshot_tick);
    for (u32 i = 0; i < m.count; ++i) check(out.cmds[i] == m.cmds[i]);
    return n;
}

u32 gen_config_strings(Reader& in) {
    read_config_strings(in, 24, kCsCount + 2, &g_cs);  // a few out-of-range indices (rejected by set)
    const u16 id = in.u16();
    const u32 from = in.u8() % (g_cs.serial() + 1);
    const u32 tick = in.u32();
    const TeamStrings& strings = covenant_strings(g_cs);
    const u32 n = net_write_config_strings(id, tick, strings, from, g_encoded, kBufBytes);
    static ConfigStringsMessage got;
    check(read_strings(g_encoded, n, &got) && got.id == id && got.tick == tick);
    for (u32 i = 0; i < kCsCount; ++i) {  // the strings modified after `from` and the secrets, as the team reads them
        const bool sent = g_cs.modified_serial(i) > from || config_string_secret(i);
        check(got.table.get(i) == (sent ? net_text(strings.get(i)) : std::string()));
    }
    return n;
}

u32 gen_gamestate(Reader& in) {
    NetGamestateInfo& g = g_sent.info;
    g = NetGamestateInfo{};
    g.sim_version = in.u32();
    g.gamestate_id = in.u16();
    g.tick_rate = in.u16();
    g.server_tick = in.u32();
    g.snapshot_interval = in.u16();
    g.client_slot = in.u8();
    g.map_name.assign(in.chunk8());
    g.map_hash = in.u64();
    g.spells_hash = ~g.map_hash;
    edit_move_vars(in, g.move_vars);
    edit_rules(in, g.rules);
    g.item_count = in.u8() % (kCsMaxItems + 8);  // the writer sends at most kCsMaxItems
    for (u32 i = 0; i < g.item_count && i < kCsMaxItems; ++i) {
        g.items[i].move_speed = in.f32();
        g.items[i].move_speed_zoomed = g.items[i].move_speed * 0.5f;
        g.items[i].slot = static_cast<ItemSlot>(i % static_cast<u32>(ItemSlot::Count));
        g.items[i].zoom_levels = static_cast<u8>(i % (kMaxZoomLevels + 1));
    }
    read_config_strings(in, 24, kCsCount, &g_sent.cs);
    NetBaselines& b = g_sent.baselines;
    b.clear();
    const u32 baselines = in.u8() % 24;
    for (u32 i = 0; i < baselines; ++i) {
        const u32 number = in.u16() % kMaxEntities;
        grim::Rng rng(in.u32());
        EntityState& s = b.states[number];
        random_entity(rng, number, &s);
        edit_fields(in, entity_state_fields(), &s, 4);
        finitize(entity_state_fields(), &s);
        s.number = static_cast<u16>(number);
        b.valid[number] = 1;
    }

    const u32 n = net_write_gamestate(g, g_sent.cs, b, g_encoded, kBufBytes);
    static Gamestate got;
    const std::string_view name = g.map_name.view().substr(0, g.map_name.view().find('\0'));
    const bool ok = read_gamestate(g_encoded, n, &got);
    check(ok == (g.gamestate_id != 0 && g.tick_rate != 0 && g.snapshot_interval != 0 &&
                 (g.client_slot == 0xFF || g.client_slot < kMaxPlayers) && grim::project_is_map_name(name, 63)));
    if (!ok) return n;
    const NetGamestateInfo& d = got.info;
    check(d.sim_version == g.sim_version && d.server_tick == g.server_tick && d.client_slot == g.client_slot &&
          d.map_name == name && d.map_hash == g.map_hash && d.spells_hash == g.spells_hash);
    move_vars_sanitize(g.move_vars);
    game_rules_sanitize(g.rules);
    check(move_vars_equal(g.move_vars, d.move_vars) && rules_bits_equal(g.rules, d.rules));
    for (u32 i = 0; i < d.item_count; ++i) {
        const auto expected = [](f32 sent, f32 fallback) {
            return std::isfinite(sent) && sent >= 0.0f ? sent : fallback;
        };
        check(d.items[i].move_speed == expected(g.items[i].move_speed, kNoItemMoveSpeed));
        check(d.items[i].move_speed_zoomed == expected(g.items[i].move_speed_zoomed, 0.0f));
        check(d.items[i].slot == g.items[i].slot && d.items[i].zoom_levels == g.items[i].zoom_levels);
    }
    for (u32 i = 0; i < kCsCount; ++i) {  // never what only one side may know
        check(got.cs.get(i) == (config_string_secret(i) ? std::string() : net_text(g_sent.cs.get(i))));
    }
    for (u32 i = 0; i < kMaxEntities; ++i) {
        check(got.baselines.valid[i] == b.valid[i]);
        check(!b.valid[i] || wire_equal(entity_state_fields(), &got.baselines.states[i], &b.states[i]));
    }
    return n;
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    check(net_fields_self_check());
    return init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > kBufBytes) return 0;
    decode_all(data, static_cast<u32>(size));
    if (size == 0 || data[0] < 0x80) return 0;

    Reader in(data + 1, size - 1);
    u32 encoded = 0;
    switch (data[0] & 3u) {
        case 0: encoded = gen_begin(in); break;
        case 1: encoded = gen_cmd_packet(in); break;
        case 2: encoded = gen_config_strings(in); break;
        default: encoded = gen_gamestate(in); break;
    }
    mutate(in, g_encoded, &encoded);
    decode_all(g_encoded, encoded);
    return 0;
}

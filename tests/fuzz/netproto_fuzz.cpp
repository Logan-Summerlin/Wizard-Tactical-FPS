// Fuzz target: the game protocol messages of game/shared/net_protocol.h --
// kClcBegin (net_read_begin), kClcMove (net_read_cmd_packet), kClcCommand
// (net_read_client_command: buy, drop, give... forwarded by a client),
// kSvcConfigStrings (net_read_config_strings) and kSvcGamestate
// (net_read_gamestate). The peer is hostile: a client sends begin/move, a
// server config strings and gamestates.
//
// Input, two forms by the first byte:
//   < 0x80   a raw game payload (the first byte is the message id), as the
//            game receives it from NetConnection;
//   >= 0x80  a message description ((byte & 3): begin, move, config strings,
//            gamestate) read field by field from the rest of the input,
//            encoded with the real encoder, decoded and compared with what
//            the decoder promises to deliver; the encoded bytes are then
//            mutated (bit flips, byte stores, truncation, from the rest of
//            the input) and decoded again as a raw payload.
// Every raw payload goes to all four decoders: a decoder must reject any
// other message id. On a successful decode: the decoder's documented
// validation holds (ids/rates/slots/counts in range, consecutive command
// numbers, ascending config string indices, printable text, finite item
// speeds, sanitised MoveVars/GameRules, baselines numbered and finite), and
// re-encoding the decoded message and decoding that gives the same message.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include "game/shared/config_strings.h"
#include "game/shared/net_fields.h"
#include "game/shared/net_protocol.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using game_fuzz::check;

constexpr u32 kBufBytes = 512u * 1024u;  // > kNetGameReliableBytes: re-encoding never runs out of room

// Large state lives in statics (every use starts by clearing or overwriting it).
u8 g_encoded[kBufBytes];
u8 g_reencoded[kBufBytes];
ConfigStrings g_cs_in;
ConfigStrings g_cs_a;
ConfigStrings g_cs_b;
NetBaselines g_base_in;
NetBaselines g_base_a;
NetBaselines g_base_b;
NetGamestateInfo g_info_in;
NetGamestateInfo g_info_a;
NetGamestateInfo g_info_b;

// ---- Begin -----------------------------------------------------------------------------------------

bool begin_equal(const NetBegin& a, const NetBegin& b) {
    return a.gamestate_id == b.gamestate_id && a.rate == b.rate && a.interp_ticks == b.interp_ticks &&
           a.snapshot_rate == b.snapshot_rate;
}

void raw_begin(const u8* data, u32 size) {
    NetBegin m;
    const bool ok = net_read_begin(data, size, &m);
    if (size == 0 || data[0] != kClcBegin) check(!ok);
    if (!ok) return;
    check(m.gamestate_id != 0);
    u8 buf[64];
    const u32 n = net_write_begin(m, buf, sizeof(buf));
    check(n > 0);
    NetBegin again;
    check(net_read_begin(buf, n, &again) && begin_equal(m, again));
}

// ---- Command packets ---------------------------------------------------------------------------------

bool cmd_packet_equal(const NetCmdPacket& a, const NetCmdPacket& b) {
    if (a.gamestate_id != b.gamestate_id || a.need_full_snapshot != b.need_full_snapshot ||
        a.newest_snapshot_tick != b.newest_snapshot_tick || a.count != b.count) {
        return false;
    }
    for (u32 i = 0; i < a.count; ++i) {
        if (a.cmds[i] != b.cmds[i]) return false;
    }
    return true;
}

void raw_cmd_packet(const u8* data, u32 size) {
    NetCmdPacket m;
    const bool ok = net_read_cmd_packet(data, size, &m);
    if (size == 0 || data[0] != kClcMove) check(!ok);
    if (!ok) return;
    check(m.count >= 1 && m.count <= kCmdsPerPacket);
    for (u32 i = 1; i < m.count; ++i) check(m.cmds[i].command_number == m.cmds[i - 1].command_number + 1);
    u8 buf[512];
    const u32 n = net_write_cmd_packet(m, buf, sizeof(buf));
    check(n > 0);
    NetCmdPacket again;
    check(net_read_cmd_packet(buf, n, &again) && cmd_packet_equal(m, again));
}

// ---- Config strings ----------------------------------------------------------------------------------------

struct CsEntry {
    u16 index;
    u32 serial;
    std::string text;
};

struct CsList {
    CsEntry entries[kCsCount];
    u32 count = 0;
};

CsList g_list_a;
CsList g_list_b;

void collect_cs(void* user, const NetConfigString& e) {
    CsList& list = *static_cast<CsList*>(user);
    // The decoder caps the entries at kCsCount and sanitises the text.
    check(list.count < kCsCount);
    check(e.text.size() < kConfigStringLength && game_fuzz::printable(e.text));
    CsEntry& out = list.entries[list.count++];
    out.index = e.index;
    out.serial = e.serial;
    out.text.assign(e.text);
}

void raw_config_strings(const u8* data, u32 size) {
    u16 id = 0;
    u32 serial = 0;
    g_list_a.count = 0;
    const bool ok = net_read_config_strings(data, size, &id, &serial, &collect_cs, &g_list_a);
    // The out-parameters and the callback are optional.
    check(net_read_config_strings(data, size, nullptr, nullptr, nullptr, nullptr) == ok);
    if (size == 0 || data[0] != kSvcConfigStrings) check(!ok);
    if (!ok) return;
    for (u32 i = 0; i < g_list_a.count; ++i) {
        const CsEntry& e = g_list_a.entries[i];
        check(e.index < kCsCount && e.serial <= serial);
        if (i > 0) check(e.index > g_list_a.entries[i - 1].index);
    }
    // Re-encode the non-empty strings (an empty string is never "modified" in
    // a fresh table) and decode them again.
    g_cs_a.clear();
    for (u32 i = 0; i < g_list_a.count; ++i) {
        if (!g_list_a.entries[i].text.empty()) check(g_cs_a.set(g_list_a.entries[i].index, g_list_a.entries[i].text));
    }
    const u32 n = net_write_config_strings(id, g_cs_a, 0, g_reencoded, kBufBytes);
    check(n > 0);
    u16 id2 = 0;
    u32 serial2 = 0;
    g_list_b.count = 0;
    check(net_read_config_strings(g_reencoded, n, &id2, &serial2, &collect_cs, &g_list_b));
    check(id2 == id && serial2 == g_cs_a.serial());
    u32 k = 0;
    for (u32 i = 0; i < g_list_a.count; ++i) {
        const CsEntry& e = g_list_a.entries[i];
        if (e.text.empty()) continue;
        check(k < g_list_b.count);
        const CsEntry& f = g_list_b.entries[k++];
        check(f.index == e.index && f.text == e.text && f.serial == g_cs_a.modified_serial(e.index));
    }
    check(k == g_list_b.count);
}

// ---- Gamestate ------------------------------------------------------------------------------------------------

bool map_name_valid(std::string_view name) {
    if (name.empty()) return false;
    for (const char c : name) {
        const bool ok =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

void check_gamestate(const NetGamestateInfo& g, const ConfigStrings& cs, const NetBaselines& b) {
    check(g.protocol == kNetGameProtocol && g.gamestate_id != 0 && g.tick_rate != 0 && g.snapshot_interval != 0);
    check(g.client_slot == 0xFF || g.client_slot < kMaxPlayers);
    check(map_name_valid(g.map_name.view()));
    check(g.item_count <= kCsMaxItems);
    for (u32 i = 0; i < g.item_count; ++i) check(std::isfinite(g.item_speed[i]) && g.item_speed[i] >= 0.0f);
    check(game_fuzz::move_vars_sane(g.move_vars));
    check(game_fuzz::rules_sane(g.rules));
    for (u32 i = 0; i < kCsCount; ++i) {
        const std::string_view s = cs.get(i);
        check(s.size() < kConfigStringLength && game_fuzz::printable(s));
    }
    for (u32 n = 0; n < kMaxEntities; ++n) {
        check(b.valid[n] <= 1);
        if (!b.valid[n]) {
            check(&b.base_for(n) == &net_default_entity_state());
            continue;
        }
        check(b.states[n].number == n);
        check(game_fuzz::float_fields_finite(entity_state_fields(), &b.states[n]));
    }
}

bool baselines_equal(const NetBaselines& a, const NetBaselines& b) {
    for (u32 n = 0; n < kMaxEntities; ++n) {
        if (a.valid[n] != b.valid[n]) return false;
        if (!a.valid[n]) continue;
        if (a.states[n].number != b.states[n].number) return false;
        if (!game_fuzz::wire_equal(entity_state_fields(), &a.states[n], &b.states[n])) return false;
    }
    return true;
}

bool cs_equal(const ConfigStrings& a, const ConfigStrings& b) {
    for (u32 i = 0; i < kCsCount; ++i) {
        if (a.get(i) != b.get(i)) return false;
    }
    return true;
}

bool item_speeds_equal(const NetGamestateInfo& a, const NetGamestateInfo& b) {
    for (u32 i = 0; i < a.item_count && i < kCsMaxItems; ++i) {
        if (std::bit_cast<u32>(a.item_speed[i]) != std::bit_cast<u32>(b.item_speed[i])) return false;
    }
    return true;
}

// Fields of two decoded gamestates (cs_serial is the sender's table serial
// and compared by the caller).
bool info_equal(const NetGamestateInfo& a, const NetGamestateInfo& b) {
    return a.protocol == b.protocol && a.sim_version == b.sim_version && a.gamestate_id == b.gamestate_id &&
           a.tick_rate == b.tick_rate && a.server_tick == b.server_tick && a.snapshot_interval == b.snapshot_interval &&
           a.client_slot == b.client_slot && a.map_name == b.map_name && a.map_checksum == b.map_checksum &&
           move_vars_equal(a.move_vars, b.move_vars) && game_fuzz::rules_bits_equal(a.rules, b.rules) &&
           a.item_count == b.item_count && item_speeds_equal(a, b);
}

void raw_gamestate(const u8* data, u32 size) {
    const bool ok = net_read_gamestate(data, size, &g_info_a, &g_cs_a, &g_base_a);
    if (size == 0 || data[0] != kSvcGamestate) check(!ok);
    if (!ok) return;
    check_gamestate(g_info_a, g_cs_a, g_base_a);
    const u32 n = net_write_gamestate(g_info_a, g_cs_a, g_base_a, g_reencoded, kBufBytes);
    check(n > 0);
    check(net_read_gamestate(g_reencoded, n, &g_info_b, &g_cs_b, &g_base_b));
    check(info_equal(g_info_a, g_info_b) && g_info_b.cs_serial == g_cs_a.serial());
    check(cs_equal(g_cs_a, g_cs_b) && baselines_equal(g_base_a, g_base_b));
}

// A player command line (kClcCommand): printable, 1..kNetMaxClientCommand characters.
void raw_client_command(const u8* data, u32 size) {
    NetClientCommand m;
    const bool ok = net_read_client_command(data, size, &m);
    if (size == 0 || data[0] != kClcCommand) check(!ok);
    if (!ok) return;
    check(!m.text.empty() && m.text.size() <= kNetMaxClientCommand);
    for (char c : m.text.view()) check(c >= 0x20 && c < 0x7F);
    u8 buf[256];
    const u32 n = net_write_client_command(m, buf, sizeof(buf));
    check(n > 0);
    NetClientCommand again;
    check(net_read_client_command(buf, n, &again) && again.gamestate_id == m.gamestate_id &&
          again.text.view() == m.text.view());
}

void raw_all(const u8* data, u32 size) {
    check(net_message_name(size ? data[0] : 0) != nullptr);
    for (auto id : {kClcRcon, kSvcPrint}) {
        NetConsoleMessage msg;
        if (net_read_console(id, data, size, &msg)) {
            u8 bytes[600];
            const u32 length = net_write_console(id, msg, bytes, sizeof(bytes));
            NetConsoleMessage again;
            check(length && net_read_console(id, bytes, length, &again) && again.text == msg.text &&
                  again.password == msg.password);
        }
    }
    raw_begin(data, size);
    raw_client_command(data, size);
    raw_cmd_packet(data, size);
    raw_config_strings(data, size);
    raw_gamestate(data, size);
}

// ---- Generated messages -------------------------------------------------------------------------------------

u32 gen_begin(grim_fuzz::Reader& in) {
    NetBegin m;
    m.gamestate_id = in.u16();
    m.rate = in.u32();
    m.interp_ticks = in.u8();
    m.snapshot_rate = in.u8();
    const u32 n = net_write_begin(m, g_encoded, kBufBytes);
    check(n > 0);
    NetBegin out;
    const bool ok = net_read_begin(g_encoded, n, &out);
    check(ok == (m.gamestate_id != 0));
    if (ok) check(begin_equal(m, out));
    return n;
}

u32 gen_cmd_packet(grim_fuzz::Reader& in) {
    NetCmdPacket m;
    m.gamestate_id = in.u16();
    m.need_full_snapshot = in.boolean();
    m.newest_snapshot_tick = in.u32();
    const u8 shape = in.u8();
    m.count = 1u + shape % kCmdsPerPacket;
    m.cmds[0] = game_fuzz::read_cmd(in);
    bool consecutive = true;
    for (u32 i = 1; i < m.count; ++i) {
        m.cmds[i] = m.cmds[i - 1];
        m.cmds[i].command_number = m.cmds[i - 1].command_number + 1;
        game_fuzz::edit_fields(in, usercmd_fields(), &m.cmds[i], 3);
        consecutive = consecutive && m.cmds[i].command_number == m.cmds[i - 1].command_number + 1;
    }
    const u32 n = net_write_cmd_packet(m, g_encoded, kBufBytes);
    check(n > 0);
    NetCmdPacket out;
    const bool ok = net_read_cmd_packet(g_encoded, n, &out);
    check(ok == consecutive);
    if (ok) check(cmd_packet_equal(m, out));  // UserCmd fields travel losslessly
    return n;
}

u32 gen_config_strings(grim_fuzz::Reader& in) {
    g_cs_in.clear();
    const u32 sets = in.u8() % 24;
    for (u32 i = 0; i < sets; ++i) {
        const u32 index = in.u16() % (kCsCount + 2);  // a few out-of-range indices (rejected by set)
        g_cs_in.set(index, in.chunk8());
    }
    const u16 id = in.u16();
    const u32 from = in.u8() % (g_cs_in.serial() + 1);
    const u32 n = net_write_config_strings(id, g_cs_in, from, g_encoded, kBufBytes);
    check(n > 0);
    u16 id2 = 0;
    u32 serial = 0;
    g_list_a.count = 0;
    check(net_read_config_strings(g_encoded, n, &id2, &serial, &collect_cs, &g_list_a));
    check(id2 == id && serial == g_cs_in.serial());
    // Exactly the strings modified after `from`, ascending, text as the decoder delivers it.
    u32 k = 0;
    for (u32 i = 0; i < kCsCount; ++i) {
        const u32 ms = g_cs_in.modified_serial(i);
        if (ms <= from) continue;
        check(k < g_list_a.count);
        const CsEntry& e = g_list_a.entries[k++];
        check(e.index == i && e.serial == ms && e.text == game_fuzz::net_text(g_cs_in.get(i)));
    }
    check(k == g_list_a.count);
    return n;
}

u32 gen_gamestate(grim_fuzz::Reader& in) {
    NetGamestateInfo& g = g_info_in;
    g = NetGamestateInfo{};
    g.sim_version = in.u32();
    g.gamestate_id = in.u16();
    g.tick_rate = in.u16();
    g.server_tick = in.u32();
    g.snapshot_interval = in.u16();
    g.client_slot = in.u8();
    g.map_name.assign(in.chunk8());
    g.map_checksum = in.u64();
    game_fuzz::edit_move_vars(in, g.move_vars);
    game_fuzz::edit_rules(in, g.rules);
    g.item_count = in.u8() % (kCsMaxItems + 8);  // the writer sends at most kCsMaxItems
    for (u32 i = 0; i < g.item_count && i < kCsMaxItems; ++i) g.item_speed[i] = in.f32();
    g_cs_in.clear();
    const u32 sets = in.u8() % 24;
    for (u32 i = 0; i < sets; ++i) {
        const u32 index = in.u16() % kCsCount;
        g_cs_in.set(index, in.chunk8());
    }
    g_base_in.clear();
    const u32 baselines = in.u8() % 24;
    for (u32 i = 0; i < baselines; ++i) {
        const u32 number = in.u16() % kMaxEntities;
        EntityState& s = g_base_in.states[number];
        s = EntityState{};
        grim::Rng rng(in.u32());
        game_fuzz::random_fields(rng, entity_state_fields(), &s);
        game_fuzz::edit_fields(in, entity_state_fields(), &s, 4);
        game_fuzz::finitize(entity_state_fields(), &s);
        s.number = static_cast<u16>(number);
        g_base_in.valid[number] = 1;
    }

    const u32 n = net_write_gamestate(g, g_cs_in, g_base_in, g_encoded, kBufBytes);
    check(n > 0);
    const bool ok = net_read_gamestate(g_encoded, n, &g_info_a, &g_cs_a, &g_base_a);
    const std::string name = std::string(g.map_name.view().substr(0, g.map_name.view().find('\0')));
    const bool valid = g.gamestate_id != 0 && g.tick_rate != 0 && g.snapshot_interval != 0 &&
                       (g.client_slot == 0xFF || g.client_slot < kMaxPlayers) && map_name_valid(name);
    check(ok == valid);
    if (!ok) return n;
    const NetGamestateInfo& d = g_info_a;
    check(d.protocol == kNetGameProtocol && d.sim_version == g.sim_version && d.gamestate_id == g.gamestate_id &&
          d.tick_rate == g.tick_rate && d.server_tick == g.server_tick && d.snapshot_interval == g.snapshot_interval &&
          d.client_slot == g.client_slot && d.map_name == name && d.map_checksum == g.map_checksum &&
          d.cs_serial == g_cs_in.serial());
    MoveVars mv = g.move_vars;
    move_vars_sanitize(mv);
    check(move_vars_equal(mv, d.move_vars));
    GameRules rules = g.rules;
    game_rules_sanitize(rules);
    check(game_fuzz::rules_bits_equal(rules, d.rules));
    check(d.item_count == (g.item_count < kCsMaxItems ? g.item_count : kCsMaxItems));
    for (u32 i = 0; i < d.item_count; ++i) {
        const f32 s = g.item_speed[i];
        const f32 want = std::isfinite(s) && s >= 0.0f ? s : 250.0f;
        check(std::bit_cast<u32>(want) == std::bit_cast<u32>(d.item_speed[i]));
    }
    for (u32 i = 0; i < kCsCount; ++i) check(g_cs_a.get(i) == game_fuzz::net_text(g_cs_in.get(i)));
    for (u32 num = 0; num < kMaxEntities; ++num) {
        check(g_base_a.valid[num] == g_base_in.valid[num]);
        if (!g_base_in.valid[num]) continue;
        check(g_base_a.states[num].number == num);
        check(game_fuzz::wire_equal(entity_state_fields(), &g_base_a.states[num], &g_base_in.states[num]));
    }
    return n;
}

// ---- Seeds ----------------------------------------------------------------------------------------------------

UserCmd seed_cmd(u32 number) {
    UserCmd c;
    c.command_number = number;
    c.tick = 1000 + number;
    usercmd_set_angles(c, grim::Angles(-12.5f, 47.0f + static_cast<f32>(number), 0.0f));
    c.forward = 127;
    c.side = static_cast<i8>(number & 1u ? -127 : 0);
    c.buttons = static_cast<u16>(kButtonCast | ((number & 1u) != 0 ? static_cast<u32>(kButtonJump) : 0u));
    c.fire_fraction = static_cast<u8>(number * 37u);
    c.interp_ticks = 2;
    return c;
}

void put_raw(const char* dir, const char* name, const u8* data, u32 size) {
    game_fuzz::write_seed(dir, name, data, size);
}

// Seeds of encoded messages.
void write_message_seeds(const char* dir) {
    {
        NetBegin m;
        m.gamestate_id = 3;
        put_raw(dir, "begin", g_encoded, net_write_begin(m, g_encoded, kBufBytes));
    }
    {
        NetClientCommand m;
        m.gamestate_id = 3;
        m.text.assign("buy frostshard_staff");
        put_raw(dir, "command", g_encoded, net_write_client_command(m, g_encoded, kBufBytes));
    }
    {
        NetCmdPacket m;
        m.gamestate_id = 3;
        m.newest_snapshot_tick = 997;
        m.count = 3;
        for (u32 i = 0; i < 3; ++i) m.cmds[i] = seed_cmd(41 + i);
        put_raw(dir, "move", g_encoded, net_write_cmd_packet(m, g_encoded, kBufBytes));
        m.count = 1;
        m.need_full_snapshot = true;
        put_raw(dir, "move_one", g_encoded, net_write_cmd_packet(m, g_encoded, kBufBytes));
    }
    g_cs_in.clear();
    g_cs_in.set(kCsVersion, "spellstrike sim 1");
    g_cs_in.set(kCsMapName, "ashford_gb");
    g_cs_in.set(kCsMapChecksum, "0123456789abcdef");
    g_cs_in.set(kCsMode, "sandbox");
    g_cs_in.model_index("*1");
    g_cs_in.model_index("*2");
    g_cs_in.model_index("models/characters/warden.gmdl");
    g_cs_in.sound_index("world/door_move");
    g_cs_in.fx_index("bolt_impact");
    g_cs_in.set(kCsLightStyles + 1, "mmnmmommommnonmmonqnmmo");
    g_cs_in.set(kCsPlayers + 0, "player\\1\\0");
    g_cs_in.set(kCsItems + 1, "stormcaller_staff");
    put_raw(dir, "configstrings", g_encoded, net_write_config_strings(3, g_cs_in, 4, g_encoded, kBufBytes));
    {
        NetGamestateInfo& g = g_info_in;
        g = NetGamestateInfo{};
        g.sim_version = kGameSimVersion;
        g.gamestate_id = 3;
        g.server_tick = 960;
        g.client_slot = 0;
        g.map_name.assign("ashford_gb");
        g.map_checksum = 0x0123456789ABCDEFull;
        g.cs_serial = g_cs_in.serial();
        g.item_count = 3;
        g.item_speed[0] = 250.0f;
        g.item_speed[1] = 230.0f;
        g.item_speed[2] = 215.5f;
        g_base_in.clear();
        grim::Rng rng(7);
        const u32 numbers[] = {1, 2, 33, 34, 35, 100};
        for (const u32 num : numbers) {
            EntityState& s = g_base_in.states[num];
            game_fuzz::random_fields(rng, entity_state_fields(), &s);
            s.number = static_cast<u16>(num);
            g_base_in.valid[num] = 1;
        }
        put_raw(dir, "gamestate", g_encoded, net_write_gamestate(g, g_cs_in, g_base_in, g_encoded, kBufBytes));
    }
}

// Generator-mode descriptions (one per kind).
void write_generator_seeds(const char* dir) {
    {
        game_fuzz::SeedBytes b;
        b.u8(0x80);
        b.u16(3);
        b.u32(96000);
        b.u8(2);
        b.u8(64);
        b.u8(0);  // no mutations
        game_fuzz::write_seed(dir, "gen_begin", b);
    }
    {
        game_fuzz::SeedBytes b;
        b.u8(0x81);
        b.u16(3);
        b.u8(0);
        b.u32(997);
        b.u8(2);  // 3 commands
        b.cmd(seed_cmd(41));
        b.u8(1);
        b.u8(0x80 | 4);  // forward
        b.u8(0x81);
        b.u8(2);
        b.u8(0x80 | 2);  // yaw
        b.u8(10);
        b.u8(0x80 | 6);  // buttons
        b.u8(5);
        b.u8(2);  // two mutations
        b.u8(0);
        b.u32(9);
        b.u8(1);
        b.u32(3);
        b.u8(0x11);
        game_fuzz::write_seed(dir, "gen_move", b);
    }
    {
        game_fuzz::SeedBytes b;
        b.u8(0x82);
        b.u8(4);
        b.u16(kCsMapName);
        b.chunk8("ashford_gb");
        b.u16(kCsModels + 1);
        b.chunk8("*1");
        b.u16(kCsSounds + 1);
        b.chunk8(
            "world/\x01"
            "door");
        b.u16(kCsMapName);
        b.chunk8("ashford_gb_night");
        b.u16(3);
        b.u8(1);
        b.u8(0);
        game_fuzz::write_seed(dir, "gen_configstrings", b);
    }
    {
        game_fuzz::SeedBytes b;
        b.u8(0x83);
        b.u32(kGameSimVersion);
        b.u16(3);
        b.u16(64);
        b.u32(960);
        b.u16(1);
        b.u8(0xFF);
        b.chunk8("ashford_gb");
        b.u64(0x0123456789ABCDEFull);
        b.u8(1);  // one MoveVars edit
        b.u8(0);
        b.f32(320.0f);
        b.u8(0);  // no rules edits
        b.u8(2);
        b.f32(250.0f);
        b.f32(230.0f);
        b.u8(2);
        b.u16(kCsMapName);
        b.chunk8("ashford_gb");
        b.u16(kCsModels + 1);
        b.chunk8("*1");
        b.u8(2);  // two baselines
        b.u16(1);
        b.u32(11);
        b.u8(0);
        b.u16(40);
        b.u32(12);
        b.u8(1);
        b.u8(0x80 | 0);
        b.u8(16);
        b.u8(0);  // no mutations
        game_fuzz::write_seed(dir, "gen_gamestate", b);
    }
}

void write_seeds(const char* dir) {
    write_message_seeds(dir);
    write_generator_seeds(dir);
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
    if (size > kBufBytes) return 0;
    const u32 n = static_cast<u32>(size);
    raw_all(data, n);
    if (n == 0 || data[0] < 0x80) return 0;

    grim_fuzz::Reader in(data + 1, size - 1);
    u32 encoded = 0;
    switch (data[0] & 3u) {
        case 0: encoded = gen_begin(in); break;
        case 1: encoded = gen_cmd_packet(in); break;
        case 2: encoded = gen_config_strings(in); break;
        default: encoded = gen_gamestate(in); break;
    }
    raw_all(g_encoded, encoded);
    game_fuzz::mutate(in, g_encoded, &encoded);
    raw_all(g_encoded, encoded);
    return 0;
}

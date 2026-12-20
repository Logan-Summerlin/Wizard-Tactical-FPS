// Game protocol messages: begin, command packets, config strings, gamestate
// (see net_protocol.h).
#include "game/shared/net_protocol.h"

#include <bit>
#include <cstring>

#include "engine/core/math.h"
#include "game/shared/game_types.h"
#include "game/shared/net_fields.h"

namespace game {

namespace {

constexpr u32 kMaxCsText = kConfigStringLength - 1;

const EntityState kDefaultEntityState{};
const PlayerState kDefaultPlayerState{};

bool begin_message(grim::BitReader& r, u8 id) {
    const u8 got = r.read_u8();
    if (r.has_error() || got != id) {
        r.set_error();
        return false;
    }
    return true;
}

// Strings from the network: printable ASCII only (config strings are
// asset names, player names, patterns). Others become '?'.
void sanitize_text(char* s) {
    for (; *s; ++s) {
        const unsigned char c = static_cast<unsigned char>(*s);
        if (c < 0x20 || c >= 0x7F) *s = '?';
    }
}

}  // namespace

const char* net_message_name(u8 id) {
    switch (id) {
        case kSvcGamestate: return "gamestate";
        case kSvcConfigStrings: return "configstrings";
        case kSvcSnapshot: return "snapshot";
        case kClcBegin: return "begin";
        case kClcMove: return "move";
        case kSvcPrint: return "print";
        case kClcRcon: return "rcon";
        case kClcCommand: return "command";
        default: return "unknown";
    }
}

const EntityState& net_default_entity_state() { return kDefaultEntityState; }
const PlayerState& net_default_player_state() { return kDefaultPlayerState; }

void NetBaselines::clear() {
    for (u32 i = 0; i < kMaxEntities; ++i) {
        states[i] = EntityState{};
        valid[i] = 0;
    }
}

const EntityState& NetBaselines::base_for(u32 number) const {
    return number < kMaxEntities && valid[number] ? states[number] : kDefaultEntityState;
}

// ---- MoveVars / GameRules blocks -------------------------------------------------------------------------

void net_write_move_vars(grim::BitWriter& w, const MoveVars& v) {
    u32 words[kMoveVarCount];
    std::memcpy(words, &v, sizeof(words));
    w.write_u8(static_cast<u8>(kMoveVarCount));
    for (const u32 word : words) w.write_u32(word);
}

bool net_read_move_vars(grim::BitReader& r, MoveVars* out) {
    const u32 count = r.read_u8();
    if (r.has_error() || count != kMoveVarCount) {
        r.set_error();
        return false;
    }
    u32 words[kMoveVarCount];
    for (u32& word : words) word = r.read_u32();
    if (r.has_error()) return false;
    MoveVars v;
    std::memcpy(&v, words, sizeof(words));
    // A well-behaved server sends sanitised values; sanitising again is a
    // no-op for them and keeps a hostile server from feeding NaNs to pmove.
    move_vars_sanitize(v);
    *out = v;
    return true;
}

void net_write_rules(grim::BitWriter& w, const GameRules& rules) {
    u32 words[kGameRulesFieldCount];
    std::memcpy(words, &rules, sizeof(words));
    w.write_u8(static_cast<u8>(kGameRulesFieldCount));
    for (const u32 word : words) w.write_u32(word);
}

bool net_read_rules(grim::BitReader& r, GameRules* out) {
    const u32 count = r.read_u8();
    if (r.has_error() || count != kGameRulesFieldCount) {
        r.set_error();
        return false;
    }
    u32 words[kGameRulesFieldCount];
    for (u32& word : words) word = r.read_u32();
    if (r.has_error()) return false;
    GameRules rules;
    std::memcpy(&rules, words, sizeof(words));
    game_rules_sanitize(rules);
    *out = rules;
    return true;
}

// ---- Begin ------------------------------------------------------------------------------------------------------

u32 net_write_begin(const NetBegin& msg, u8* out, u32 capacity) {
    grim::BitWriter w(out, capacity);
    w.write_u8(kClcBegin);
    w.write_u16(msg.gamestate_id);
    w.write_var_u32(msg.rate);
    w.write_u8(msg.interp_ticks);
    w.write_u8(msg.snapshot_rate);
    return w.overflowed() ? 0 : net_bytes(w);
}

bool net_read_begin(const u8* data, u32 size, NetBegin* out) {
    grim::BitReader r(data, size);
    if (!begin_message(r, kClcBegin)) return false;
    NetBegin m;
    m.gamestate_id = r.read_u16();
    m.rate = r.read_var_u32();
    m.interp_ticks = r.read_u8();
    m.snapshot_rate = r.read_u8();
    if (r.has_error() || m.gamestate_id == 0) return false;
    *out = m;
    return true;
}

// ---- Client commands -----------------------------------------------------------------------------------------------

u32 net_write_console(NetMessageId id, const NetConsoleMessage& msg, u8* out, u32 capacity) {
    if ((id != kClcRcon && id != kSvcPrint) || msg.text.empty()) return 0;
    grim::BitWriter w(out, capacity);
    w.write_u8(id);
    if (id == kClcRcon) w.write_string(msg.password.view(), 63);
    w.write_string(msg.text.view(), 511);
    return w.overflowed() ? 0 : net_bytes(w);
}

bool net_read_console(NetMessageId id, const u8* data, u32 size, NetConsoleMessage* out) {
    grim::BitReader r(data, size);
    if ((id != kClcRcon && id != kSvcPrint) || !begin_message(r, id)) return false;
    char secret[64]{}, line[512]{};
    if (id == kClcRcon && !r.read_string(secret, sizeof(secret), 63)) return false;
    if (!r.read_string(line, sizeof(line), 511) || !line[0] || r.bits_remaining() != 0) return false;
    const usize line_bytes = std::string_view(line).size();
    const usize total =
        1 + (id == kClcRcon ? 1 + std::string_view(secret).size() : 0) + (line_bytes >= 128 ? 2 : 1) + line_bytes;
    if (total != size) return false;  // embedded NUL or non-canonical length
    for (const char* p = line; *p; ++p)
        if (static_cast<unsigned char>(*p) < 32 || *p == 127) return false;
    out->text.assign(line);
    out->password.assign(secret);
    return true;
}

u32 net_write_client_command(const NetClientCommand& msg, u8* out, u32 capacity) {
    const std::string_view text = msg.text.view();
    if (text.empty() || text.size() > kNetMaxClientCommand) return 0;
    grim::BitWriter w(out, capacity);
    w.write_u8(kClcCommand);
    w.write_u16(msg.gamestate_id);
    w.write_u8(static_cast<u8>(text.size()));
    for (const char c : text) w.write_u8(static_cast<u8>(c));
    return w.overflowed() ? 0 : net_bytes(w);
}

bool net_read_client_command(const u8* data, u32 size, NetClientCommand* out) {
    grim::BitReader r(data, size);
    if (!begin_message(r, kClcCommand)) return false;
    NetClientCommand m;
    m.gamestate_id = r.read_u16();
    const u32 len = r.read_u8();
    if (r.has_error() || len == 0 || len > kNetMaxClientCommand) return false;
    char text[kNetMaxClientCommand + 1] = {};
    for (u32 i = 0; i < len; ++i) {
        const u8 c = r.read_u8();
        if (c < 0x20 || c >= 0x7F) return false;
        text[i] = static_cast<char>(c);
    }
    if (r.has_error()) return false;
    m.text.assign(std::string_view(text, len));
    *out = m;
    return true;
}

// ---- Command packets ----------------------------------------------------------------------------------------------

u32 net_write_cmd_packet(const NetCmdPacket& msg, u8* out, u32 capacity) {
    if (msg.count < 1 || msg.count > kCmdsPerPacket) return 0;
    grim::BitWriter w(out, capacity);
    w.write_u8(kClcMove);
    w.write_u16(msg.gamestate_id);
    w.write_bool(msg.need_full_snapshot);
    w.write_var_u32(msg.newest_snapshot_tick);
    w.write_bits(msg.count - 1, 2);
    const UserCmd zero{};
    for (u32 i = 0; i < msg.count; ++i) net_delta_write(w, i == 0 ? zero : msg.cmds[i - 1], msg.cmds[i]);
    return w.overflowed() ? 0 : net_bytes(w);
}

bool net_read_cmd_packet(const u8* data, u32 size, NetCmdPacket* out) {
    grim::BitReader r(data, size);
    if (!begin_message(r, kClcMove)) return false;
    NetCmdPacket m;
    m.gamestate_id = r.read_u16();
    m.need_full_snapshot = r.read_bool();
    m.newest_snapshot_tick = r.read_var_u32();
    m.count = r.read_bits(2) + 1;
    if (r.has_error() || m.count > kCmdsPerPacket) return false;
    const UserCmd zero{};
    for (u32 i = 0; i < m.count; ++i) {
        if (!net_delta_read(r, i == 0 ? zero : m.cmds[i - 1], m.cmds[i])) return false;
        if (i > 0 && m.cmds[i].command_number != m.cmds[i - 1].command_number + 1) return false;
    }
    if (r.has_error()) return false;
    *out = m;
    return true;
}

// ---- Config strings ---------------------------------------------------------------------------------------------------

namespace {

void write_cs_entries(grim::BitWriter& w, const ConfigStrings& cs, u32 from_serial, u32 to_serial) {
    for (u32 i = 0; i < kCsCount; ++i) {
        const u32 serial = cs.modified_serial(i);
        if (serial <= from_serial || serial > to_serial) continue;
        w.write_bool(true);
        w.write_var_u32(i);
        w.write_var_u32(to_serial - serial);
        w.write_string(cs.get(i), kMaxCsText);
    }
    w.write_bool(false);
}

// Reads entries until the end bit; calls fn per entry. Text is copied into
// `scratch` (kConfigStringLength) and sanitised.
bool read_cs_entries(grim::BitReader& r, u32 to_serial, u32 max_entries, NetConfigStringFn fn, void* user) {
    u32 count = 0;
    u32 prev = 0;
    bool first = true;
    char text[kConfigStringLength];
    while (r.read_bool()) {
        if (++count > max_entries) {
            r.set_error();
            return false;
        }
        const u32 index = r.read_var_u32();
        const u32 back = r.read_var_u32();
        if (!r.read_string(text, sizeof(text), kMaxCsText)) return false;
        if (r.has_error() || index >= kCsCount || back > to_serial || (!first && index <= prev)) {
            r.set_error();
            return false;
        }
        first = false;
        prev = index;
        sanitize_text(text);
        NetConfigString e;
        e.index = static_cast<u16>(index);
        e.serial = to_serial - back;
        e.text = std::string_view(text);
        if (fn) fn(user, e);
    }
    return !r.has_error();
}

}  // namespace

u32 net_write_config_strings(u16 gamestate_id, const ConfigStrings& cs, u32 from_serial, u8* out, u32 capacity) {
    grim::BitWriter w(out, capacity);
    w.write_u8(kSvcConfigStrings);
    w.write_u16(gamestate_id);
    w.write_var_u32(cs.serial());
    write_cs_entries(w, cs, from_serial, cs.serial());
    return w.overflowed() ? 0 : net_bytes(w);
}

bool net_read_config_strings(const u8* data, u32 size, u16* gamestate_id, u32* cs_serial, NetConfigStringFn fn,
                             void* user) {
    grim::BitReader r(data, size);
    if (!begin_message(r, kSvcConfigStrings)) return false;
    const u16 id = r.read_u16();
    const u32 serial = r.read_var_u32();
    if (r.has_error()) return false;
    if (gamestate_id) *gamestate_id = id;
    if (cs_serial) *cs_serial = serial;
    return read_cs_entries(r, serial, kCsCount, fn, user);
}

// ---- Gamestate ------------------------------------------------------------------------------------------------------------

u32 net_write_gamestate(const NetGamestateInfo& info, const ConfigStrings& cs, const NetBaselines& baselines, u8* out,
                        u32 capacity) {
    grim::BitWriter w(out, capacity);
    w.write_u8(kSvcGamestate);
    w.write_u32(info.protocol);
    w.write_u32(info.sim_version);
    w.write_string(info.build_id.view(), 31);
    w.write_u16(info.gamestate_id);
    w.write_u16(info.tick_rate);
    w.write_u32(info.server_tick);
    w.write_u16(info.snapshot_interval);
    w.write_u8(info.client_slot);
    w.write_string(info.map_name.view(), 63);
    w.write_u64(info.map_checksum);
    net_write_move_vars(w, info.move_vars);
    net_write_rules(w, info.rules);
    w.write_u8(static_cast<u8>(info.item_count > kCsMaxItems ? kCsMaxItems : info.item_count));
    for (u32 i = 0; i < info.item_count && i < kCsMaxItems; ++i) w.write_f32(info.item_speed[i]);
    // Every non-empty config string (as of cs.serial()).
    w.write_var_u32(cs.serial());
    for (u32 i = 0; i < kCsCount; ++i) {
        const std::string_view s = cs.get(i);
        if (s.empty()) continue;
        w.write_bool(true);
        w.write_var_u32(i);
        w.write_string(s, kMaxCsText);
    }
    w.write_bool(false);
    // Baselines, delta-encoded against the default state.
    i32 prev = -1;
    for (u32 n = 0; n < kMaxEntities; ++n) {
        if (!baselines.valid[n]) continue;
        w.write_bool(true);
        w.write_var_u32(static_cast<u32>(static_cast<i32>(n) - prev - 1));
        net_delta_write(w, kDefaultEntityState, baselines.states[n]);
        prev = static_cast<i32>(n);
    }
    w.write_bool(false);
    return w.overflowed() ? 0 : net_bytes(w);
}

bool net_read_gamestate(const u8* data, u32 size, NetGamestateInfo* info, ConfigStrings* cs, NetBaselines* baselines) {
    grim::BitReader r(data, size);
    if (!begin_message(r, kSvcGamestate)) return false;
    NetGamestateInfo g;
    g.protocol = r.read_u32();
    if (r.has_error() || g.protocol != kNetGameProtocol) return false;
    g.sim_version = r.read_u32();
    char build[32];
    const auto start = r.bits_remaining();
    if (!r.read_string(build, sizeof(build), 31) || !build[0] ||
        start - r.bits_remaining() != 8 * (1 + std::string_view(build).size()))
        return false;
    if (std::string_view(build).find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.+-") != std::string_view::npos)
        return false;
    g.build_id.assign(build);
    g.gamestate_id = r.read_u16();
    g.tick_rate = r.read_u16();
    g.server_tick = r.read_u32();
    g.snapshot_interval = r.read_u16();
    g.client_slot = r.read_u8();
    char name[64];
    if (!r.read_string(name, sizeof(name), 63)) return false;
    g.map_name.assign(name);
    g.map_checksum = r.read_u64();
    if (!net_read_move_vars(r, &g.move_vars)) return false;
    if (!net_read_rules(r, &g.rules)) return false;
    g.item_count = r.read_u8();
    if (r.has_error() || g.item_count > kCsMaxItems) return false;
    for (u32 i = 0; i < g.item_count; ++i) {
        const f32 s = r.read_f32();
        g.item_speed[i] = grim::is_finite(s) && s >= 0.0f ? s : 250.0f;
    }
    if (r.has_error() || g.gamestate_id == 0 || g.tick_rate == 0 || g.snapshot_interval == 0 ||
        (g.client_slot != 0xFF && g.client_slot >= kMaxPlayers)) {
        return false;
    }
    // Map names are plain file names.
    for (char c : g.map_name.view()) {
        const bool ok =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    if (g.map_name.empty()) return false;
    g.cs_serial = r.read_var_u32();
    cs->clear();
    u32 count = 0;
    char text[kConfigStringLength];
    i32 prev_index = -1;
    while (r.read_bool()) {
        if (++count > kCsCount) return false;
        const u32 index = r.read_var_u32();
        if (!r.read_string(text, sizeof(text), kMaxCsText)) return false;
        if (r.has_error() || index >= kCsCount || static_cast<i32>(index) <= prev_index) return false;
        prev_index = static_cast<i32>(index);
        sanitize_text(text);
        cs->set(index, text);
    }
    if (r.has_error()) return false;
    baselines->clear();
    i32 prev = -1;
    count = 0;
    while (r.read_bool()) {
        if (++count > kMaxEntities) return false;
        const u32 gap = r.read_var_u32();
        if (r.has_error() || gap >= kMaxEntities) return false;
        const i64 n = static_cast<i64>(prev) + 1 + gap;
        if (n >= kMaxEntities) return false;
        EntityState& s = baselines->states[n];
        if (!net_delta_read(r, kDefaultEntityState, s)) return false;
        s.number = static_cast<u16>(n);
        baselines->valid[n] = 1;
        prev = static_cast<i32>(n);
    }
    if (r.has_error()) return false;
    *info = g;
    return true;
}

}  // namespace game

// GDEM demo writer and reader.
#include "game/shared/demo.h"

#include <bit>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace game {

namespace {

void put_u16_le(u8* p, u16 v) {
    p[0] = static_cast<u8>(v);
    p[1] = static_cast<u8>(v >> 8);
}
void put_u32_le(u8* p, u32 v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<u8>(v >> (8 * i));
}
u16 get_u16_le(const u8* p) { return static_cast<u16>(p[0] | (p[1] << 8)); }
u32 get_u32_le(const u8* p) {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) |
           (static_cast<u32>(p[3]) << 24);
}
u64 get_u64_le(const u8* p) { return static_cast<u64>(get_u32_le(p)) | (static_cast<u64>(get_u32_le(p + 4)) << 32); }

// MoveVars and GameRules are POD structs of 4-byte fields: serialised as
// their field bits in declaration order.
template <typename T>
void struct_to_words(const T& s, u32* words) {
    std::memcpy(words, static_cast<const void*>(&s), sizeof(T));
}
template <typename T>
void words_to_struct(const u32* words, T& s) {
    std::memcpy(static_cast<void*>(&s), words, sizeof(T));
}
// GameRules from `count` words: the fields a shorter (older) demo does not store keep their defaults.
void words_to_rules(const u32* words, u32 count, GameRules& rules) {
    rules = GameRules{};
    std::memcpy(static_cast<void*>(&rules), words, static_cast<usize>(count) * 4u);
}
bool rules_count_ok(u32 count) { return count >= kGameRulesPhase1FieldCount && count <= kGameRulesFieldCount; }
constexpr u32 kMoveVarWords = sizeof(MoveVars) / 4;
static_assert(kMoveVarWords == kMoveVarCount, "MoveVars: one 4-byte word per field");

}  // namespace

void usercmd_serialize(const UserCmd& c, u8 out[kUserCmdWireBytes]) {
    put_u32_le(out + 0, c.command_number);
    put_u32_le(out + 4, c.tick);
    put_u16_le(out + 8, c.pitch);
    put_u16_le(out + 10, c.yaw);
    out[12] = static_cast<u8>(c.forward);
    out[13] = static_cast<u8>(c.side);
    out[14] = static_cast<u8>(c.up);
    out[15] = c.fire_fraction;
    put_u16_le(out + 16, c.buttons);
    out[18] = c.item_select;
    out[19] = c.view_fraction;
}

UserCmd usercmd_deserialize(const u8 in[kUserCmdWireBytes]) {
    UserCmd c{};
    c.command_number = get_u32_le(in + 0);
    c.tick = get_u32_le(in + 4);
    c.pitch = get_u16_le(in + 8);
    c.yaw = get_u16_le(in + 10);
    c.forward = static_cast<i8>(in[12]);
    c.side = static_cast<i8>(in[13]);
    c.up = static_cast<i8>(in[14]);
    c.fire_fraction = in[15];
    c.buttons = get_u16_le(in + 16);
    c.item_select = in[18];
    c.view_fraction = in[19];
    return c;
}

// ---- Writer ----

bool DemoWriter::begin(const DemoHeader& h, SinkFn sink, void* user) {
    sink_ = sink;
    user_ = user;
    body_hash_.reset(kDemoBodyHashSeed);
    staged_ = 0;
    bytes_ = 0;
    ticks_ = 0;
    failed_ = sink == nullptr;
    active_ = !failed_;
    if (!active_) return false;

    // Header size: fixed part + movevars + rules + players.
    usize player_bytes = 0;
    const u32 players = h.player_count < kMaxPlayers ? h.player_count : kMaxPlayers;
    for (u32 i = 0; i < players; ++i) {
        const usize n = h.players[i].name.size() < kDemoMaxNameLength ? h.players[i].name.size() : kDemoMaxNameLength;
        player_bytes += 4 + n;
    }
    const u32 header_bytes =
        static_cast<u32>(56 + 64 + 4 + kMoveVarWords * 4 + 4 + kGameRulesFieldCount * 4 + 4 + player_bytes);
    put_value<u32>(kDemoMagic);
    put_value<u32>(kDemoVersion);
    put_value<u32>(header_bytes);
    put_value<u32>(h.sim_version);
    put_value<u32>(h.tick_rate);
    put_value<u32>(h.start_tick);
    put_value<u64>(h.rng_seed);
    put_value<u64>(h.map_hash);
    put_value<u64>(h.move_vars_hash);
    put_value<u64>(h.items_hash);
    char name[64] = {};
    grim::str_copy(name, sizeof(name), h.map_name.view());
    put(name, sizeof(name));
    u32 words[kMoveVarWords > kGameRulesFieldCount ? kMoveVarWords : kGameRulesFieldCount];
    put_value<u32>(kMoveVarWords);
    struct_to_words(h.move_vars, words);
    put(words, kMoveVarWords * 4);
    put_value<u32>(kGameRulesFieldCount);
    struct_to_words(h.rules, words);
    put(words, kGameRulesFieldCount * 4);
    put_value<u32>(players);
    for (u32 i = 0; i < players; ++i) {
        put_value<u8>(h.players[i].slot);
        put_value<u8>(h.players[i].team);
        put_value<u8>(h.players[i].flags);
        put_name(h.players[i].name.view());
    }
    return flush();
}

void DemoWriter::put(const void* data, usize size) {
    if (!active_ || failed_) return;
    body_hash_.update(data, size);
    const u8* p = static_cast<const u8*>(data);
    while (size > 0) {
        if (staged_ == kStagingBytes && !flush()) return;
        const usize room = kStagingBytes - staged_;
        const usize n = size < room ? size : room;
        std::memcpy(staging_ + staged_, p, n);
        staged_ += n;
        p += n;
        size -= n;
    }
}

void DemoWriter::put_name(std::string_view name) {
    const usize n = name.size() < kDemoMaxNameLength ? name.size() : kDemoMaxNameLength;
    put_value<u8>(static_cast<u8>(n));
    put(name.data(), n);
}

bool DemoWriter::flush() {
    if (failed_) return false;
    if (staged_ == 0) return true;
    if (!sink_(staging_, staged_, user_)) {
        failed_ = true;
        grim::log_error("demo: write failed, recording stopped");
        return false;
    }
    bytes_ += staged_;
    staged_ = 0;
    return true;
}

void DemoWriter::tick(u32 tick) {
    put_value<u8>(static_cast<u8>(DemoOpType::Tick));
    put_value<u32>(tick);
}

void DemoWriter::cmd(u8 slot, const UserCmd& cmd) {
    u8 buf[1 + 1 + kUserCmdWireBytes];
    buf[0] = static_cast<u8>(DemoOpType::Cmd);
    buf[1] = slot;
    usercmd_serialize(cmd, buf + 2);
    put(buf, sizeof(buf));
}

void DemoWriter::add_player(u8 slot, u8 team, u8 flags, std::string_view name) {
    put_value<u8>(static_cast<u8>(DemoOpType::AddPlayer));
    put_value<u8>(slot);
    put_value<u8>(team);
    put_value<u8>(flags);
    put_name(name);
}

void DemoWriter::remove_player(u8 slot) {
    put_value<u8>(static_cast<u8>(DemoOpType::RemovePlayer));
    put_value<u8>(slot);
}

void DemoWriter::move_vars(const MoveVars& vars) {
    u32 words[kMoveVarWords];
    struct_to_words(vars, words);
    put_value<u8>(static_cast<u8>(DemoOpType::MoveVars));
    put_value<u32>(kMoveVarWords);
    put(words, sizeof(words));
}

void DemoWriter::rules(const GameRules& rules) {
    u32 words[kGameRulesFieldCount];
    struct_to_words(rules, words);
    put_value<u8>(static_cast<u8>(DemoOpType::Rules));
    put_value<u32>(kGameRulesFieldCount);
    put(words, sizeof(words));
}

void DemoWriter::cheats(u8 slot, u16 flags) {
    put_value<u8>(static_cast<u8>(DemoOpType::Cheats));
    put_value<u8>(slot);
    put_value<u16>(flags);
}

void DemoWriter::kill_player(u8 slot) {
    put_value<u8>(static_cast<u8>(DemoOpType::KillPlayer));
    put_value<u8>(slot);
}

void DemoWriter::fire_targets(std::string_view targetname) {
    const usize n = targetname.size() < kDemoMaxTargetLength ? targetname.size() : kDemoMaxTargetLength;
    if (n == 0) return;
    put_value<u8>(static_cast<u8>(DemoOpType::FireTargets));
    put_value<u8>(static_cast<u8>(n));
    put(targetname.data(), n);
}

void DemoWriter::player_action(u8 slot, u8 action, u16 arg) {
    put_value<u8>(static_cast<u8>(DemoOpType::PlayerAction));
    put_value<u8>(slot);
    put_value<u8>(action);
    put_value<u16>(arg);
}

void DemoWriter::set_pose(u8 slot, u8 parts, grim::Vec3 origin, grim::Angles angles) {
    const f32 values[6] = {origin.x, origin.y, origin.z, angles.pitch, angles.yaw, angles.roll};
    put_value<u8>(static_cast<u8>(DemoOpType::SetPose));
    put_value<u8>(slot);
    put_value<u8>(parts);
    for (const f32 v : values) put_value<u32>(std::bit_cast<u32>(v));
}

void DemoWriter::tick_end(u64 world_hash) {
    put_value<u8>(static_cast<u8>(DemoOpType::TickEnd));
    put_value<u64>(world_hash);
    ++ticks_;
}

void DemoWriter::tick_end_unhashed() {
    put_value<u8>(static_cast<u8>(DemoOpType::TickEndUnhashed));
    ++ticks_;
}

bool DemoWriter::finish(u64 final_hash) {
    if (!active_) return false;
    put_value<u8>(static_cast<u8>(DemoOpType::End));
    put_value<u32>(ticks_);
    put_value<u64>(final_hash);
    const u64 body = body_hash_.digest();  // covers everything up to here, the trailer counts included
    put_value<u64>(body);
    put_value<u32>(kDemoTrailerMagic);
    const bool ok = flush();
    active_ = false;
    return ok && !failed_;
}

// ---- Reader ----

bool DemoReader::fail(const char* fmt, ...) {
    char msg[160];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);
    error_ = grim::make_error(grim::ErrorCode::Corrupt, "demo: %s (at byte %zu)", msg, pos_);
    done_ = true;
    return false;
}

grim::Status DemoReader::open(grim::Span<const grim::u8> bytes) {
    bytes_ = bytes;
    pos_ = 0;
    header_ = DemoHeader{};
    error_ = grim::Status();
    body_hash_.reset(kDemoBodyHashSeed);
    trailer_ticks_ = 0;
    trailer_hash_ = 0;
    complete_ = false;
    done_ = false;

    const u8* p = bytes.data();
    const usize size = bytes.size();
    if (!p || size < 12) return grim::make_error(grim::ErrorCode::Corrupt, "demo: file too small (%zu bytes)", size);
    if (get_u32_le(p) != kDemoMagic) return grim::make_error(grim::ErrorCode::Corrupt, "demo: not a GDEM file");
    const u32 version = get_u32_le(p + 4);
    if (version < kDemoOldestVersion || version > kDemoVersion) {
        return grim::make_error(grim::ErrorCode::Unsupported, "demo: version %u, this build reads versions %u to %u",
                                version, kDemoOldestVersion, kDemoVersion);
    }
    const u32 header_bytes = get_u32_le(p + 8);
    const usize fixed = 56 + 64;
    if (header_bytes < fixed + 12 || header_bytes > size || header_bytes > kDemoMaxHeaderBytes) {
        return grim::make_error(grim::ErrorCode::Corrupt, "demo: header size %u invalid (file %zu bytes)", header_bytes,
                                size);
    }
    DemoHeader& h = header_;
    h.version = version;
    h.sim_version = get_u32_le(p + 12);
    h.tick_rate = get_u32_le(p + 16);
    h.start_tick = get_u32_le(p + 20);
    h.rng_seed = get_u64_le(p + 24);
    h.map_hash = get_u64_le(p + 32);
    h.move_vars_hash = get_u64_le(p + 40);
    h.items_hash = get_u64_le(p + 48);
    char name[65] = {};
    std::memcpy(name, p + 56, 64);
    for (int i = 0; i < 64 && name[i]; ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (c < 0x20 || c >= 0x7F) return grim::make_error(grim::ErrorCode::Corrupt, "demo: map name not printable");
    }
    h.map_name.assign(name);
    if (h.map_name.empty()) return grim::make_error(grim::ErrorCode::Corrupt, "demo: empty map name");
    if (h.tick_rate != static_cast<u32>(grim::kTickRate)) {
        return grim::make_error(grim::ErrorCode::Unsupported, "demo: tick rate %u, this build simulates %d Hz",
                                h.tick_rate, grim::kTickRate);
    }

    usize pos = fixed;
    auto need = [&](usize n) { return pos <= header_bytes && n <= header_bytes - pos; };
    if (!need(4)) return grim::make_error(grim::ErrorCode::Corrupt, "demo: header truncated (movevars)");
    const u32 mv_count = get_u32_le(p + pos);
    pos += 4;
    if (mv_count != kMoveVarWords || !need(mv_count * 4ull)) {
        return grim::make_error(grim::ErrorCode::Unsupported, "demo: %u movement variables, this build has %u",
                                mv_count, kMoveVarWords);
    }
    u32 words[kMoveVarWords > kGameRulesFieldCount ? kMoveVarWords : kGameRulesFieldCount];
    for (u32 i = 0; i < mv_count; ++i) words[i] = get_u32_le(p + pos + i * 4);
    words_to_struct(words, h.move_vars);
    pos += mv_count * 4;
    if (!need(4)) return grim::make_error(grim::ErrorCode::Corrupt, "demo: header truncated (rules)");
    const u32 rules_count = get_u32_le(p + pos);
    pos += 4;
    if (!rules_count_ok(rules_count) || !need(rules_count * 4ull)) {
        return grim::make_error(grim::ErrorCode::Unsupported, "demo: %u rule fields, this build has %u", rules_count,
                                kGameRulesFieldCount);
    }
    for (u32 i = 0; i < rules_count; ++i) words[i] = get_u32_le(p + pos + i * 4);
    words_to_rules(words, rules_count, h.rules);
    pos += rules_count * 4;
    if (!need(4)) return grim::make_error(grim::ErrorCode::Corrupt, "demo: header truncated (players)");
    h.player_count = get_u32_le(p + pos);
    pos += 4;
    if (h.player_count > kMaxPlayers) {
        return grim::make_error(grim::ErrorCode::Corrupt, "demo: %u players (max %u)", h.player_count, kMaxPlayers);
    }
    for (u32 i = 0; i < h.player_count; ++i) {
        if (!need(4)) return grim::make_error(grim::ErrorCode::Corrupt, "demo: header truncated (player %u)", i);
        DemoPlayerInfo& pl = h.players[i];
        pl.slot = p[pos];
        pl.team = p[pos + 1];
        pl.flags = p[pos + 2];
        const u8 len = p[pos + 3];
        pos += 4;
        if (pl.slot >= kMaxPlayers || pl.team >= kTeamCount || len > kDemoMaxNameLength || !need(len)) {
            return grim::make_error(grim::ErrorCode::Corrupt, "demo: player %u invalid (slot %u team %u name %u)", i,
                                    pl.slot, pl.team, len);
        }
        for (u32 j = 0; j < i; ++j) {
            if (h.players[j].slot == pl.slot)
                return grim::make_error(grim::ErrorCode::Corrupt, "demo: duplicate slot %u", pl.slot);
        }
        pl.name.assign(std::string_view(reinterpret_cast<const char*>(p + pos), len));
        pos += len;
    }
    if (pos != header_bytes) {
        return grim::make_error(grim::ErrorCode::Corrupt, "demo: header size mismatch (%zu parsed, %u declared)", pos,
                                header_bytes);
    }
    // The header (including the 12 bytes of magic/version/size) is part of the body hash.
    body_hash_.update(p, header_bytes);
    pos_ = header_bytes;
    return {};
}

bool DemoReader::next(DemoOp* op) {
    if (done_) return false;
    *op = DemoOp{};
    const u8* p = bytes_.data();
    const usize size = bytes_.size();
    if (pos_ >= size) {
        done_ = true;  // truncated demo: no trailer, but every complete op was delivered
        return false;
    }
    const usize start = pos_;
    auto need = [&](usize n) { return n <= size - pos_; };
    const u8 code = p[pos_++];
    switch (static_cast<DemoOpType>(code)) {
        case DemoOpType::Tick:
            if (!need(4)) return fail("truncated tick op");
            op->type = DemoOpType::Tick;
            op->tick = get_u32_le(p + pos_);
            pos_ += 4;
            break;
        case DemoOpType::Cmd:
            if (!need(1 + kUserCmdWireBytes)) return fail("truncated cmd op");
            op->type = DemoOpType::Cmd;
            op->slot = p[pos_];
            if (op->slot >= kMaxPlayers) return fail("cmd for slot %u", op->slot);
            op->cmd = usercmd_deserialize(p + pos_ + 1);
            pos_ += 1 + kUserCmdWireBytes;
            break;
        case DemoOpType::AddPlayer: {
            if (!need(4)) return fail("truncated add-player op");
            op->type = DemoOpType::AddPlayer;
            op->slot = p[pos_];
            op->team = p[pos_ + 1];
            op->flags = p[pos_ + 2];
            const u8 len = p[pos_ + 3];
            pos_ += 4;
            if (op->slot >= kMaxPlayers || op->team >= kTeamCount || len > kDemoMaxNameLength || !need(len)) {
                return fail("add-player slot %u team %u name %u invalid", op->slot, op->team, len);
            }
            op->name.assign(std::string_view(reinterpret_cast<const char*>(p + pos_), len));
            pos_ += len;
            break;
        }
        case DemoOpType::RemovePlayer:
            if (!need(1)) return fail("truncated remove-player op");
            op->type = DemoOpType::RemovePlayer;
            op->slot = p[pos_++];
            if (op->slot >= kMaxPlayers) return fail("remove-player slot %u", op->slot);
            break;
        case DemoOpType::MoveVars: {
            if (!need(4)) return fail("truncated movevars op");
            const u32 count = get_u32_le(p + pos_);
            pos_ += 4;
            if (count != kMoveVarWords || !need(count * 4ull)) return fail("movevars count %u", count);
            u32 words[kMoveVarWords];
            for (u32 i = 0; i < count; ++i) words[i] = get_u32_le(p + pos_ + i * 4);
            words_to_struct(words, op->move_vars);
            pos_ += count * 4;
            op->type = DemoOpType::MoveVars;
            break;
        }
        case DemoOpType::Rules: {
            if (!need(4)) return fail("truncated rules op");
            const u32 count = get_u32_le(p + pos_);
            pos_ += 4;
            if (!rules_count_ok(count) || !need(count * 4ull)) return fail("rules count %u", count);
            u32 words[kGameRulesFieldCount];
            for (u32 i = 0; i < count; ++i) words[i] = get_u32_le(p + pos_ + i * 4);
            words_to_rules(words, count, op->rules);
            pos_ += count * 4;
            op->type = DemoOpType::Rules;
            break;
        }
        case DemoOpType::TickEnd:
            if (!need(8)) return fail("truncated tick-end op");
            op->type = DemoOpType::TickEnd;
            op->hash = get_u64_le(p + pos_);
            pos_ += 8;
            break;
        case DemoOpType::TickEndUnhashed: op->type = DemoOpType::TickEndUnhashed; break;
        case DemoOpType::End: {
            if (!need(4 + 8 + 8 + 4)) return fail("truncated trailer");
            body_hash_.update(p + start, 1 + 4 + 8);  // opcode, tick_count, final_hash
            const u64 body = body_hash_.digest();
            op->type = DemoOpType::End;
            op->tick_count = get_u32_le(p + pos_);
            op->hash = get_u64_le(p + pos_ + 4);
            const u64 recorded_body = get_u64_le(p + pos_ + 12);
            const u32 magic = get_u32_le(p + pos_ + 20);
            pos_ += 24;
            if (magic != kDemoTrailerMagic) return fail("bad trailer magic");
            if (recorded_body != body) return fail("body checksum mismatch (file damaged)");
            trailer_ticks_ = op->tick_count;
            trailer_hash_ = op->hash;
            complete_ = true;
            done_ = true;
            return true;
        }
        default: {
            bool handled = false;
            if (!next_console_op(static_cast<DemoOpType>(code), op, &handled)) {
                return handled ? false : fail("unknown op 0x%02x", code);
            }
            break;
        }
    }
    body_hash_.update(p + start, pos_ - start);
    return true;
}

bool DemoReader::next_console_op(DemoOpType type, DemoOp* op, bool* handled) {
    const u8* p = bytes_.data();
    const usize size = bytes_.size();
    auto need = [&](usize n) { return n <= size - pos_; };
    *handled = true;
    switch (type) {
        case DemoOpType::Cheats:
            if (!need(3)) return fail("truncated cheats op");
            op->type = DemoOpType::Cheats;
            op->slot = p[pos_];
            op->cheats = get_u16_le(p + pos_ + 1);
            pos_ += 3;
            if (op->slot >= kMaxPlayers) return fail("cheats slot %u", op->slot);
            break;
        case DemoOpType::KillPlayer:
            if (!need(1)) return fail("truncated kill op");
            op->type = DemoOpType::KillPlayer;
            op->slot = p[pos_++];
            if (op->slot >= kMaxPlayers) return fail("kill slot %u", op->slot);
            break;
        case DemoOpType::FireTargets: {
            if (!need(1)) return fail("truncated fire op");
            const u8 len = p[pos_++];
            if (len == 0 || len > kDemoMaxTargetLength || !need(len)) return fail("fire name length %u", len);
            for (u32 i = 0; i < len; ++i) {
                if (p[pos_ + i] < 0x20 || p[pos_ + i] >= 0x7F) return fail("fire name not printable");
            }
            op->type = DemoOpType::FireTargets;
            op->name.assign(std::string_view(reinterpret_cast<const char*>(p + pos_), len));
            pos_ += len;
            break;
        }
        case DemoOpType::PlayerAction:
            if (!need(4)) return fail("truncated player-action op");
            op->type = DemoOpType::PlayerAction;
            op->slot = p[pos_];
            op->action = p[pos_ + 1];
            op->arg = get_u16_le(p + pos_ + 2);
            pos_ += 4;
            if (op->slot >= kMaxPlayers) return fail("player-action slot %u", op->slot);
            if (op->action == 0 || op->action >= static_cast<u8>(PlayerAction::Count)) {
                return fail("player action %u", op->action);
            }
            break;
        case DemoOpType::SetPose: {
            if (!need(2 + 6 * 4)) return fail("truncated set-pose op");
            op->type = DemoOpType::SetPose;
            op->slot = p[pos_];
            op->pose_parts = p[pos_ + 1];
            f32 v[6];
            for (u32 i = 0; i < 6; ++i) v[i] = std::bit_cast<f32>(get_u32_le(p + pos_ + 2 + i * 4));
            pos_ += 2 + 6 * 4;
            if (op->slot >= kMaxPlayers) return fail("set-pose slot %u", op->slot);
            if (op->pose_parts == 0 || (op->pose_parts & ~kPoseAll) != 0)
                return fail("set-pose parts %u", op->pose_parts);
            for (const f32 x : v) {
                if (!std::isfinite(x)) return fail("set-pose value not finite");
            }
            op->origin = grim::Vec3(v[0], v[1], v[2]);
            op->angles = grim::Angles(v[3], v[4], v[5]);
            break;
        }
        default: *handled = false; return false;
    }
    return true;
}

}  // namespace game

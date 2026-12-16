// Fuzz target: GDEM command-stream demos (game/shared/demo.h): DemoReader
// on hostile files, and DemoWriter -> DemoReader round trips.
//
// Input, two forms by the first byte:
//   bit 7 clear  the rest is a .gdem file read with DemoReader::open/next
//                (bit 0 set: when the file ends like a trailer -- End opcode
//                25 bytes before the end, 'MEDG' last -- its body hash is
//                recomputed first, so mutations get past the checksum);
//   bit 7 set    the rest describes a header and a list of ops (bytes picked
//                into valid values; optionally one invalid op at the end),
//                plus a truncation length and a byte flip. The demo is
//                written with DemoWriter into memory and read back.
// Checks: an opened header is valid (version, tick rate, printable map name,
// players: count, slots unique and in range, teams, name lengths); every op
// next() returns is valid for its type; complete() only after End, with the
// trailer accessors matching it; the reader stays done once next() returned
// false; a file that reads must survive a rewrite (DemoWriter with the same
// header and ops) and read back to the same header and ops. Round trips:
// header and every op come back bit-exact (MoveVars/GameRules bits,
// UserCmds, names cut as documented), the trailer carries the tick count and
// final hash; an invalid op stops the reader with an error exactly there; a
// cut at a fuzzed length delivers exactly the ops that end before the cut,
// with an error iff the cut is inside an op and complete() only for the
// whole file; a flipped byte never crashes the reader.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/bit_equal.h"
#include "engine/core/hash.h"
#include "game/shared/demo.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using game_fuzz::check;

constexpr u32 kMaxOps = 1024;

// Large state lives in statics (reset for every input).
DemoWriter g_writer;
std::vector<u8> g_file;
DemoOp g_ops[kMaxOps + 2];
usize g_header_end = 0;       // file size after the header (DemoWriter::begin flushes it)
usize g_op_end[kMaxOps + 2];  // file size after each written op
DemoOp g_read[kMaxOps + 2];
DemoHeader g_header;
DemoHeader g_header2;

bool sink(const void* data, usize size, void* user) {
    auto* out = static_cast<std::vector<u8>*>(user);
    const auto* p = static_cast<const u8*>(data);
    out->insert(out->end(), p, p + size);
    return true;
}

bool slot_op(DemoOpType t) {
    return t == DemoOpType::Cmd || t == DemoOpType::AddPlayer || t == DemoOpType::RemovePlayer ||
           t == DemoOpType::Cheats || t == DemoOpType::KillPlayer;
}

void check_header(const DemoHeader& h) {
    check(h.version == kDemoVersion && h.tick_rate == static_cast<u32>(grim::kTickRate));
    check(!h.map_name.empty() && game_fuzz::printable(h.map_name.view()));
    check(h.player_count <= kMaxPlayers);
    for (u32 i = 0; i < h.player_count; ++i) {
        const DemoPlayerInfo& p = h.players[i];
        check(p.slot < kMaxPlayers && p.team < kTeamCount && p.name.size() <= kDemoMaxNameLength);
        for (u32 j = 0; j < i; ++j) check(h.players[j].slot != p.slot);
    }
}

void check_op(const DemoOp& op) {
    check(op.type != DemoOpType::None);
    if (slot_op(op.type)) check(op.slot < kMaxPlayers);
    if (op.type == DemoOpType::AddPlayer) check(op.team < kTeamCount && op.name.size() <= kDemoMaxNameLength);
    if (op.type == DemoOpType::FireTargets) {
        check(!op.name.empty() && op.name.size() <= kDemoMaxTargetLength && game_fuzz::printable(op.name.view()));
    }
}

bool headers_equal(const DemoHeader& a, const DemoHeader& b) {
    if (a.version != b.version || a.sim_version != b.sim_version || a.tick_rate != b.tick_rate ||
        a.start_tick != b.start_tick || a.rng_seed != b.rng_seed || a.map_checksum != b.map_checksum ||
        a.move_vars_hash != b.move_vars_hash || a.items_hash != b.items_hash || a.map_name != b.map_name ||
        !move_vars_equal(a.move_vars, b.move_vars) || !game_fuzz::rules_bits_equal(a.rules, b.rules) ||
        a.player_count != b.player_count) {
        return false;
    }
    for (u32 i = 0; i < a.player_count; ++i) {
        const DemoPlayerInfo& p = a.players[i];
        const DemoPlayerInfo& q = b.players[i];
        if (p.slot != q.slot || p.team != q.team || p.flags != q.flags || p.name != q.name) return false;
    }
    return true;
}

bool ops_equal(const DemoOp& a, const DemoOp& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case DemoOpType::Tick: return a.tick == b.tick;
        case DemoOpType::Cmd: return a.slot == b.slot && std::memcmp(&a.cmd, &b.cmd, sizeof(UserCmd)) == 0;
        case DemoOpType::AddPlayer:
            return a.slot == b.slot && a.team == b.team && a.flags == b.flags && a.name == b.name;
        case DemoOpType::RemovePlayer:
        case DemoOpType::KillPlayer: return a.slot == b.slot;
        case DemoOpType::MoveVars: return move_vars_equal(a.move_vars, b.move_vars);
        case DemoOpType::Rules: return game_fuzz::rules_bits_equal(a.rules, b.rules);
        case DemoOpType::Cheats: return a.slot == b.slot && a.cheats == b.cheats;
        case DemoOpType::TickEnd: return a.hash == b.hash;
        case DemoOpType::FireTargets: return a.name == b.name;
        case DemoOpType::PlayerAction: return a.slot == b.slot && a.action == b.action && a.arg == b.arg;
        case DemoOpType::SetPose:
            return a.slot == b.slot && a.pose_parts == b.pose_parts && grim::bit_equal(a.origin, b.origin) &&
                   grim::bit_equal(a.angles, b.angles);
        case DemoOpType::End: return a.tick_count == b.tick_count && a.hash == b.hash;
        case DemoOpType::None: return true;
    }
    return false;
}

void write_op(DemoWriter& w, const DemoOp& op) {
    switch (op.type) {
        case DemoOpType::Tick: w.tick(op.tick); break;
        case DemoOpType::Cmd: w.cmd(op.slot, op.cmd); break;
        case DemoOpType::AddPlayer: w.add_player(op.slot, op.team, op.flags, op.name.view()); break;
        case DemoOpType::RemovePlayer: w.remove_player(op.slot); break;
        case DemoOpType::MoveVars: w.move_vars(op.move_vars); break;
        case DemoOpType::Rules: w.rules(op.rules); break;
        case DemoOpType::Cheats: w.cheats(op.slot, op.cheats); break;
        case DemoOpType::TickEnd: w.tick_end(op.hash); break;
        case DemoOpType::KillPlayer: w.kill_player(op.slot); break;
        case DemoOpType::FireTargets: w.fire_targets(op.name.view()); break;
        case DemoOpType::PlayerAction: w.player_action(op.slot, op.action, op.arg); break;
        case DemoOpType::SetPose: w.set_pose(op.slot, op.pose_parts, op.origin, op.angles); break;
        case DemoOpType::End:
        case DemoOpType::None: break;
    }
}

struct ReadResult {
    bool opened = false;
    u32 count = 0;  // ops delivered (into `ops`)
    bool error = false;
    bool complete = false;
};

// Reads a whole demo with the invariants every reader result must satisfy.
ReadResult read_demo(std::span<const u8> bytes, DemoHeader* header, DemoOp* ops, u32 capacity) {
    ReadResult rr;
    DemoReader reader;
    const grim::Status st = reader.open(bytes);
    if (!st.ok()) return rr;
    rr.opened = true;
    check_header(reader.header());
    if (header) *header = reader.header();
    DemoOp op;
    u32 delivered = 0;
    while (reader.next(&op)) {
        check_op(op);
        ++delivered;
        check(delivered <= bytes.size());  // every op consumes at least one byte
        check(reader.complete() == (op.type == DemoOpType::End));
        if (op.type == DemoOpType::End) {
            check(reader.trailer_tick_count() == op.tick_count && reader.trailer_final_hash() == op.hash);
        }
        if (rr.count < capacity) ops[rr.count++] = op;
    }
    check(!reader.next(&op));  // done stays done
    rr.error = !reader.error().ok();
    rr.complete = reader.complete();
    check(!(rr.error && rr.complete));
    if (!rr.complete) check(reader.trailer_tick_count() == 0 && reader.trailer_final_hash() == 0);
    return rr;
}

// Writes header + ops (+ End when `finish`) into g_file, flushing after the
// header and after every op to record where each one ends.
void write_demo(const DemoHeader& h, const DemoOp* ops, u32 count, bool finish, u64 final_hash) {
    g_file.clear();
    g_writer.reset();
    check(g_writer.begin(h, &sink, &g_file));
    g_header_end = g_file.size();
    for (u32 i = 0; i < count; ++i) {
        write_op(g_writer, ops[i]);
        check(g_writer.flush());
        g_op_end[i] = g_file.size();
    }
    if (finish) {
        check(g_writer.finish(final_hash));
        check(!g_writer.active());
    }
    check(!g_writer.failed() && g_writer.bytes_written() == g_file.size());
}

// A file that reads must survive a rewrite: same header, same ops.
void check_rewrite(const DemoHeader& h, const DemoOp* ops, const ReadResult& rr) {
    u32 body = rr.count;
    const bool had_end = rr.complete;
    if (had_end) --body;  // End is written by finish()
    u32 tick_ends = 0;
    for (u32 i = 0; i < body; ++i) tick_ends += ops[i].type == DemoOpType::TickEnd ? 1u : 0u;
    const u64 final_hash = had_end ? ops[body].hash : 0;
    write_demo(h, ops, body, true, final_hash);
    check(g_writer.ticks_written() == tick_ends);
    const std::vector<u8> exact(g_file.begin(), g_file.end());
    const ReadResult again = read_demo(exact, &g_header2, g_read, kMaxOps + 2);
    check(again.opened && again.complete && !again.error && again.count == body + 1);
    check(headers_equal(h, g_header2));
    for (u32 i = 0; i < body; ++i) check(ops_equal(ops[i], g_read[i]));
    check(g_read[body].type == DemoOpType::End && g_read[body].tick_count == tick_ends &&
          g_read[body].hash == final_hash);
}

// ---- Raw files ---------------------------------------------------------------------------------------------

void fix_body_hash(std::vector<u8>& f) {
    const usize n = f.size();
    if (n < 25 + 12) return;
    if (f[n - 25] != static_cast<u8>(DemoOpType::End)) return;
    u32 magic = 0;
    std::memcpy(&magic, f.data() + n - 4, 4);
    if (magic != kDemoTrailerMagic) return;
    grim::Hasher64 h(kDemoBodyHashSeed);
    h.update(f.data(), n - 12);
    const u64 digest = h.digest();
    for (u32 i = 0; i < 8; ++i) f[n - 12 + i] = static_cast<u8>(digest >> (8 * i));
}

void raw_file(u8 form, const u8* data, usize size) {
    std::vector<u8> file(data, data + size);  // exact size: ASan sees reads past the end
    if ((form & 1u) != 0) fix_body_hash(file);
    const ReadResult rr = read_demo(file, &g_header, g_read, kMaxOps + 2);
    if (!rr.opened || rr.count > kMaxOps) return;
    // g_read is reused by the rewrite: keep a copy of the ops.
    std::memcpy(static_cast<void*>(g_ops), g_read, sizeof(DemoOp) * rr.count);
    check_rewrite(g_header, g_ops, rr);
}

// ---- Generated demos ---------------------------------------------------------------------------------------------

// Fuzz bytes -> printable text of 0..max characters.
std::string printable_text(grim_fuzz::Reader& in, usize max) {
    std::string s(in.chunk8().substr(0, max));
    for (char& c : s) c = static_cast<char>(0x20 + static_cast<u8>(c) % 95u);
    return s;
}

// Fills g_header from the input: any versions, seeds and hashes, a printable
// map name, MoveVars and GameRules edits, and players with unique slots.
void generate_header(grim_fuzz::Reader& in) {
    DemoHeader& h = g_header;
    h = DemoHeader{};
    h.sim_version = in.u32();
    h.start_tick = in.u32();
    h.rng_seed = in.u64();
    h.map_checksum = in.u64();
    h.move_vars_hash = in.u64();
    h.items_hash = in.u64();
    h.map_name.assign(printable_text(in, 63));
    if (h.map_name.empty()) h.map_name.assign("m");
    game_fuzz::edit_move_vars(in, h.move_vars);
    game_fuzz::edit_rules(in, h.rules);
    const u32 players = in.u8() % (kMaxPlayers + 1);
    for (u32 i = 0; i < players; ++i) {
        DemoPlayerInfo p;
        p.slot = static_cast<u8>(in.u8() % kMaxPlayers);
        p.team = static_cast<u8>(in.u8() % kTeamCount);
        p.flags = in.u8();
        p.name.assign(in.chunk8());  // any bytes; FixedString<32> keeps 31
        bool dup = false;
        for (u32 j = 0; j < h.player_count; ++j) dup = dup || h.players[j].slot == p.slot;
        if (!dup) h.players[h.player_count++] = p;
    }
}

// One op the reader must reject; `v` picks which kind.
DemoOp invalid_op(u8 v) {
    DemoOp op;
    switch (v % 3u) {
        case 0:
            op.type = DemoOpType::Cmd;
            op.slot = static_cast<u8>(kMaxPlayers + v % (256u - kMaxPlayers));
            break;
        case 1:
            op.type = DemoOpType::AddPlayer;
            op.team = static_cast<u8>(kTeamCount + v % (256u - kTeamCount));
            break;
        default:
            op.type = DemoOpType::FireTargets;
            op.name.assign(std::string_view("bad\x01name", 8));
            break;
    }
    return op;
}

// The ops of a generated demo (in g_ops).
struct GeneratedOps {
    u32 count = 0;
    bool invalid = false;  // the last op is one the reader must reject
    u32 tick_ends = 0;     // TickEnd ops among them
};

// Fills g_ops from the rest of the input, one op per kind byte.
GeneratedOps generate_ops(grim_fuzz::Reader& in) {
    // Ops (valid, except optionally one invalid op that ends the list).
    u32 count = 0;
    bool invalid = false;
    u32 tick_ends = 0;
    while (!in.empty() && count < kMaxOps && !invalid) {
        DemoOp op;
        const u8 kind = in.u8();
        switch (kind % 12u) {
            case 0:
                op.type = DemoOpType::Tick;
                op.tick = in.u32();
                break;
            case 1:
                op.type = DemoOpType::Cmd;
                op.slot = static_cast<u8>(in.u8() % kMaxPlayers);
                op.cmd = game_fuzz::read_cmd(in);
                break;
            case 2:
                op.type = DemoOpType::AddPlayer;
                op.slot = static_cast<u8>(in.u8() % kMaxPlayers);
                op.team = static_cast<u8>(in.u8() % kTeamCount);
                op.flags = in.u8();
                op.name.assign(in.chunk8().substr(0, kDemoMaxNameLength));  // the writer cuts at 31
                break;
            case 3:
                op.type = DemoOpType::RemovePlayer;
                op.slot = static_cast<u8>(in.u8() % kMaxPlayers);
                break;
            case 4:
                op.type = DemoOpType::MoveVars;
                game_fuzz::edit_move_vars(in, op.move_vars);
                break;
            case 5:
                op.type = DemoOpType::Rules;
                game_fuzz::edit_rules(in, op.rules);
                break;
            case 6:
                op.type = DemoOpType::Cheats;
                op.slot = static_cast<u8>(in.u8() % kMaxPlayers);
                op.cheats = in.u16();
                break;
            case 7:
                op.type = DemoOpType::TickEnd;
                op.hash = in.u64();
                ++tick_ends;
                break;
            case 8:
                op.type = DemoOpType::KillPlayer;
                op.slot = static_cast<u8>(in.u8() % kMaxPlayers);
                break;
            case 9:
                op.type = DemoOpType::FireTargets;
                op.name.assign(printable_text(in, kDemoMaxTargetLength));
                if (op.name.empty()) continue;  // the writer ignores empty names
                break;
            case 10: {
                op.type = DemoOpType::SetPose;
                op.slot = static_cast<u8>(in.u8() % kMaxPlayers);
                op.pose_parts = static_cast<u8>(1u + in.u8() % kPoseAll);
                f32 v[6];
                for (f32& x : v) {
                    x = in.f32();
                    if (!std::isfinite(x)) x = 0.0f;  // the reader rejects non-finite values (invalid_op territory)
                }
                op.origin = grim::Vec3(v[0], v[1], v[2]);
                op.angles = grim::Angles(v[3], v[4], v[5]);
                break;
            }
            default:
                // One op the reader must reject.
                invalid = true;
                op = invalid_op(in.u8());
                break;
        }
        g_ops[count++] = op;
    }
    return GeneratedOps{count, invalid, tick_ends};
}

// A cut file: the ops that end before the cut, an error iff the cut is inside an op.
// `full` is the complete file of `count` ops that write_demo just wrote.
void check_cut_file(const std::vector<u8>& full, u32 cut, u32 count) {
    const usize size = full.size();
    const usize len = cut % (size + 1);
    const std::vector<u8> part(full.begin(), full.begin() + static_cast<std::ptrdiff_t>(len));
    const ReadResult pr = read_demo(part, nullptr, g_read, kMaxOps + 2);
    const usize header_size = g_header_end;
    if (len < header_size) {
        check(!pr.opened);
    } else {
        check(pr.opened);
        u32 whole = 0;
        bool boundary = len == header_size;
        for (u32 i = 0; i < count; ++i) {
            if (g_op_end[i] <= len) ++whole;
            boundary = boundary || g_op_end[i] == len;
        }
        if (len == size) {
            check(pr.complete && pr.count == count + 1);
        } else {
            check(!pr.complete && pr.count == whole && pr.error == !boundary);
            for (u32 i = 0; i < whole; ++i) check(ops_equal(g_ops[i], g_read[i]));
        }
    }
}

// A flipped byte: anything but a crash (a flip can even make another valid demo).
void check_flipped_byte(const std::vector<u8>& full, u32 flip_at, u8 flip) {
    if (!full.empty()) {
        std::vector<u8> bad(full);
        bad[flip_at % bad.size()] = static_cast<u8>(bad[flip_at % bad.size()] ^ flip);
        (void)read_demo(bad, nullptr, g_read, kMaxOps + 2);
    }
}

void generated(grim_fuzz::Reader& in) {
    generate_header(in);
    const DemoHeader& h = g_header;
    const u64 final_hash = in.u64();
    const u32 cut = in.u32();
    const u32 flip_at = in.u32();
    const u8 flip = static_cast<u8>(in.u8() | 1u);
    const GeneratedOps ops = generate_ops(in);

    write_demo(h, g_ops, ops.count, true, final_hash);
    check(g_writer.ticks_written() == ops.tick_ends);
    const std::vector<u8> full(g_file.begin(), g_file.end());
    const ReadResult rr = read_demo(full, &g_header2, g_read, kMaxOps + 2);
    check(rr.opened && headers_equal(h, g_header2));
    if (ops.invalid) {
        // Everything before the invalid op, then an error.
        check(rr.error && !rr.complete && rr.count == ops.count - 1);
        for (u32 i = 0; i + 1 < ops.count; ++i) check(ops_equal(g_ops[i], g_read[i]));
        return;
    }
    check(!rr.error && rr.complete && rr.count == ops.count + 1);
    for (u32 i = 0; i < ops.count; ++i) check(ops_equal(g_ops[i], g_read[i]));
    check(g_read[ops.count].type == DemoOpType::End && g_read[ops.count].tick_count == ops.tick_ends &&
          g_read[ops.count].hash == final_hash);

    check_cut_file(full, cut, ops.count);
    check_flipped_byte(full, flip_at, flip);
}

// ---- Seeds --------------------------------------------------------------------------------------------------------

// The generated form (generate_ops): a short demo with one of each op, then the same with an invalid op.
void write_generated_seeds(const char* dir, const UserCmd& c) {
    game_fuzz::SeedBytes b;
    b.u8(0x80);
    b.u32(kGameSimVersion);
    b.u32(0);
    b.u64(1);
    b.u64(2);
    b.u64(3);
    b.u64(4);
    b.chunk8("ashford_gb");
    b.u8(1);  // one MoveVars edit
    b.u8(2);
    b.f32(300.0f);
    b.u8(0);
    b.u8(1);  // one player
    b.u8(3);
    b.u8(1);
    b.u8(0);
    b.chunk8("player");
    b.u64(0xFEEDu);  // final hash
    b.u32(1000);     // cut
    b.u32(77);       // flip position
    b.u8(0x10);
    b.u8(0);  // tick
    b.u32(1);
    b.u8(1);  // cmd
    b.u8(3);
    b.cmd(c);
    b.u8(2);  // add player
    b.u8(4);
    b.u8(2);
    b.u8(1);
    b.chunk8("bot");
    b.u8(3);  // remove
    b.u8(4);
    b.u8(4);  // movevars
    b.u8(1);
    b.u8(0);
    b.f32(1.5f);
    b.u8(5);  // rules
    b.u8(0);
    b.u8(6);  // cheats
    b.u8(3);
    b.u16(1);
    b.u8(9);  // fire
    b.chunk8("door_1");
    b.u8(8);  // kill
    b.u8(3);
    b.u8(10);  // setpos / setang
    b.u8(3);
    b.u8(2);
    for (const f32 v : {64.0f, -32.0f, 40.0f, 10.0f, 90.0f, 0.0f}) b.f32(v);
    b.u8(7);  // tick end
    b.u64(0x77);
    game_fuzz::write_seed(dir, "gen_all_ops", b);
    b.u8(11);  // + an invalid op
    b.u8(0);
    game_fuzz::write_seed(dir, "gen_invalid_op", b);
}

void write_seeds(const char* dir) {
    DemoHeader h;
    h.start_tick = 0;
    h.rng_seed = 0x1234;
    h.map_checksum = 0xABCDEF0123456789ull;
    h.move_vars_hash = move_vars_hash(h.move_vars);
    h.map_name.assign("ashford_gb");
    h.player_count = 2;
    h.players[0].slot = 0;
    h.players[0].team = 1;
    h.players[0].name.assign("player");
    h.players[1].slot = 5;
    h.players[1].team = 2;
    h.players[1].flags = kDemoPlayerBot;
    h.players[1].name.assign("bot_5");
    u32 n = 0;
    UserCmd c;
    c.interp_ticks = 2;
    for (u32 t = 1; t <= 12; ++t) {
        DemoOp& tick = g_ops[n++];
        tick = DemoOp{};
        tick.type = DemoOpType::Tick;
        tick.tick = t;
        if (t == 3) {
            DemoOp& add = g_ops[n++];
            add = DemoOp{};
            add.type = DemoOpType::AddPlayer;
            add.slot = 7;
            add.team = 1;
            add.name.assign("late joiner");
        }
        if (t == 5) {
            DemoOp& mv = g_ops[n++];
            mv = DemoOp{};
            mv.type = DemoOpType::MoveVars;
            mv.move_vars.gravity = 600.0f;
            DemoOp& rules = g_ops[n++];
            rules = DemoOp{};
            rules.type = DemoOpType::Rules;
            rules.rules.cheats = 1;
            DemoOp& cheats = g_ops[n++];
            cheats = DemoOp{};
            cheats.type = DemoOpType::Cheats;
            cheats.slot = 0;
            cheats.cheats = 3;
        }
        if (t == 8) {
            DemoOp& fire = g_ops[n++];
            fire = DemoOp{};
            fire.type = DemoOpType::FireTargets;
            fire.name.assign("door_1");
            DemoOp& kill = g_ops[n++];
            kill = DemoOp{};
            kill.type = DemoOpType::KillPlayer;
            kill.slot = 5;
        }
        if (t == 9) {
            DemoOp& pose = g_ops[n++];
            pose = DemoOp{};
            pose.type = DemoOpType::SetPose;
            pose.slot = 0;
            pose.pose_parts = kPoseAll;
            pose.origin = grim::Vec3(100.0f, -50.0f, 40.0f);
            pose.angles = grim::Angles(-15.0f, 45.0f, 0.0f);
        }
        if (t == 10) {
            DemoOp& rm = g_ops[n++];
            rm = DemoOp{};
            rm.type = DemoOpType::RemovePlayer;
            rm.slot = 7;
        }
        for (const u8 slot : {u8{0}, u8{5}}) {
            ++c.command_number;
            c.tick = t;
            usercmd_set_angles(c, grim::Angles(static_cast<f32>(t), static_cast<f32>(slot) * 30.0f, 0.0f));
            c.forward = static_cast<i8>(t % 2 ? 127 : 0);
            c.buttons = static_cast<u16>(t == 6 ? static_cast<u32>(kButtonCast) : 0u);
            DemoOp& cmd = g_ops[n++];
            cmd = DemoOp{};
            cmd.type = DemoOpType::Cmd;
            cmd.slot = slot;
            cmd.cmd = c;
        }
        DemoOp& end = g_ops[n++];
        end = DemoOp{};
        end.type = DemoOpType::TickEnd;
        end.hash = 0x9E3779B97F4A7C15ull * t;
    }
    write_demo(h, g_ops, n, true, 0x5555AAAA5555AAAAull);
    std::vector<u8> seed;
    seed.push_back(0x00);
    seed.insert(seed.end(), g_file.begin(), g_file.end());
    game_fuzz::write_seed(dir, "complete.gdem", seed.data(), seed.size());
    seed[0] = 0x01;  // with the body hash fix-up
    game_fuzz::write_seed(dir, "complete_fixup.gdem", seed.data(), seed.size());
    write_demo(h, g_ops, n / 2, false, 0);
    seed.assign(1, 0x00);
    seed.insert(seed.end(), g_file.begin(), g_file.end());
    game_fuzz::write_seed(dir, "truncated.gdem", seed.data(), seed.size());

    write_generated_seeds(dir, c);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    if (const char* dir = game_fuzz::seed_dir()) {
        write_seeds(dir);
        game_fuzz::seeds_written();
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    const u8 form = data[0];
    if ((form & 0x80u) == 0) {
        raw_file(form, data + 1, size - 1);
    } else {
        grim_fuzz::Reader in(data + 1, size - 1);
        generated(in);
    }
    return 0;
}

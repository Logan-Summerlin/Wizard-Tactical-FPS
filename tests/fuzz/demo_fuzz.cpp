// Fuzz target: GDEM command-stream demos (game/shared/demo.h). Input: a form byte, then either the bytes of a hostile
// demo file (form & 1: its body hash is fixed up, so mutated files get past the trailer), or (form & 0x80) a header and
// ops for DemoWriter whose file is read back, cut short and damaged.
#include "game/shared/demo.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/hash.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

using Bytes = std::vector<u8>;

constexpr u32 kMaxOps = 1024;

bool append_bytes(const void* data, usize size, void* user) {
    const auto* p = static_cast<const u8*>(data);
    static_cast<Bytes*>(user)->insert(static_cast<Bytes*>(user)->end(), p, p + size);
    return true;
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
        case DemoOpType::TickEndUnhashed: w.tick_end_unhashed(); break;
        case DemoOpType::KillPlayer: w.kill_player(op.slot); break;
        case DemoOpType::FireTargets: w.fire_targets(op.name.view()); break;
        case DemoOpType::PlayerAction: w.player_action(op.slot, op.action, op.arg); break;
        case DemoOpType::SetPose: w.set_pose(op.slot, op.pose_parts, op.origin, op.angles); break;
        case DemoOpType::End: w.finish(op.hash); break;
        case DemoOpType::None: check(false); break;
    }
}

// Writes header + ops; `ends` (optional) receives the file size after the header and after every op.
Bytes write_demo(const DemoHeader& h, const std::vector<DemoOp>& ops, std::vector<usize>* ends = nullptr) {
    static DemoWriter writer;
    Bytes file;
    writer.reset();
    check(writer.begin(h, &append_bytes, &file));
    if (ends) ends->assign(1, file.size());
    for (const DemoOp& op : ops) {
        write_op(writer, op);
        check(op.type == DemoOpType::End ? !writer.active() : writer.flush());
        if (ends) ends->push_back(file.size());
    }
    check(!writer.failed() && writer.bytes_written() == file.size());
    return file;
}

void check_header(const DemoHeader& h) {
    check(h.version >= kDemoOldestVersion && h.version <= kDemoVersion);
    check(h.tick_rate == static_cast<u32>(grim::kTickRate));
    check(!h.map_name.empty() && printable(h.map_name.view()));
    check(h.player_count <= kMaxPlayers);
    for (u32 i = 0; i < h.player_count; ++i) {
        const DemoPlayerInfo& p = h.players[i];
        check(p.slot < kMaxPlayers && p.team < kTeamCount && p.name.size() <= kDemoMaxNameLength);
        for (u32 j = 0; j < i; ++j) check(h.players[j].slot != p.slot);
    }
}

void check_op(const DemoOp& op) {
    check(op.type != DemoOpType::None && op.slot < kMaxPlayers);
    if (op.type == DemoOpType::AddPlayer) check(op.team < kTeamCount && op.name.size() <= kDemoMaxNameLength);
    if (op.type == DemoOpType::FireTargets) {
        check(!op.name.empty() && op.name.size() <= kDemoMaxTargetLength && printable(op.name.view()));
    }
}

struct Demo {
    bool opened = false;
    bool error = false;
    bool complete = false;
    DemoHeader header;
    std::vector<DemoOp> ops;  // with End
};

// Reads a whole demo with the invariants every reader result must satisfy. `file` has its exact size, so ASan sees
// reads past the end.
Demo read_demo(const Bytes& file) {
    Demo d;
    static DemoReader reader;
    d.opened = reader.open(grim::Span<const u8>(file.data(), file.size())).ok();
    if (!d.opened) return d;
    d.header = reader.header();
    check_header(d.header);
    DemoOp op;
    while (reader.next(&op)) {
        check_op(op);
        d.ops.push_back(op);
        check(d.ops.size() <= file.size());  // every op consumes at least one byte
        check(reader.complete() == (op.type == DemoOpType::End));
    }
    check(!reader.next(&op));  // done stays done
    d.error = !reader.error().ok();
    d.complete = reader.complete();
    check(!d.error || !d.complete);
    check(reader.trailer_tick_count() == (d.complete ? d.ops.back().tick_count : 0));
    check(reader.trailer_final_hash() == (d.complete ? d.ops.back().hash : 0));
    return d;
}

// ---- Hostile files ----

void fix_body_hash(Bytes& f) {
    const usize n = f.size();
    if (n < 25 + 12 || f[n - 25] != static_cast<u8>(DemoOpType::End)) return;
    u32 magic = 0;
    std::memcpy(&magic, f.data() + n - 4, 4);
    if (magic != kDemoTrailerMagic) return;
    grim::Hasher64 h(kDemoBodyHashSeed);
    h.update(f.data(), n - 12);
    const u64 digest = h.digest();
    std::memcpy(f.data() + n - 12, &digest, sizeof(digest));
}

// What the reader accepted survives write -> read -> write byte for byte.
void hostile_file(Bytes file, bool fix_hash) {
    if (fix_hash) fix_body_hash(file);
    const Demo d = read_demo(file);
    if (!d.opened || d.ops.size() > kMaxOps) return;
    const Bytes rewritten = write_demo(d.header, d.ops);
    const Demo again = read_demo(rewritten);
    check(again.opened && !again.error && again.complete == d.complete && again.ops.size() == d.ops.size());
    check(write_demo(again.header, again.ops) == rewritten);
}

// ---- Generated demos ----

// Fuzz bytes -> printable text of 0..max characters.
std::string printable_text(Reader& in, usize max) {
    std::string s(in.chunk8().substr(0, max));
    for (char& c : s) c = static_cast<char>(0x20 + static_cast<u8>(c) % 95u);
    return s;
}

// Any versions, seeds and hashes, a printable map name, and players with unique slots.
DemoHeader read_header(Reader& in) {
    DemoHeader h;
    h.sim_version = in.u32();
    h.start_tick = in.u32();
    h.rng_seed = in.u64();
    h.map_hash = in.u64();
    h.move_vars_hash = in.u64();
    h.items_hash = in.u64();
    h.map_name.assign(printable_text(in, 63));
    if (h.map_name.empty()) h.map_name.assign("m");
    edit_move_vars(in, h.move_vars);
    edit_rules(in, h.rules);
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
    return h;
}

// One op the reader must reject; `v` picks which kind.
DemoOp invalid_op(u8 v) {
    DemoOp op;
    if (v % 3u == 0) {
        op.type = DemoOpType::Cmd;
        op.slot = static_cast<u8>(kMaxPlayers + v % (256u - kMaxPlayers));
    } else if (v % 3u == 1) {
        op.type = DemoOpType::AddPlayer;
        op.team = static_cast<u8>(kTeamCount + v % (256u - kTeamCount));
    } else {
        op.type = DemoOpType::FireTargets;
        op.name.assign(std::string_view("bad\x01name", 8));
    }
    return op;
}

// The op types of kinds 0..11 in the input; 12 is an invalid op.
constexpr DemoOpType kKinds[] = {DemoOpType::Tick,         DemoOpType::Cmd,      DemoOpType::AddPlayer,
                                 DemoOpType::RemovePlayer, DemoOpType::MoveVars, DemoOpType::Rules,
                                 DemoOpType::Cheats,       DemoOpType::TickEnd,  DemoOpType::KillPlayer,
                                 DemoOpType::FireTargets,  DemoOpType::SetPose,  DemoOpType::TickEndUnhashed};
constexpr u32 kInvalidKind = 12;

DemoOp read_op(Reader& in, u32 kind) {
    if (kind == kInvalidKind) return invalid_op(in.u8());
    DemoOp op;
    op.type = kKinds[kind];
    const auto slot = [&in] { return static_cast<u8>(in.u8() % kMaxPlayers); };
    switch (op.type) {
        case DemoOpType::Tick: op.tick = in.u32(); break;
        case DemoOpType::Cmd:
            op.slot = slot();
            op.cmd = read_cmd(in);
            break;
        case DemoOpType::AddPlayer:
            op.slot = slot();
            op.team = static_cast<u8>(in.u8() % kTeamCount);
            op.flags = in.u8();
            op.name.assign(in.chunk8().substr(0, kDemoMaxNameLength));
            break;
        case DemoOpType::MoveVars: edit_move_vars(in, op.move_vars); break;
        case DemoOpType::Rules: edit_rules(in, op.rules); break;
        case DemoOpType::Cheats:
            op.slot = slot();
            op.cheats = in.u16();
            break;
        case DemoOpType::TickEnd: op.hash = in.u64(); break;
        case DemoOpType::FireTargets: op.name.assign(printable_text(in, kDemoMaxTargetLength)); break;
        case DemoOpType::SetPose: {
            op.slot = slot();
            op.pose_parts = static_cast<u8>(1u + in.u8() % kPoseAll);
            f32 v[6];
            for (f32& x : v) {
                x = in.f32();
                if (!std::isfinite(x)) x = 0.0f;  // the reader rejects non-finite values
            }
            op.origin = grim::Vec3(v[0], v[1], v[2]);
            op.angles = grim::Angles(v[3], v[4], v[5]);
            break;
        }
        default: op.slot = slot(); break;
    }
    return op;
}

void generated_demo(Reader& in) {
    const DemoHeader header = read_header(in);
    DemoOp end;
    end.type = DemoOpType::End;
    end.hash = in.u64();
    const u32 cut = in.u32();
    const u32 flip_at = in.u32();
    const u8 flip = static_cast<u8>(in.u8() | 1u);
    std::vector<DemoOp> ops;
    bool invalid = false;
    while (!in.empty() && ops.size() < kMaxOps && !invalid) {
        const u32 kind = in.u8() % (kInvalidKind + 1);
        invalid = kind == kInvalidKind;
        const DemoOp op = read_op(in, kind);
        if (op.type != DemoOpType::FireTargets || !op.name.empty())
            ops.push_back(op);  // the writer ignores empty names
    }
    ops.push_back(end);

    std::vector<usize> ends;
    const Bytes file = write_demo(header, ops, &ends);
    const Demo whole = read_demo(file);
    check(whole.opened && whole.error == invalid && whole.complete == !invalid);
    check(whole.ops.size() == ops.size() - (invalid ? 2 : 0));  // an invalid op hides itself and End
    const Bytes rewritten = write_demo(whole.header, whole.ops);
    check(rewritten.size() == ends[whole.ops.size()] && std::equal(rewritten.begin(), rewritten.end(), file.begin()));
    if (invalid) return;

    // A cut file: the ops that end before the cut, an error iff the cut is inside an op.
    const usize size = cut % (file.size() + 1);
    const Demo part = read_demo(Bytes(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(size)));
    check(part.opened == (size >= ends[0]));
    if (part.opened) {
        const auto next = std::upper_bound(ends.begin(), ends.end(), size);
        check(part.ops.size() + 1 == static_cast<usize>(next - ends.begin()));
        check(part.error == (*(next - 1) != size) && part.complete == (size == file.size()));
    }

    // A flipped byte: anything but a crash (a flip can even make another valid demo).
    Bytes bad = file;
    bad[flip_at % bad.size()] ^= flip;
    (void)read_demo(bad);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    if ((data[0] & 0x80u) != 0) {
        Reader in(data + 1, size - 1);
        generated_demo(in);
    } else {
        hostile_file(Bytes(data + 1, data + size), (data[0] & 1u) != 0);
    }
    return 0;
}

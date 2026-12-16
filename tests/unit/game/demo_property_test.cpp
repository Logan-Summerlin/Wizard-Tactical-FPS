// GDEM writer/reader properties (QA principles section 5 "save/load" =
// demos; section 6 "Save/load: round-trip correctness and state
// preservation"), complementing demo_test.cpp:
//
//   * random headers and random op streams (every op type, random valid
//     payloads, streams far larger than the writer's 64 KiB staging buffer)
//     read back op for op, field for field, with a complete trailer;
//   * a stream cut at EVERY length reads back as an exact prefix of the
//     written ops (never a garbage op) and is never reported complete;
//   * a failing sink stops the writer (failed(), finish() false);
//   * regression: GameWorld::console_fire cannot record a target name the
//     reader would reject (non-printable bytes made the demo unplayable).
#include <doctest.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "engine/core/bit_equal.h"
#include "engine/core/rng.h"
#include "game/server/sv_demo.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

struct WrittenOp {
    DemoOp op;  // the expected read-back
};

bool sink_vector(const void* data, grim::usize size, void* user) {
    auto* v = static_cast<std::vector<grim::u8>*>(user);
    v->insert(v->end(), static_cast<const grim::u8*>(data), static_cast<const grim::u8*>(data) + size);
    return true;
}

std::string printable(grim::Rng& rng, u32 min_len, u32 max_len) {
    const u32 n = min_len + rng.next_below(max_len - min_len + 1);
    std::string s;
    for (u32 i = 0; i < n; ++i) s.push_back(static_cast<char>(0x20 + rng.next_below(0x7F - 0x20)));
    return s;
}

f32 finite_f32(grim::Rng& rng) {
    u32 bits = rng.next_u32();
    if ((bits & 0x7F800000u) == 0x7F800000u) bits &= 0xBFFFFFFFu;
    f32 v;
    std::memcpy(&v, &bits, 4);
    return v;
}

DemoHeader random_header(grim::Rng& rng) {
    DemoHeader h;
    h.sim_version = rng.next_u32();
    h.start_tick = rng.next_u32();
    h.rng_seed = rng.next_u64();
    h.map_checksum = rng.next_u64();
    h.move_vars_hash = rng.next_u64();
    h.items_hash = rng.next_u64();
    std::string map = "m";
    const u32 n = rng.next_below(40);
    for (u32 i = 0; i < n; ++i) map.push_back("abcxyz_-0123456789"[rng.next_below(18)]);
    h.map_name.assign(map);
    f32* mv = reinterpret_cast<f32*>(&h.move_vars);
    for (usize i = 0; i < sizeof(MoveVars) / 4; ++i) mv[i] = finite_f32(rng);
    h.rules.respawn_time = finite_f32(rng);
    h.rules.friendly_fire = rng.next_u32();
    h.player_count = rng.next_below(kMaxPlayers + 1);
    for (u32 i = 0; i < h.player_count; ++i) {
        h.players[i].slot = static_cast<u8>(i);  // distinct slots
        h.players[i].team = static_cast<u8>(rng.next_below(kTeamCount));
        h.players[i].flags = static_cast<u8>(rng.next_below(2));
        h.players[i].name.assign(printable(rng, 0, kDemoMaxNameLength));
    }
    return h;
}

UserCmd random_usercmd(grim::Rng& rng) {
    UserCmd c;
    c.command_number = rng.next_u32();
    c.tick = rng.next_u32();
    c.pitch = static_cast<u16>(rng.next_u32());
    c.yaw = static_cast<u16>(rng.next_u32());
    c.forward = static_cast<grim::i8>(rng.next_u32());
    c.side = static_cast<grim::i8>(rng.next_u32());
    c.up = static_cast<grim::i8>(rng.next_u32());
    c.fire_fraction = static_cast<u8>(rng.next_u32());
    c.buttons = static_cast<u16>(rng.next_u32());
    c.item_select = static_cast<u8>(rng.next_u32());
    c.interp_ticks = static_cast<u8>(rng.next_u32());
    return c;
}

// Writes one random op through `w` and returns what the reader must return.
DemoOp write_random_op(grim::Rng& rng, DemoWriter& w) {
    DemoOp op;
    switch (rng.next_below(12)) {
        case 0:
            op.type = DemoOpType::Tick;
            op.tick = rng.next_u32();
            w.tick(op.tick);
            break;
        case 1:
            op.type = DemoOpType::Cmd;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            op.cmd = random_usercmd(rng);
            w.cmd(op.slot, op.cmd);
            break;
        case 2: {
            op.type = DemoOpType::AddPlayer;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            op.team = static_cast<u8>(rng.next_below(kTeamCount));
            op.flags = static_cast<u8>(rng.next_below(2));
            const std::string name = printable(rng, 0, 40);  // longer names are cut to 31
            op.name.assign(std::string_view(name).substr(0, kDemoMaxNameLength));
            w.add_player(op.slot, op.team, op.flags, name);
            break;
        }
        case 3:
            op.type = DemoOpType::RemovePlayer;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            w.remove_player(op.slot);
            break;
        case 4: {
            op.type = DemoOpType::MoveVars;
            f32* mv = reinterpret_cast<f32*>(&op.move_vars);
            for (usize i = 0; i < sizeof(MoveVars) / 4; ++i) mv[i] = finite_f32(rng);
            w.move_vars(op.move_vars);
            break;
        }
        case 5:
            op.type = DemoOpType::Rules;
            op.rules.mode = rng.next_u32();
            op.rules.respawn_time = finite_f32(rng);
            op.rules.friendly_fire = rng.next_u32();
            op.rules.friendly_fire_direct = finite_f32(rng);
            op.rules.friendly_fire_area = finite_f32(rng);
            op.rules.fall_damage = rng.next_u32();
            op.rules.cheats = rng.next_u32();
            op.rules.dummy_respawn_scale = finite_f32(rng);
            w.rules(op.rules);
            break;
        case 6:
            op.type = DemoOpType::Cheats;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            op.cheats = static_cast<u16>(rng.next_u32());
            w.cheats(op.slot, op.cheats);
            break;
        case 7:
            op.type = DemoOpType::KillPlayer;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            w.kill_player(op.slot);
            break;
        case 8: {
            op.type = DemoOpType::FireTargets;
            const std::string name = printable(rng, 1, 70);  // longer names are cut to 63
            op.name.assign(std::string_view(name).substr(0, kDemoMaxTargetLength));
            w.fire_targets(name);
            break;
        }
        case 9:
            op.type = DemoOpType::PlayerAction;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            op.action = static_cast<u8>(1 + rng.next_below(static_cast<u32>(PlayerAction::Count) - 1));
            op.arg = static_cast<u16>(rng.next_u32());
            w.player_action(op.slot, op.action, op.arg);
            break;
        case 10:
            op.type = DemoOpType::SetPose;
            op.slot = static_cast<u8>(rng.next_below(kMaxPlayers));
            op.pose_parts = static_cast<u8>(1 + rng.next_below(kPoseAll));
            op.origin = grim::Vec3(finite_f32(rng), finite_f32(rng), finite_f32(rng));
            op.angles = grim::Angles(finite_f32(rng), finite_f32(rng), finite_f32(rng));
            w.set_pose(op.slot, op.pose_parts, op.origin, op.angles);
            break;
        default:
            op.type = DemoOpType::TickEnd;
            op.hash = rng.next_u64();
            w.tick_end(op.hash);
            break;
    }
    return op;
}

bool same_op(const DemoOp& a, const DemoOp& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case DemoOpType::Tick: return a.tick == b.tick;
        case DemoOpType::Cmd: return a.slot == b.slot && a.cmd == b.cmd;
        case DemoOpType::AddPlayer:
            return a.slot == b.slot && a.team == b.team && a.flags == b.flags && a.name.view() == b.name.view();
        case DemoOpType::RemovePlayer:
        case DemoOpType::KillPlayer: return a.slot == b.slot;
        case DemoOpType::MoveVars: return grim::bit_equal(a.move_vars, b.move_vars);
        case DemoOpType::Rules: return grim::bit_equal(a.rules, b.rules);
        case DemoOpType::Cheats: return a.slot == b.slot && a.cheats == b.cheats;
        case DemoOpType::FireTargets: return a.name.view() == b.name.view();
        case DemoOpType::PlayerAction: return a.slot == b.slot && a.action == b.action && a.arg == b.arg;
        case DemoOpType::SetPose:
            return a.slot == b.slot && a.pose_parts == b.pose_parts && grim::bit_equal(a.origin, b.origin) &&
                   grim::bit_equal(a.angles, b.angles);
        case DemoOpType::TickEnd: return a.hash == b.hash;
        default: return false;
    }
}

bool same_header(const DemoHeader& a, const DemoHeader& b) {
    if (a.sim_version != b.sim_version || a.start_tick != b.start_tick || a.rng_seed != b.rng_seed ||
        a.map_checksum != b.map_checksum || a.move_vars_hash != b.move_vars_hash || a.items_hash != b.items_hash ||
        a.map_name.view() != b.map_name.view() || a.player_count != b.player_count) {
        return false;
    }
    if (!grim::bit_equal(a.move_vars, b.move_vars)) return false;
    if (!grim::bit_equal(a.rules, b.rules)) return false;
    for (u32 i = 0; i < a.player_count; ++i) {
        const DemoPlayerInfo& x = a.players[i];
        const DemoPlayerInfo& y = b.players[i];
        if (x.slot != y.slot || x.team != y.team || x.flags != y.flags || x.name.view() != y.name.view()) return false;
    }
    return true;
}

struct Stream {
    DemoHeader header;
    std::vector<DemoOp> ops;
    std::vector<grim::u8> bytes;
    u32 ticks = 0;
    u64 final_hash = 0;
};

Stream make_stream(u64 seed, u32 op_count) {
    grim::Rng rng(seed, 17);
    Stream s;
    s.header = random_header(rng);
    DemoWriter w;
    REQUIRE(w.begin(s.header, sink_vector, &s.bytes));
    for (u32 i = 0; i < op_count; ++i) {
        s.ops.push_back(write_random_op(rng, w));
        if (s.ops.back().type == DemoOpType::TickEnd) ++s.ticks;
    }
    s.final_hash = rng.next_u64();
    REQUIRE(w.finish(s.final_hash));
    CHECK_FALSE(w.failed());
    CHECK(w.bytes_written() == s.bytes.size());
    return s;
}

}  // namespace

TEST_CASE("demo property: random headers and op streams round-trip op for op") {
    for (u64 seed : {1ull, 2ull, 3ull, 4ull, 5ull}) {
        CAPTURE(seed);
        const u32 count = seed == 5 ? 30000u : 200u * static_cast<u32>(seed);  // seed 5: ~1 MB, many flushes
        const Stream s = make_stream(seed, count);
        if (seed == 5) CHECK(s.bytes.size() > 4u * 64u * 1024u);
        DemoReader r;
        REQUIRE(r.open(grim::Span<const grim::u8>(s.bytes.data(), s.bytes.size())).ok());
        CHECK(same_header(r.header(), s.header));
        DemoOp op;
        u32 mismatches = 0;
        for (const DemoOp& want : s.ops) {
            if (!r.next(&op)) {
                ++mismatches;
                break;
            }
            mismatches += same_op(op, want) ? 0u : 1u;
        }
        CHECK(mismatches == 0);
        REQUIRE(r.next(&op));
        CHECK(op.type == DemoOpType::End);
        CHECK(op.tick_count == s.ticks);
        CHECK(op.hash == s.final_hash);
        CHECK_FALSE(r.next(&op));
        CHECK(r.complete());
        CHECK(r.error().ok());
    }
}

TEST_CASE("demo property: a stream cut at every length reads back an exact prefix") {
    const Stream s = make_stream(99, 120);
    // Byte offset at which each op ends (to know the longest complete prefix).
    std::vector<grim::usize> op_end;
    {
        // Re-encode op by op to measure: write the header + first k ops for every k.
        DemoWriter w;
        std::vector<grim::u8> partial;
        REQUIRE(w.begin(s.header, sink_vector, &partial));
        REQUIRE(w.flush());
        op_end.push_back(partial.size());
        grim::Rng rng(99, 17);
        (void)random_header(rng);
        for (usize i = 0; i < s.ops.size(); ++i) {
            write_random_op(rng, w);
            REQUIRE(w.flush());
            op_end.push_back(partial.size());
        }
        REQUIRE(std::equal(partial.begin(), partial.end(), s.bytes.begin()));  // same bytes as the full stream
    }
    const grim::usize header_bytes = op_end[0];
    u32 failures = 0, opened = 0;
    for (grim::usize len = 0; len < s.bytes.size(); ++len) {
        DemoReader r;
        const bool ok = r.open(grim::Span<const grim::u8>(s.bytes.data(), len)).ok();
        if (len < header_bytes) {
            failures += ok ? 1u : 0u;  // an incomplete header never opens
            continue;
        }
        ++opened;
        failures += ok ? 0u : 1u;
        if (!ok) continue;
        // Complete ops in [0, len): exactly those whose end offset <= len.
        usize expect = 0;
        while (expect < s.ops.size() && op_end[expect + 1] <= len) ++expect;
        DemoOp op;
        usize got = 0;
        while (r.next(&op)) {
            if (got >= s.ops.size() || !same_op(op, s.ops[got])) {
                ++failures;
                break;
            }
            ++got;
        }
        failures += got == expect ? 0u : 1u;
        failures += r.complete() ? 1u : 0u;
    }
    CHECK(opened > 1000);
    CHECK(failures == 0);
}

TEST_CASE("demo property: a failing sink stops the writer") {
    struct Budget {
        grim::usize left;
    };
    auto limited = [](const void*, grim::usize size, void* user) {
        Budget* b = static_cast<Budget*>(user);
        if (size > b->left) return false;
        b->left -= size;
        return true;
    };
    grim::Rng rng(3, 3);
    const DemoHeader h = random_header(rng);
    Budget budget{100 * 1024};
    DemoWriter w;
    REQUIRE(w.begin(h, limited, &budget));
    for (int i = 0; i < 20000 && !w.failed(); ++i) write_random_op(rng, w);
    CHECK(w.failed());
    CHECK_FALSE(w.finish(1));
    CHECK(w.bytes_written() <= 100u * 1024u);
}

TEST_CASE("demo property: console_fire never records a target name the reader rejects (regression)") {
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "0 0 40"));
    const std::vector<grim::u8> map = b.build("fire_map", 0x99);
    GameWorldConfig cfg;
    auto w = gtest::make_world(map, cfg, "fire_map");
    REQUIRE(w->add_player("p", kTeamNone, false) == 0);
    grim::Array<grim::u8> bytes(grim::MemTag::Demo);
    DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    const char* names[] = {"caf\xC3\xA9", "tab\tname", "bell\x07", "del\x7F", "ok_name"};
    for (const char* n : names) {
        w->console_fire(n);
        w->run_tick();
    }
    w->set_recorder(nullptr);
    REQUIRE(rec.finish(w->state_hash()));
    // The whole demo must read back (and replay) without an error.
    DemoReader r;
    REQUIRE(r.open(grim::Span<const grim::u8>(bytes.data(), bytes.size())).ok());
    DemoOp op;
    u32 fires = 0;
    while (r.next(&op)) fires += op.type == DemoOpType::FireTargets ? 1u : 0u;
    CHECK(r.error().ok());
    CHECK(r.complete());
    CHECK(fires >= 1);  // the printable name is still recorded
    auto pw = gtest::make_world(map, cfg, "fire_map");
    DemoPlayback p;
    REQUIRE(p.begin(*pw, grim::Span<const grim::u8>(bytes.data(), bytes.size()), cfg).ok());
    DemoPlayback::Step st;
    while ((st = p.step()) == DemoPlayback::Step::Tick) {
    }
    CHECK(st == DemoPlayback::Step::End);
    CHECK(p.report().mismatches == 0);
    CHECK(p.report().complete);
    p.end();
}

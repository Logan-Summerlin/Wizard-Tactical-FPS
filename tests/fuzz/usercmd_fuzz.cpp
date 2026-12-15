// Fuzz target: user commands (game/shared/usercmd.h): usercmd_sanitize,
// usercmd_set_angles, equality and hashing; the 20-byte demo serialisation
// (usercmd_serialize / usercmd_deserialize, game/shared/demo.h); and the
// UserCmd netfield delta codec (game/shared/net_fields.h).
//
// Input: one byte b, then n = 1 + b % 8 commands of 20 bytes (fields in struct
// order, little-endian) each followed by a pitch/yaw float pair; a u64 hash
// seed; the rest is a hostile bit stream of UserCmd deltas (a chain from
// the zero command, like kClcMove).
// Checks:
//   * serialisation is a bijection between UserCmds and 20-byte strings with
//     the documented field layout, and usercmd_hash equals xxHash64 of it;
//   * usercmd_equal agrees with memcmp (no padding), operator== / != agree;
//   * usercmd_sanitize clamps exactly what it documents (axes >= -127,
//     reserved buttons cleared, pitch within +-kMaxPitchSteps with its sign
//     kept), leaves every other field alone, reports a change exactly when
//     it made one, and is idempotent; usercmd_set_angles never produces a
//     pitch the sanitiser would change, and the dequantised angles are in
//     their documented ranges;
//   * the delta codec is lossless for UserCmd (every field has its full
//     width): a chain of deltas, written into one stream, reads back exactly,
//     consuming exactly the bits written; net_quantize_copy is the identity;
//     changed/last-changed counts agree with a field-by-field comparison;
//   * hostile deltas decode to commands that re-encode (never longer than
//     the hostile encoding) and decode to the same command.
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "engine/core/bitstream.h"
#include "engine/core/hash.h"
#include "game/shared/demo.h"
#include "game/shared/net_fields.h"
#include "game/shared/usercmd.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using game_fuzz::check;

constexpr u32 kMaxCmds = 8;
// The largest dequantised pitch: kMaxPitchSteps is round(89 * 65536 / 360),
// which is 89.0002 degrees ("in practice [-89, 89]").
const f32 kMaxPitchDequantised = grim::u16_to_angle_signed(static_cast<u16>(kMaxPitchSteps));

bool bytes_equal(const UserCmd& a, const UserCmd& b) { return std::memcmp(&a, &b, sizeof(UserCmd)) == 0; }

// The documented wire layout, written independently of usercmd_serialize.
void expected_wire(const UserCmd& c, u8 out[kUserCmdWireBytes]) {
    u32 n = 0;
    auto put = [&](u32 v, u32 size) {
        for (u32 i = 0; i < size; ++i) out[n++] = static_cast<u8>(v >> (8 * i));
    };
    put(c.command_number, 4);
    put(c.tick, 4);
    put(c.pitch, 2);
    put(c.yaw, 2);
    put(static_cast<u8>(c.forward), 1);
    put(static_cast<u8>(c.side), 1);
    put(static_cast<u8>(c.up), 1);
    put(c.fire_fraction, 1);
    put(c.buttons, 2);
    put(c.item_select, 1);
    put(c.interp_ticks, 1);
}

void check_serialization(const UserCmd& c, u64 seed) {
    u8 wire[kUserCmdWireBytes];
    u8 want[kUserCmdWireBytes];
    usercmd_serialize(c, wire);
    expected_wire(c, want);
    check(std::memcmp(wire, want, kUserCmdWireBytes) == 0);
    const UserCmd back = usercmd_deserialize(wire);
    check(bytes_equal(back, c) && back == c && !(back != c));
    check(usercmd_hash(c, seed) == grim::hash_bytes(wire, kUserCmdWireBytes, seed));
    check(usercmd_hash(back, seed) == usercmd_hash(c, seed));
    // The other direction: any 20 bytes round-trip through a UserCmd.
    u8 again[kUserCmdWireBytes];
    usercmd_serialize(usercmd_deserialize(want), again);
    check(std::memcmp(again, want, kUserCmdWireBytes) == 0);
}

void check_sanitize(const UserCmd& c) {
    UserCmd s = c;
    const bool changed = usercmd_sanitize(s);
    check(changed == !bytes_equal(s, c));
    check(s.forward >= -kMoveAxisMax && s.side >= -kMoveAxisMax && s.up >= -kMoveAxisMax);
    check(s.forward == (c.forward < -kMoveAxisMax ? -kMoveAxisMax : c.forward));
    check(s.side == (c.side < -kMoveAxisMax ? -kMoveAxisMax : c.side));
    check(s.up == (c.up < -kMoveAxisMax ? -kMoveAxisMax : c.up));
    check(s.buttons == (c.buttons & kButtonMaskValid));
    const i32 before = static_cast<i16>(c.pitch);
    const i32 after = static_cast<i16>(s.pitch);
    if (before >= -kMaxPitchSteps && before <= kMaxPitchSteps) {
        check(after == before);
    } else {
        check(after == (before > 0 ? kMaxPitchSteps : -kMaxPitchSteps));
    }
    check(s.command_number == c.command_number && s.tick == c.tick && s.yaw == c.yaw &&
          s.fire_fraction == c.fire_fraction && s.item_select == c.item_select && s.interp_ticks == c.interp_ticks);
    const f32 pitch = usercmd_pitch(s);
    const f32 yaw = usercmd_yaw(s);
    check(pitch >= -kMaxPitchDequantised && pitch <= kMaxPitchDequantised);
    check(yaw >= 0.0f && yaw < 360.0f);
    const grim::Angles a = usercmd_angles(s);
    check(a.pitch == pitch && a.yaw == yaw && a.roll == 0.0f);
    UserCmd twice = s;
    check(!usercmd_sanitize(twice) && bytes_equal(twice, s));
}

void check_set_angles(UserCmd c, f32 pitch, f32 yaw) {
    const UserCmd before = c;
    usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    // Only the angles change, and the pitch is already within the sanitiser's clamp.
    UserCmd only_angles = before;
    only_angles.pitch = c.pitch;
    only_angles.yaw = c.yaw;
    check(bytes_equal(only_angles, c));
    const i32 steps = static_cast<i16>(c.pitch);
    check(steps >= -kMaxPitchSteps && steps <= kMaxPitchSteps);
    check(usercmd_pitch(c) >= -kMaxPitchDequantised && usercmd_pitch(c) <= kMaxPitchDequantised);
}

// Fields whose raw bytes differ (UserCmd fields are all lossless).
u32 differing_fields(const UserCmd& a, const UserCmd& b, u32* last) {
    const NetFieldTable& t = usercmd_fields();
    u32 n = 0;
    *last = 0;
    for (u32 i = 0; i < t.count; ++i) {
        const NetField& f = t.fields[i];
        if (std::memcmp(reinterpret_cast<const u8*>(&a) + f.offset, reinterpret_cast<const u8*>(&b) + f.offset,
                        f.size) != 0) {
            ++n;
            *last = i + 1;
        }
    }
    return n;
}

void check_delta_chain(const UserCmd* cmds, u32 count) {
    const NetFieldTable& t = usercmd_fields();
    u8 buf[kMaxCmds * 64];
    grim::BitWriter w(buf, sizeof(buf));
    const UserCmd zero{};
    for (u32 i = 0; i < count; ++i) {
        const UserCmd& base = i == 0 ? zero : cmds[i - 1];
        u32 last = 0;
        const u32 diff = differing_fields(base, cmds[i], &last);
        check(net_delta_changed_fields(t, &base, &cmds[i]) == diff);
        check(net_delta_last_changed(t, &base, &cmds[i]) == last);
        check((net_first_difference(t, &base, &cmds[i]) == nullptr) == (diff == 0));
        check((diff == 0) == (base == cmds[i]));
        check(net_delta_write(w, base, cmds[i]) == diff);
        UserCmd q;
        net_quantize_copy(t, &cmds[i], &q);
        check(bytes_equal(q, cmds[i]));
    }
    check(!w.overflowed());
    const usize bits = w.bits_written();
    grim::BitReader r(buf, w.bytes_written());
    for (u32 i = 0; i < count; ++i) {
        UserCmd out;
        check(net_delta_read(r, i == 0 ? zero : cmds[i - 1], out));
        check(bytes_equal(out, cmds[i]));
    }
    check(r.bits_read() == bits);
    // Decoding in place (base and out alias).
    grim::BitReader r2(buf, w.bytes_written());
    UserCmd cur{};
    for (u32 i = 0; i < count; ++i) {
        check(net_delta_read(r2, cur, cur));
        check(bytes_equal(cur, cmds[i]));
    }
}

void check_hostile_deltas(grim_fuzz::Reader& in) {
    const std::string_view rest = in.rest();
    grim::BitReader r(rest.data(), rest.size());
    UserCmd base{};  // a chain starting from the zero command, like kClcMove
    for (int i = 0; i < 64 && !r.at_end(); ++i) {
        UserCmd out;
        const usize before = r.bits_read();
        if (!net_delta_read(r, base, out)) {
            check(r.has_error());
            break;
        }
        check(r.bits_read() > before);  // at least the lc field
        u8 buf[128];
        grim::BitWriter w(buf, sizeof(buf));
        net_delta_write(w, base, out);
        check(!w.overflowed() && w.bits_written() <= r.bits_read() - before);  // canonical is never longer
        grim::BitReader again(buf, w.bytes_written());
        UserCmd out2;
        check(net_delta_read(again, base, out2) && bytes_equal(out2, out));
        base = out;
    }
}

void write_seeds(const char* dir) {
    // A realistic stream: consecutive commands, small changes, then a few edge cases.
    game_fuzz::SeedBytes b;
    b.u8(6 - 1);  // 6 commands
    UserCmd c;
    c.command_number = 1000;
    c.tick = 5000;
    c.interp_ticks = 2;
    for (u32 i = 0; i < 6; ++i) {
        usercmd_set_angles(c, grim::Angles(-10.0f + static_cast<f32>(i) * 3.5f, 90.0f + static_cast<f32>(i), 0.0f));
        c.forward = static_cast<i8>(i < 3 ? 127 : -128);
        c.side = static_cast<i8>(i & 1u ? -127 : 127);
        c.buttons = static_cast<u16>(i == 4 ? 0xFFFFu : kButtonCast | kButtonWalk);
        c.fire_fraction = static_cast<u8>(i * 40u);
        b.cmd(c);
        b.f32(-10.0f + static_cast<f32>(i) * 50.0f);
        b.f32(static_cast<f32>(i) * 123.25f);
        ++c.command_number;
        ++c.tick;
    }
    b.u64(0x5350454C4CULL);
    // A delta stream from the real encoder (against a zero command).
    u8 buf[256];
    grim::BitWriter w(buf, sizeof(buf));
    UserCmd prev{};
    for (u32 i = 0; i < 4; ++i) {
        UserCmd next = prev;
        next.command_number = 77 + i;
        next.tick = 400 + i;
        next.yaw = static_cast<u16>(1000u * i);
        next.forward = static_cast<i8>(i * 30);
        net_delta_write(w, prev, next);
        prev = next;
    }
    b.bytes(buf, w.bytes_written());
    game_fuzz::write_seed(dir, "stream", b);

    game_fuzz::SeedBytes e;
    e.u8(2 - 1);  // 2 commands
    UserCmd x;
    x.pitch = 0x8000;  // -180 degrees: clamped
    x.forward = -128;
    x.up = -128;
    x.buttons = 0xF800;
    e.cmd(x);
    e.u32(0x7FC00000u);  // NaN pitch
    e.u32(0x7F800000u);  // +inf yaw
    x = UserCmd{};
    x.pitch = static_cast<u16>(kMaxPitchSteps + 1);
    x.command_number = 0xFFFFFFFFu;
    e.cmd(x);
    e.f32(89.5f);
    e.f32(-720.0f);
    e.u64(0);
    game_fuzz::write_seed(dir, "edges", e);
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
    grim_fuzz::Reader in(data, size);
    const u32 count = 1u + in.u8() % kMaxCmds;
    UserCmd cmds[kMaxCmds];
    f32 angles[kMaxCmds][2] = {};
    for (u32 i = 0; i < count; ++i) {
        cmds[i] = game_fuzz::read_cmd(in);
        angles[i][0] = in.f32();
        angles[i][1] = in.f32();
    }
    const u64 seed = in.u64();

    for (u32 i = 0; i < count; ++i) {
        const UserCmd& c = cmds[i];
        check_serialization(c, seed);
        check_sanitize(c);
        check_set_angles(c, angles[i][0], angles[i][1]);
        // Equality against a neighbour and against a one-field change.
        const UserCmd& other = cmds[(i + 1) % count];
        check(usercmd_equal(c, other) == bytes_equal(c, other));
        check(!usercmd_equal(c, other) || usercmd_hash(c, seed) == usercmd_hash(other, seed));
        UserCmd changed = c;
        changed.interp_ticks = static_cast<u8>(changed.interp_ticks + 1);
        check(!usercmd_equal(c, changed) && c != changed);
    }
    check_delta_chain(cmds, count);
    check_hostile_deltas(in);
    return 0;
}

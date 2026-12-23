// Fuzz target: user commands (game/shared/usercmd.h): sanitising, angles, equality and hashing; their demo serialisation
// (game/shared/demo.h); and the UserCmd netfield deltas (game/shared/net_fields.h). Input: 1..8 commands with an angle
// pair each, a hash seed, then a bit stream of hostile deltas.
#include "game/shared/usercmd.h"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "engine/core/bitstream.h"
#include "game/shared/demo.h"
#include "tests/fuzz/fuzz_common.h"
#include "tests/fuzz/game_fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

constexpr u32 kMaxCmds = 8;

bool bytes_equal(const UserCmd& a, const UserCmd& b) { return std::memcmp(&a, &b, sizeof(UserCmd)) == 0; }

void check_serialization(const UserCmd& c, u64 seed) {
    u8 wire[kUserCmdWireBytes];
    usercmd_serialize(c, wire);
    const UserCmd back = usercmd_deserialize(wire);
    check(bytes_equal(back, c) && back == c && usercmd_hash(back, seed) == usercmd_hash(c, seed));
}

// Dequantised angles of a command whose pitch is inside the clamp (kMaxPitchSteps is 89.0002 degrees).
void check_angles(const UserCmd& c) {
    const f32 max_pitch = grim::u16_to_angle_signed(static_cast<u16>(kMaxPitchSteps));
    const grim::Angles a = usercmd_angles(c);
    check(std::fabs(a.pitch) <= max_pitch && a.yaw >= 0.0f && a.yaw < 360.0f && a.roll == 0.0f);
}

void check_sanitize(const UserCmd& c) {
    UserCmd s = c;
    check(usercmd_sanitize(s) == !bytes_equal(s, c));
    UserCmd want = c;  // the moves and the pitch clamped, unknown buttons cleared, the rest untouched
    want.forward = std::max<i8>(c.forward, -kMoveAxisMax);
    want.side = std::max<i8>(c.side, -kMoveAxisMax);
    want.up = std::max<i8>(c.up, -kMoveAxisMax);
    want.buttons = static_cast<u16>(c.buttons & kButtonMaskValid);
    want.pitch = static_cast<u16>(std::clamp<i32>(static_cast<i16>(c.pitch), -kMaxPitchSteps, kMaxPitchSteps));
    check(bytes_equal(s, want));
    check_angles(s);
}

// Only the angles change, and the pitch is already within the sanitiser's clamp.
void check_set_angles(const UserCmd& before, f32 pitch, f32 yaw) {
    UserCmd c = before;
    usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    check_angles(c);
    c.pitch = before.pitch;
    c.yaw = before.yaw;
    check(bytes_equal(c, before));
}

// A chain of deltas, each command against the one before (the first against zero), decoded in place.
void check_delta_chain(const UserCmd* cmds, u32 count) {
    u8 buf[kMaxCmds * 64];
    grim::BitWriter w(buf, sizeof(buf));
    UserCmd prev{};
    for (u32 i = 0; i < count; ++i) {
        const u32 changed = net_delta_changed_fields(usercmd_fields(), &prev, &cmds[i]);
        check((changed == 0) == (prev == cmds[i]) && wire_equal(usercmd_fields(), &prev, &cmds[i]) == (changed == 0));
        check(net_delta_write(w, prev, cmds[i]) == changed);
        prev = cmds[i];
    }
    check(!w.overflowed());
    grim::BitReader r(buf, w.bytes_written());
    UserCmd cur{};
    for (u32 i = 0; i < count; ++i) check(net_delta_read(r, cur, cur) && bytes_equal(cur, cmds[i]));
    check(r.bits_read() == w.bits_written());
}

void check_hostile_deltas(std::string_view stream) {
    grim::BitReader r(stream.data(), stream.size());
    UserCmd base{};
    for (int i = 0; i < 64 && !r.at_end(); ++i) {
        UserCmd out;
        const usize before = r.bits_read();
        if (!net_delta_read(r, base, out)) {
            check(r.has_error());
            break;
        }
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

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    check(net_fields_self_check());
    return init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in(data, size);
    const u32 count = 1u + in.u8() % kMaxCmds;
    UserCmd cmds[kMaxCmds];
    f32 angles[kMaxCmds][2] = {};
    for (u32 i = 0; i < count; ++i) {
        cmds[i] = read_cmd(in);
        angles[i][0] = in.f32();
        angles[i][1] = in.f32();
    }
    const u64 seed = in.u64();
    for (u32 i = 0; i < count; ++i) {
        const UserCmd& c = cmds[i];
        check_serialization(c, seed);
        check_sanitize(c);
        check_set_angles(c, angles[i][0], angles[i][1]);
        const UserCmd& other = cmds[(i + 1) % count];
        check(usercmd_equal(c, other) == bytes_equal(c, other));
    }
    check_delta_chain(cmds, count);
    check_hostile_deltas(in.rest());
    return 0;
}

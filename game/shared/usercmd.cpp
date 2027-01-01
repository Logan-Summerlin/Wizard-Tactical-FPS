// UserCmd helpers (see usercmd.h).
#include "game/shared/usercmd.h"

#include "engine/core/hash.h"

namespace game {

namespace {

f32 clamp_pitch(f32 pitch) {
    if (!(pitch == pitch)) return 0.0f;  // NaN
    return grim::clamp(pitch, -kMaxPitch, kMaxPitch);
}

}  // namespace

void usercmd_set_angles(UserCmd& cmd, const grim::Angles& view) {
    cmd.pitch = grim::angle_to_u16(clamp_pitch(grim::angle_normalize180(view.pitch)));
    cmd.yaw = grim::angle_to_u16(view.yaw);
}

bool usercmd_sanitize(UserCmd& cmd) {
    bool changed = false;
    auto fix_axis = [&changed](i8& axis) {
        if (axis < -kMoveAxisMax) {
            axis = static_cast<i8>(-kMoveAxisMax);
            changed = true;
        }
    };
    fix_axis(cmd.forward);
    fix_axis(cmd.side);
    fix_axis(cmd.up);
    if ((cmd.buttons & ~kButtonMaskValid) != 0) {
        cmd.buttons = static_cast<u16>(cmd.buttons & kButtonMaskValid);
        changed = true;
    }
    // Clamp in quantised steps (kMaxPitch itself quantises to kMaxPitchSteps).
    const i32 steps = static_cast<i16>(cmd.pitch);
    if (steps > kMaxPitchSteps || steps < -kMaxPitchSteps) {
        const i32 fixed = steps > 0 ? kMaxPitchSteps : -kMaxPitchSteps;
        cmd.pitch = static_cast<u16>(static_cast<u32>(fixed) & 0xFFFFu);
        changed = true;
    }
    return changed;
}

bool usercmd_equal(const UserCmd& a, const UserCmd& b) {
    return a.command_number == b.command_number && a.tick == b.tick && a.pitch == b.pitch && a.yaw == b.yaw &&
           a.forward == b.forward && a.side == b.side && a.up == b.up && a.fire_fraction == b.fire_fraction &&
           a.buttons == b.buttons && a.item_select == b.item_select && a.view_fraction == b.view_fraction;
}

u64 usercmd_hash(const UserCmd& cmd, u64 seed) {
    // Serialise explicitly (little-endian field order) instead of hashing the
    // struct bytes, so the hash does not depend on the host's endianness.
    u8 bytes[sizeof(UserCmd)];
    usize n = 0;
    auto put = [&](u64 v, usize size) {
        for (usize i = 0; i < size; ++i) bytes[n++] = static_cast<u8>(v >> (8 * i));
    };
    put(cmd.command_number, 4);
    put(cmd.tick, 4);
    put(cmd.pitch, 2);
    put(cmd.yaw, 2);
    put(static_cast<u8>(cmd.forward), 1);
    put(static_cast<u8>(cmd.side), 1);
    put(static_cast<u8>(cmd.up), 1);
    put(cmd.fire_fraction, 1);
    put(cmd.buttons, 2);
    put(cmd.item_select, 1);
    put(cmd.view_fraction, 1);
    return grim::hash_bytes(bytes, n, seed);
}

}  // namespace game

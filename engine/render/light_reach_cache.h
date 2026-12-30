// Which faces the dynamic lights reach, remembered from frame to frame. A light that stands still (a torch in someone's
// hand, a burning field, a barrier) would otherwise trace the same lines through the map in every frame.
#pragma once

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/lights.h"

namespace grim {

class LightReachCache {
public:
    void init(u32 faces, MemTag tag) {
        known_ = Array<u32>(tag);
        reached_ = Array<u32>(tag);
        known_.resize(faces, 0);
        reached_.resize(faces, 0);
        used_ = 0;
        last_count_ = 0;
    }
    void reset() {
        known_.reset();
        reached_.reset();
    }

    // The lights of a new frame. `serial` changes whenever a line that was free may be blocked now, or the other way
    // round: a door moved.
    void begin_frame(const DynamicLight* lights, u32 count, u64 serial) {
        if (serial != serial_) used_ = 0;
        serial_ = serial;
        u32 kept = 0;
        for (u32 i = 0; i < count; ++i) {
            slot_[i] = kNoSlot;
            for (u32 s = 0; s < kMaxDynamicLights && slot_[i] == kNoSlot; ++s) {
                if ((used_ & (1u << s)) && slots_[s].same(lights[i])) slot_[i] = static_cast<u8>(s);
            }
            if (slot_[i] != kNoSlot) kept |= 1u << slot_[i];
        }
        // A light gets a slot in the second frame it stands still in: one that moves or fades would only waste the work.
        used_ = kept;
        u32 fresh = 0;
        for (u32 i = 0; i < count; ++i) {
            if (slot_[i] != kNoSlot || !stood_still(lights[i])) continue;
            u32 s = 0;
            while (used_ & (1u << s)) ++s;  // one is free: there are as many slots as lights
            slots_[s] = Place{lights[i].origin, lights[i].radius};
            slot_[i] = static_cast<u8>(s);
            used_ |= 1u << s;
            fresh |= 1u << s;
        }
        if (fresh) {
            for (u32& k : known_) k &= ~fresh;
        }
        for (u32 i = 0; i < count; ++i) last_[i] = Place{lights[i].origin, lights[i].radius};
        last_count_ = count;
    }

    // Whether light `light` of this frame reaches `face`: remembered, else `test()`.
    template <typename Test>
    bool reaches(u32 light, u32 face, const Test& test) {
        if (slot_[light] == kNoSlot) return test();
        const u32 bit = 1u << slot_[light];
        if (!(known_[face] & bit)) {
            known_[face] |= bit;
            reached_[face] = test() ? reached_[face] | bit : reached_[face] & ~bit;
        }
        return (reached_[face] & bit) != 0;
    }

private:
    static constexpr u8 kNoSlot = 0xFF;
    static_assert(kMaxDynamicLights <= 32);
    struct Place {
        Vec3 origin;
        f32 radius = 0.0f;
        bool same(const DynamicLight& l) const { return origin == l.origin && radius == l.radius; }
    };
    bool stood_still(const DynamicLight& l) const {
        for (u32 i = 0; i < last_count_; ++i) {
            if (last_[i].same(l)) return true;
        }
        return false;
    }

    Array<u32> known_;    // per face: a bit per slot whose answer is known
    Array<u32> reached_;  // per face: the answers
    Place slots_[kMaxDynamicLights];
    u32 used_ = 0;
    u8 slot_[kMaxDynamicLights] = {};  // of this frame's lights
    Place last_[kMaxDynamicLights];    // the lights of the frame before
    u32 last_count_ = 0;
    u64 serial_ = 0;
};

}  // namespace grim

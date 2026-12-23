// Helpers for tests/unit/netproto: random replicated states.
#pragma once

#include <vector>

#include "engine/core/rng.h"
#include "game/shared/net_snapshot.h"

namespace netproto_test {

using namespace game;
using grim::Vec3;

inline Vec3 random_vec(grim::Rng& rng, f32 range) {
    // One draw per statement: argument evaluation order differs between compilers.
    const f32 x = rng.range_f32(-range, range);
    const f32 y = rng.range_f32(-range, range);
    const f32 z = rng.range_f32(-range, range);
    return Vec3(x, y, z);
}

// Gives `count` random fields of the table random values (finite floats); all of them when count is the table's.
inline void edit_random_fields(grim::Rng& rng, const NetFieldTable& t, void* object, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        const NetField& f = t.fields[count == t.count ? i : rng.next_below(t.count)];
        while (!net_field_store(f, object, rng.next_u32())) {
        }
    }
}

// `count` entities with random states and ascending numbers, `step` apart.
inline std::vector<SnapshotEntity> random_entities(grim::Rng& rng, u32 count, u32 step) {
    std::vector<SnapshotEntity> out(count);
    for (u32 i = 0; i < count; ++i) {
        edit_random_fields(rng, entity_state_fields(), &out[i].state, entity_state_fields().count);
        out[i].number = out[i].state.number = static_cast<u16>(1 + i * step);
    }
    return out;
}

}  // namespace netproto_test

// Helpers for tests/unit/netproto: random replicated states.
#pragma once

#include <cmath>

#include "engine/core/rng.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/usercmd.h"

namespace netproto_test {

using game::EntityState;
using game::f32;
using game::i16;
using game::i32;
using game::PlayerState;
using game::u16;
using game::u32;
using game::u8;
using grim::Vec3;

inline f32 angle_error(f32 a, f32 b) {
    f32 d = std::fmod(std::fabs(a - b), 360.0f);
    return d > 180.0f ? 360.0f - d : d;
}

inline Vec3 random_vec(grim::Rng& rng, f32 range) {
    // One draw per statement: argument evaluation order differs between compilers.
    const f32 x = rng.range_f32(-range, range);
    const f32 y = rng.range_f32(-range, range);
    const f32 z = rng.range_f32(-range, range);
    return Vec3(x, y, z);
}

inline EntityState random_entity_state(grim::Rng& rng) {
    EntityState s{};
    s.number = static_cast<u16>(rng.range_i32(1, 2047));
    s.type = static_cast<u8>(rng.range_i32(1, 18));
    s.team = static_cast<u8>(rng.range_i32(0, 2));
    s.handle = rng.next_u32();
    s.origin = random_vec(rng, 8000.0f);
    s.velocity = random_vec(rng, 600.0f);
    s.angles[0] = rng.range_f32(-89.0f, 89.0f);
    s.angles[1] = rng.range_f32(0.0f, 360.0f);
    s.model_id = static_cast<u16>(rng.range_i32(0, 255));
    s.owner = static_cast<u16>(rng.range_i32(0, 2048));
    s.anim_seq = static_cast<u16>(rng.range_i32(0, 40));
    s.anim_cycle = static_cast<u8>(rng.next_u32());
    s.solid = static_cast<u8>(rng.range_i32(0, 2));
    for (int a = 0; a < 3; ++a) {
        s.mins[a] = static_cast<i16>(rng.range_i32(-64, 0));
        s.maxs[a] = static_cast<i16>(rng.range_i32(0, 64));
    }
    s.brush_model = static_cast<i16>(rng.range_i32(-1, 40));
    s.effect_bits = static_cast<u16>(rng.next_u32() & 0x0FFF);
    s.loop_sound = static_cast<u16>(rng.range_i32(0, 255));
    s.event_seq = static_cast<u8>(rng.next_u32());
    s.duck_frac = static_cast<u8>(rng.next_u32());
    s.held_item = static_cast<u16>(rng.range_i32(0, 64));
    if (rng.next_bool()) {
        s.pos.type = static_cast<game::TrajectoryType>(rng.range_i32(0, 3));
        s.pos.start_tick = rng.next_u32() >> 8;
        s.pos.duration = static_cast<u32>(rng.range_i32(0, 600));
        s.pos.gravity = rng.range_f32(0.0f, 800.0f);
        s.pos.base = random_vec(rng, 8000.0f);
        s.pos.delta = random_vec(rng, 2000.0f);
    }
    return s;
}

// Changes `n` random things.
inline void mutate_entity_state(grim::Rng& rng, EntityState& s, int n) {
    for (int i = 0; i < n; ++i) {
        switch (rng.range_i32(0, 9)) {
            case 0: s.origin = s.origin + random_vec(rng, 20.0f); break;
            case 1: s.velocity = random_vec(rng, 400.0f); break;
            case 2: s.angles[1] = rng.range_f32(0.0f, 360.0f); break;
            case 3: s.anim_cycle = static_cast<u8>(rng.next_u32()); break;
            case 4: s.effect_bits ^= static_cast<u16>(1u << rng.range_i32(0, 11)); break;
            case 5: s.event_seq = static_cast<u8>(s.event_seq + 1); break;
            case 6: s.duck_frac = static_cast<u8>(rng.next_u32()); break;
            case 7: s.pos.base = random_vec(rng, 8000.0f); break;
            case 8: s.handle = rng.next_u32(); break;
            default: s.model_id = static_cast<u16>(rng.range_i32(0, 255)); break;
        }
    }
}

inline f32 random_float(grim::Rng& rng) {
    switch (rng.range_i32(0, 4)) {
        case 0: return 0.0f;
        case 1: return static_cast<f32>(rng.range_i32(-5000, 5000));
        case 2: return -0.0f;
        default: return rng.range_f32(-5000.0f, 5000.0f);
    }
}

inline PlayerState random_player_state(grim::Rng& rng) {
    PlayerState p{};
    f32* pm = reinterpret_cast<f32*>(&p.pm);
    for (int i = 0; i < 20; ++i) pm[i] = random_float(rng);  // origin .. step_distance
    p.pm.ground_model = rng.range_i32(-40, 40);
    p.pm.ground_brush = rng.range_i32(-1, 100000);
    p.pm.ground_contents = rng.next_u32();
    p.pm.flags = rng.next_u32() & 0x7F;
    p.pm.water_level = static_cast<u32>(rng.range_i32(0, 3));
    p.pm.water_contents = rng.next_u32() & 0xFF;
    p.pm.air_ticks = rng.next_u32() >> 2;
    p.command_number = rng.next_u32();
    p.entity = static_cast<u16>(rng.range_i32(1, 32));
    p.slot = static_cast<u8>(rng.range_i32(0, 31));
    p.team = static_cast<u8>(rng.range_i32(0, 2));
    p.health = static_cast<i16>(rng.range_i32(0, 100));
    p.ward = static_cast<i16>(rng.range_i32(0, 100));
    p.alive = static_cast<u8>(rng.range_i32(0, 1));
    p.held_index = static_cast<u8>(rng.range_i32(0, 7));
    p.inventory_count = static_cast<u8>(rng.range_i32(0, 8));
    for (u16& item : p.inventory) item = static_cast<u16>(rng.range_i32(0, 64));
    p.item_move_speed = random_float(rng);
    p.speed_scale = rng.range_f32(0.0f, 1.0f);
    p.item_switch_tick = rng.next_u32();
    for (u32& t : p.status_end_tick) t = rng.next_bool() ? 0 : rng.next_u32();
    p.view_height = random_float(rng);
    p.punch_angles[1] = random_float(rng);
    p.forced_angles[1] = random_float(rng);
    p.forced_angles_seq = rng.next_u32();
    p.flags = static_cast<u16>(rng.next_u32());
    p.kills = static_cast<u16>(rng.next_u32());
    p.spell.heat = rng.range_f32(0.0f, 1.0f);
    p.spell.charges[2] = static_cast<u16>(rng.next_u32());
    p.spell.next_cast_tick = rng.next_u32();
    return p;
}

inline game::UserCmd random_cmd(grim::Rng& rng, u32 number, u32 tick) {
    game::UserCmd c{};
    c.command_number = number;
    c.tick = tick;
    c.pitch = static_cast<u16>(rng.next_u32());
    c.yaw = static_cast<u16>(rng.next_u32());
    c.forward = static_cast<game::i8>(rng.range_i32(-127, 127));
    c.side = static_cast<game::i8>(rng.range_i32(-127, 127));
    c.up = static_cast<game::i8>(rng.range_i32(-127, 127));
    c.fire_fraction = static_cast<u8>(rng.next_u32());
    c.buttons = static_cast<u16>(rng.next_u32() & 0x7FF);
    c.item_select = static_cast<u8>(rng.range_i32(0, 8));
    c.interp_ticks = 2;
    return c;
}

}  // namespace netproto_test

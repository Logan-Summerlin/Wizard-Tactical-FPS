// Shared helpers for tests/unit/game: tiny programmatic maps (CollisionBuilder
// brushes + entity text -> GbspWriter -> GameWorld) and command helpers.
#pragma once

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/array.h"
#include "engine/core/math.h"
#include "game/server/game_world.h"
#include "game/shared/usercmd.h"

namespace gtest {

using grim::f32;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::Vec3;

// Builds a .gbsp in memory: world brushes, brush models and entities.
struct MapBuilder {
    grim::CollisionBuilder col;
    std::string ents = "{\n\"classname\" \"worldspawn\"\n\"message\" \"test map\"\n}\n";

    void world_box(Vec3 mins, Vec3 maxs, u32 contents = grim::gbsp::kContentsSolid) {
        col.add_box(mins, maxs, contents);
    }

    // A brush model made of one box. Returns its model index N ("*N").
    u32 model_box(Vec3 mins, Vec3 maxs, u32 contents = grim::gbsp::kContentsSolid) {
        const u32 m = col.begin_model(Vec3());
        col.add_box(mins, maxs, contents);
        col.end_model();
        return m;
    }

    // Appends one entity; `kv` is the inner text ("\"classname\" \"x\"\n...").
    void entity(const std::string& kv) { ents += "{\n" + kv + "}\n"; }

    static std::string kv(const char* key, const std::string& value) {
        return std::string("\"") + key + "\" \"" + value + "\"\n";
    }
    static std::string vec(Vec3 v) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%g %g %g", static_cast<double>(v.x), static_cast<double>(v.y),
                      static_cast<double>(v.z));
        return buf;
    }
    static std::string model(u32 n) { return "*" + std::to_string(n); }

    // A closed room: floor top at z = 0, walls and ceiling.
    void room(Vec3 mins, Vec3 maxs) {
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z - 32), Vec3(maxs.x + 32, maxs.y + 32, mins.z));  // floor
        world_box(Vec3(mins.x - 32, mins.y - 32, maxs.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z + 32));  // ceiling
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z), Vec3(mins.x, maxs.y + 32, maxs.z));            // -x
        world_box(Vec3(maxs.x, mins.y - 32, mins.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z));            // +x
        world_box(Vec3(mins.x, mins.y - 32, mins.z), Vec3(maxs.x, mins.y, maxs.z));                      // -y
        world_box(Vec3(mins.x, maxs.y, mins.z), Vec3(maxs.x, maxs.y + 32, maxs.z));                      // +y
    }

    std::vector<grim::u8> build(const char* name = "testmap", u64 checksum = 0x1234) {
        const grim::CollisionData& d = col.data();
        GRIM_UNUSED(d);
        grim::GbspWriter w;
        w.set_source(name, checksum);
        w.set_entities(ents);
        w.set_planes(col.planes());
        w.set_brushes(col.brushes());
        w.set_brush_sides(col.sides());
        w.set_models(col.models());
        grim::Array<grim::u8> out(grim::MemTag::Tools);
        const grim::Status st = w.write(out);
        REQUIRE(st.ok());
        return std::vector<grim::u8>(out.data(), out.data() + out.size());
    }
};

inline std::unique_ptr<game::GameWorld> make_world(const std::vector<grim::u8>& bytes,
                                                   const game::GameWorldConfig& cfg = game::GameWorldConfig(),
                                                   const char* name = "testmap") {
    auto w = std::make_unique<game::GameWorld>();
    const grim::Status st = w->load_map_from_memory(grim::Span<const grim::u8>(bytes.data(), bytes.size()), name, cfg);
    if (!st) FAIL(st.error().message);
    return w;
}

inline game::UserCmd cmd(f32 yaw, f32 pitch = 0.0f, grim::i8 fwd = 0, grim::i8 side = 0, u16 buttons = 0) {
    game::UserCmd c{};
    game::usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    c.forward = fwd;
    c.side = side;
    c.buttons = buttons;
    return c;
}

// Runs `ticks` ticks feeding the same command to `slot` each tick.
inline void run(game::GameWorld& w, i32 slot, const game::UserCmd& c, u32 ticks) {
    for (u32 i = 0; i < ticks; ++i) {
        if (slot >= 0) w.set_player_cmd(static_cast<u32>(slot), c);
        w.run_tick();
    }
}

// Moves a player to `origin` (hull centre) and drops it to the floor.
inline void place(game::GameWorld& w, u32 slot, Vec3 origin) {
    game::PlayerComponent* p = w.player(slot);
    REQUIRE(p);
    p->pm = game::pmove_spawn_state(origin);
    game::CollisionPmoveWorld pw(&w.collision());
    game::pmove_drop_to_floor(p->pm, w.move_vars(), pw);
    w.entity(w.player_handle(slot))->origin = p->pm.origin;
}

inline u32 count_events(const game::GameWorld& w, game::GameEventType type) { return w.events().count_of(type); }

}  // namespace gtest

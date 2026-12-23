// Shared helpers of the tests that run a GameWorld (game, spells, bots, replay): small programmatic maps
// (CollisionBuilder brushes + entity text -> GbspWriter), commands and player placement.
#pragma once

#include <doctest.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/array.h"
#include "engine/core/hash.h"
#include "engine/core/math.h"
#include "game/server/game_world.h"
#include "game/shared/usercmd.h"

namespace gtest {

using grim::f32;
using grim::i32;
using grim::i8;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::Vec3;

// Builds a .gbsp in memory: world brushes, brush models and entities. Its checksum is a hash of every call's inputs, so a
// changed map refuses the demos recorded on the old one.
struct MapBuilder {
    grim::CollisionBuilder col;
    std::string ents;
    grim::Hasher64 inputs{0x5245504C41594D50ull};

    explicit MapBuilder(const char* title = "test map") {
        ents = std::string("{\n\"classname\" \"worldspawn\"\n\"message\" \"") + title + "\"\n}\n";
    }

    void world_box(Vec3 mins, Vec3 maxs, u32 contents = grim::gbsp::kContentsSolid) {
        hash_box(1, mins, maxs, contents);
        col.add_box(mins, maxs, contents);
    }
    // A brush model made of one box. Returns its model index N ("*N").
    u32 model_box(Vec3 mins, Vec3 maxs, u32 contents = grim::gbsp::kContentsSolid) {
        hash_box(2, mins, maxs, contents);
        const u32 m = col.begin_model(Vec3());
        col.add_box(mins, maxs, contents);
        col.end_model();
        return m;
    }
    // A closed room: floor top at mins.z, walls and ceiling 32 thick.
    void room(Vec3 mins, Vec3 maxs) {
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z - 32), Vec3(maxs.x + 32, maxs.y + 32, mins.z));
        world_box(Vec3(mins.x - 32, mins.y - 32, maxs.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z + 32));
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z), Vec3(mins.x, maxs.y + 32, maxs.z));
        world_box(Vec3(maxs.x, mins.y - 32, mins.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z));
        world_box(Vec3(mins.x, mins.y - 32, mins.z), Vec3(maxs.x, mins.y, maxs.z));
        world_box(Vec3(mins.x, maxs.y, mins.z), Vec3(maxs.x, maxs.y + 32, maxs.z));
    }

    // Appends one entity; `keys`: "key value; key value; ..." (a value may hold spaces).
    void entity(const char* classname, std::string_view keys = {}) {
        ents += std::string("{\n\"classname\" \"") + classname + "\"\n";
        while (!keys.empty()) {
            const size_t end = keys.find(';');
            std::string_view pair = keys.substr(0, end);
            keys.remove_prefix(end == std::string_view::npos ? keys.size() : end + 1);
            while (pair.starts_with(' ')) pair.remove_prefix(1);
            const size_t space = pair.find(' ');
            ents += "\"" + std::string(pair.substr(0, space)) + "\" \"" + std::string(pair.substr(space + 1)) + "\"\n";
        }
        ents += "}\n";
    }
    // An entity of brush model `model`.
    void entity(const char* classname, u32 model, const std::string& keys = {}) {
        entity(classname, "model *" + std::to_string(model) + (keys.empty() ? "" : "; ") + keys);
    }
    // An entity at a point, with an angle.
    void entity_at(const char* classname, Vec3 origin, f32 yaw, const std::string& keys = {}) {
        entity(classname, "origin " + vec(origin) + "; angle " + num(yaw) + (keys.empty() ? "" : "; ") + keys);
    }
    void spawn(Vec3 origin, f32 yaw = 0.0f, const char* classname = "info_player_start") {
        entity_at(classname, origin, yaw);
    }

    static std::string num(f32 v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
        return buf;
    }
    static std::string vec(Vec3 v) { return num(v.x) + " " + num(v.y) + " " + num(v.z); }

    std::vector<u8> build(const char* name = "testmap", u64 checksum = 0) {
        inputs.update(ents.data(), ents.size());
        inputs.update(name, std::strlen(name));
        grim::GbspWriter w;
        w.set_source(name, checksum ? checksum : inputs.digest());
        w.set_entities(ents);
        w.set_planes(col.planes());
        w.set_brushes(col.brushes());
        w.set_brush_sides(col.sides());
        w.set_models(col.models());
        grim::Array<u8> out(grim::MemTag::Tools);
        REQUIRE(w.write(out).ok());
        return std::vector<u8>(out.data(), out.data() + out.size());
    }

private:
    void hash_box(u32 tag, Vec3 mins, Vec3 maxs, u32 contents) {
        const f32 v[6] = {mins.x, mins.y, mins.z, maxs.x, maxs.y, maxs.z};
        inputs.update(&tag, sizeof(tag));
        inputs.update(v, sizeof(v));
        inputs.update(&contents, sizeof(contents));
    }
};

inline grim::Span<const u8> as_span(const std::vector<u8>& bytes) { return {bytes.data(), bytes.size()}; }

inline std::unique_ptr<game::GameWorld> make_world(const std::vector<u8>& bytes,
                                                   const game::GameWorldConfig& cfg = game::GameWorldConfig(),
                                                   const char* name = "testmap") {
    auto w = std::make_unique<game::GameWorld>();
    const grim::Status st = w->load_map_from_memory(as_span(bytes), name, cfg);
    if (!st) FAIL(st.error().message);
    return w;
}

inline game::UserCmd cmd(f32 yaw, f32 pitch = 0.0f, i8 fwd = 0, i8 side = 0, u16 buttons = 0) {
    game::UserCmd c{};
    game::usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    c.forward = fwd;
    c.side = side;
    c.buttons = buttons;
    return c;
}

// Runs `ticks` ticks feeding the same command to `slot` (< 0: nobody) each tick.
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
    game::pmove_drop_to_floor(p->pm, w.move_vars(), game::CollisionPmoveWorld(&w.collision()));
    w.entity(w.player_handle(slot))->origin = p->pm.origin;
}

// Entity index of the n-th live entity of class `classname` (0: none).
inline u32 find_entity(const game::GameWorld& w, std::string_view classname, u32 n = 0) {
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        if (w.entities().live(i) && w.entities().at(i).classname == classname && n-- == 0) return i;
    }
    return 0;
}

}  // namespace gtest

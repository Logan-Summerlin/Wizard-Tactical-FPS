// Helpers for tests/unit/spells: in-memory maps (CollisionBuilder brushes +
// entity text -> GbspWriter -> GameWorld with the "spells" system), the
// Spike D range layout (shared with content/maps/spike_d.map), commands.
#pragma once

#include <doctest.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/array.h"
#include "engine/core/math.h"
#include "game/server/game_system.h"
#include "game/server/game_world.h"
#include "game/server/sv_spell.h"
#include "game/shared/usercmd.h"

namespace stest {

using grim::f32;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::Vec3;

struct MapBuilder {
    grim::CollisionBuilder col;
    std::string ents = "{\n\"classname\" \"worldspawn\"\n\"message\" \"spell test map\"\n}\n";

    void world_box(Vec3 mins, Vec3 maxs, u32 contents = grim::gbsp::kContentsSolid) {
        col.add_box(mins, maxs, contents);
    }
    u32 model_box(Vec3 mins, Vec3 maxs, u32 contents = grim::gbsp::kContentsSolid) {
        const u32 m = col.begin_model(Vec3());
        col.add_box(mins, maxs, contents);
        col.end_model();
        return m;
    }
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
    static std::string num(f32 v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
        return buf;
    }
    // A closed room: floor top at z = mins.z, walls and ceiling 32 thick.
    void room(Vec3 mins, Vec3 maxs) {
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z - 32), Vec3(maxs.x + 32, maxs.y + 32, mins.z));
        world_box(Vec3(mins.x - 32, mins.y - 32, maxs.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z + 32));
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z), Vec3(mins.x, maxs.y + 32, maxs.z));
        world_box(Vec3(maxs.x, mins.y - 32, mins.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z));
        world_box(Vec3(mins.x, mins.y - 32, mins.z), Vec3(maxs.x, mins.y, maxs.z));
        world_box(Vec3(mins.x, maxs.y, mins.z), Vec3(maxs.x, maxs.y + 32, maxs.z));
    }
    void spawn(Vec3 origin, f32 yaw) {
        entity(kv("classname", "info_player_start") + kv("origin", vec(origin)) + kv("angle", num(yaw)));
    }
    void dummy(Vec3 origin, f32 yaw, int ward, f32 respawn = 0.5f) {
        entity(kv("classname", "info_target_dummy") + kv("origin", vec(origin)) + kv("angle", num(yaw)) +
               kv("ward", std::to_string(ward)) + kv("respawn", num(respawn)));
    }
    std::vector<u8> build(const char* name = "spelltest", u64 checksum = 0x5D5D) {
        grim::GbspWriter w;
        w.set_source(name, checksum);
        w.set_entities(ents);
        w.set_planes(col.planes());
        w.set_brushes(col.brushes());
        w.set_brush_sides(col.sides());
        w.set_models(col.models());
        grim::Array<u8> out(grim::MemTag::Tools);
        const grim::Status st = w.write(out);
        REQUIRE(st.ok());
        return std::vector<u8>(out.data(), out.data() + out.size());
    }
};

// Registers the spell system for the lifetime of the test (worlds created
// inside get spell state at map load).
struct SpellsOn {
    SpellsOn() { game::sv_spells_init(); }
    ~SpellsOn() { game::sv_spells_shutdown(); }
    SpellsOn(const SpellsOn&) = delete;
    SpellsOn& operator=(const SpellsOn&) = delete;
};

inline std::unique_ptr<game::GameWorld> make_world(const std::vector<u8>& bytes,
                                                   const game::GameWorldConfig& cfg = game::GameWorldConfig(),
                                                   const char* name = "spelltest") {
    auto w = std::make_unique<game::GameWorld>();
    const grim::Status st = w->load_map_from_memory(grim::Span<const u8>(bytes.data(), bytes.size()), name, cfg);
    if (!st) FAIL(st.error().message);
    return w;
}

// ---- The Spike D range (content/maps/spike_d.map uses the same numbers) --------------------
inline constexpr f32 kRangeShooterX = -1536.0f;
inline constexpr f32 kRangeDistances[5] = {250.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f};
inline Vec3 range_dummy_origin(u32 k, f32 distance) {
    const f32 deg = -42.0f + 6.0f * static_cast<f32>(k);
    const double rad = static_cast<double>(deg) * 3.14159265358979323846 / 180.0;
    return Vec3(kRangeShooterX + distance * static_cast<f32>(std::cos(rad)), distance * static_cast<f32>(std::sin(rad)),
                40.0f);
}
inline f32 range_dummy_yaw(u32 k) { return -42.0f + 6.0f * static_cast<f32>(k) + 180.0f; }

// Shooter at (-1536, 0), 15 dummies: 5 distances x (no ward, ward, ward + hood).
inline std::vector<u8> build_range_map(f32 respawn = 0.5f) {
    MapBuilder b;
    b.room(Vec3(-1700, -2200, 0), Vec3(1600, 2200, 640));
    b.spawn(Vec3(kRangeShooterX, 0, 40), 0.0f);
    u32 k = 0;
    for (f32 d : kRangeDistances) {
        for (int ward = 0; ward < 3; ++ward, ++k) b.dummy(range_dummy_origin(k, d), range_dummy_yaw(k), ward, respawn);
    }
    return b.build("spike_d_test", 0x5D00);
}

inline game::UserCmd cmd(f32 yaw, f32 pitch = 0.0f, grim::i8 fwd = 0, grim::i8 side = 0, u16 buttons = 0) {
    game::UserCmd c{};
    game::usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    c.forward = fwd;
    c.side = side;
    c.buttons = buttons;
    return c;
}

// Runs one tick with `c` for `slot` (command numbers increase).
inline void tick(game::GameWorld& w, i32 slot, game::UserCmd c, u32* command_number = nullptr) {
    static u32 s_number = 0;
    u32& n = command_number ? *command_number : s_number;
    c.command_number = ++n;
    c.tick = w.tick();
    if (slot >= 0) w.set_player_cmd(static_cast<u32>(slot), c);
    w.run_tick();
}

// Places a player at `origin` (hull centre) and drops it to the floor.
inline void place(game::GameWorld& w, u32 slot, Vec3 origin) {
    game::PlayerComponent* p = w.player(slot);
    REQUIRE(p);
    p->pm = game::pmove_spawn_state(origin);
    game::CollisionPmoveWorld pw(&w.collision());
    game::pmove_drop_to_floor(p->pm, w.move_vars(), pw);
    w.entity(w.player_handle(slot))->origin = p->pm.origin;
}

// Selects inventory item `name` and waits for the deploy.
inline bool select_item(game::GameWorld& w, i32 slot, const char* name, f32 yaw = 0.0f, f32 pitch = 0.0f) {
    game::PlayerComponent* p = w.player(static_cast<u32>(slot));
    for (u32 i = 0; i < p->inventory_count; ++i) {
        if (w.items().at(p->inventory[i]).name.view() != name) continue;
        game::UserCmd c = cmd(yaw, pitch);
        c.item_select = static_cast<u8>(i + 1);
        tick(w, slot, c);
        for (int t = 0; t < 40; ++t) tick(w, slot, cmd(yaw, pitch));
        return w.player(static_cast<u32>(slot))->held_index == i;
    }
    return false;
}

inline u32 count_spell_events(const game::GameWorld& w, u8 kind) {
    u32 n = 0;
    for (const game::GameEvent& e : w.events()) {
        n += (e.type == game::GameEventType::Spell && (e.flags & 0x3F) == kind) ? 1u : 0u;
    }
    return n;
}

}  // namespace stest

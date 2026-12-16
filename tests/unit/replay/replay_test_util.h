// Helpers for the replay regression tests (tests/golden/replay/README.md):
// in-memory maps (a copy of the game tests' MapBuilder whose map checksum is
// a hash of the scenario's own inputs, so editing a scenario map makes old
// demos refuse to play), the process-wide settings the scenarios run with,
// command helpers, golden file I/O, and wrappers over the canonical state
// dump parser/comparator (game/server/sv_state_dump.h, sv_replay.h).
#pragma once

#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/array.h"
#include "engine/core/cvar.h"
#include "engine/core/hash.h"
#include "engine/core/math.h"
#include "game/server/game_world.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_replay.h"
#include "game/server/sv_spell.h"
#include "game/server/sv_state_dump.h"
#include "game/server/sv_sunder.h"
#include "game/shared/spell_defs.h"
#include "game/shared/usercmd.h"
#include "test_support.h"

namespace rtest {

using grim::f32;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::Vec3;

// ---- Maps ------------------------------------------------------------------------------------
// Builds a .gbsp in memory. The map checksum is xxHash64 of every builder
// call's inputs (box coordinates, contents, entity text): identical on every
// compiler, and different as soon as the scenario's geometry or entities change.
struct MapBuilder {
    grim::CollisionBuilder col;
    std::string ents;
    grim::Hasher64 inputs{0x5245504C41594D50ull};  // "REPLAYMP"

    explicit MapBuilder(const char* title = "replay test map") {
        ents = std::string("{\n\"classname\" \"worldspawn\"\n\"message\" \"") + title + "\"\n}\n";
    }

    void hash_box(u32 tag, Vec3 mins, Vec3 maxs, u32 contents) {
        const f32 v[6] = {mins.x, mins.y, mins.z, maxs.x, maxs.y, maxs.z};
        inputs.update(&tag, sizeof(tag));
        inputs.update(v, sizeof(v));
        inputs.update(&contents, sizeof(contents));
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
    void entity(const std::string& kv) { ents += "{\n" + kv + "}\n"; }

    static std::string kv(const char* key, const std::string& value) {
        return std::string("\"") + key + "\" \"" + value + "\"\n";
    }
    static std::string num(f32 v) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
        return buf;
    }
    static std::string vec(Vec3 v) { return num(v.x) + " " + num(v.y) + " " + num(v.z); }
    static std::string model(u32 n) { return "*" + std::to_string(n); }

    // A closed room: floor top at mins.z, walls and ceiling 32 thick.
    void room(Vec3 mins, Vec3 maxs) {
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z - 32), Vec3(maxs.x + 32, maxs.y + 32, mins.z));
        world_box(Vec3(mins.x - 32, mins.y - 32, maxs.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z + 32));
        world_box(Vec3(mins.x - 32, mins.y - 32, mins.z), Vec3(mins.x, maxs.y + 32, maxs.z));
        world_box(Vec3(maxs.x, mins.y - 32, mins.z), Vec3(maxs.x + 32, maxs.y + 32, maxs.z));
        world_box(Vec3(mins.x, mins.y - 32, mins.z), Vec3(maxs.x, mins.y, maxs.z));
        world_box(Vec3(mins.x, maxs.y, mins.z), Vec3(maxs.x, maxs.y + 32, maxs.z));
    }
    void spawn(Vec3 origin, f32 yaw, const char* cls = "info_player_start") {
        entity(kv("classname", cls) + kv("origin", vec(origin)) + kv("angle", num(yaw)));
    }

    std::vector<u8> build(const char* name) {
        inputs.update(ents.data(), ents.size());
        inputs.update(name, std::strlen(name));
        grim::GbspWriter w;
        w.set_source(name, inputs.digest());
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

inline std::unique_ptr<game::GameWorld> make_world(const std::vector<u8>& bytes, const char* name,
                                                   const game::GameWorldConfig& cfg = game::GameWorldConfig()) {
    auto w = std::make_unique<game::GameWorld>();
    const grim::Status st = w->load_map_from_memory(grim::Span<const u8>(bytes.data(), bytes.size()), name, cfg);
    if (!st) FAIL(st.error().message);
    return w;
}

// ---- Process-wide settings ----------------------------------------------------------------------
// The replay scenarios run like the real server: with the "spells" and
// "sunder" game systems, the built-in spell definitions (identical to content/defs/items.gdf,
// checked by the spells tests), the built-in hit boxes and the default lag
// compensation cvars, whatever other tests in the same process changed.
struct ReplayEnvironment {
    std::string unlag, maxunlag, hitbox_model;
    bool spells_were_registered = false;

    ReplayEnvironment() {
        spells_were_registered = game::sv_spells_registered();
        save("sv_unlag", &unlag);
        save("sv_maxunlag", &maxunlag);
        save("sv_hitbox_model", &hitbox_model);
        grim::cvar_set("sv_unlag", "1", grim::CvarSource::Code);
        grim::cvar_set("sv_maxunlag", "0.2", grim::CvarSource::Code);
        grim::cvar_set("sv_hitbox_model", "", grim::CvarSource::Code);
        game::sv_spells_set_definitions_override(game::SpellTable::builtin_gdf());
        game::sv_spells_init();
        game::sv_sunder_init();      // as sv_init: idle outside GameMode::Sunder
        game::sv_archetypes_init();  // ... idle while the rules have archetypes off
        game::sv_minions_init();
    }
    ~ReplayEnvironment() {
        game::sv_minions_shutdown();
        game::sv_archetypes_shutdown();
        game::sv_sunder_shutdown();
        game::sv_spells_set_definitions_override(std::string_view());
        if (!spells_were_registered) game::sv_spells_shutdown();
        restore("sv_unlag", unlag);
        restore("sv_maxunlag", maxunlag);
        restore("sv_hitbox_model", hitbox_model);
    }
    ReplayEnvironment(const ReplayEnvironment&) = delete;
    ReplayEnvironment& operator=(const ReplayEnvironment&) = delete;

private:
    static void save(const char* name, std::string* out) {
        if (grim::Cvar* c = grim::cvar_find(name)) *out = std::string(c->view());
    }
    static void restore(const char* name, const std::string& value) {
        if (grim::cvar_find(name)) grim::cvar_set(name, value, grim::CvarSource::Code);
    }
};

// ---- Commands -----------------------------------------------------------------------------------------
inline game::UserCmd cmd(f32 yaw, f32 pitch = 0.0f, grim::i8 fwd = 0, grim::i8 side = 0, u16 buttons = 0) {
    game::UserCmd c{};
    game::usercmd_set_angles(c, grim::Angles(pitch, yaw, 0.0f));
    c.forward = fwd;
    c.side = side;
    c.buttons = buttons;
    return c;
}

// Yaw/pitch (degrees) from `from` looking at `to`, with the deterministic
// grim::det_atan2 so scripted aim is identical on every compiler.
inline f32 aim_yaw(Vec3 from, Vec3 to) { return grim::rad_to_deg(grim::det_atan2(to.y - from.y, to.x - from.x)); }
inline f32 aim_pitch(Vec3 from, Vec3 to) {
    const f32 dx = to.x - from.x, dy = to.y - from.y;
    const f32 flat = grim::det_sqrt(dx * dx + dy * dy);
    return -grim::rad_to_deg(grim::det_atan2(to.z - from.z, flat));  // positive pitch looks down
}

// ---- Files ---------------------------------------------------------------------------------------------
inline std::string golden_dir() { return grim_test::source_path("tests/golden/replay"); }
inline std::string golden_path(const std::string& name, const char* ext) { return golden_dir() + "/" + name + ext; }

inline bool read_file(const std::string& path, std::string* out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out->resize(size > 0 ? static_cast<size_t>(size) : 0);
    const size_t n = out->empty() ? 0 : std::fread(out->data(), 1, out->size(), f);
    std::fclose(f);
    return n == out->size();
}

inline bool write_file(const std::string& path, const void* data, size_t size) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = size == 0 || std::fwrite(data, 1, size, f) == size;
    return std::fclose(f) == 0 && ok;
}

// Explicit golden updates only: grim_tests_replay --update-goldens with the
// reason in GRIM_REPLAY_UPDATE_REASON (tools/ci/replay.py --update --reason).
inline std::string update_reason() {
    const char* r = std::getenv("GRIM_REPLAY_UPDATE_REASON");
    return grim_test::g_update_goldens && r && r[0] ? std::string(r) : std::string();
}

// ---- Dump helpers -----------------------------------------------------------------------------------------
inline std::string dump_text(const game::GameWorld& w) {
    grim::TextBuilder t(grim::MemTag::Temp);
    game::state_dump_write(w, t);
    return std::string(t.view());
}

inline std::string describe(const game::DumpDifference& d) {
    grim::TextBuilder t(grim::MemTag::Temp);
    game::state_dump_format_difference(d, t);
    return std::string(t.view());
}

inline std::string summary(const game::CheckpointCompareResult& r) {
    grim::TextBuilder t(grim::MemTag::Temp);
    game::checkpoints_format_summary(r, t);
    return std::string(t.view());
}

inline std::string hex64(u64 v) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "0x%016llx", static_cast<unsigned long long>(v));
    return buf;
}

}  // namespace rtest

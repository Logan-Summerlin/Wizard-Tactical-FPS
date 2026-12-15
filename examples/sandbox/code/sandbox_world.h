// The Grimoire sandbox: a second, minimal game on the engine (ADR-0016,
// examples/sandbox/README.md). It exists to prove that a project needs no
// SPELLSTRIKE code: it links only the non-graphical engine modules (core,
// fs, bsp, collision), and tools/ci/check_arch.py forbids any game/ include.
//
// The game: a runner spawns at info_player_start and, every fixed tick,
// steers toward the nearest coin left (item_coin), falls under gravity and
// slides along the world brushes (sidestepping when it runs into a wall
// head-on); touching a coin adds its value to the score. The level is finished when every coin is taken.
//
//   grim::EntitySchema schema;  schema.parse(entities_gdf, "defs/entities.gdf");
//   sandbox::SandboxWorld w;
//   GRIM_TRY(w.load(gbsp_bytes, schema, "coin_room"));
//   while (!w.finished() && w.tick_count() < limit) w.tick();
//
// load() validates the map's entities against the project's entity schema
// (the same validator grimc and defc use) and spawns them through a table of
// registered classes. The simulation is deterministic: the same map and
// tick rate give the same state_hash() on every compiler (no randomness, no
// clocks, entities in index order). Nothing allocates after load().
#pragma once

#include <span>
#include <string_view>

#include "engine/bsp/bsp_map.h"
#include "engine/collision/collision.h"
#include "engine/core/array.h"
#include "engine/core/entity_schema.h"
#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/result.h"

namespace sandbox {

using grim::f32;
using grim::i32;
using grim::u32;
using grim::u64;
using grim::Vec3;

// Runner hull, relative to its origin (the hull centre).
inline constexpr Vec3 kHullMins{-16.0f, -16.0f, -24.0f};
inline constexpr Vec3 kHullMaxs{16.0f, 16.0f, 24.0f};
inline constexpr f32 kRunSpeed = 240.0f;  // units per second
inline constexpr f32 kGravity = 800.0f;   // units per second squared
inline constexpr f32 kPickupRadius = 32.0f;
inline constexpr f32 kDetourSeconds = 0.5f;  // sidestep after running into a wall head-on
inline constexpr u32 kMaxCoins = 256;

struct Coin {
    Vec3 origin;
    u32 value = 1;
    bool taken = false;
};

class SandboxWorld {
public:
    SandboxWorld() = default;
    SandboxWorld(const SandboxWorld&) = delete;
    SandboxWorld& operator=(const SandboxWorld&) = delete;
    SandboxWorld(SandboxWorld&&) = delete;
    SandboxWorld& operator=(SandboxWorld&&) = delete;
    ~SandboxWorld() = default;

    // Loads a compiled map (.gbsp bytes), checks its entities against
    // `schema` and spawns them. Errors: the map does not load, an entity
    // fails the schema (first error in the message), no info_player_start,
    // more than kMaxCoins coins. `tick_rate` is the manifest's (Hz).
    grim::Status load(std::span<const grim::u8> gbsp, const grim::EntitySchema& schema, std::string_view name,
                      u32 tick_rate = static_cast<u32>(grim::kTickRate));

    // One fixed simulation step.
    void tick();

    bool finished() const { return coins_left_ == 0; }
    u32 tick_count() const { return tick_; }
    u32 score() const { return score_; }
    u32 coins_left() const { return coins_left_; }
    u32 coin_count() const { return static_cast<u32>(coins_.size()); }
    const Coin& coin(u32 i) const { return coins_[i]; }
    Vec3 runner_origin() const { return origin_; }
    Vec3 runner_velocity() const { return velocity_; }
    bool on_ground() const { return on_ground_; }
    std::string_view title() const { return title_.view(); }  // worldspawn "message"
    // Hash of the simulation state (bit patterns; equal states, equal hashes).
    u64 state_hash() const;

    // Every class the spawner handles (the schema must declare exactly
    // these; tests/unit/sandbox checks it).
    static u32 spawn_class_count();
    static std::string_view spawn_class_name(u32 index);

private:
    friend struct SandboxSpawner;
    void move(f32 dt);
    i32 nearest_coin() const;

    grim::BspMap map_;
    grim::CollisionWorld collision_;
    grim::Array<Coin> coins_{grim::MemTag::Game};
    grim::FixedString<64> title_;
    Vec3 origin_;
    Vec3 velocity_;
    f32 dt_ = 1.0f / static_cast<f32>(grim::kTickRate);
    u32 tick_ = 0;
    u32 score_ = 0;
    u32 coins_left_ = 0;
    u32 detour_ticks_ = 0;  // > 0: sidestepping to the left
    bool on_ground_ = false;
    bool has_spawn_ = false;
};

}  // namespace sandbox

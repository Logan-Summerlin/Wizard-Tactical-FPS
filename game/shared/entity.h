// Entities: handles, types, the hot common data and sparse component pools
// (PROJECT_PLAN 5.7, docs/design/game.md 2).
//
// A "lite ECS": every entity has one EntityCore record (type, team, flags,
// transform, bounds, owner, model, think time) in a fixed table of
// kMaxEntities slots; type-specific data lives in ComponentPool<T, N>
// objects keyed by the entity index. Nothing here allocates: the table and
// the pools are fixed-size members of the world.
//
//   EntityTable table;
//   EntityHandle h = table.alloc(EntityType::Mover);
//   table.core(h)->origin = ...;
//   movers.add(h.index());
//   ...
//   table.free(h);            // bumps the slot's generation: h is now stale
//
// Index layout: 0 is the world (worldspawn), 1..kMaxPlayers are reserved for
// player slots (entity index = slot + 1, as the netcode expects), dynamic
// entities use the remaining indices from a FIFO free list (delays reuse of a
// freed index so stale handles show up in logs and demos).
//
// Determinism: systems iterate entities by index (0 .. high_water()), never
// by pointer or hash order. alloc() order depends only on the sequence of
// alloc/free calls, so identical inputs give identical indices.
#pragma once

#include "engine/core/math.h"
#include "game/shared/game_types.h"

namespace game {

using grim::Angles;
using grim::Vec3;

// ---- Handle ----------------------------------------------------------------------
// index:11 | generation:21 packed into 32 bits (PROJECT_PLAN 5.7). Generation 0
// is never used, so a zero handle is invalid.
struct EntityHandle {
    static constexpr u32 kIndexBits = 11;
    static constexpr u32 kIndexMask = (1u << kIndexBits) - 1u;
    static constexpr u32 kGenerationMask = (1u << (32 - kIndexBits)) - 1u;

    u32 value = 0;

    static constexpr EntityHandle make(u32 index, u32 generation) {
        EntityHandle h;
        h.value = (index & kIndexMask) | ((generation & kGenerationMask) << kIndexBits);
        return h;
    }
    static constexpr EntityHandle from_packed(u32 packed) {
        EntityHandle h;
        h.value = packed;
        return h;
    }
    constexpr u32 index() const { return value & kIndexMask; }
    constexpr u32 generation() const { return value >> kIndexBits; }
    constexpr bool valid() const { return generation() != 0; }
    constexpr explicit operator bool() const { return valid(); }
    constexpr bool operator==(const EntityHandle&) const = default;
};
static_assert(sizeof(EntityHandle) == 4, "EntityHandle packs into 32 bits");
inline constexpr EntityHandle kNullEntity{};

// ---- Types ------------------------------------------------------------------------
// The first entries follow PROJECT_PLAN 5.7; the rest name the map entities of
// the FGD (14.6) so every spawned entity has a precise type.
enum class EntityType : u8 {
    None = 0,      // free slot
    World,         // index 0: worldspawn
    Player,        // player slots (humans and bots)
    Projectile,    // Spike D: fireballs, bolts, thrown runes (ProjectileComponent)
    AreaField,     // fog, fire pools, frost fields (later)
    Minion,        // skeletons, thralls (Phase 3)
    Barrier,       // Arcane Barrier (later)
    DroppedItem,   // dropped foci/wands (later)
    RiftSeed,      // Sunder objective (Phase 3)
    Corpse,        // persistent bodies (later)
    Mover,         // func_door, func_plat, func_portcullis (MoverComponent)
    Trigger,       // trigger_hurt/push/teleport, func_buyzone, func_nexus, func_water (TriggerComponent)
    Info,          // spawn points, teleport destinations, info_map_params, info_nav_hint
    Dummy,         // info_target_dummy (DummyComponent)
    Brush,         // func_wall, func_breakable, other static brush entities (BreakableComponent when breakable)
    Light,         // switchable light / light_spot, light_style_controller (LightComponent)
    Sound,         // ambient_sound
    Effect,        // env_glow, env_sprite, env_fog_*, env_cubemap, env_3dsky_camera
    Prop,          // prop_static
    Count
};

const char* entity_type_name(EntityType type);

// ---- Flags --------------------------------------------------------------------------
enum EntityFlags : u16 {
    kEntSolid = 1u << 0,        // blocks movement (characters: hull; brushes: collision model solid)
    kEntDamageable = 1u << 1,   // apply_damage accepts it
    kEntDead = 1u << 2,         // dead character / broken brush (not solid, not damageable)
    kEntHidden = 1u << 3,       // not sent to clients (server-only helpers)
    kEntStatic = 1u << 4,       // never moves (map data the client can also read from the .gbsp)
    kEntTeleported = 1u << 5,   // moved discontinuously this tick (no interpolation); cleared each tick
    kEntNoclip = 1u << 6,       // noclip cheat (players)
    kEntGod = 1u << 7,          // god cheat (players)
    kEntBot = 1u << 8,          // player driven by a server-side bot brain
    kEntStartOff = 1u << 9,     // spawnflag "start off" was set (lights, triggers, sounds)
    kEntDisabled = 1u << 10,    // switched off (triggers, sounds, sprites)
};

// ---- Hot common data -----------------------------------------------------------------
// Plain data; 4-byte aligned fields, explicit padding. bounds are relative to
// `origin` (characters: the current hull; brush entities: the model's bounds
// at its current transform minus origin).
struct EntityCore {
    EntityType type = EntityType::None;
    u8 team = kTeamNone;
    u16 flags = 0;            // EntityFlags
    u32 generation = 0;       // current generation of this slot (0 = never used)
    Vec3 origin;
    Vec3 velocity;
    Angles angles;            // degrees (pitch, yaw, roll); positive pitch looks down
    Vec3 mins;                // bounds relative to origin
    Vec3 maxs;
    EntityHandle owner;       // who spawned it (projectiles: the caster)
    u32 model_id = 0;         // ConfigStrings model index (0 = none)
    u32 next_think = 0;       // tick at which the entity's think callback runs (0 = never)
    i32 brush_model = -1;     // collision model index (*N) for brush entities, -1 otherwise
    i32 map_entity = -1;      // index in the map's entity lump, -1 for runtime entities
    u16 targetname = 0;       // NameTable id (0 = none)
    u16 target = 0;           // NameTable id (0 = none)
    u16 loop_sound = 0;       // ConfigStrings sound index of a looping sound (0 = none)
    u16 effect_bits = 0;      // EntityEffectBits (entity_state.h)
    u16 anim_seq = 0;         // animation sequence (characters)
    u8 anim_cycle = 0;        // 0..255 phase of anim_seq
    u8 event_type = 0;        // last per-entity event (EntityState parity events)
    u8 event_parm = 0;
    u8 event_seq = 0;         // incremented per entity event (2-bit parity on the wire)
    u16 spawn_index = 0;      // order of creation within the map (diagnostics)
    u32 spawn_tick = 0;       // tick the entity was created
    const char* classname = "";  // static string (FGD class name or a runtime name)

    bool has(u16 flag) const { return (flags & flag) != 0; }
    grim::Bounds abs_bounds() const { return grim::Bounds(origin + mins, origin + maxs); }
};

// ---- Entity table -------------------------------------------------------------------
class EntityTable {
public:
    static constexpr u32 kWorldIndex = 0;
    static constexpr u32 kFirstPlayerIndex = 1;
    static constexpr u32 kFirstDynamicIndex = 1 + kMaxPlayers;

    EntityTable() { clear(); }

    // Frees everything and resets every generation (a new map starts from the
    // same state, which keeps demos and replays deterministic).
    void clear();

    // Allocates a dynamic entity (index >= kFirstDynamicIndex). Returns an
    // invalid handle when the table is full. The core is reset to defaults
    // with `type` set.
    EntityHandle alloc(EntityType type);
    // Allocates a specific reserved index (the world, player slots). Fails if
    // the index is in use or not a reserved index.
    EntityHandle alloc_reserved(u32 index, EntityType type);
    // Frees the entity; stale or invalid handles are ignored (returns false).
    bool free(EntityHandle handle);

    // nullptr for stale/invalid handles.
    EntityCore* core(EntityHandle handle);
    const EntityCore* core(EntityHandle handle) const;
    // Slot access by index (type None = free).
    EntityCore& at(u32 index) { return entities_[index < kMaxEntities ? index : 0]; }
    const EntityCore& at(u32 index) const { return entities_[index < kMaxEntities ? index : 0]; }
    bool live(u32 index) const { return index < kMaxEntities && entities_[index].type != EntityType::None; }
    // Handle of the live entity in slot `index` (invalid if free).
    EntityHandle handle_of(u32 index) const;
    bool valid(EntityHandle handle) const { return core(handle) != nullptr; }

    // One past the highest index ever allocated since clear(): iterate
    // `for (u32 i = 0; i < high_water(); ++i) if (live(i)) ...`.
    u32 high_water() const { return high_water_; }
    u32 live_count() const { return live_count_; }
    u32 free_count() const { return free_count_; }

private:
    void reset_core(u32 index, EntityType type);

    EntityCore entities_[kMaxEntities];
    u16 next_free_[kMaxEntities];  // FIFO free list links (dynamic indices only)
    u16 free_head_ = 0;
    u16 free_tail_ = 0;
    u32 free_count_ = 0;
    u32 live_count_ = 0;
    u32 high_water_ = 0;
    u16 spawn_counter_ = 0;
};

// ---- Sparse component pool ---------------------------------------------------------------
// Up to N components of type T keyed by entity index, stored densely.
// add() value-initialises the component. Iterate by entity index for
// deterministic order (for (i < table.high_water()) if (T* c = pool.get(i))),
// or densely (dense order depends only on the add/remove sequence).
template <typename T, u32 N>
class ComponentPool {
    static_assert(N > 0 && N < 0xFFFFu, "ComponentPool capacity");

public:
    static constexpr u16 kNoSlot = 0xFFFFu;

    ComponentPool() { clear(); }

    void clear() {
        for (u32 i = 0; i < kMaxEntities; ++i) slot_of_[i] = kNoSlot;
        for (u32 i = 0; i < N; ++i) entity_of_[i] = 0;
        count_ = 0;
    }
    static constexpr u32 capacity() { return N; }
    u32 size() const { return count_; }
    bool full() const { return count_ >= N; }

    // Adds (or returns the existing) component of `entity`; nullptr when the
    // pool is full or the index is out of range.
    T* add(u32 entity) {
        if (entity >= kMaxEntities) return nullptr;
        if (slot_of_[entity] != kNoSlot) return &items_[slot_of_[entity]];
        if (count_ >= N) return nullptr;
        const u32 slot = count_++;
        slot_of_[entity] = static_cast<u16>(slot);
        entity_of_[slot] = static_cast<u16>(entity);
        items_[slot] = T{};
        return &items_[slot];
    }
    // Removes the component (swap with the last dense element).
    void remove(u32 entity) {
        if (entity >= kMaxEntities || slot_of_[entity] == kNoSlot) return;
        const u32 slot = slot_of_[entity];
        const u32 last = count_ - 1;
        if (slot != last) {
            items_[slot] = items_[last];
            entity_of_[slot] = entity_of_[last];
            slot_of_[entity_of_[slot]] = static_cast<u16>(slot);
        }
        slot_of_[entity] = kNoSlot;
        items_[last] = T{};
        --count_;
    }
    bool has(u32 entity) const { return entity < kMaxEntities && slot_of_[entity] != kNoSlot; }
    T* get(u32 entity) { return has(entity) ? &items_[slot_of_[entity]] : nullptr; }
    const T* get(u32 entity) const { return has(entity) ? &items_[slot_of_[entity]] : nullptr; }

    // Dense access (0 .. size()-1).
    T& dense(u32 i) { return items_[i < N ? i : 0]; }
    const T& dense(u32 i) const { return items_[i < N ? i : 0]; }
    u32 dense_entity(u32 i) const { return i < count_ ? entity_of_[i] : 0; }

private:
    u16 slot_of_[kMaxEntities];
    u16 entity_of_[N];
    T items_[N];
    u32 count_ = 0;
};

}  // namespace game

// Damage model core (PROJECT_PLAN 9.6; docs/design/game.md 7): health,
// wards with penetration, hit-group multipliers, self/friendly scaling and
// radius falloff. Pure functions on plain numbers: the server applies them to
// entities (GameWorld::apply_damage), tests check the numbers directly.
//
// Order of operations for one hit (apply_damage):
//   1. raw = DamageInfo::amount
//   2. x hit-group multiplier (head: DamageInfo::headshot_mult or 4.0;
//      chest/arm 1.0; stomach 1.25; leg 0.75; generic 1.0)
//   3. x self_damage_scale when the attacker hits itself (Fireball: 0.45)
//      x friendly-fire scale for teammates (rules: 0.33 direct, 0.5 area)
//   4. ward: covered when ward > 0 and (not a head hit, or the hood is worn).
//      absorbed = dmg x (1 - ward_pen); the ward pays absorbed x 0.5; if that
//      exceeds the remaining ward the ward breaks mid-hit (absorbed =
//      ward / 0.5, ward = 0). Health takes dmg - absorbed.
//   5. health -= to_health; dead at health <= 0 (or kDamageInstantKill).
#pragma once

#include "engine/core/math.h"
#include "game/shared/entity.h"

namespace game {

// Damage sources (feedback, kill feed, resistances).
enum class DamageType : u8 {
    Generic = 0,
    Fire,
    Frost,
    Storm,
    Arcane,
    Death,
    Martial,    // melee
    Fall,
    Crush,      // movers
    Drown,
    Hazard,     // trigger_hurt generic
    Telefrag,
    OutOfBounds,
    Count
};
const char* damage_type_name(DamageType type);

enum DamageFlags : u32 {
    kDamageNoWard = 1u << 0,        // ignores the ward (fall damage, hazards, crush)
    kDamageNoKnockback = 1u << 1,
    kDamageArea = 1u << 2,          // splash/field: no hit group, area friendly-fire scale
    kDamageInstantKill = 1u << 3,   // kills regardless of health and ward (lethal falls, out of bounds, telefrag)
    kDamageNoTag = 1u << 4,         // does not apply the tagging slowdown
    kDamageNoSelfScale = 1u << 5,   // full damage even when attacker == target
    kDamageIgnoreGod = 1u << 6,     // hurts god-mode players (out of bounds)
    kDamageNoFriendlyScale = 1u << 7,
};

// One hit. amount is the raw damage before the hit-group multiplier.
struct DamageInfo {
    f32 amount = 0.0f;
    EntityHandle attacker;          // credited entity (a player, or invalid for the world)
    EntityHandle inflictor;         // the projectile, trigger or mover that dealt it
    u8 hit_group = kHitGeneric;     // HitGroup
    DamageType type = DamageType::Generic;
    u16 item = 0;                   // ItemTable id + 1 of the weapon (0 = none)
    u32 flags = 0;                  // DamageFlags
    f32 ward_penetration = 0.0f;    // fraction of damage that passes through the ward (0..1)
    f32 headshot_mult = 0.0f;       // item's head multiplier; <= 0 uses kDefaultHeadMultiplier
    f32 self_damage_scale = 1.0f;   // when attacker == target (Fireball 0.45)
    Vec3 point;                     // impact point (events)
    Vec3 direction;                 // unit direction of the hit (knockback, indicators); zero = none
    f32 knockback = 0.0f;           // velocity change in u/s along direction (players)
};

struct DamageResult {
    f32 to_health = 0.0f;     // health removed
    f32 to_ward = 0.0f;       // ward points removed
    f32 absorbed = 0.0f;      // damage the ward stopped
    f32 scaled = 0.0f;        // damage after multipliers, before the ward
    bool ward_hit = false;
    bool ward_broke = false;
    bool killed = false;
    bool applied = false;     // false when the target ignored the hit (dead, god, not damageable)
};

inline constexpr f32 kDefaultHealth = 100.0f;
inline constexpr f32 kMaxWard = 100.0f;
inline constexpr f32 kWardDrainRate = 0.5f;       // ward points lost per point of damage absorbed
inline constexpr f32 kDefaultHeadMultiplier = 4.0f;
inline constexpr f32 kChestMultiplier = 1.0f;
inline constexpr f32 kArmMultiplier = 1.0f;
inline constexpr f32 kStomachMultiplier = 1.25f;
inline constexpr f32 kLegMultiplier = 0.75f;

// Multiplier for a hit group; `head_mult` <= 0 means kDefaultHeadMultiplier.
f32 hit_group_multiplier(u8 hit_group, f32 head_mult);

// The ward rule of PROJECT_PLAN 9.6 on one hit of `damage` (after
// multipliers). Updates *health and *ward; returns the split.
DamageResult damage_apply_ward(f32 damage, u8 hit_group, f32 ward_pen, bool has_hood, f32* health, f32* ward);

// Linear radius falloff: full at the centre, 0 at `radius` (and beyond).
f32 radius_damage_falloff(f32 distance, f32 radius);

}  // namespace game

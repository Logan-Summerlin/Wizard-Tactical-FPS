// Archetype definitions: archetypes, passives and signature spells from
// defs/archetypes.gdf (PROJECT_PLAN 9.5; docs/design/archetypes.md 9).
//
// An archetype is one passive (a few modifiers the server applies) and one
// signature spell (free, one charge per round). The table keeps every
// archetype of the file; an archetype is *playable* when its signature's
// delivery is one the game executes (MVP: the Wizard's Arcane Barrier and
// the Warlock's Hex Mark). The others are parsed and kept for later phases.
//
//   ArchetypeTable t;
//   GRIM_TRY(t.load_gdf(text, "defs/archetypes.gdf"));   // or t.load_builtin()
//   i32 id = t.find_id("wizard");                         // -1 if missing
//   const SignatureDef* sig = t.signature_of(id);         // the Arcane Barrier
//
// Ids are archetype indices in file order (deterministic). PlayerComponent
// stores id + 1 so 0 means "none". Load-time only: parsing allocates.
#pragma once

#include <string_view>

#include "engine/collision/collision.h"
#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "game/shared/spell_defs.h"

namespace game {

inline constexpr u32 kMaxArchetypes = 8;
inline constexpr u32 kMaxSignatures = 8;

// How a signature is cast. Barrier and Projectile are executable in the MVP.
enum class SignatureDelivery : u8 { None = 0, Barrier, Projectile, Blink, Summon, Shield, Familiar };
const char* signature_delivery_name(SignatureDelivery d);

struct SignatureDef {
    grim::FixedString<32> name;          // "arcane_barrier"
    grim::FixedString<48> display_name;  // "Arcane Barrier"
    SignatureDelivery delivery = SignatureDelivery::None;
    SpellSchool school = SpellSchool::None;
    u8 charges = 1;      // per round (restored at every spawn, unused charges do not stack)
    u8 max_charges = 1;  // refunds may raise the charges up to this
    bool refund_on_kill = false;
    u32 kill_reward = 300;
    // Barrier: a box centred on the floor point under the crosshair.
    f32 range = 900.0f;                       // the floor point at most this far from the eye
    Vec3 size = Vec3(256.0f, 128.0f, 16.0f);  // width (across the view), height, thickness
    f32 rise_time = 0.75f;                    // seconds from the floor to its full height
    f32 health = 600.0f;
    f32 duration = 10.0f;      // seconds standing, from the cast
    f32 dissolve_time = 0.5f;  // seconds it takes to sink away at the end (no longer blocks)
    // Projectile: a straight bolt (no gravity).
    f32 speed = 3000.0f;
    f32 radius = 4.0f;
    f32 lifetime = 1.0f;
    u8 status = kStatusMarked;  // applied to the first enemy player hit
    f32 status_duration = 4.0f;
    f32 damage_taken_mult = 1.10f;  // while the status lasts
    // Cosmetics (names; the server registers them as config strings).
    SpellName cast_sound;
    SpellName end_sound;  // barrier: breaks or ends; projectile: hits
    SpellName flight_fx;
    SpellName impact_fx;
    SpellName model;
    u32 gdf_line = 0;

    bool executable() const {
        return delivery == SignatureDelivery::Barrier || delivery == SignatureDelivery::Projectile;
    }
};

// Passive modifiers (archetypes.md 8). The MVP applies the Wizard's and the
// Warlock's; the other archetypes' keys are parsed and ignored.
struct PassiveDef {
    grim::FixedString<48> name;     // "Studious"
    f32 recharge_time_mult = 1.0f;  // Charges reloads and PerCharge refills (not heat, not draws)
    f32 heal_on_kill = 0.0f;        // health per kill credited to the player ...
    f32 heal_max_health = 100.0f;   // ... never above this
};

struct ArchetypeDef {
    grim::FixedString<32> name;          // "wizard"
    grim::FixedString<48> display_name;  // "Wizard"
    SpellSchool school = SpellSchool::None;
    i32 signature = -1;  // index into the signatures, -1 none
    PassiveDef passive;
    bool playable = false;  // its signature is executable
    u32 gdf_line = 0;
};

// Where an Arcane Barrier cast from `eye` looking along `forward` would stand (archetypes.md 2):
// on the floor point under the crosshair within `range`, or the floor under where the view
// meets a wall or ends; its long axis across the view, snapped to the world axes (it collides as
// a box); 128 u of headroom over its centre. False when there is no such floor. The server adds
// its rules about characters and the Rift; the client draws its preview with it.
struct BarrierPlacement {
    Vec3 base;  // the floor point under its centre
    Vec3 half;  // half extents (world axes; z: half the height)
    f32 yaw = 0.0f;
};
bool barrier_placement(const grim::CollisionWorld& world, const SignatureDef& sig, f32 standable_normal, Vec3 eye,
                       Vec3 forward, BarrierPlacement* out);
// The same for any barrier (an item's `barrier` block, arsenal-v2 2.10): `size` = width across the
// view, height, thickness.
bool barrier_placement(const grim::CollisionWorld& world, f32 range, Vec3 size, f32 standable_normal, Vec3 eye,
                       Vec3 forward, BarrierPlacement* out);

class ArchetypeTable {
public:
    // Parses archetypes.gdf text. Unknown keys and values warn and keep the
    // defaults; only a GDF syntax error fails (the table is then empty).
    grim::Status load_gdf(std::string_view text, const char* source_name);
    // The playable archetypes of content/defs/archetypes.gdf, compiled in.
    void load_builtin();
    void clear();

    u32 count() const { return count_; }
    const ArchetypeDef& at(u32 id) const { return archetypes_[id < count_ ? id : 0]; }
    i32 find_id(std::string_view name) const;  // -1 when missing
    // The archetype of a PlayerComponent::archetype value (id + 1), nullptr for 0 or out of range.
    const ArchetypeDef* from_player(u8 archetype_plus_one) const {
        return archetype_plus_one > 0 && archetype_plus_one <= count_ ? &archetypes_[archetype_plus_one - 1u] : nullptr;
    }
    u32 signature_count() const { return signature_count_; }
    const SignatureDef& signature(u32 index) const { return signatures_[index < signature_count_ ? index : 0]; }
    const SignatureDef* signature_of(i32 archetype_id) const;  // nullptr when none
    i32 find_signature(std::string_view name) const;           // -1 when missing
    // Playable archetype ids in file order.
    u32 playable_count() const;
    i32 playable_id(u32 n) const;  // the n-th playable archetype id, -1 past the end

    u32 limit_per_team() const { return limit_per_team_; }
    u32 warnings() const { return warnings_; }
    // xxHash64 of every simulation value of the playable archetypes and their signatures.
    u64 sim_hash() const;

private:
    void warn(const char* source, u32 line, const char* fmt, ...) GRIM_PRINTF_FMT(4, 5);
    void parse_archetype(const grim::GdfNode& node, const char* source);
    void parse_signature(const grim::GdfNode& node, const char* source);
    void parse_passive(const grim::GdfNode& node, const char* source, PassiveDef& p);
    f32 num(const grim::GdfNode& node, f32 fallback, f32 lo, f32 hi, const char* source);

    ArchetypeDef archetypes_[kMaxArchetypes];
    SignatureDef signatures_[kMaxSignatures];
    grim::FixedString<32> signature_refs_[kMaxArchetypes];  // signature names until resolved
    u32 count_ = 0;
    u32 signature_count_ = 0;
    u32 limit_per_team_ = 2;
    u32 warnings_ = 0;
};

}  // namespace game

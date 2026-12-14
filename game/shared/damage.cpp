// Damage arithmetic (PROJECT_PLAN 9.6), written from the plan's description.
#include "game/shared/damage.h"

namespace game {

const char* damage_type_name(DamageType type) {
    switch (type) {
        case DamageType::Generic: return "generic";
        case DamageType::Fire: return "fire";
        case DamageType::Frost: return "frost";
        case DamageType::Storm: return "storm";
        case DamageType::Arcane: return "arcane";
        case DamageType::Death: return "death";
        case DamageType::Martial: return "martial";
        case DamageType::Fall: return "fall";
        case DamageType::Crush: return "crush";
        case DamageType::Drown: return "drown";
        case DamageType::Hazard: return "hazard";
        case DamageType::Telefrag: return "telefrag";
        case DamageType::OutOfBounds: return "out_of_bounds";
        case DamageType::Count: break;
    }
    return "?";
}

f32 hit_group_multiplier(u8 hit_group, f32 head_mult) {
    switch (hit_group) {
        case kHitHead: return head_mult > 0.0f ? head_mult : kDefaultHeadMultiplier;
        case kHitChest: return kChestMultiplier;
        case kHitArm: return kArmMultiplier;
        case kHitStomach: return kStomachMultiplier;
        case kHitLeg: return kLegMultiplier;
        default: return 1.0f;
    }
}

DamageResult damage_apply_ward(f32 damage, u8 hit_group, f32 ward_pen, bool has_hood, f32* health, f32* ward) {
    DamageResult r;
    if (!grim::is_finite(damage) || damage < 0.0f) damage = 0.0f;
    if (!grim::is_finite(ward_pen)) ward_pen = 1.0f;
    ward_pen = grim::clamp(ward_pen, 0.0f, 1.0f);
    r.scaled = damage;
    f32 to_health = damage;
    const bool covered = *ward > 0.0f && (hit_group != kHitHead || has_hood);
    if (covered && damage > 0.0f) {
        f32 absorbed = damage * (1.0f - ward_pen);
        f32 ward_cost = absorbed * kWardDrainRate;
        if (ward_cost >= *ward) {
            // The ward breaks during this hit: it only stops what it can pay for.
            absorbed = *ward / kWardDrainRate;
            ward_cost = *ward;
            r.ward_broke = true;
        }
        *ward -= ward_cost;
        if (*ward < 0.0f) *ward = 0.0f;
        to_health = damage - absorbed;
        r.absorbed = absorbed;
        r.to_ward = ward_cost;
        r.ward_hit = absorbed > 0.0f;
    }
    *health -= to_health;
    r.to_health = to_health;
    r.killed = *health <= 0.0f;
    r.applied = true;
    return r;
}

f32 radius_damage_falloff(f32 distance, f32 radius) {
    if (!(radius > 0.0f) || !grim::is_finite(distance)) return 0.0f;
    if (distance <= 0.0f) return 1.0f;
    if (distance >= radius) return 0.0f;
    return 1.0f - distance / radius;
}

}  // namespace game

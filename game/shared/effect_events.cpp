// Spell event names (docs/design/spells.md 7).
#include "game/shared/effect_events.h"

namespace game {

const char* spell_event_name(u32 kind) {
    switch (kind & kSpellEvKindMask) {
        case kSpellEvNone: return "none";
        case kSpellEvCast: return "cast";
        case kSpellEvTracer: return "tracer";
        case kSpellEvProjectile: return "projectile";
        case kSpellEvExplosion: return "explosion";
        case kSpellEvFizzle: return "fizzle";
        case kSpellEvDryFire: return "dry_fire";
        case kSpellEvRechargeStart: return "recharge_start";
        case kSpellEvRechargeDone: return "recharge_done";
        case kSpellEvChargeStart: return "charge_start";
        case kSpellEvChargeCancel: return "charge_cancel";
        case kSpellEvStatus: return "status";
        case kSpellEvElectrify: return "electrify";
        case kSpellEvMelee: return "melee";
        default: break;
    }
    return "?";
}

}  // namespace game

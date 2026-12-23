// Cosmetic outputs of the spell system as game events (10.3 "Cosmetic").
#pragma once

#include "engine/core/math.h"
#include "game/shared/game_types.h"

namespace game {

enum SpellEventKind : u8 {
    kSpellEvNone = 0,
    kSpellEvCast,
    kSpellEvTracer,
    kSpellEvProjectile,
    kSpellEvExplosion,
    kSpellEvFizzle,
    kSpellEvDryFire,
    kSpellEvRechargeStart,
    kSpellEvRechargeDone,
    kSpellEvChargeStart,
    kSpellEvChargeCancel,
    kSpellEvStatus,
    kSpellEvElectrify,
    kSpellEvMelee,
    kSpellEvSignature,  // archetypes: a signature cast, refused, refunded; an archetype pick refused; a heal
    kSpellEvChannelStart,
    kSpellEvChannelStop,
    kSpellEvHeal,  // a heal field's first heal of a player (arsenal-v2 2.8; the client's "healed" voice line)
    kSpellEvCount,
};
inline constexpr u8 kSpellEvKindMask = 0x3F;

// GameEvent::iparam of a kSpellEvSignature event (id = the signature index + 1, 0 = none).
enum SignatureEventResult : i32 {
    kSignatureEvCast = 0,         // other = the Barrier or the bolt
    kSignatureEvRefused = 1,      // no charge, not now, no room: the charge is kept
    kSignatureEvRefund = 2,       // a Marked enemy died to the caster's team: a charge back
    kSignatureEvPickRefused = 3,  // an archetype pick was refused (the team's limit, or not now)
    kSignatureEvHeal = 4,         // Soul Siphon: fparam = health gained
};
inline constexpr u8 kSpellEvAltFlag = 0x80;

enum TracerFlags : i32 {
    kTracerHitCharacter = 1,
    kTracerHitWorld = 2,
    kTracerPenetrated = 4,
};

// EntityEffectBits owned by the spell system (bits 12-15 are unused by the world).
enum SpellEffectBits : u16 {
    kEfSpellCharging = 1u << 12,    // charging a telegraphed cast (Greater Fireball glow)
    kEfSpellRecharging = 1u << 13,  // recharge animation
    kEfFieldParted = 1u << 14,      // an area field (fog) is parted (Thunder Rune): draw it thinned, it blocks no sight
    kEfFieldFog = 1u << 15,         // an area field that blocks sight: a camera inside it sees only fog
    // Characters (the bit is kEfFieldParted's on area fields): a channel is running.
    kEfSpellChanneling = 1u << 14,
};

// (r << 16) | (g << 8) | b, channels clamped to [0, 1].
inline i32 pack_rgb8(grim::Vec3 c) {
    auto ch = [](f32 v) { return static_cast<i32>(grim::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return (ch(c.x) << 16) | (ch(c.y) << 8) | ch(c.z);
}
inline grim::Vec3 unpack_rgb8(i32 v) {
    return grim::Vec3(static_cast<f32>((v >> 16) & 0xFF) / 255.0f, static_cast<f32>((v >> 8) & 0xFF) / 255.0f,
                      static_cast<f32>(v & 0xFF) / 255.0f);
}

}  // namespace game

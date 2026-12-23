// Cosmetic outputs of the spell system as game events (PROJECT_PLAN 6.7,
// 9.14, 10.3 "Cosmetic"; docs/design/spells.md 7, spike-d.md 4).
//
// The spell system emits two families of GameEvents (game_events.h):
//
// 1. Generic presentation events that any client already plays:
//      Fx      id = fx config string (fx.gdf effect), position, normal = direction, fparam = scale
//      Sound   id = sound config string (sounds.gdf), position, fparam = volume (1)
//      Impact  bolt/projectile hit: entity = hit entity (or the world), other = attacker,
//              id = impact fx, id2 = surface id, iparam = hit group, fparam = damage to health
//    Decals are Fx events of a decal effect ("scorch") with normal = surface normal.
//
// 2. GameEventType::Spell events with a SpellEventKind in GameEvent::flags
//    (bits 0-5; bit 7 kSpellEvAltFlag = the alt cast) for what only the
//    spell code knows. Per kind:
//
// | kind        | entity  | other      | position        | normal          | id          | id2      | iparam                | fparam          | fparam2      |
// |-------------|---------|------------|-----------------|-----------------|-------------|----------|-----------------------|-----------------|--------------|
// | Cast        | caster  | -          | eye             | aim direction   | cast fx     | item + 1 | dlight RGB8           | dlight radius   | dlight time  |
// | Tracer      | caster  | hit entity | start (eye)     | END POINT       | beam fx     | item + 1 | segments | flags<<8   | noise           | distance     |
// | Projectile  | caster  | projectile | spawn point     | unit velocity   | flight fx   | item + 1 | predict_id            | speed           | fx scale     |
// | Explosion   | attacker| projectile | centre          | surface normal  | impact fx   | item + 1 | dlight RGB8           | splash radius   | dlight radius|
// | Fizzle      | owner   | projectile | position        | -               | -           | item + 1 | predict_id            | -               | -            |
// | DryFire     | caster  | -          | eye             | -               | -           | item + 1 | charges left          | -               | -            |
// | RechargeStart| caster | -          | -               | -               | -           | item + 1 | duration (ticks)      | -               | -            |
// | RechargeDone| caster  | -          | -               | -               | -           | item + 1 | charges now           | -               | -            |
// | ChargeStart | caster  | -          | eye             | aim direction   | -           | item + 1 | charge time (ticks)   | -               | -            |
// | ChargeCancel| caster  | -          | -               | -               | -           | item + 1 | -                     | -               | -            |
// | Status      | victim  | attacker   | victim origin   | -               | StatusEffect| item + 1 | expiry tick           | seconds         | -            |
// | Electrify   | attacker| -          | water point     | -               | -           | item + 1 | characters hit        | radius          | damage       |
// | Melee       | caster  | hit entity | eye             | aim direction   | -           | item + 1 | hit (0/1) | backstab<<1 | range       | damage       |
// | Signature   | player  | spawned    | where           | aim direction   | sig. + 1    | -        | SignatureEventResult  | heal amount     | -            |
// | ChannelStart| caster  | -          | eye             | aim direction   | cast fx     | item + 1 | -                     | -               | -            |
// | ChannelStop | caster  | -          | caster origin   | -               | -           | item + 1 | -                     | -               | -            |
// | Heal        | healed  | field owner| healed origin   | -               | -           | item + 1 | -                     | health gained   | -            |
//
// A channel (arsenal-v2 2.1: the Hellfire Stream, Arc Lightning) sends one ChannelStart and one
// ChannelStop and no Cast event per tick; its hits send Impact events, a beam's chain arcs and an
// aura's arcs Tracer events. While it lasts the caster has kEfSpellChanneling: clients draw the
// cast's channel_fx from the focus along the view and play its loop_sound.
//
// A Status event of a Hex Mark (MVP M8) carries no item (id2 0) and the point the bolt was
// cast from in `normal` (the victim's tether).
//
// RGB8 = (r << 16) | (g << 8) | b with each channel clamp(c, 0, 1) * 255.
// Tracer flags: 1 = hit a character, 2 = hit the world, 4 = penetrated a wall.
//
// Entity telegraphs: EntityCore/EntityState::effect_bits bits 12-15 are owned
// by the spell system (kEfSpellCharging: Greater Fireball glow, kEfSpellRecharging, on characters
// kEfSpellChanneling, on area fields kEfFieldParted and kEfFieldFog).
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
    kSpellEvSignature,  // archetypes (MVP M8): a signature cast, refused, refunded; an archetype pick refused; a heal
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
    kEfSpellCharging = 1u << 12,    // charging a telegraphed cast (Greater Fireball glow, PROJECT_PLAN 9.14)
    kEfSpellRecharging = 1u << 13,  // recharge animation
    kEfFieldParted = 1u << 14,      // an area field (fog) is parted (Thunder Rune): draw it thinned, it blocks no sight
    kEfFieldFog = 1u << 15,         // an area field that blocks sight: a camera inside it sees only fog
    // Characters (the bit is kEfFieldParted's on area fields): a channel is running (arsenal-v2 2.1).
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

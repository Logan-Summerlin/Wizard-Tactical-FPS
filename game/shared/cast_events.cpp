// The events of a cast step (see cast_events.h).
#include "game/shared/cast_events.h"

namespace game {

namespace {

constexpr f32 kKnownAimDegrees = 0.5f;  // half a degree is 9 units at 1,000: less than a body

GameEvent* spell_event(CastEvents* out, u8 kind, bool alt, EntityHandle caster, u16 item_plus_one, Vec3 at) {
    GameEvent* e = out->add(GameEventType::Spell, caster);
    if (!e) return nullptr;
    e->flags = static_cast<u8>(kind | (alt ? kSpellEvAltFlag : 0));
    e->id2 = item_plus_one;
    e->position = at;
    return e;
}

void sound_event(CastEvents* out, EntityHandle caster, u16 sound, Vec3 at, u8 flags) {
    if (!sound) return;
    if (GameEvent* e = out->add(GameEventType::Sound, caster)) {
        e->id = sound;
        e->position = at;
        e->fparam = 1.0f;
        e->flags = flags;  // 1 = distant layer (play beyond the near sound's audible range)
    }
}

}  // namespace

CastEventIds cast_event_ids(const CastDef& cd) {
    return {cd.cast_fx.id, cd.cast_sound.id, cd.cast_sound.far_id, cd.tracer.beam.id};
}

CastEventIds cast_event_ids(const CastDef& cd, const ConfigStrings& cs) {
    return {cs.find_fx(cd.cast_fx.name.view()), cs.find_sound(cd.cast_sound.name.view()),
            cs.find_sound(cd.cast_sound.far_layer.view()), cs.find_fx(cd.tracer.beam.name.view())};
}

GameEvent* CastEvents::add(GameEventType type, EntityHandle entity) {
    if (count == kCapacity) return nullptr;
    GameEvent& e = events[count++];
    e = GameEvent{};
    e.type = type;
    e.entity = entity;
    return &e;
}

void step_events(const SpellStepResult& step, EntityHandle caster, Vec3 origin, CastEvents* out) {
    const u16 item = step.held_valid ? static_cast<u16>(step.item_id + 1u) : u16{0};
    const auto add = [&](u32 bit, u8 kind, i32 value) {
        if (!(step.events & bit)) return;
        if (GameEvent* e = spell_event(out, kind, step.cast != 0, caster, item, origin)) e->iparam = value;
    };
    add(kStepDryFire, kSpellEvDryFire, step.charges);
    add(kStepRechargeStart, kSpellEvRechargeStart, static_cast<i32>(step.recharge_ticks));
    add(kStepRechargeDone, kSpellEvRechargeDone, step.charges);
    add(kStepChargeStart, kSpellEvChargeStart, static_cast<i32>(step.charge_ticks));
    add(kStepChargeCancel, kSpellEvChargeCancel, 0);
}

void cast_events(const ItemSpellDef& def, const SpellShot& shot, const CastEventIds& ids, EntityHandle caster,
                 CastEvents* out) {
    const CastDef& cd = def.cast[shot.cast];
    const u16 item = static_cast<u16>(def.item_id + 1u);
    if (GameEvent* e = spell_event(out, kSpellEvCast, shot.cast != 0, caster, item, shot.origin)) {
        e->normal = shot.aim;
        e->id = ids.flash;
        e->iparam = cd.dlight.enabled ? pack_rgb8(cd.dlight.color) : 0;
        e->fparam = cd.dlight.enabled ? cd.dlight.radius : 0.0f;
        e->fparam2 = cd.dlight.time;
    }
    if (ids.flash) {
        if (GameEvent* e = out->add(GameEventType::Fx, caster)) {
            e->id = ids.flash;
            e->position = shot.origin;
            e->normal = shot.aim;
            e->fparam = 1.0f;
        }
    }
    sound_event(out, caster, ids.sound, shot.origin, 0);
    sound_event(out, caster, ids.far_sound, shot.origin, 1);
}

void channel_start_events(const ItemSpellDef& def, const SpellShot& shot, const CastEventIds& ids, EntityHandle caster,
                          CastEvents* out) {
    const u16 item = static_cast<u16>(def.item_id + 1u);
    if (GameEvent* e = spell_event(out, kSpellEvChannelStart, shot.cast != 0, caster, item, shot.origin)) {
        e->normal = shot.aim;
        e->id = ids.flash;
    }
    sound_event(out, caster, ids.sound, shot.origin, 0);
    sound_event(out, caster, ids.far_sound, shot.origin, 1);
}

void channel_stop_event(u16 item_plus_one, EntityHandle caster, Vec3 origin, CastEvents* out) {
    spell_event(out, kSpellEvChannelStop, false, caster, item_plus_one, origin);
}

void tracer_event(const ItemSpellDef& def, u8 cast, const CastEventIds& ids, EntityHandle caster, EntityHandle hit,
                  Vec3 from, Vec3 to, i32 flags, CastEvents* out) {
    const TracerDef& tracer = def.cast[cast].tracer;
    GameEvent* e = spell_event(out, kSpellEvTracer, cast != 0, caster, static_cast<u16>(def.item_id + 1u), from);
    if (!e) return;
    e->other = hit;
    e->normal = to;
    e->id = ids.tracer;
    e->iparam = static_cast<i32>(tracer.segments) | (flags << 8);
    e->fparam = tracer.noise;
    e->fparam2 = grim::length(to - from);
}

bool first_shot_of_cast(const SpellStepResult& step, u32 shot) {
    if (shot == 0) return true;
    const SpellShot& s = step.shots[shot];
    const SpellShot& before = step.shots[shot - 1];
    return s.time != before.time || s.cast != before.cast;
}

bool tracer_follows_aim(const CastDef& cd, const SpellShot& shot) {
    return shot.delivery == CastDelivery::Hitscan && !cd.channel && shot.spread <= kKnownAimDegrees;
}

}  // namespace game

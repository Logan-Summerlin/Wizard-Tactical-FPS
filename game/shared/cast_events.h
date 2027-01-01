// What a cast step looks and sounds like, as game events: the flash, the light, the sounds and the hands of casts,
// channels, recharges and charge-ups. The server makes them for everybody. The caster's own client makes the same ones
// at the moment of the command, so that casting feels alike at every latency, and leaves out the server's when they
// arrive: GameEvent::command says which command they belong to.
//
// What a cast does to the world is not among them. Hits, damage and projectiles are the server's to tell.
#pragma once

#include "game/shared/config_strings.h"
#include "game/shared/effect_events.h"
#include "game/shared/game_events.h"
#include "game/shared/spell_cast.h"

namespace game {

// Config string ids of what a cast shows.
struct CastEventIds {
    u16 flash = 0;
    u16 sound = 0;
    u16 far_sound = 0;
    u16 tracer = 0;
};
CastEventIds cast_event_ids(const CastDef& cd);                           // as SpellTable::register_ids left them
CastEventIds cast_event_ids(const CastDef& cd, const ConfigStrings& cs);  // by name

struct CastEvents {
    // A cast (4) and its line, or a channel's start (3), beside the step's own events (5).
    static constexpr u32 kCapacity = kMaxCastsPerStep * 5 + 5;
    GameEvent events[kCapacity];
    u32 count = 0;

    GameEvent* add(GameEventType type, EntityHandle entity);
};

// The step's own events for a caster at `origin`: a dry press, the start and end of a recharge and of a charge-up.
void step_events(const SpellStepResult& step, EntityHandle caster, Vec3 origin, CastEvents* out);
// A new cast's flash, light and sounds.
void cast_events(const ItemSpellDef& def, const SpellShot& shot, const CastEventIds& ids, EntityHandle caster,
                 CastEvents* out);
// The first tick of a channel: with the cast's flash and sounds, which a channel's ticks do not repeat.
void channel_start_events(const ItemSpellDef& def, const SpellShot& shot, const CastEventIds& ids, EntityHandle caster,
                          CastEvents* out);
void channel_stop_event(u16 item_plus_one, EntityHandle caster, Vec3 origin, CastEvents* out);
// The line a bolt draws from the caster to where it ends.
void tracer_event(const ItemSpellDef& def, u8 cast, const CastEventIds& ids, EntityHandle caster, EntityHandle hit,
                  Vec3 from, Vec3 to, i32 flags, CastEvents* out);

// Whether `shot` is the first of its cast: one Cast event per cast, however many pellets it has.
bool first_shot_of_cast(const SpellStepResult& step, u32 shot);
// Whether the caster's client shows the line of `shot` itself: it knows the aim but not the match's seed, so only when
// the shot cannot stray visibly from the aim.
bool tracer_follows_aim(const CastDef& cd, const SpellShot& shot);

}  // namespace game

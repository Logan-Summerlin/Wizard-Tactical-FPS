// One-shot game events (PROJECT_PLAN 8.4 "events", 9.14 feedback;
// docs/design/game.md 6).
//
// The server collects every event of a tick in an EventList (fixed
// capacity, cleared at the start of each tick). Clients consume them for
// audio and effects; the netcode replicates them (only to clients that can
// hear/see them, PROJECT_PLAN 8.8). GameEvent is a flat 64-byte POD.
//
// Field use per type (unused fields are zero):
//
// | type          | entity          | other         | position / normal          | id / id2            | iparam / fparam                          |
// |---------------|-----------------|---------------|----------------------------|---------------------|------------------------------------------|
// | Sound         | source (or 0)   | -             | where                      | sound id / -        | - / volume                               |
// | Fx            | source (or 0)   | -             | where / direction          | fx id / -           | - / scale                                |
// | Impact        | hit entity      | attacker      | point / surface normal     | fx id / surface     | hit group / damage                       |
// | DamageTaken   | victim          | attacker      | point / direction          | item id / inflictor | hit group | flags<<8 / damage to health    |
// | Kill          | victim          | attacker      | victim origin / direction  | item id / -         | hit group / -                            |
// | Footstep      | player          | -             | feet / -                   | surface / -         | audible (0/1) / speed                    |
// | Jump          | player          | -             | feet / -                   | - / -               | - / -                                    |
// | Land          | player          | -             | feet / -                   | surface / -         | hard (0/1) / impact speed                |
// | ItemSwitch    | player          | -             | - / -                      | new item / old item | inventory index / -                      |
// | MoverStart    | mover           | activator     | mover centre / -           | sound id / -        | - / -                                    |
// | MoverStop     | mover           | -             | mover centre / -           | sound id / -        | - / -                                    |
// | Spawn         | entity          | -             | origin / -                 | - / -               | - / -                                    |
// | Teleport      | player          | trigger       | destination / source       | - / -               | silent (0/1) / -                         |
// | Break         | breakable       | attacker      | centre / -                 | material / -        | - / -                                    |
// | Water         | player          | -             | origin / -                 | - / -               | WaterEventKind / -                       |
// | LightStyle    | light entity    | activator     | - / -                      | style / -           | on (0/1) / -                             |
// | Use           | used entity     | user          | - / -                      | - / -               | - / -                                    |
// | Message       | entity          | -             | - / -                      | config string / -   | - / -                                    |
// | Spell         | caster          | target        | origin / direction         | spell defined       | spell defined (Spike D)                  |
#pragma once

#include <type_traits>

#include "engine/core/fixed_array.h"
#include "engine/core/math.h"
#include "game/shared/entity.h"

namespace game {

enum class GameEventType : u8 {
    None = 0,
    Sound,
    Fx,
    Impact,
    DamageTaken,
    Kill,
    Footstep,
    Jump,
    Land,
    ItemSwitch,
    MoverStart,
    MoverStop,
    Spawn,
    Teleport,
    Break,
    Water,
    LightStyle,
    Use,
    Message,
    Spell,       // reserved for the spell system (Spike D)
    ItemPickup,  // entity = the player, id = item id + 1, position = where it lay
    ItemDrop,    // entity = the player, other = the dropped entity, id = item id + 1
    Mode,        // game-mode announcement: flags = ModeEventKind, entity / other / id / iparam per kind (sunder.h)
    Count
};

const char* game_event_name(GameEventType type);

enum WaterEventKind : i32 {
    kWaterEnter = 1,
    kWaterLeave = 2,
    kWaterHeadUnder = 3,
    kWaterHeadOut = 4,
};

// DamageTaken flags (iparam >> 8).
enum DamageEventFlags : i32 {
    kDmgEvHeadshot = 1 << 0,
    kDmgEvWardBroke = 1 << 1,  // the ward reached 0 on this hit (ward-break chime)
    kDmgEvWardHit = 1 << 2,    // the ward absorbed part of the hit
    kDmgEvKilled = 1 << 3,     // this hit killed
    kDmgEvSelf = 1 << 4,       // attacker == victim
    kDmgEvFriendly = 1 << 5,   // same team
};

struct GameEvent {
    GameEventType type = GameEventType::None;
    u8 flags = 0;  // type-specific
    u16 id2 = 0;
    u32 tick = 0;
    EntityHandle entity;
    EntityHandle other;
    Vec3 position;
    Vec3 normal;
    u32 id = 0;  // sound / fx / item / surface id (see the table above)
    i32 iparam = 0;
    f32 fparam = 0.0f;
    f32 fparam2 = 0.0f;
    u32 pad[2] = {};
};
static_assert(std::is_trivially_copyable_v<GameEvent>, "GameEvent must be POD");
static_assert(sizeof(GameEvent) == 64, "GameEvent layout");

// Events of one tick. push() never allocates; when full the event is dropped
// and counted (dropped()).
class EventList {
public:
    void clear() { events_.clear(); }
    // Removes every event whose tick is not `tick` (order kept).
    void retain_tick(u32 tick) {
        u32 kept = 0;
        for (u32 i = 0; i < size(); ++i) {
            if (events_[i].tick != tick) continue;
            if (kept != i) events_[kept] = events_[i];
            ++kept;
        }
        while (size() > kept) events_.pop_back();
    }
    GameEvent* push(GameEventType type, u32 tick) {
        GameEvent* e = events_.emplace_back();
        if (!e) {
            ++dropped_;
            return nullptr;
        }
        e->type = type;
        e->tick = tick;
        return e;
    }
    u32 size() const { return static_cast<u32>(events_.size()); }
    bool empty() const { return events_.empty(); }
    const GameEvent& operator[](u32 i) const { return events_[i]; }
    const GameEvent* begin() const { return events_.begin(); }
    const GameEvent* end() const { return events_.end(); }
    // Total events dropped since the list was created (overflow diagnostic).
    u32 dropped() const { return dropped_; }
    u32 count_of(GameEventType type) const {
        u32 n = 0;
        for (const GameEvent& e : events_) n += e.type == type ? 1u : 0u;
        return n;
    }

private:
    grim::FixedArray<GameEvent, kMaxEventsPerTick> events_;
    u32 dropped_ = 0;
};

}  // namespace game

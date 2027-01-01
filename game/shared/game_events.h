// One-shot game events (9.14 feedback). The server collects every event of a tick in an EventList (fixed capacity,
// cleared at the start of each tick). Clients consume them for audio and effects; the netcode replicates them (only to
// clients that can hear/see them). GameEvent is a flat 64-byte POD.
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
    Spell,       // reserved for the spell system
    ItemPickup,  // entity = the player, id = item id + 1, position = where it lay
    ItemDrop,    // entity = the player, other = the dropped entity, id = item id + 1
    Mode,        // game-mode announcement: flags = ModeEventKind, entity / other / id / iparam per kind (sunder.h)
    Count
};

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
    // The command of `entity`'s player whose cast this shows (cast_events.h), told to that player only; 0: none.
    u32 command = 0;
    u32 pad = 0;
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

// The projectiles of the client's own player between the cast and the server's word of them. A projectile leaves the
// hand with the command that casts it, not a round trip later: it flies along the path the server will give it, shown
// in the time the player acts in, which is ahead of the time in which the client shows everybody else. While it flies it
// falls back to that time, and from then on it is where the server says.
//
// Nothing here decides anything. A projectile shown early passes through people and waits at a wall: whom it hits, and
// that it goes off, is known when the server says so.
#pragma once

#include "engine/collision/collision.h"
#include "game/shared/cast_events.h"
#include "game/shared/entity_state.h"
#include "game/shared/net_snapshot.h"

namespace game {

inline constexpr u32 kMaxOwnShots = 8;
// Own shots are shown as entities with numbers of their own, behind those of the server.
inline constexpr u32 kOwnShotEntityBase = kMaxEntities;

// Where a straight way from `from` to `to` meets the first wall: of the map, or a Barrier of the snapshot.
Vec3 stop_at_walls(const grim::CollisionWorld& world, grim::Span<const SnapshotEntity> entities, Vec3 from, Vec3 to);

class OwnShots {
public:
    void clear() { *this = OwnShots(); }
    // A command cast `shot` (a Projectile or Thrown delivery) by a player who moves with `velocity`.
    void launch(const ItemSpellDef& def, const SpellShot& shot, Vec3 velocity, const MoveVars& vars, u16 flight_fx);
    // The server's Projectile event of the own player: entity `e.other` is the shot of command `e.command`.
    void confirm(const GameEvent& e);

    // Moves the shots to a frame that shows the others at tick `shown` and the own player at tick `own`. `newest` and
    // `current`: the entities of the newest snapshot and of the one the frame shows.
    void advance(f64 shown, f64 own, grim::Span<const SnapshotEntity> newest, grim::Span<const SnapshotEntity> current,
                 const grim::CollisionWorld& world);

    // Whether entity `handle` of the server is shown as one of these.
    bool shows(u32 handle) const;
    u32 count() const { return kMaxOwnShots; }
    // The shot in place `i`, or nullptr.
    const EntityState* shot(u32 i) const { return shots_[i].command ? &shots_[i].state : nullptr; }

private:
    struct Shot {
        u32 command = 0;     // 0: free
        u32 handle = 0;      // the server's entity, once it is known
        u32 start_tick = 0;  // of the flight
        EntityState state;   // as it is shown; state.pos: the flight as it is known now
    };
    static void move(Shot& s, f64 shown, f64 own, grim::Span<const SnapshotEntity> newest,
                     const grim::CollisionWorld& world);

    Shot shots_[kMaxOwnShots];
    u32 next_ = 0;
};

}  // namespace game

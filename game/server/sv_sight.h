// Which characters a player could see within the next moments. The PVS of a map only tells which rooms can see each
// other; this looks at the walls between two characters, so that a client is not told of an enemy its player cannot see
// yet. It errs on the side of telling: a player is taken to stand wherever they could get to before the next snapshots
// arrive, a character is taken to be larger than it is, and only the walls of the map hide anything.
#pragma once

#include "game/server/map_rules.h"

namespace game {

struct SightStats {
    u64 tested = 0;  // pairs looked at (the others were answered from the ticks before)
    u64 rays = 0;
};

class CharacterSight {
public:
    CharacterSight() = default;
    ~CharacterSight() { release(); }
    CharacterSight(const CharacterSight&) = delete;
    CharacterSight& operator=(const CharacterSight&) = delete;

    // A map was loaded.
    void reset(const GameWorld& w);
    void release();
    // Seconds between the world a player's client shows and the world of the server (0: a player without a client).
    void set_delay(u32 viewer_slot, f32 seconds) { delay_[viewer_slot] = seconds; }

    // Whether the living player in `viewer_slot` could see the living character `target` (an entity index) before the
    // client hears of the world again. Answers for one tick must be asked in that tick.
    bool may_see(const GameWorld& w, u32 viewer_slot, u32 target);
    const SightStats& stats() const { return stats_; }

private:
    // Where the eye of a player can be soon: here, at the end of a run in each direction, higher and lower.
    static constexpr u32 kDirections = 8;
    static constexpr u32 kEyes = kDirections + 3;
    struct Eyes {
        u32 tick = 0xFFFFFFFFu;
        Vec3 at[kEyes];
    };
    // The last answer for a viewer and a target. Targets share an entry when their entity indices differ by a multiple
    // of kTargets; the handle tells them apart.
    static constexpr u32 kTargets = 64;
    struct Pair {
        u32 handle = 0;
        u32 seen_until = 0;    // could be seen: true without a look before this tick
        u32 hidden_until = 0;  // could not: false without a look before this tick
    };

    const Eyes& eyes_of(const GameWorld& w, u32 viewer_slot);
    bool look(const Eyes& eyes, const EntityCore& target, u32 tick);

    MapSight* map_ = nullptr;
    Eyes eyes_[kMaxPlayers];
    Pair pairs_[kMaxPlayers][kTargets];
    f32 delay_[kMaxPlayers] = {};
    SightStats stats_;
};

}  // namespace game

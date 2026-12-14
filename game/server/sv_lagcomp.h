// Lag compensation for hitscan, beams and melee (PROJECT_PLAN 8.7;
// docs/design/spells.md 6.3).
//
// LagCompHistory keeps one second (64 ticks) of hit box transforms for every
// character (players and training dummies; minions later): the model origin
// (feet), yaw, pose and alive flag -- 28 bytes per character per tick, from
// which CharacterHitboxModel rebuilds the oriented boxes exactly. The server
// records a frame at the end of every tick with the time stamp the snapshot
// of that tick carries (GameWorld::tick() + 1, i.e. PlayerState::server_tick).
//
// LagCompensator is the rewind/restore API used by a hitscan cast:
//
//   const f32 t = LagCompensator::target_time(cmd, world.tick(), sv_maxunlag, shot.time);
//   if (lagcomp.rewind(history, hitbox_model, t, shooter.index())) { ...trace lagcomp's boxes... }
//   lagcomp.restore();
//
// target time = cmd.tick - cmd.interp_ticks + fire time within the command
// (fire_fraction / 256), clamped to [now - sv_maxunlag, now]. rewind()
// builds the hit boxes of every character recorded at that time (linear
// interpolation of position and yaw between the two neighbouring frames;
// discontinuities larger than kLagCompSnapDistance snap to the nearer frame)
// into a scratch table; restore() discards it. The world itself is never
// moved, so nothing can be left rewound by mistake. Rewinding to the present
// (no latency: the sandbox, bots) is a no-op that returns false; callers then
// trace the live hit boxes.
//
// Memory per world: history 64 x 2.7 KB = 172 KB, rewound boxes 120 KB.
#pragma once

#include "game/shared/hitbox.h"
#include "game/shared/usercmd.h"

namespace game {

inline constexpr u32 kLagCompHistoryTicks = 64;                       // 1 s at 64 Hz
inline constexpr u32 kLagCompMaxCharacters = kMaxPlayers + kMaxDummies;
inline constexpr f32 kLagCompSnapDistance = 64.0f;                    // larger jumps between ticks = teleports

struct LagCompRecord {
    u32 handle = 0;          // packed EntityHandle (a freed/reused slot never matches)
    Vec3 feet;               // model origin: hull bottom centre
    f32 yaw = 0.0f;          // degrees
    u16 entity = 0;          // entity index
    u8 pose = 0;             // HitboxPose
    u8 alive = 0;
};

struct LagCompFrame {
    u32 tick = 0;            // time stamp (snapshot server_tick)
    u32 count = 0;
    LagCompRecord records[kLagCompMaxCharacters];  // ascending entity index
};

class LagCompHistory {
public:
    void clear();
    // Stores a frame for `tick` (ascending entity order required), replacing
    // the oldest one when full. A frame for an older or equal tick than the
    // newest resets the history first (map restart, time going backwards).
    void record(u32 tick, const LagCompRecord* records, u32 count);
    u32 frame_count() const { return count_; }
    u32 newest_tick() const;
    u32 oldest_tick() const;
    const LagCompFrame* frame_at(u32 tick) const;   // exact tick, nullptr if not stored
    // State of `entity` at fractional time `t` (ticks), interpolated between
    // the two frames around t. False when t is outside the history or the
    // entity (with this handle) is in neither frame.
    bool sample(u32 entity, u32 handle, f32 t, LagCompRecord* out) const;

private:
    LagCompFrame frames_[kLagCompHistoryTicks];
    u32 head_ = 0;   // index of the next frame to write
    u32 count_ = 0;
};

class LagCompensator {
public:
    // Rewind time for a command executed at server tick `now_tick` (the time
    // stamp of the latest snapshot is `now_tick`). `shot_time` is the cast's
    // sub-tick time (tick * 256 + fraction): its fraction is the fire_fraction.
    static f32 target_time(const UserCmd& cmd, u32 now_tick, f32 max_unlag_seconds, u32 shot_time);

    // Builds the hit boxes of every character alive at time `t`, except
    // `shooter_entity`. Returns false (and stays inactive) when t is the
    // present or no frame covers it.
    bool rewind(const LagCompHistory& history, const CharacterHitboxModel& model, f32 t, u32 shooter_entity);
    void restore();
    bool active() const { return active_; }
    f32 time() const { return time_; }

    u32 count() const { return active_ ? count_ : 0; }
    u32 entity(u32 i) const { return entities_[i < count_ ? i : 0]; }
    const CharacterHitboxSet& boxes(u32 i) const { return sets_[i < count_ ? i : 0]; }

private:
    bool active_ = false;
    f32 time_ = 0.0f;
    u32 count_ = 0;
    u32 entities_[kLagCompMaxCharacters] = {};
    CharacterHitboxSet sets_[kLagCompMaxCharacters];
};

}  // namespace game

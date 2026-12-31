// Lag compensation for hitscan, beams and melee. LagCompHistory keeps one second (64 ticks) of hit box transforms for
// every character (players and training dummies; minions later): the model origin (feet), yaw, pose and alive flag --
// 28 bytes per character per tick, from which CharacterHitboxModel rebuilds the oriented boxes exactly.
//
// How far back a cast is judged is a decision between two players. In the open, a target is where the caster saw them,
// up to sv_maxunlag. A target who has reached cover since is not: they are judged at most sv_maxunlag_cover back, where
// the cover protects them, so that no latency of the caster's reaches far round a corner.
#pragma once

#include "game/shared/hitbox.h"
#include "game/shared/spell_trace.h"
#include "game/shared/usercmd.h"

namespace game {

inline constexpr u32 kLagCompHistoryTicks = 64;  // 1 s at 64 Hz
inline constexpr u32 kLagCompMaxCharacters = kMaxCharacters;
inline constexpr f32 kLagCompSnapDistance = 64.0f;  // larger jumps between ticks = teleports

struct LagCompRecord {
    u32 handle = 0;  // packed EntityHandle (a freed/reused slot never matches)
    Vec3 feet;       // model origin: hull bottom centre
    f32 yaw = 0.0f;  // degrees
    u16 entity = 0;  // entity index
    u8 pose = 0;     // HitboxPose
    u8 alive = 0;
};

struct LagCompFrame {
    u32 tick = 0;  // time stamp (snapshot server_tick)
    u32 count = 0;
    LagCompRecord records[kLagCompMaxCharacters];  // ascending entity index
};

class LagCompHistory {
public:
    void clear();
    // Stores a frame for `tick` (ascending entity order required), replacing the oldest one when full. A frame for an
    // older or equal tick than the newest resets the history first (map restart, time going backwards).
    void record(u32 tick, const LagCompRecord* records, u32 count);
    u32 frame_count() const { return count_; }
    u32 newest_tick() const;
    u32 oldest_tick() const;
    const LagCompFrame* frame_at(u32 tick) const;  // exact tick, nullptr if not stored
    // State of `entity` at fractional time `t` (ticks), interpolated between the two frames around t. False when t is
    // outside the history or the entity (with this handle) is in neither frame.
    bool sample(u32 entity, u32 handle, f64 t, LagCompRecord* out) const;

private:
    LagCompFrame frames_[kLagCompHistoryTicks];
    u32 head_ = 0;  // index of the next frame to write
    u32 count_ = 0;
};

// The cover rule of a cast from `eye`: a target none of whom could be seen from there at `time` is judged at `time`.
struct LagCompCover {
    const SpellTraceWorld* world = nullptr;  // its brushes and Barriers, as they stand now
    Vec3 eye;
    f64 time = 0.0;
};

class LagCompensator {
public:
    // Rewind time for a command executed at server tick `now_tick` (the time stamp of the latest snapshot is
    // `now_tick`): what the player saw. `shot_time` is the cast's sub-tick time (tick * 256 + fraction): its fraction
    // is the fire_fraction.
    static f64 target_time(const UserCmd& cmd, u32 now_tick, f32 max_unlag_seconds, u64 shot_time);

    // Builds the hit boxes of every character alive at time `t`, except `shooter_entity`; those in cover where `cover`
    // has them. Returns false (and stays inactive) when t is the present or no frame covers it.
    bool rewind(const LagCompHistory& history, const CharacterHitboxModel& model, f64 t, u32 shooter_entity,
                const LagCompCover& cover);
    void restore();
    bool active() const { return active_; }
    f64 time() const { return time_; }
    u32 covered() const { return active_ ? covered_ : 0; }  // characters that the cover rule applied to

    u32 count() const { return active_ ? count_ : 0; }
    u32 entity(u32 i) const { return entities_[i < count_ ? i : 0]; }
    const CharacterHitboxSet& boxes(u32 i) const { return sets_[i < count_ ? i : 0]; }

private:
    bool active_ = false;
    f64 time_ = 0.0;
    u32 count_ = 0;
    u32 covered_ = 0;
    u32 entities_[kLagCompMaxCharacters] = {};
    CharacterHitboxSet sets_[kLagCompMaxCharacters];
};

}  // namespace game

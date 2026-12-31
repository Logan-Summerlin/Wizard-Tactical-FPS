// How a player aims, for a person who reviews a match. An aim bot or a trigger bot sends commands that are legal, so
// nothing here refuses a command, changes the match or punishes anyone: it counts how often a player's aim shows a
// pattern that such programs leave and hands hardly ever do. One count proves nothing. Players whose counts stand out in
// two independent ways are named in the log, for someone to watch the recording of the match.
//
// The monitor only reads the world after each tick. A recording holds every command, so it gives the same counts when it
// is played (console command `conduct`, demo_verify).
#pragma once

#include "engine/core/fixed_string.h"
#include "game/server/game_world.h"

namespace game {

enum class ConductSign : u8 {
    RoundTrip = 0,  // the view jumps to an enemy for the one tick of a cast and back again
    Snap,           // it arrives at the enemy in a single tick, still before and after
    Reaction,       // from a view held still, a cast hits an enemy sooner after they appear than anyone reacts
    SamePoint,      // flick after flick ends at the same point of the body
    Lock,           // it follows an enemy's moves within the same tick, by the same angle
    Count,
};
inline constexpr u32 kConductSignCount = static_cast<u32>(ConductSign::Count);

struct ConductCount {
    u32 seen = 0;  // occasions
    u32 odd = 0;   // ... that showed the pattern
};
struct Conduct {
    ConductCount signs[kConductSignCount];
};

// Whether a count is beyond what hands do: enough occasions, and the pattern in too many of them.
bool conduct_stands_out(ConductSign sign, const ConductCount& count);
// How many signs stand out. From kConductReview on someone should look at the match.
u32 conduct_signs(const Conduct& conduct);
inline constexpr u32 kConductReview = 2;

class ConductMonitor {
public:
    // After every tick of a world. Another world, or the same one started again, begins with empty counts. The counts of
    // a player who has left, or whose world has ended, go to the log when they stand out.
    void after_tick(const GameWorld& w);
    // The counts of the human in `slot`; nullptr for nobody and for bots.
    const Conduct* of(u32 slot) const;
    // Logs the counts of every human.
    void report() const;

private:
    // One command of a player and what it was aimed at. Angles are in degrees.
    struct Sample {
        u32 number = 0;
        f32 view[2] = {};       // pitch, yaw
        f32 drift[2] = {};      // of the focus, which the aim has on top of the view
        f32 to_enemy[2] = {};   // the direction to the enemy nearest to the aim ...
        f32 from_head[2] = {};  // ... and how far the aim is from the middle of their head, in radii of it
        u32 enemy = 0;          // their handle; 0: nobody near the aim
        bool on = false;        // the aim is on their body and no wall is between
        bool in_sight = true;   // some of them can be seen (looked at only while the view is held still)
        bool cast = false;
    };
    static constexpr u32 kSamples = 48;
    struct Track {
        u32 player = 0;  // handle; 0: the slot is empty
        u32 forced_angles = 0;
        grim::FixedString<kMaxPlayerNameLength> name;
        Conduct conduct;
        Sample samples[kSamples];
        u32 count = 0;      // samples since the last gap
        f32 drift[2] = {};  // what the last command left of the drift
        bool has_point = false;
        f32 point[2] = {};  // from_head of the last flick

        const Sample& at(u32 back) const { return samples[(count - 1 - back) % kSamples]; }
        u32 size() const { return count < kSamples ? count : kSamples; }
        void add(const Sample& s) { samples[count++ % kSamples] = s; }
        ConductCount& operator[](ConductSign sign) { return conduct.signs[static_cast<u32>(sign)]; }
    };

    static void end(Track& t);
    static void observe(const GameWorld& w, const PlayerComponent& p, bool still, Sample& s);
    static void judge(Track& t);
    static void judge_flick(Track& t);
    static void judge_reaction(Track& t);

    const GameWorld* world_ = nullptr;
    u32 tick_ = 0;
    Track tracks_[kMaxPlayers];
};

}  // namespace game

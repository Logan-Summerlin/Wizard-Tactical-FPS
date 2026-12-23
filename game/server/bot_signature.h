// Bot archetypes and signature spells: which archetype a Sunder bot picks for its role, where a Wizard bot raises its
// Arcane Barrier, when a Warlock bot throws its Hex Mark. Never next to a Barrier of its team.
#pragma once

#include "game/server/bot_context.h"

namespace game {

enum class BotGoal : u8;

// The PlayerAction::Archetype argument (archetype id + 1) the bot's role calls for, 0 when it keeps
// what it has (archetypes off, the phase allows no pick, or the role's pick is what it plays).
u16 bot_archetype_pick(const BotContext& ctx, const PlayerComponent& p, u32 slot);

// Whether the bot (alive, not fighting, going for `goal` at `goal_pos`) should raise its Barrier
// now, and the floor point to raise it on.
bool bot_choose_barrier(const BotContext& ctx, const PlayerComponent& p, BotGoal goal, Vec3 goal_pos, Vec3* at);

// Whether a Warlock bot fighting enemy `target` (a slot it sees) should throw its Hex Mark now:
// a charge, the phase, the target not Marked yet.
bool bot_hex_mark_wanted(const BotContext& ctx, const PlayerComponent& p, u32 target);

// One Barrier from start to release: stop, turn the view onto the floor point, hold the signature key for a few ticks
// (the ghost shows), release on a placement the server takes.
class BotBarrierCaster {
public:
    static constexpr u32 kGiveUpTicks = 128;  // 2 s

    bool active() const { return phase_ != Phase::Idle; }
    void start(Vec3 at, u32 tick);
    void cancel() { phase_ = Phase::Idle; }
    // Runs a cast under way for this tick: the buttons and the view it wants (`view_*` is where the
    // view is now). Returns false when no cast is under way.
    bool run(const BotContext& ctx, const PlayerComponent& p, f32 view_yaw, f32 view_pitch, f32* want_yaw,
             f32* want_pitch, BotOutput* out);
    // Barriers released (the server may still refuse one placed in a changed world).
    u32 raised() const { return raised_; }
    bool released() const { return released_; }

private:
    enum class Phase : u8 { Idle, Aim, Hold };

    Phase phase_ = Phase::Idle;
    Vec3 at_;
    u32 start_tick_ = 0;
    u32 hold_tick_ = 0;
    u32 raised_ = 0;
    bool released_ = false;
};

}  // namespace game

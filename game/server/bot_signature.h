// Bot archetypes and signature spells (MVP M8; docs/design/bots.md 9):
// which archetype a Sunder bot picks for its role, where a Wizard bot raises
// its Arcane Barrier, when a Warlock bot throws its Hex Mark.
//
//   if (u16 arg = bot_archetype_pick(ctx, p, slot)) out.action = PlayerAction::Archetype, out.action_arg = arg;
//   Vec3 at; if (bot_choose_barrier(ctx, p, goal, goal_pos, &at)) caster.start(at, tick);
//   each tick: if (caster.run(ctx, p, view_yaw, view_pitch, &want_yaw, &want_pitch, &out)) ... the bot stands still
//   if (bot_hex_mark_wanted(ctx, p, target)) out.cmd.buttons |= kButtonSpell;   // one press, on the target
//
// Like the utility rules (bot_utility.h), the rules name no archetype: a role
// wants a signature by its delivery (a Barrier or a bolt), and the archetype
// whose signature that is gets picked when the team's limit allows it.
//
//   * Picks, while the phase allows them (sv_archetype_pick_open): a Warden
//     holding a site and a Covenant bot that does not lead the execute take
//     the Barrier; the Warden rotator and the Covenant bots that lead the
//     execute (onto the site centre) the bolt; the other one when the limit is
//     reached.
//   * The Barrier: a Warden holding or rotating to a site raises it on a choke
//     hint between the site and an enemy the team knows about; a Covenant bot
//     raises it between a teammate planting (or the planted Rift) and the
//     Wardens' entry onto the site. Never next to a Barrier of its team.
//   * The Hex Mark: on an enemy the bot has just started fighting, once the
//     reaction time has passed and the view is on it, unless it is Marked.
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

// One Barrier from start to release: stop, turn the view onto the floor point, hold the signature
// key for a few ticks (the ghost shows), release on a placement the server takes. Gives up after
// kGiveUpTicks or when the view finds no placement.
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

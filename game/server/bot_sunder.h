// SunderBot: one bot's brain in a Sunder match (docs/design/bots.md 5).
//
// Each tick think() turns the context (the world, the map annotations, the
// team's plan and knowledge, the bot's sight) into a UserCmd and at most one
// player action (a purchase). Goals are re-chosen at 10 Hz; movement follows
// navmesh paths; aim follows the skill model of defs/bots.gdf (reaction,
// aim error that settles, turn rate, overshoot, head chance, stopping to
// cast). Owned and run by BotDirector; deterministic for a given seed.
#pragma once

#include "engine/core/rng.h"
#include "game/server/bot_context.h"
#include "game/server/bot_signature.h"
#include "game/server/bot_utility.h"

namespace game {

enum class BotGoal : u8 {
    Idle,     // warmup, freeze time, dead
    Buy,      // freeze / buy time: shopping
    Stage,    // Covenant: wait at the approach until the execute
    Execute,  // Covenant: move onto the target site
    Plant,    // carrier: plant at the plant spot
    Guard,    // Covenant after the plant: hold around the Rift
    Pickup,   // Covenant: fetch the dropped seed
    Hold,     // Wardens: hold the assigned position
    Rotate,   // Wardens: go to the site under attack
    Retake,   // Wardens after the plant: go to the Rift
    Seal,     // Wardens: Seal the Rift
    Save,     // the round is lost: get away from the Rift
    Hunt,     // go to the last known enemy
    Count,
};
const char* bot_goal_name(BotGoal goal);

// The way `dir` (2D) a bot walks when a wall stands within a short step of it: along the wall
// at the same length, instead of into it (pmove would slide, slowly, along it; a bot pressed into
// the edge of a doorway never got through). `dir` unchanged when nothing is in the way. Exposed for tests.
Vec3 bot_slide_along_walls(const GameWorld& w, const PlayerComponent& p, Vec3 dir);

class SunderBot {
public:
    static constexpr u32 kMaxCorners = 32;
    static constexpr u32 kStuckReportTicks = 640;  // 10 s

    void reset(u64 seed, BotDifficulty difficulty);
    BotDifficulty difficulty() const { return difficulty_; }
    BotGoal goal() const { return goal_; }
    Vec3 goal_pos() const { return goal_pos_; }
    i32 target() const { return target_; }
    const BotRunStats& stats() const { return stats_; }
    // Ticks the bot has wanted to move without moving (0 when moving).
    u32 stuck_ticks() const { return stuck_ticks_; }
    const BotThrower& thrower() const { return thrower_; }
    const BotBarrierCaster& barrier_caster() const { return barrier_; }

    BotOutput think(const BotContext& ctx, u32 slot);
    // One line of state for `bot_debug` (goal, path, aim, stuck time).
    void describe(char* out, usize size) const;

private:
    // Goal selection (10 Hz) and the goal's position.
    void decide(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    void decide_covenant(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    void decide_wardens(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    bool decide_hunt(const BotContext& ctx, const PlayerComponent& p);
    void set_goal(BotGoal goal, Vec3 pos);

    // Behaviours.
    void buy(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out);
    void move(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void follow_path(const BotContext& ctx, const PlayerComponent& p, Vec3* move_dir);
    void avoid_characters(const GameWorld& w, const PlayerComponent& p, Vec3* dir);
    void track_stuck(const GameWorld& w, const PlayerComponent& p, bool wants_move, BotOutput* out);
    void report_stuck(const GameWorld& w, const PlayerComponent& p, u32 tick) const;
    WorldTrace sweep_ahead(const GameWorld& w, const PlayerComponent& p) const;
    bool overlapped_by(const GameWorld& w, const PlayerComponent& p, Vec3* away) const;
    bool step_aside(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void fight(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out);
    void choose_target(const BotContext& ctx, const PlayerComponent& p);
    bool avoids_fight(const GameWorld& w, const PlayerComponent& p) const;
    void aim(const BotContext& ctx, const PlayerComponent& p, f32 dt);
    void cast(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void select_item(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void channel(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void look_at(Vec3 from, Vec3 to);
    bool throw_utility(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void pick_archetype(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out);
    bool raise_barrier(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    bool hex_mark(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    bool on_target(const GameWorld& w, const PlayerComponent& p, const PlayerComponent& q) const;

    BotDifficulty difficulty_ = BotDifficulty::Normal;
    u64 seed_ = 0;
    u32 command_number_ = 0;
    u16 round_ = 0xFFFF;  // round the per-round state belongs to

    // Goal.
    BotGoal goal_ = BotGoal::Idle;
    Vec3 goal_pos_;
    u32 next_decide_tick_ = 0;
    u8 hold_slot_ = 0;  // which plan position (rotates for variety)

    // Path.
    Vec3 corners_[kMaxCorners];
    u32 corner_count_ = 0;
    u32 corner_ = 0;
    Vec3 path_goal_;
    u32 path_tick_ = 0;
    bool have_path_ = false;

    // Stuck tracking.
    Vec3 window_pos_;
    u32 window_tick_ = 0;
    u32 stuck_ticks_ = 0;
    u32 unstick_until_ = 0;
    i8 unstick_side_ = 1;
    u8 avoid_choice_ = 0xFF;  // local avoidance: the side kept until avoid_until_
    u32 avoid_until_ = 0;
    u32 yield_seen_ = 0;  // the step-aside request yield_dir_ was chosen for
    Vec3 yield_dir_;
    u16 sealer_round_ = 0xFFFF;  // round is_sealer_ was decided for
    bool is_sealer_ = false;     // this Warden Seals the Rift; the others guard

    // Aim and casting.
    f32 yaw_ = 0.0f;  // current view (degrees)
    f32 pitch_ = 0.0f;
    f32 want_yaw_ = 0.0f;  // where the view turns to
    f32 want_pitch_ = 0.0f;
    i32 target_ = -1;     // enemy slot engaged, -1 none
    u32 ready_tick_ = 0;  // first cast allowed (reaction)
    f32 err_yaw_ = 0.0f;  // aim error (degrees), settles over time
    f32 err_pitch_ = 0.0f;
    bool aim_head_ = false;
    bool stop_to_cast_ = false;
    bool attack_held_ = false;
    u32 attack_start_tick_ = 0;
    u32 strafe_until_ = 0;
    i8 strafe_dir_ = 1;
    bool look_valid_ = false;
    Vec3 watch_;  // where a holding bot looks

    // Buying.
    u32 next_buy_tick_ = 0;
    u8 buy_step_ = 0;

    // Utilities (bot_utility.h).
    BotThrower thrower_;
    u32 next_throw_tick_ = 0;

    // Archetypes and signatures (bot_signature.h).
    u32 next_pick_tick_ = 0;
    BotBarrierCaster barrier_;
    u32 next_barrier_tick_ = 0;
    i32 hex_target_ = -1;      // the enemy the Hex Mark was thrown at this round
    bool spell_held_ = false;  // the signature key pressed last tick (released on the next)

    BotRunStats stats_;
};

}  // namespace game

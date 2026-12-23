// SunderBot: one bot's brain in a Sunder match (docs/design/bots.md 5).
//
// Each tick think() turns the context (the world, the map annotations, the
// team's plan and knowledge, the bot's sight and hearing) into a UserCmd and
// at most one player action (a purchase). Goals are re-chosen at 10 Hz;
// movement follows navmesh paths with a little wobble (a Covenant bot walks
// its group's route of the round's play: through the route's via point); a bot that sees nobody
// turns toward what it heard; aim follows the human-like skill model of
// defs/bots.gdf (reaction, aim error that settles to a wandering floor,
// tracking lag, turn rate, overshoot, head chance, stopping to cast, trigger
// rates). Owned and run by BotDirector; deterministic for a given seed.
#pragma once

#include "engine/core/rng.h"
#include "game/server/bot_arsenal.h"
#include "game/server/bot_context.h"
#include "game/server/bot_signature.h"
#include "game/server/bot_utility.h"

namespace game {

struct CastDef;

enum class BotGoal : u8 {
    Idle,     // warmup, freeze time, dead
    Buy,      // freeze / buy time: shopping
    Stage,    // Covenant: wait on its group's route until the execute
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

// Whether `p` carries the Rift Seed.
bool bot_carries_seed(const GameWorld& w, const PlayerComponent& p);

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
    const BotAltCaster& alt_caster() const { return alt_; }

    BotOutput think(const BotContext& ctx, u32 slot);
    // One line of state for `bot_debug` (goal, path, aim, stuck time).
    void describe(char* out, usize size) const;

private:
    // Goal selection (10 Hz) and the goal's position.
    void decide(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    void decide_covenant(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    void decide_approach(const BotContext& ctx, const PlayerComponent& p, u32 slot, const BotSite& target);
    void walk_route(const BotRoute& route, Vec3 feet, bool beyond_via);
    void decide_wardens(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    void decide_retake(const BotContext& ctx, const PlayerComponent& p, u32 slot);
    bool sneaks(const BotContext& ctx, const PlayerComponent& p) const;
    void take_cover(const BotContext& ctx, const PlayerComponent& p);
    bool covering(u32 tick) const { return tick < cover_until_; }
    bool decide_hunt(const BotContext& ctx, const PlayerComponent& p);
    void set_goal(BotGoal goal, Vec3 pos);

    // Behaviours.
    void buy(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out);
    void move(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void follow_path(const BotContext& ctx, const PlayerComponent& p, Vec3* move_dir);
    Vec3 path_target(u32 tick, Vec3 feet);
    void start_detour(const GameWorld& w, const PlayerComponent& p, EntityHandle blocker);
    Vec3 wobble(u32 tick, Vec3 dir);
    void avoid_characters(const GameWorld& w, const PlayerComponent& p, Vec3* dir);
    void track_stuck(const GameWorld& w, const PlayerComponent& p, bool wants_move, BotOutput* out);
    void report_stuck(const GameWorld& w, const PlayerComponent& p, u32 tick) const;
    WorldTrace sweep_ahead(const GameWorld& w, const PlayerComponent& p) const;
    bool barrier_ahead(const GameWorld& w, const PlayerComponent& p) const;
    bool overlapped_by(const GameWorld& w, const PlayerComponent& p, Vec3* away) const;
    bool step_aside(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void fight(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out);
    void choose_target(const BotContext& ctx, const PlayerComponent& p);
    bool avoids_fight(const GameWorld& w, const PlayerComponent& p) const;
    void track(const BotSkill& skill, const PlayerComponent& q, Vec3 point);
    bool face_alert(const BotContext& ctx, const PlayerComponent& p);
    Vec3 pre_aim(const GameWorld& w, Vec3 feet, Vec3 at);
    void aim(const BotContext& ctx, f32 dt, f32 sway);
    bool trigger_ready(const BotSkill& skill, const CastDef& def, const PlayerComponent& p, u32 tick);
    void cast(const BotContext& ctx, const PlayerComponent& p, Vec3 at, bool aimed, BotOutput* out);
    bool choose_minion(const BotContext& ctx, const PlayerComponent& p);
    void fight_minion(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void select_item(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void channel(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void look_at(Vec3 from, Vec3 to);
    bool throw_utility(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    void pick_archetype(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out);
    bool raise_barrier(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    bool cast_alt(const BotContext& ctx, const PlayerComponent& p, bool fighting, BotOutput* out);
    void log_use(const BotContext& ctx, const PlayerComponent& p, u16 item, bool alt);
    void keep_clear(const BotContext& ctx, const PlayerComponent& p);
    bool can_break(const BotContext& ctx, const PlayerComponent& p, const BarrierComponent& bc) const;
    bool handle_wall(const BotContext& ctx, const PlayerComponent& p, Vec3 dir, BotOutput* out);
    bool hex_mark(const BotContext& ctx, const PlayerComponent& p, BotOutput* out);
    bool on_target(const GameWorld& w, const PlayerComponent& p, const PlayerComponent& q) const;
    bool aimed_at(const PlayerComponent& p, Vec3 at) const;

    BotDifficulty difficulty_ = BotDifficulty::Normal;
    u64 seed_ = 0;
    u32 command_number_ = 0;
    u16 round_ = 0xFFFF;  // round the per-round state belongs to

    // Goal.
    BotGoal goal_ = BotGoal::Idle;
    Vec3 goal_pos_;
    Vec3 walk_to_;          // where the path leads now: goal_pos_, or the via point of the bot's route first
    bool on_route_ = true;  // Covenant: still short of its route's via point (false once passed, or off the route)
    u32 next_decide_tick_ = 0;
    u8 hold_slot_ = 0;  // which plan position (rotates for variety)

    // Path.
    Vec3 corners_[kMaxCorners];
    u32 corner_count_ = 0;
    u32 corner_ = 0;
    Vec3 path_goal_;
    u32 path_tick_ = 0;
    bool have_path_ = false;
    Vec3 detour_;           // a character blocks the path: walk here first (bot_find_detour) ...
    Vec3 detour_goal_;      // ... while walk_to_ stays here ...
    u32 detour_until_ = 0;  // ... and until this tick (0: no detour)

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
    bool seal_urgent_ = false;  // the Seal must start now to beat the Rift: no regrouping or clearing
    Vec3 cover_;                // seen by two or more enemies while holding: out of their sight here ...
    Vec3 cover_watch_;          // ... watching the corner they come round ...
    u32 cover_until_ = 0;       // ... until this tick (0: not in cover)
    u32 next_cover_tick_ = 0;   // the next look for cover
    f32 wobble_ = 0.0f;         // degrees the walk turns off the path, easing toward wobble_goal_
    f32 wobble_goal_ = 0.0f;
    u32 wobble_next_tick_ = 0;

    // Aim and casting.
    f32 yaw_ = 0.0f;  // current view (degrees)
    f32 pitch_ = 0.0f;
    f32 want_yaw_ = 0.0f;  // where the view turns to
    f32 want_pitch_ = 0.0f;
    i32 target_ = -1;            // enemy slot seen (engaged from notice_tick_), -1 none
    bool engaged_ = false;       // fighting target_ this tick
    EntityHandle minion_;        // no enemy player in sight: an enemy minion in sight it shoots ...
    u32 minion_ready_tick_ = 0;  // ... from this tick (its reaction) ...
    u32 next_minion_tick_ = 0;   // ... looked for again from this tick
    bool clearing_ = false;      // shooting minion_ this tick
    bool alerted_ = false;       // turned toward a sound this tick
    bool aware_ = false;         // knows of an enemy it does not see (a sound, a call) ...
    u32 react_tick_ = 0;         // ... and turns toward it from here
    u32 notice_tick_ = 0;        // the view starts turning to target_ (half the reaction)
    u32 ready_tick_ = 0;         // first cast allowed (reaction)
    i32 track_slot_ = -1;        // the enemy track_pos_ follows
    Vec3 track_pos_;             // where the aim believes the target's aim point is (lags a moving target)
    Vec3 track_vel_;             // ... and its velocity (for leading projectiles)
    f32 noise_yaw_ = 0.0f;       // the aim's wander (unit amplitude, scaled by the sway), easing toward a goal
    f32 noise_pitch_ = 0.0f;
    f32 noise_goal_yaw_ = 0.0f;
    f32 noise_goal_pitch_ = 0.0f;
    u32 noise_next_tick_ = 0;
    Vec3 pre_aim_;      // face_alert: where the heard enemy would come into view ...
    Vec3 pre_aim_for_;  // ... for an enemy here
    u32 pre_aim_tick_ = 0;
    f32 sway_yaw_ = 0.0f;      // degrees of wander applied to the view last tick
    u32 next_press_tick_ = 0;  // the trigger is pressed again from here
    f32 err_yaw_ = 0.0f;       // aim error (degrees), settles over time
    f32 err_pitch_ = 0.0f;
    bool aim_head_ = false;
    bool stop_to_cast_ = false;
    bool attack_held_ = false;
    u32 strafe_until_ = 0;
    i8 strafe_dir_ = 1;
    i8 strafe_amount_ = 127;  // side move of this strafe (some strafes stand still)
    bool look_valid_ = false;
    Vec3 watch_;  // where a holding bot looks

    // Buying.
    u32 next_buy_tick_ = 0;
    u8 buy_step_ = 0;

    // Utilities (bot_utility.h).
    BotThrower thrower_;
    u32 next_throw_tick_ = 0;

    // The arsenal v2 (bot_arsenal.h): alternate casts and item walls, what was used this round,
    // a wall in the way.
    BotAltCaster alt_;
    u32 next_alt_tick_ = 0;
    u32 last_alt_tick_ = 0;
    u64 used_items_ = 0;  // items whose use was logged this round (bit per ItemTable id below 64)
    EntityHandle wall_;   // a barrier across the bot's way ...
    u8 wall_plan_ = 0;    // ... and what the bot does about it (WallPlan in bot_sunder.cpp)
    u32 wall_since_ = 0;

    // Archetypes and signatures (bot_signature.h).
    u32 next_pick_tick_ = 0;
    BotBarrierCaster barrier_;
    u32 next_barrier_tick_ = 0;
    i32 hex_target_ = -1;      // the enemy the Hex Mark was thrown at this round
    bool spell_held_ = false;  // the signature key pressed last tick (released on the next)

    BotRunStats stats_;
};

}  // namespace game

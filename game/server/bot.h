// Server-side bot brains (PROJECT_PLAN 11.2: bots submit UserCmds exactly like
// players; docs/design/game.md 11).
//
// A BotBrain looks at the world (read-only) and produces the UserCmd its
// player executes this tick; the world never knows the player is a bot
// beyond a flag. Demos record the commands, not the brain, so playback needs
// no bot code. Brains are deterministic (seeded grim::Rng streams, det_*
// trigonometry), so a bot run is reproducible too.
//
//   BotBrain brain;
//   brain.set_route(*routes.find("bhop"));          // or set_wander(seed) / set_idle()
//   each tick:  world.set_player_cmd(slot, brain.think(world, slot));  world.run_tick();
//
// Behaviours:
//   Idle    stands still (keeps facing).
//   Wander  deterministic random walking: picks a heading every 0.5-2 s,
//           random strafes and hops, turns around when blocked.
//   Route   follows a route.gdf route (a looping route is joined at the nearest
//           point visible from the spawn -- the bot wanders until one is in
//           sight; other routes start at their first point): bunny-hops
//           toward waypoints with an
//           autostrafe controller (each airborne tick the view follows the
//           velocity and the bot strafes toward the next waypoint: the wish
//           direction is perpendicular to the velocity, which is the optimal
//           strafe for air_wishcap < accelerate x wish speed / 64), jumps on
//           the first grounded tick, and runs (no hops) toward `run`/`walk`
//           points, through tight spots, and for 3 s after getting stuck.
//   Goto    (bot_goto, a cheat for testing in the client) a one-point route:
//           runs straight to a position (no path finding: walls stop it) and
//           settles on it.
//
// Independently of the behaviour, set_use(true) (bot_use) makes the bot stand
// still holding +use, with the Rift Seed in hand when it carries it: it
// plants on a Nexus or Seals a planted Rift (Sunder) until set_use(false).
#pragma once

#include "engine/core/rng.h"
#include "game/server/game_world.h"
#include "game/shared/route.h"

namespace game {

enum class BotBehavior : u8 { Idle, Wander, Route };
const char* bot_behavior_name(BotBehavior b);

struct BotStats {
    u32 waypoints_reached = 0;
    u32 laps = 0;               // completed passes of a looping route (back at the join point)
    u32 stuck_events = 0;       // no progress for 1 s (switched to running)
    u32 skipped_waypoints = 0;  // gave up on a waypoint after kSkipTicks without progress
    u32 jumps = 0;
    u32 air_ticks = 0;
    u32 ground_ticks = 0;
    f32 distance = 0.0f;   // horizontal distance travelled
    f32 max_speed = 0.0f;  // horizontal
};

class BotBrain {
public:
    static constexpr u32 kStuckCheckTicks = 64;   // progress window
    static constexpr f32 kStuckProgress = 24.0f;  // units of progress expected per window
    static constexpr u32 kRunAfterStuckTicks = 192;
    static constexpr u32 kSkipTicks = 640;          // 10 s without any progress toward a waypoint: skip it
    static constexpr f32 kMinHopDistance = 192.0f;  // do not start a hop closer than this to a run point
    static constexpr f32 kMinHopSpeed = 150.0f;     // start hopping once running this fast
    static constexpr f32 kJoinMaxRise = 48.0f;      // looping routes: join points at most this far above the feet
    static constexpr f32 kJoinMaxDrop = 200.0f;     // ... or this far below
    static constexpr u32 kJoinRetryTicks = 16;      // no point in sight: wander, look again this often

    BotBrain() = default;

    void set_idle();
    void set_wander(u64 seed);
    // Copies the route. Returns false for an empty route.
    bool set_route(const Route& route);
    // A route of one `run precise` point at `target` (feet position) named `name`.
    void set_goto(Vec3 target, std::string_view name);
    // Hold +use, standing still (see above).
    void set_use(bool on) { use_ = on; }
    bool use() const { return use_; }
    BotBehavior behavior() const { return behavior_; }
    // Route bot looking for a route point in sight (wandering meanwhile).
    bool joining() const { return joining_; }
    const Route& route() const { return route_; }
    u32 waypoint() const { return waypoint_; }
    // A non-looping route was completed (the bot idles afterwards).
    bool finished() const { return finished_; }
    const BotStats& stats() const { return stats_; }
    // Restarts the route from its first point (after a respawn).
    void restart();

    // The command for player `slot` this tick (reads the world, never writes).
    UserCmd think(const GameWorld& world, u32 slot);

private:
    // Looping routes: the nearest point with a clear hull path from the
    // player (within kJoinMaxRise/kJoinMaxDrop of its feet), else -1.
    i32 join_waypoint(const GameWorld& world, const PlayerComponent& p) const;
    UserCmd think_route(const GameWorld& world, u32 slot, const PlayerComponent& p);
    UserCmd think_wander(const GameWorld& world, u32 slot, const PlayerComponent& p);
    UserCmd think_use(const GameWorld& world, const PlayerComponent& p);
    UserCmd base_cmd(const GameWorld& world, f32 pitch, f32 yaw);
    void track(const PlayerComponent& p);

    BotBehavior behavior_ = BotBehavior::Idle;
    Route route_;
    u64 seed_ = 0;
    u32 waypoint_ = 0;
    u32 lap_start_ = 0;           // waypoint a pass of a looping route started at (laps count returns to it)
    bool joining_ = false;        // looping route, no point in sight since the spawn: wandering
    bool from_previous_ = false;  // heading to waypoint_ from waypoint_ - 1 (enables the overshoot test)
    u32 join_check_tick_ = 0;
    bool finished_ = false;
    bool use_ = false;              // bot_use: hold +use
    bool restart_windows_ = false;  // restart(): the progress windows start at the next think's tick
    bool jump_was_held_ = false;
    bool want_jump_ = false;
    u32 command_number_ = 0;
    f32 yaw_ = 0.0f;  // last commanded yaw
    // Progress / stuck tracking.
    u32 window_start_tick_ = 0;
    f32 window_best_dist_ = 0.0f;
    u32 waypoint_start_tick_ = 0;
    u32 last_progress_tick_ = 0;  // last tick the distance to the waypoint shrank by kStuckProgress
    u32 run_until_tick_ = 0;
    u32 spawn_seq_ = 0;                  // PlayerComponent::forced_angles_seq seen last (respawns/teleports)
    u32 seen_spawn_tick_ = 0xFFFFFFFFu;  // PlayerComponent::spawn_tick seen last (respawn restarts the route)
    Vec3 last_pos_;
    bool have_last_pos_ = false;
    // Wander state.
    u32 wander_next_tick_ = 0;
    f32 wander_yaw_ = 0.0f;
    i8 wander_side_ = 0;
    u32 wander_decisions_ = 0;
    u32 slow_ticks_ = 0;
    BotStats stats_;
};

}  // namespace game

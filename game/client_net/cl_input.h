// Input generators for headless clients (Spike C bots, tests): CmdSource
// implementations that drive a NetClient without a player (no render, no
// audio). All are deterministic for a given seed and the client's predicted
// state.
//
//   RandomInput    random strafing, turning, running, jumping (single jumps
//                  and bunny-hop bursts), crouching and walking
//   RouteInput     follows a bot route (content/maps/<map>.route.gdf) and
//                  bunny-hops on open stretches (own controller: the server's
//                  BotBrain needs a GameWorld)
//   ScriptedInput  a fixed list of steps, looped
#pragma once

#include "engine/core/rng.h"
#include "game/client_net/cl_net.h"
#include "game/shared/route.h"

namespace game {

class RandomInput final : public CmdSource {
public:
    explicit RandomInput(u64 seed = 1) { reset(seed); }
    void reset(u64 seed);
    void build_cmd(const NetClient& client, UserCmd& cmd) override;

private:
    void decide(const PlayerState& ps);
    grim::Rng rng_;
    f32 yaw_ = 0.0f;
    f32 pitch_ = 0.0f;
    f32 turn_rate_ = 0.0f;  // degrees per tick
    i8 forward_ = 0;
    i8 side_ = 0;
    u16 hold_buttons_ = 0;  // duck / walk
    bool bhop_ = false;
    bool jump_once_ = false;
    bool jump_held_ = false;
    u32 ticks_left_ = 0;
    u32 slow_ticks_ = 0;
    bool started_ = false;
};

class RouteInput final : public CmdSource {
public:
    RouteInput() = default;
    // Copies the route. Returns false for an empty route.
    bool set_route(const Route& route, u64 seed = 1);
    bool has_route() const { return route_.count > 0; }
    void build_cmd(const NetClient& client, UserCmd& cmd) override;
    u32 waypoint() const { return waypoint_; }
    u32 waypoints_reached() const { return reached_; }
    u32 stuck_events() const { return stuck_events_; }

private:
    Route route_;
    grim::Rng rng_;
    bool joined_ = false;
    u32 waypoint_ = 0;
    u32 reached_ = 0;
    u32 stuck_events_ = 0;
    u32 window_ticks_ = 0;
    f32 window_best_ = 0.0f;   // closest distance to the target in this window
    f32 window_start_ = 0.0f;  // distance at the start of the window
    u32 unstick_ticks_ = 0;
    u32 stuck_windows_ = 0;
    i8 unstick_side_ = 0;
    bool jump_held_ = false;
};

struct ScriptStep {
    u32 ticks = 1;
    f32 yaw_rate = 0.0f;  // degrees per tick
    f32 pitch = 0.0f;
    i8 forward = 0;
    i8 side = 0;
    u16 buttons = 0;
    u8 item_select = 0;  // first tick only
};

class ScriptedInput final : public CmdSource {
public:
    static constexpr u32 kMaxSteps = 64;
    void clear() {
        count_ = 0;
        step_ = 0;
        tick_in_step_ = 0;
    }
    bool add(const ScriptStep& step);
    void set_start_yaw(f32 yaw) { yaw_ = yaw; }
    void build_cmd(const NetClient& client, UserCmd& cmd) override;

private:
    ScriptStep steps_[kMaxSteps];
    u32 count_ = 0;
    u32 step_ = 0;
    u32 tick_in_step_ = 0;
    f32 yaw_ = 0.0f;
};

}  // namespace game

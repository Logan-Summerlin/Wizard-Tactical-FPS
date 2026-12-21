// BotDirector: runs the Sunder bots of one server (docs/design/bots.md):
// the map annotations, each team's plan and knowledge, each bot's sight,
// and the per-bot brains (bot_sunder.h).
//
//   BotDirector d;
//   d.on_map_loaded(world, defs);                 // annotations; brains reset
//   d.add_bot(slot, BotDifficulty::Normal);       // bot_add <name> sunder
//   each tick, before run_tick:
//       d.update(world);                          // plans at round start, perception
//       BotOutput o = d.think(world, slot);        // per Sunder bot
//       world.set_player_cmd(slot, o.cmd);  if (o.action != None) world.player_action(slot, ...)
//
// The director reads the world and never writes it: the host applies the
// commands and actions, so demos record them like a human's. Everything is
// deterministic (seeded streams keyed by the world seed, slot and round).
#pragma once

#include "game/server/bot_sunder.h"

namespace game {

class BotDirector {
public:
    // Builds the annotations and resets every brain; `defs` must outlive the director's use.
    void on_map_loaded(const GameWorld& world, const BotDefs& defs);
    void add_bot(u32 slot, BotDifficulty difficulty, u64 seed);
    void remove_bot(u32 slot);
    bool has_bot(u32 slot) const { return slot < kMaxPlayers && active_[slot]; }

    void update(const GameWorld& world);
    BotOutput think(const GameWorld& world, u32 slot);

    const BotAnnotations& annotations() const { return ann_; }
    // Seconds a Warden runs from one site to the other (the navmesh path at 250 u/s; 0 without two sites).
    f32 rotate_seconds() const { return rotate_seconds_; }
    const TeamPlan& plan(u8 team) const { return plans_[team < kTeamCount ? team : 0]; }
    const TeamKnowledge& knowledge(u8 team) const { return know_[team < kTeamCount ? team : 0]; }
    const BotSight& sight(u32 slot) const { return sight_[slot < kMaxPlayers ? slot : 0]; }
    const SunderBot& bot(u32 slot) const { return bots_[slot < kMaxPlayers ? slot : 0]; }
    BotDifficulty difficulty(u32 slot) const { return bots_[slot < kMaxPlayers ? slot : 0].difficulty(); }

private:
    void make_plans(const GameWorld& w);
    void plan_covenant(const GameWorld& w, TeamPlan& p);
    void assign_groups(const GameWorld& w, TeamPlan& p, grim::Rng* rng) const;
    void plan_wardens(const GameWorld& w, TeamPlan& p);
    void update_sight(const GameWorld& w, u32 slot);
    void hear(const GameWorld& w);
    void hit_by(const GameWorld& w, const GameEvent& ev);
    void report_sound(const GameWorld& w, u32 slot, u32 src, f32 d);
    void update_rotation(const GameWorld& w);
    void update_sealer(const GameWorld& w);
    void update_retake(const GameWorld& w);
    void record_round(const GameWorld& w);
    void monitor(const GameWorld& w);

    BotAnnotations ann_;
    f32 rotate_seconds_ = 0.0f;
    const BotDefs* defs_ = nullptr;
    TeamPlan plans_[kTeamCount];
    TeamKnowledge know_[kTeamCount];
    BotSight sight_[kMaxPlayers];
    BotYield yield_[kMaxPlayers];
    SunderBot bots_[kMaxPlayers];
    bool active_[kMaxPlayers] = {};
    u16 planned_round_ = 0xFFFF;
    u32 site_lost_[2] = {};  // rounds the Covenant won with the Rift planted on A / B this match
    u16 recorded_round_ = 0xFFFF;
    BotPlay last_play_;  // the Covenant's play of the round before (not played twice in a row)
    bool have_last_play_ = false;
    // Headless-match checks (bots.md 8): motion, economy, round winners.
    Vec3 sample_pos_[kMaxPlayers];
    u32 last_motion_tick_ = 0;
    u16 still_reported_round_ = 0xFFFF;
    u16 reported_round_end_ = 0xFFFF;
    bool gold_reported_[kMaxPlayers] = {};
};

// How strongly the Wardens' rotation reacts on a map whose sites lie `rotate_seconds` apart
// (bots.md 4): 1 up to the MVP map's 12.5 s, growing to 1.8 on the largest maps. Exposed for tests.
f32 bot_rotation_scale(f32 rotate_seconds);
// The number of enemies the Wardens must know of near a site (seen, or heard) before they rotate
// there, on a map of `scale` (bot_rotation_scale). Exposed for tests.
u32 bot_rotation_need(f32 scale, bool seen);
// The site the Wardens stack three on this round ('A' / 'B'), 0 for the 2-1-2: the site where the
// Covenant has won kStackLead more planted rounds than at the other this match (bots.md 4).
// Exposed for tests.
char bot_stack_site(u32 lost_a, u32 lost_b);

// Whether `viewer` sees `target` now (bots.md 3): field of view, distance,
// blindness, a clear line to the head, chest or feet. Exposed for tests.
bool bot_can_see(const GameWorld& world, const PlayerComponent& viewer, u32 target_slot);
// The economy a team plays this round (bots.md 4). Exposed for tests.
BotEconomy bot_team_economy(const GameWorld& world, u8 team);

}  // namespace game

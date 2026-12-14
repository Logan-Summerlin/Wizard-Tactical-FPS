// Client-side prediction of the local player (PROJECT_PLAN 8.5;
// docs/design/netcode.md 6).
//
// The client runs every user command through the same simulation the server
// runs for it (GameWorld::run_player_cmd): item switch, mover rider push,
// pmove against the world + brush movers + other characters' hulls (or
// noclip), and fall damage (tagging / death). On each snapshot it restores
// the server's PlayerState for the last executed command and replays the
// commands the server has not executed yet ("reconciliation").
//
// PredictionWorld is the client's view of the world for that simulation: the
// map's CollisionWorld (owned by the NetClient), the brush movers with their
// replicated trajectories (positioned per predicted tick exactly like
// run_movers does on the server), and the hulls of other characters moved
// along their replicated velocity (see advance_movers and fit_boxes).
//
// Nothing here allocates; everything is deterministic for a given input.
#pragma once

#include "engine/collision/collision.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_rules.h"
#include "game/shared/move_vars.h"
#include "game/shared/net_snapshot.h"
#include "game/shared/pmove.h"
#include "game/shared/usercmd.h"

namespace game {

// Flags of one predicted command (why it might mispredict).
enum PredictFlags : u8 {
    kPredNearCharacter = 1u << 0,  // another player/dummy hull was within reach
    kPredNearMover = 1u << 1,      // touched or rode a brush mover
    kPredDead = 1u << 2,           // the player was dead (nothing simulated)
    kPredItemSwitch = 1u << 3,     // the command switched items
    kPredFallDamage = 1u << 4,     // predicted fall damage (tag/death)
};

struct PredictParams {
    const MoveVars* move_vars = nullptr;
    const GameRules* rules = nullptr;
    const f32* item_speeds = nullptr;   // ItemDef::move_speed by item id
    u32 item_count = 0;
};

class PredictionWorld {
public:
    static constexpr u32 kMaxBoxes = kMaxPlayers + kMaxDummies;
    static constexpr u32 kMaxMovers = 128;

    void set_collision(grim::CollisionWorld* world) { collision_ = world; }
    grim::CollisionWorld* collision() const { return collision_; }

    // Takes the characters and brush entities of a snapshot. `own_number` is
    // excluded from the boxes; `snapshot_tick` is the snapshot's tick (the
    // state after server tick snapshot_tick - 1).
    void prepare(grim::Span<const SnapshotEntity> entities, u32 own_number, u32 snapshot_tick);
    // Moves the brush movers to their positions during server tick `tick`
    // (as GameWorld::run_movers does before running players) and pushes the
    // player when it rides or overlaps a moving mover. Returns true if a mover
    // moved the player. Also moves the other characters' hulls to where their
    // replicated velocity puts them when the local player moves in `tick`
    // (horizontally, at most kMaxBoxExtrapolateTicks beyond the snapshot;
    // players with a higher slot have not moved yet in that tick).
    bool advance_movers(u32 tick, PmoveState& pm);
    static constexpr u32 kMaxBoxExtrapolateTicks = 16;
    // Fits the other characters' hulls (as advance_movers placed them) to the
    // local player's hull at the start of a move: a hull that overlaps it is
    // trimmed along its shallowest axis until it only touches (and dropped
    // when nothing is left). The server put the player there, so an overlap
    // is a client artefact (1/8 unit origin quantisation, extrapolation) that
    // would otherwise make pmove start in solid and nudge the player away.
    void fit_boxes(const PmoveState& pm);
    // Box list for pmove (other characters), after advance_movers / fit_boxes.
    grim::Span<const PmoveBox> boxes() const { return grim::Span<const PmoveBox>(boxes_, active_box_count_); }
    // Prediction-risk flags for a hull moving from `from` to `to` during
    // `tick` (how far beyond the snapshot it is decides the margin).
    u8 proximity_flags(const PmoveState& from, const PmoveState& to, u32 tick) const;
    u32 box_count() const { return box_count_; }
    u32 mover_count() const { return mover_count_; }

private:
    struct Mover {
        i32 model = -1;
        Trajectory tr;
        Vec3 offset;      // current collision offset
        bool moving = false;
    };
    Vec3 mover_offset_at(const Mover& m, u32 tick) const;

    grim::CollisionWorld* collision_ = nullptr;
    PmoveBox boxes_[kMaxBoxes];
    PmoveBox box_base_[kMaxBoxes];   // as of the snapshot
    u8 box_after_[kMaxBoxes] = {};   // 1: a player that moves after the local one within a tick
    Vec3 box_velocity_[kMaxBoxes];
    u32 box_count_ = 0;
    u32 active_box_count_ = 0;       // boxes_ entries in use for the current command
    Mover movers_[kMaxMovers];
    u32 mover_count_ = 0;
    u32 snapshot_tick_ = 0;
};

// Runs one command on `ps` the way the server runs it for the player.
// `exec_tick` is the server tick the command is expected to run on. Returns
// PredictFlags; `events` (nullable) receives pmove's events.
u8 predict_player_cmd(PlayerState& ps, const UserCmd& cmd, u32 exec_tick, PredictionWorld& world,
                      const PredictParams& params, PmoveEvents* events);

// Noclip movement as the server applies it (cheats).
void predict_noclip_move(PmoveState& pm, const UserCmd& cmd);

}  // namespace game

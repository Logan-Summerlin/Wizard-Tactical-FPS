// Bot utility use (MVP M6; docs/design/bots.md 6): when a Sunder bot
// throws which utility where, how it aims the throw, and the throw itself.
//
//   BotThrowRequest req;
//   if (bot_choose_throw(ctx, p, difficulty, goal, goal_pos, &req)) thrower.start(req, tick);
//   each tick: if (thrower.run(ctx, p, view_yaw, view_pitch, &want_yaw, &want_pitch, &out)) ... the bot stands still
//
// What a utility does comes from its definition (a field that blocks sight is
// fog, a Blind is a flash, a fire field is fire, a blast that parts fog is a
// Thunder rune, one that summons minions a Grave Bell), so the rules name no item. The rules (bots.md 6): fog on
// the Wardens' entry when the Covenant executes and on the Rift for a Warden
// retake; a Sunburst over cover onto an enemy the team knows about before
// walking into them; Dragonfire on a plant spot with enemies on it, and on the
// Rift while a Warden Seals; Thunder on enemies standing together or holding
// the site or Rift the bot goes for, and on the other team's fog in its way
// (it parts it); a Grave Bell (M8) on the target site as the Covenant's
// execute starts and on the Rift for a Warden retake. A bot throws only the utilities of its skill level
// (bots.gdf `utility`).
//
// The aim (bot_aim_throw) is a lineup computed from where the bot stands: the
// ballistic arc (low, then high) to the target for each throw strength, flown
// with the server's own thrown_simulate against the map's brushes and
// corrected (secant steps on the aimed distance) for bounces, rolls and fuses
// until the item goes off close enough to the target.
#pragma once

#include "game/server/bot_context.h"
#include "game/shared/spell_defs.h"
#include "game/shared/spell_trace.h"

namespace game {

enum class BotGoal : u8;

// A computed throw: the view (bot convention: positive pitch looks down) and strength.
struct ThrowAim {
    f32 yaw = 0.0f;
    f32 pitch = 0.0f;
    ThrowStrength strength = ThrowStrength::Long;
    Vec3 lands;  // where it goes off
};

// Aims a throw of `cd` from `eye` (standing still) so that it goes off within `tolerance` (2D)
// and `height_tolerance` of `target`, ignoring the thrower (character entity `ignore_entity`).
// Tries the short, medium and long throws, each on its low and its high arc, corrected twice for
// bounces and fuses. False when none goes off close enough.
bool bot_aim_throw(const SpellTraceWorld& world, const CastDef& cd, f32 gravity, Vec3 eye, Vec3 target, f32 tolerance,
                   f32 height_tolerance, u32 tick, u32 ignore_entity, ThrowAim* out);

// What a utility is for the rules (from its definition).
UtilityKind utility_kind(const CastDef& cd);
const char* utility_kind_name(UtilityKind kind);

struct BotThrowRequest {
    u16 item = 0;  // ItemTable id
    UtilityKind kind = UtilityKind::None;
    Vec3 target;
    f32 tolerance = 160.0f;
    f32 height_tolerance = 96.0f;
};

// Whether the bot (alive, not fighting, going to `goal_pos`) should throw a utility now, and which where.
bool bot_choose_throw(const BotContext& ctx, const PlayerComponent& p, BotDifficulty difficulty, BotGoal goal,
                      Vec3 goal_pos, BotThrowRequest* out);

// One throw from start to release: select the item, stop, turn to the computed aim, hold the
// buttons of the throw strength for a few ticks, release. Gives up after kThrowGiveUpTicks or
// when the aim finds no throw.
class BotThrower {
public:
    static constexpr u32 kThrowGiveUpTicks = 192;  // 3 s

    bool active() const { return phase_ != Phase::Idle; }
    void start(const BotThrowRequest& request, u32 tick);
    void cancel() { phase_ = Phase::Idle; }
    // Runs a throw under way for this tick: the command's item selection, buttons and the view it
    // wants (`view_*` is where the view is now). Returns false when no throw is under way.
    bool run(const BotContext& ctx, const PlayerComponent& p, f32 view_yaw, f32 view_pitch, f32* want_yaw,
             f32* want_pitch, BotOutput* out);
    // Throws released, per kind; whether the last run() released one, and its kind.
    u32 thrown(UtilityKind kind) const { return thrown_[static_cast<u32>(kind)]; }
    bool released() const { return released_; }
    UtilityKind last_kind() const { return request_.kind; }
    u16 last_item() const { return request_.item; }

private:
    enum class Phase : u8 { Idle, Select, Aim, Hold };

    bool plan(const BotContext& ctx, const PlayerComponent& p);

    Phase phase_ = Phase::Idle;
    BotThrowRequest request_;
    ThrowAim aim_;
    u32 start_tick_ = 0;
    u32 hold_tick_ = 0;
    bool released_ = false;
    u32 thrown_[static_cast<u32>(UtilityKind::Count)] = {};
};

}  // namespace game

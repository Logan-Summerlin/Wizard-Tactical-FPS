// Bots and the arsenal v2 (docs/design/arsenal-v2.md 6, docs/design/bots.md 10): the alternate
// spells and the item walls a Sunder bot casts, and what it knows about the new things on the
// ground: walls in its way, its team's slowing fields, the enemy's armed glyphs.
//
//   BotAltRequest req;
//   if (bot_choose_alt(ctx, p, goal, fighting, target, &req)) caster.start(req, tick);
//   each tick: if (caster.run(ctx, p, view_yaw, view_pitch, &want_yaw, &want_pitch, &out)) ... casting
//
// Like the utility rules (bot_utility.h), the rules name no item: a cast is a wall by its
// delivery (`barrier`), a lob into a choke by the field or the aura its projectile carries, a
// bomb by its splash and its arc. The rules (arsenal-v2 6):
//
//   * Wall (the Ice Wall): fighting and under fire, hurt or facing two or more enemies: across
//     the way between the bot and the enemy, close to the bot (the doorway it falls back through).
//   * Lob (the Flame Carpet, Ball Lightning): not fighting, an enemy the team saw in the last 3 s
//     out of sight 450-1,200 u away: onto where it was seen.
//   * Bomb (the Cinder Bomb): fighting a target whose body is behind low cover (its head in sight).
//   * Item wall (the Stone Bulwark): the Covenant's carrier on its way onto a plant spot, or a
//     teammate planting: between the plant spot and the Wardens' entry.
//   * Leaps (Wind Leap): never.
#pragma once

#include "game/server/bot_context.h"
#include "game/shared/spell_defs.h"

namespace game {

enum class BotGoal : u8;

enum class BotAltKind : u8 { None = 0, Wall, Lob, Bomb, ItemWall, Count };
const char* bot_alt_kind_name(BotAltKind kind);

struct BotAltRequest {
    BotAltKind kind = BotAltKind::None;
    u16 item = 0;  // ItemTable id
    u8 cast = 1;   // 0 primary (a utility's wall), 1 alt
    Vec3 at;       // the floor point of a wall, the point a projectile goes for
};

// What kind of alternate (or item wall) cast `cd` is for the rules; None for the others.
BotAltKind bot_alt_kind(const CastDef& cd, u8 cast);

// Whether the bot should cast an alternate spell or raise an item wall now, and which where.
// `fighting`: it fights enemy `target` (a slot it sees).
bool bot_choose_alt(const BotContext& ctx, const PlayerComponent& p, BotGoal goal, bool fighting, i32 target,
                    u32 last_alt_tick, BotAltRequest* out);

// The view (bot convention: positive pitch looks down) that sends a projectile of `cd` from
// `eye` to `at` on its low arc; false when out of reach.
bool bot_lob_aim(const CastDef& cd, f32 world_gravity, Vec3 eye, Vec3 at, f32* yaw, f32* pitch);

// One alternate cast from start to release: select the item, wait for its deploy, turn the view
// onto the point, press the cast's button once. A wall is pressed only on a placement the server
// takes. Gives up after kGiveUpTicks.
class BotAltCaster {
public:
    static constexpr u32 kGiveUpTicks = 128;  // 2 s

    bool active() const { return phase_ != Phase::Idle; }
    void start(const BotAltRequest& request, u32 tick);
    void cancel() { phase_ = Phase::Idle; }
    bool run(const BotContext& ctx, const PlayerComponent& p, f32 view_yaw, f32 view_pitch, f32* want_yaw,
             f32* want_pitch, BotOutput* out);
    bool released() const { return released_; }
    const BotAltRequest& request() const { return request_; }

private:
    enum class Phase : u8 { Idle, Select, Aim };

    Phase phase_ = Phase::Idle;
    BotAltRequest request_;
    u32 start_tick_ = 0;
    bool released_ = false;
};

// ---- What lies in the way ------------------------------------------------------------------------

// A standing barrier whose box (grown by a hull) the 2D segment `from`-`to` crosses within `reach`
// of `from`; invalid when none.
EntityHandle bot_barrier_across(const GameWorld& w, Vec3 from, Vec3 to, f32 reach);

// Whether `p` lies in an active slowing or grounding field of team `team` (a Rime field): its
// centre and radius.
bool bot_in_slow_field(const GameWorld& w, u8 team, Vec3 p, Vec3* center, f32* radius);

// An armed enemy glyph (fuse proximity) the bot at `eye` sees within `range` whose trigger radius
// plus `margin` reaches `pos`: its position and trigger radius.
bool bot_enemy_glyph_near(const GameWorld& w, const PlayerComponent& p, Vec3 pos, f32 margin, f32 range, Vec3* at,
                          f32* trigger);

}  // namespace game

// SunderBot: goals, path following, aiming, casting, buying and channelling
// for one Sunder bot (see bot_sunder.h, docs/design/bots.md 5).
#include "game/server/bot_sunder.h"

#include <cmath>
#include <utility>

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/server/bot_cover.h"
#include "game/server/bot_routes.h"
#include "game/server/bot_sight.h"
#include "game/server/sv_spell.h"
#include "game/shared/pmove.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_cast.h"
#include "game/shared/spell_defs.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kRad2Deg = 180.0f / grim::kPi;
constexpr f32 kDeg2Rad = grim::kPi / 180.0f;
constexpr u32 kDecideTicks = 6;          // goals re-chosen at ~10 Hz
constexpr u32 kRepathTicks = 128;        // 2 s
constexpr f32 kCornerReach = 8.0f;       // a path corner counts as reached this close (2D) ...
constexpr f32 kCornerSkip = 64.0f;       // ... or this close when the hull can go straight to the next one
constexpr f32 kGoalReach = 40.0f;        // standing at a precise goal (plant spot, Rift, seed)
constexpr f32 kAreaReach = 112.0f;       // ... at an area goal (stage, hold, guard): teammates crowd it
constexpr u32 kCrowdedTicks = 128;       // stuck this long near an area goal: arrived
constexpr f32 kRepathMove = 96.0f;       // the goal moved this far: new path
constexpr u32 kDetourTicks = 64 * 8;     // a detour around a character is given up after this long
constexpr f32 kDetourReach = 48.0f;      // ... and done this close to its point (2D)
constexpr f32 kViaReach = 96.0f;         // a route's via point counts as passed this close (2D) ...
constexpr f32 kViaHeight = 64.0f;        // ... on the same floor
constexpr u32 kStuckWindow = 64;         // 1 s
constexpr u32 kAvoidKeepTicks = 24;      // local avoidance keeps a side this long
constexpr f32 kSaveFightRange = 400.0f;  // a saving bot fights back only closer than this
constexpr f32 kStuckDistance = 32.0f;    // moved less than this in a window: stuck
constexpr f32 kMaxEngageRange = 3500.0f;
constexpr f32 kSettleSeconds = 0.35f;  // aim error halves about this often
constexpr f32 kTick = static_cast<f32>(grim::kTickSeconds);
constexpr u32 kThrowCheckTicks = 16;       // the utility rules are looked at this often
constexpr u32 kThrowAgainTicks = 128;      // after a throw starts (thrown or given up), the next one waits
constexpr f32 kGateWaitRange = 320.0f;     // a timed gate this far ahead, the way blocked: wait for it
constexpr f32 kBarrierCheckSpeed = 40.0f;  // a bot slower than this looks for a Barrier in its way
constexpr f32 kGateMargin = 16.0f;         // (the gate's box grown by a hull's half width)
constexpr f32 kStepLift = 18.0f;           // walls are looked for a step above the feet ...
constexpr f32 kWallProbe = 24.0f;          // ... this far along the way
constexpr u32 kPickCheckTicks = 32;        // an archetype pick is looked at this often while picks are open
constexpr u8 kBuySteps = 7;                // primary, armour, sigil, then up to four utilities
constexpr f32 kRunSpeed = 250.0f;          // walking-time estimates (u/s)
constexpr u32 kAltCheckTicks = 16;         // the alternate-cast rules are looked at this often
constexpr f32 kWallReach = 260.0f;         // a barrier this close ahead on the way is dealt with ...
constexpr f32 kWallBreakShare =
    0.6f;  // ... an enemy's the held item breaks within this share of its time left is broken ...
constexpr f32 kWallCastGap = 0.45f;       // seconds between a bot's casts at least (its trigger finger)
constexpr u32 kWallBreakTicks = 64 * 8;   // ... for this long at most, then the bot waits for it
constexpr f32 kWallDetourStretch = 1.6f;  // a way round it is taken when no longer than this ...
constexpr f32 kWallDetourSlack = 400.0f;  // ... times the direct way plus this
constexpr f32 kWallWaitBack = 96.0f;      // a waiting bot keeps this far from the wall
constexpr f32 kWallBreakNear = 160.0f;    // a breaking bot walks on to this far from it, then stops and casts
constexpr f32 kWallWaitNear = 128.0f;     // a waiting bot walks on to this far from it
constexpr f32 kSealHeight = 64.0f;        // the sealer's feet this close to the Rift's height
constexpr f32 kPlantAbove = 24.0f;        // feet this far above the plant spot: not on its floor
constexpr f32 kWallJumpable = 48.0f;      // a walkable wall this high or lower is crouch-jumped ...
constexpr f32 kWallJumpFrom = 72.0f;      // ... from this far
constexpr f32 kFieldEdge = 48.0f;         // a goal in the team's own slowing field moves this far past its edge
constexpr f32 kGlyphMargin = 64.0f;       // an enemy glyph this much beyond its trigger radius is kept clear of
constexpr f32 kGlyphSight = 1500.0f;      // ... when the bot sees it this close
constexpr f32 kStreamClose = 0.85f;       // a channel's caster closes in beyond this share of its range
// Hearing (bots.md 3): a bot that sees nobody turns toward an enemy it heard this recently, or
// toward one its team saw or heard this close to it (a teammate's call).
constexpr u32 kAlertTicks = 64 * 3;
constexpr u32 kCalloutTicks = 64 * 2;
constexpr f32 kCalloutRange = 900.0f;
constexpr u32 kSealHoldTicks = 64;      // a close sound this recent keeps a Warden from starting a Seal ...
constexpr f32 kSealHoldRange = 800.0f;  // ... when this close
// Retakes (bots.md 5): the Wardens regroup before they clear a site the enemy holds.
constexpr f32 kRetakeClearRadius = 1000.0f;  // an enemy known this close to the Rift holds the site ...
constexpr u32 kRetakeMemoryTicks = 64 * 5;   // ... when seen or heard this recently
constexpr f32 kWatchRange = 3000.0f;         // the sealer watches the last enemy known this close ...
constexpr u32 kWatchMemoryTicks = 64 * 20;   // ... within this long
constexpr f32 kSneakRange = 800.0f;          // retaking Wardens walk silently this close to a known enemy
constexpr f32 kSealMargin = 3.0f;            // seconds of slack before a Seal must start, whatever the site holds
// Cover (bots.md 5): a Warden holding ground that sees two or more enemies at once while under fire
// falls back out of their sight and holds the corner they come round, instead of trading one
// against several.
constexpr u32 kCoverCheckTicks = 16;     // the enemies in sight are counted this often in a fight
constexpr u32 kCoverHoldTicks = 64 * 2;  // the bot stays in cover this long
constexpr u32 kCoverAgainTicks = 64;     // in cover and seen by several again: look for the next cover after this
constexpr u32 kUnderFireTicks = 64;      // ... and only under fire: hit by an enemy this recently
constexpr f32 kMinionRange = 1500.0f;    // an enemy minion this close in sight is shot when no enemy player is
constexpr u32 kMinionCheckTicks = 6;     // ... looked for at the sight rate
// Human-like aim and movement (bots.gdf).
constexpr f32 kPreAimNear = 96.0f;   // a path corner this close says little about where an enemy comes from
constexpr f32 kPreAimMove = 64.0f;   // the pre-aim is re-planned when the enemy moved this far ...
constexpr u32 kPreAimTicks = 16;     // ... or after this long
constexpr f32 kIdleSway = 1.5f;      // degrees the view wanders out of a fight
constexpr f32 kNoiseEase = 0.15f;    // seconds the wander takes to ease toward its next goal
constexpr f32 kWalkWobble = 10.0f;   // degrees a walk drifts off the path, at most
constexpr f32 kWobbleNear = 128.0f;  // no wobble this close to the next path corner

const char* const kGoalNames[] = {"idle", "buy",    "stage",  "execute", "plant", "guard", "pickup",
                                  "hold", "rotate", "retake", "seal",    "save",  "hunt"};
static_assert(sizeof(kGoalNames) / sizeof(kGoalNames[0]) == static_cast<u32>(BotGoal::Count), "goal names");

f32 wrap180(f32 a) {
    while (a >= 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

f32 yaw_between(Vec3 from, Vec3 to) {
    const f32 dx = to.x - from.x;
    const f32 dy = to.y - from.y;
    if (dx == 0.0f && dy == 0.0f) return 0.0f;
    return grim::det_atan2(dy, dx) * kRad2Deg;
}

// Positive pitch looks down.
f32 pitch_between(Vec3 from, Vec3 to) {
    const f32 d = grim::length2d(to - from);
    return -grim::det_atan2(to.z - from.z, d < 1.0f ? 1.0f : d) * kRad2Deg;
}

// The command's forward and side moves for a run along `dir` (2D) while the view looks along `view_yaw`.
void run_along(Vec3 dir, f32 view_yaw, UserCmd* cmd) {
    const f32 delta = (yaw_between(Vec3(), dir) - view_yaw) * kDeg2Rad;
    cmd->forward = static_cast<i8>(grim::det_cos(delta) * 127.0f);
    cmd->side = static_cast<i8>(-grim::det_sin(delta) * 127.0f);
}

f32 step_toward(f32 from, f32 to, f32 max_step) {
    const f32 d = wrap180(to - from);
    if (d > max_step) return wrap180(from + max_step);
    if (d < -max_step) return wrap180(from - max_step);
    return to;
}

i32 inventory_with(const GameWorld& w, const PlayerComponent& p, ItemSlot slot) {
    for (u32 i = 0; i < p.inventory_count; ++i) {
        if (w.items().at(p.inventory[i]).slot == slot) return static_cast<i32>(i);
    }
    return -1;
}

bool owns(const PlayerComponent& p, u16 item) {
    for (u32 i = 0; i < p.inventory_count; ++i) {
        if (p.inventory[i] == item) return true;
    }
    return false;
}

const CastDef* primary_cast(const BotContext& ctx, const PlayerComponent& p) {
    if (!ctx.spells || p.held_index >= p.inventory_count) return nullptr;
    const ItemSpellDef* def = ctx.spells->item(p.inventory[p.held_index]);
    return def && def->cast[0].defined ? &def->cast[0] : nullptr;
}

// The slot of the alive player carrying the seed, -1 when nobody does.
i32 seed_carrier(const GameWorld& w) {
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = w.player(s);
        if (p && p->alive && inventory_with(w, *p, ItemSlot::Objective) >= 0) return static_cast<i32>(s);
    }
    return -1;
}

// The dropped seed or the planted Rift, if any.
const EntityCore* seed_entity(const GameWorld& w) { return w.entity(w.sunder().seed); }

u32 alive_count(const GameWorld& w, u8 team) {
    u32 n = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = w.player(s);
        if (p && p->alive && p->team == team) ++n;
    }
    return n;
}

// Whether the player's hull can slide straight to a path corner (lifted by a
// step so stairs do not count as walls; doors do). Characters do not count:
// they move, and local avoidance steers around them; a teammate standing on
// a corner must not keep a bot from skipping it.
bool hull_clear(const GameWorld& w, const PlayerComponent& p, Vec3 corner) {
    const Vec3 lift(0.0f, 0.0f, 18.0f);
    const Vec3 start = p.pm.origin + lift;
    const Vec3 end(corner.x, corner.y, corner.z - pmove_hull_mins(p.pm).z + lift.z);
    return !w.collision()
                .trace(start, end, pmove_hull_mins(p.pm), pmove_hull_maxs(p.pm), grim::gbsp::kMaskPlayerSolid)
                .hit();
}

// Whether the 2D segment a-b crosses `box` (slab test, z ignored).
bool segment_crosses_2d(Vec3 a, Vec3 b, const grim::Bounds& box) {
    const f32 o[2] = {a.x, a.y};
    const f32 d[2] = {b.x - a.x, b.y - a.y};
    const f32 lo[2] = {box.mins.x, box.mins.y};
    const f32 hi[2] = {box.maxs.x, box.maxs.y};
    f32 t0 = 0.0f;
    f32 t1 = 1.0f;
    for (u32 k = 0; k < 2; ++k) {
        if (grim::abs(d[k]) < 1.0e-6f) {
            if (o[k] < lo[k] || o[k] > hi[k]) return false;
            continue;
        }
        f32 ta = (lo[k] - o[k]) / d[k];
        f32 tb = (hi[k] - o[k]) / d[k];
        if (ta > tb) std::swap(ta, tb);
        t0 = grim::max(t0, ta);
        t1 = grim::min(t1, tb);
        if (t0 > t1) return false;
    }
    return true;
}

// A timed portcullis about to open (its open time set, or rising) across the way from `from`
// along `dir` within kGateWaitRange: the bot waits for it.
bool timed_gate_ahead(const GameWorld& w, Vec3 from, Vec3 dir) {
    const f32 len = grim::length2d(dir);
    if (len < 1.0f) return false;
    const Vec3 to = from + Vec3(dir.x, dir.y, 0.0f) * (kGateWaitRange / len);
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const MoverComponent* m = w.movers().get(i);
        if (!m || m->kind != MoverKind::Portcullis || !w.entities().live(i)) continue;
        if (m->state != MoverState::Opening && m->open_tick == 0) continue;
        const grim::Bounds b = w.entities().at(i).abs_bounds().expanded(Vec3(kGateMargin, kGateMargin, 0.0f));
        if (segment_crosses_2d(from, to, b)) return true;
    }
    return false;
}

// A utility the bot's level throws, not owned yet, that it can afford: the list starts at a place
// that depends on the slot, so a team buys a mix. -1 when none.
i32 pick_utility(const BotContext& ctx, const BotItemList& list, const PlayerComponent& p, u32 slot,
                 BotDifficulty difficulty) {
    const BotItemList& allowed = ctx.defs.skill(difficulty).utility;
    for (u32 k = 0; k < list.count; ++k) {
        const u16 id = list.ids[(k + slot) % list.count];
        bool throws = false;
        for (u32 a = 0; a < allowed.count; ++a) throws = throws || allowed.ids[a] == id;
        const ItemDef& d = ctx.world.items().at(id);
        if (throws && !owns(p, id) && d.cost <= p.gold) return id;
    }
    return -1;
}

// Where a Warden gathers for a retake of `site`: the mapper's retake hint nearest to `feet` (a
// site without hints has only its centre there), else the Wardens' entry.
Vec3 retake_point(const BotSite& site, Vec3 feet) {
    Vec3 best = site.warden_entry;
    f32 best_d = 1.0e9f;
    for (u32 i = 0; i < site.retake_count; ++i) {
        const Vec3 at = site.retake[i].pos;
        if (grim::length2d(at - site.center) < 1.0f) continue;
        const f32 d = grim::length(at - feet);
        if (d < best_d) {
            best_d = d;
            best = at;
        }
    }
    return best;
}

// The enemy behind the bot's alert (bots.md 3) when it is alive and was heard within `ticks`.
bool alert_live(const BotContext& ctx, const PlayerComponent& p, u32 ticks) {
    const GameWorld& w = ctx.world;
    const BotAlert& a = ctx.sight.alert;
    const PlayerComponent* q = a.slot >= 0 ? w.player(static_cast<u32>(a.slot)) : nullptr;
    return q && q->alive && q->team != p.team && a.tick != 0 && w.tick() - a.tick <= ticks;
}

// The enemy the team knows of (seen or heard within `max_age` ticks) nearest to `pos` within
// `radius`: its last known feet position in `at`.
bool known_enemy_near(const BotContext& ctx, const PlayerComponent& p, Vec3 pos, f32 radius, u32 max_age, Vec3* at) {
    const GameWorld& w = ctx.world;
    f32 best = radius;
    bool found = false;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        const EnemyInfo& e = ctx.know.enemy[o];
        if (!q || !q->alive || q->team == p.team || e.tick == 0 || w.tick() - e.tick > max_age) continue;
        const f32 d = grim::length(e.pos - pos);
        if (d >= best) continue;
        best = d;
        *at = e.pos;
        found = true;
    }
    return found;
}

// Where an enemy at `at` (feet) would come into view of a bot at `feet`: the first corner of the
// walking path between them at least kPreAimNear away (the enemy itself on a straight path, or
// off the mesh).
Vec3 first_corner(const grim::NavMesh& nav, Vec3 feet, Vec3 at) {
    Vec3 corners[4];
    const grim::NavPath path = nav.find_path(feet, at, grim::Span<Vec3>(corners, 4));
    for (u32 i = 1; i < path.count; ++i) {
        if (grim::length2d(corners[i] - feet) >= kPreAimNear) return corners[i];
    }
    return at;
}

// The nearest live enemy minion (a Skeleton) that `p`, looking along (`pitch`, `yaw`), sees within
// kMinionRange: in its field of view, a clear line to the minion's head, no fog between, the bot not
// blind. An invalid handle when there is none.
EntityHandle visible_enemy_minion(const GameWorld& w, const PlayerComponent& p, f32 pitch, f32 yaw) {
    if (w.minions().size() == 0 || status_active(p.status_end_tick, kStatusBlind, w.tick())) return EntityHandle();
    const Vec3 eye = bot_eye(p);
    const Vec3 view = grim::angles_forward(grim::Angles(pitch, yaw, 0.0f));
    f32 best = kMinionRange;
    EntityHandle found;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const MinionComponent* m = w.minions().get(i);
        if (!m || m->dead || w.entities().at(i).team == p.team) continue;
        const Vec3 head = spell_eye(m->pm);
        const Vec3 to = head - eye;
        const f32 d = grim::length(to);
        if (d >= best || d < 1.0f || grim::dot(view, to * (1.0f / d)) < 0.5f) continue;  // 120 degree view
        if (w.collision().trace(eye, head, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit() ||
            sv_vision_blocked(w, eye, head)) {
            continue;
        }
        best = d;
        found = w.entities().handle_of(i);
    }
    return found;
}

// The minion behind `h` while it lives and belongs to another team than `team`.
const MinionComponent* live_enemy_minion(const GameWorld& w, EntityHandle h, u8 team) {
    const EntityCore* e = w.entity(h);
    const MinionComponent* m = e ? w.minions().get(h.index()) : nullptr;
    return m && !m->dead && e->team != team ? m : nullptr;
}

}  // namespace

Vec3 bot_slide_along_walls(const GameWorld& w, const PlayerComponent& p, Vec3 dir) {
    const f32 len = grim::length2d(dir);
    if (len < 1.0f) return dir;
    const Vec3 d(dir.x / len, dir.y / len, 0.0f);
    // Lifted by a step: stairs and kerbs are not walls.
    const Vec3 start = p.pm.origin + Vec3(0.0f, 0.0f, kStepLift);
    const grim::TraceResult tr = w.collision().trace(start, start + d * kWallProbe, pmove_hull_mins(p.pm),
                                                     pmove_hull_maxs(p.pm), grim::gbsp::kMaskPlayerSolid);
    if (!tr.hit() || tr.start_solid || grim::abs(tr.normal.z) > 0.7f) return dir;
    Vec3 n(tr.normal.x, tr.normal.y, 0.0f);
    const f32 nl = grim::length2d(n);
    if (nl < 0.01f) return dir;
    n = n * (1.0f / nl);
    const f32 into = grim::dot(d, n);
    if (into >= 0.0f) return dir;
    const Vec3 along = d - n * into;
    const f32 al = grim::length2d(along);
    if (al < 0.1f) return dir;  // straight into the wall: nothing to slide along
    return along * (len / al);
}

bool bot_carries_seed(const GameWorld& w, const PlayerComponent& p) {
    return inventory_with(w, p, ItemSlot::Objective) >= 0;
}

const char* bot_goal_name(BotGoal goal) {
    const u32 i = static_cast<u32>(goal);
    return i < static_cast<u32>(BotGoal::Count) ? kGoalNames[i] : "?";
}

void SunderBot::reset(u64 seed, BotDifficulty difficulty) {
    *this = SunderBot{};
    seed_ = seed;
    difficulty_ = difficulty;
}

void SunderBot::set_goal(BotGoal goal, Vec3 pos) {
    goal_ = goal;
    goal_pos_ = pos;
    walk_to_ = pos;
}

void SunderBot::look_at(Vec3 from, Vec3 to) {
    want_yaw_ = yaw_between(from, to);
    want_pitch_ = pitch_between(from, to);
}

// ---- Think ---------------------------------------------------------------------------------------

BotOutput SunderBot::think(const BotContext& ctx, u32 slot) {
    BotOutput out;
    const GameWorld& w = ctx.world;
    const PlayerComponent* pp = w.player(slot);
    out.cmd.command_number = ++command_number_;
    out.cmd.tick = w.tick();
    if (!pp) return out;
    const PlayerComponent& p = *pp;
    const SunderState& s = w.sunder();
    if (round_ != s.round_number) {
        round_ = s.round_number;
        buy_step_ = 0;
        have_path_ = false;
        detour_until_ = 0;
        on_route_ = true;
        target_ = -1;
        hex_target_ = -1;
        used_items_ = 0;
        wall_ = EntityHandle();
        hold_slot_ = static_cast<u8>(grim::rng_stream(seed_, round_, 1).next_below(4));
    }
    if (p.spawn_tick == w.tick() || p.forced_angles_seq != 0) {
        // Spawned or teleported: the view starts where the world put it.
        if (p.spawn_tick == w.tick()) {
            yaw_ = want_yaw_ = p.forced_angles.yaw;
            pitch_ = want_pitch_ = 0.0f;
        }
    }
    if (!p.alive) {
        usercmd_set_angles(out.cmd, grim::Angles(pitch_, yaw_, 0.0f));
        stuck_ticks_ = 0;
        return out;
    }
    if (w.tick() >= next_decide_tick_) {
        next_decide_tick_ = w.tick() + kDecideTicks;
        decide(ctx, p, slot);
    }
    pick_archetype(ctx, p, slot, &out);
    if ((p.mode_flags & kModeCanBuy) != 0 && out.action == PlayerAction::None) buy(ctx, p, slot, &out);
    choose_target(ctx, p);
    // A bot notices a new enemy halfway through its reaction time (the view starts to turn then).
    engaged_ = target_ >= 0 && w.tick() >= notice_tick_;
    const bool fighting = engaged_ && !avoids_fight(w, p);
    clearing_ = !fighting && choose_minion(ctx, p);
    if (fighting || clearing_) {
        thrower_.cancel();
        barrier_.cancel();
    }
    const bool alting = !clearing_ && cast_alt(ctx, p, fighting, &out);
    if (fighting && !alting) take_cover(ctx, p);
    const bool raising = !fighting && !clearing_ && !alting && raise_barrier(ctx, p, &out);
    const bool throwing = !fighting && !clearing_ && !raising && !alting && throw_utility(ctx, p, &out);
    if (alting || throwing || raising) {
        // Standing still to cast an alternate spell, raise a wall or the Barrier, or throw (throwing
        // and raising are never chosen while fighting or clearing).
        track_stuck(w, p, false, &out);
    } else if (fighting) {
        fight(ctx, p, slot, &out);
    } else if (clearing_) {
        fight_minion(ctx, p, &out);
    } else {
        move(ctx, p, &out);
        if (goal_ == BotGoal::Plant || goal_ == BotGoal::Seal) channel(ctx, p, &out);
    }
    // The carrier keeps the seed in hand for the plant (channel), not in a fight: with the seed held
    // it cannot cast (headless match, Mirewood seed 3008: a carrier stood facing two Wardens).
    const bool planting = goal_ == BotGoal::Plant && !fighting && !clearing_;
    if (out.cmd.item_select == 0 && !planting && !throwing && !alting) select_item(ctx, p, &out);
    alerted_ =
        !fighting && !clearing_ && !throwing && !raising && !alting && goal_ != BotGoal::Plant && face_alert(ctx, p);
    // The view wanders a little: by the skill's floor in a fight, less out of one, not at all
    // while lining up a throw or a Barrier (those aim at a point).
    const f32 sway = (throwing || raising || alting)
                         ? 0.0f
                         : (fighting || clearing_ ? ctx.defs.skill(difficulty_).aim_floor : kIdleSway);
    aim(ctx, kTick, sway);
    usercmd_set_angles(out.cmd, grim::Angles(pitch_, yaw_, 0.0f));
    return out;
}

void SunderBot::describe(char* out, usize size) const {
    const Vec3 next = corner_ < corner_count_ ? corners_[corner_] : Vec3();
    grim::str_format(out, size,
                     "goal %s (%.0f %.0f %.0f) corner %u/%u next (%.0f %.0f %.0f) target %d ready %u view %.0f/%.0f "
                     "want %.0f/%.0f stuck %u",
                     bot_goal_name(goal_), static_cast<double>(goal_pos_.x), static_cast<double>(goal_pos_.y),
                     static_cast<double>(goal_pos_.z), corner_, corner_count_, static_cast<double>(next.x),
                     static_cast<double>(next.y), static_cast<double>(next.z), target_, ready_tick_,
                     static_cast<double>(yaw_), static_cast<double>(pitch_), static_cast<double>(want_yaw_),
                     static_cast<double>(want_pitch_), stuck_ticks_);
}

// ---- Goals -------------------------------------------------------------------------------------

void SunderBot::decide(const BotContext& ctx, const PlayerComponent& p, u32 slot) {
    const MatchPhase phase = ctx.world.sunder().phase;
    if (phase != MatchPhase::Live && phase != MatchPhase::RiftPlanted && phase != MatchPhase::FreezeTime) {
        set_goal(BotGoal::Idle, bot_feet(p));
        return;
    }
    if (!ctx.ann.ready()) {
        set_goal(BotGoal::Idle, bot_feet(p));
        return;
    }
    if (p.team == kTeamCovenant) {
        decide_covenant(ctx, p, slot);
    } else {
        decide_wardens(ctx, p, slot);
    }
    // In cover (take_cover): the bot holds there, not at its post, while the goal stays the same.
    if (covering(ctx.world.tick()) && (goal_ == BotGoal::Hold || goal_ == BotGoal::Rotate)) {
        goal_pos_ = cover_;
        walk_to_ = cover_;
        watch_ = cover_watch_;
    } else {
        cover_until_ = 0;
    }
    keep_clear(ctx, p);
}

// A goal in the bot's own team's slowing field (a Rime field it threw on a plant spot) moves
// past the field's edge; one an armed enemy glyph the bot sees would catch moves out of its
// reach, and a path that leads past one goes round it (arsenal-v2 6). The plant and the Seal
// stay where they are (the bot goes regardless).
void SunderBot::keep_clear(const BotContext& ctx, const PlayerComponent& p) {
    const GameWorld& w = ctx.world;
    if (goal_ == BotGoal::Plant || goal_ == BotGoal::Seal || goal_ == BotGoal::Pickup || goal_ == BotGoal::Idle) return;
    const auto push_out = [&](Vec3 center, f32 radius) {
        Vec3 out = goal_pos_ - center;
        out.z = 0.0f;
        const f32 len = grim::length(out);
        Vec3 dir = len > 1.0f ? out * (1.0f / len) : Vec3(bot_feet(p).x - center.x, bot_feet(p).y - center.y, 0.0f);
        const f32 dl = grim::length(dir);
        dir = dl > 1.0f ? dir * (1.0f / dl) : Vec3(1.0f, 0.0f, 0.0f);
        Vec3 at = center + dir * (radius + kFieldEdge);
        at.z = goal_pos_.z;
        if (w.nav().find_nearest(at, &at)) {
            goal_pos_ = at;
            if (!on_route_) walk_to_ = at;
        }
    };
    Vec3 c;
    f32 r = 0.0f;
    if (bot_in_slow_field(w, p.team, goal_pos_, &c, &r)) push_out(c, r);
    if (bot_enemy_glyph_near(w, p, goal_pos_, kGlyphMargin, kGlyphSight, &c, &r)) {
        push_out(c, r + kGlyphMargin);
        return;
    }
    // The way ahead: the next corners of the path.
    for (u32 k = corner_; k < corner_count_ && k < corner_ + 3 && w.tick() >= detour_until_; ++k) {
        if (!bot_enemy_glyph_near(w, p, corners_[k], kGlyphMargin * 0.5f, kGlyphSight, &c, &r)) continue;
        f32 length = 0.0f;
        if (bot_find_detour_clear(w.nav(), bot_feet(p), walk_to_, c, r + kGlyphMargin, &detour_, &length)) {
            detour_goal_ = walk_to_;
            detour_until_ = w.tick() + kDetourTicks;
        }
        break;
    }
}

void SunderBot::decide_covenant(const BotContext& ctx, const PlayerComponent& p, u32 slot) {
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    const BotSite* target = ctx.ann.site(ctx.plan.play.site);
    if (!target) target = &ctx.ann.site_at(0);
    if (s.phase == MatchPhase::RiftPlanted) {
        on_route_ = false;
        const BotSite* planted = ctx.ann.site(s.rift_site);
        const BotSite& site = planted ? *planted : *target;
        const EntityCore* rift = seed_entity(w);
        const Vec3 rift_pos = rift ? rift->origin : site.center;
        if (s.sealer != 0) {
            // A Warden is Sealing: everyone collapses onto the Rift.
            set_goal(BotGoal::Hunt, rift_pos);
            watch_ = rift_pos;
            return;
        }
        // Guard the Rift from the mapper's post-plant positions, watching the Rift (a Sealing Warden
        // must stand at it); without any, from the site's holds watching where the Wardens come from.
        if (site.guard_count > 0) {
            set_goal(BotGoal::Guard, site.guard[(slot + hold_slot_) % site.guard_count].pos);
            watch_ = rift_pos;
            return;
        }
        const Vec3 around = site.hold[(slot + hold_slot_) % (site.hold_count ? site.hold_count : 1)].pos;
        set_goal(BotGoal::Guard, site.hold_count ? around : rift_pos);
        watch_ = site.warden_entry;
        return;
    }
    // A dropped seed: the closest Covenant bot fetches it.
    const EntityCore* seed = seed_entity(w);
    if (seed && seed_carrier(w) < 0 && seed->type != EntityType::RiftSeed) {
        bool closest = true;
        const f32 mine = grim::length(seed->origin - p.pm.origin);
        for (u32 o = 0; o < kMaxPlayers && closest; ++o) {
            const PlayerComponent* q = w.player(o);
            if (!q || o == slot || !q->alive || q->team != p.team || !q->bot) continue;
            const f32 d = grim::length(seed->origin - q->pm.origin);
            closest = !(d < mine || (d == mine && o < slot));
        }
        if (closest) {
            on_route_ = false;
            set_goal(BotGoal::Pickup, seed->origin);
            return;
        }
    }
    if (!bot_carries_seed(w, p) && decide_hunt(ctx, p)) {
        on_route_ = false;
        return;
    }
    decide_approach(ctx, p, slot, *target);
}

// The round's play (bots.md 4): the bot walks its group's route, waits at the route's staging
// point until the execute, then moves onto the target site (the carrier to a plant spot). The
// carrier always belongs to the main group.
void SunderBot::decide_approach(const BotContext& ctx, const PlayerComponent& p, u32 slot, const BotSite& target) {
    const GameWorld& w = ctx.world;
    const TeamPlan& plan = ctx.plan;
    const bool carrier = bot_carries_seed(w, p);
    const BotApproach approach = plan.play.approach[carrier || plan.group[slot] == 0 ? 0 : 1];
    const BotSite* from = ctx.ann.site(approach.site);
    if (!from) from = &target;
    const BotRoute& route = from->route[approach.route < from->route_count ? approach.route : 0];
    const Vec3 feet = bot_feet(p);
    if (plan.play.tempo != BotTempo::Rush && w.tick() < plan.execute_tick) {
        Vec3 at = route.stage;
        if (!carrier) {
            // Spread out a little around the staging point.
            grim::Rng rng = grim::rng_stream(seed_, round_, 2);
            const f32 dx = rng.range_f32(-96.0f, 96.0f);  // one draw per statement (argument order)
            const f32 dy = rng.range_f32(-96.0f, 96.0f);
            if (!w.nav().find_nearest(route.stage + Vec3(dx, dy, 0.0f), &at)) at = route.stage;
        }
        set_goal(BotGoal::Stage, at);
        walk_route(route, feet, route.stage_past_via);
        watch_ = from->center;
        return;
    }
    if (carrier) {
        set_goal(BotGoal::Plant, target.plant[hold_slot_ % target.plant_count].pos);
    } else {
        const u32 n = target.hold_count;
        const Vec3 at = n ? target.hold[(slot + hold_slot_) % n].pos : target.center;
        set_goal(BotGoal::Execute, (slot % 2 == 0) ? target.center : at);
    }
    // A group that waited at the other site (lurk, fake) comes over the shortest way.
    if (from != &target) on_route_ = false;
    walk_route(route, feet, true);
    watch_ = target.center;
}

// Leads the path to the route's via point while the bot is short of it and its goal lies
// beyond it (`beyond_via`); the goal set before stays what the bot is going for.
void SunderBot::walk_route(const BotRoute& route, Vec3 feet, bool beyond_via) {
    if (!on_route_) return;
    if (grim::length2d(route.via - feet) < kViaReach && std::fabs(route.via.z - feet.z) < kViaHeight) {
        on_route_ = false;
        return;
    }
    if (beyond_via) walk_to_ = route.via;
}

void SunderBot::decide_wardens(const BotContext& ctx, const PlayerComponent& p, u32 slot) {
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    if (s.phase == MatchPhase::RiftPlanted) {
        decide_retake(ctx, p, slot);
        return;
    }
    if (decide_hunt(ctx, p)) return;
    char site = ctx.plan.hold_site[slot];
    if (site == 0) site = 'A';
    if (ctx.plan.rotate_to && site != ctx.plan.rotate_to) {
        const BotSite* r = ctx.ann.site(ctx.plan.rotate_to);
        if (r) {
            set_goal(BotGoal::Rotate, r->hold_count ? r->hold[slot % r->hold_count].pos : r->center);
            watch_ = r->center;
            return;
        }
    }
    if (site == 'M') {
        set_goal(BotGoal::Hold, ctx.ann.mid());
        watch_ = ctx.ann.spawn_center(kTeamCovenant);
        return;
    }
    const BotSite* hs = ctx.ann.site(site);
    if (!hs) hs = &ctx.ann.site_at(0);
    const Vec3 at = hs->hold_count ? hs->hold[ctx.plan.hold_index[slot] % hs->hold_count].pos : hs->center;
    set_goal(BotGoal::Hold, at);
    // Look from the hold across the site, toward where attackers come from.
    watch_ = hs->center + (ctx.ann.spawn_center(kTeamCovenant) - hs->center) * 0.25f;
}

// Wardens after a plant (bots.md 5): save when it is too late; otherwise one Warden Seals while
// the others cover it, but not into an enemy holding the site: the Wardens first regroup at their
// entry, then clear the enemies the team knows of near the Rift, together. When the Seal must
// start now to beat the Rift, the sealer goes regardless.
void SunderBot::decide_retake(const BotContext& ctx, const PlayerComponent& p, u32 slot) {
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    const SunderRules& rules = w.rules().sunder;
    const EntityCore* rift = seed_entity(w);
    if (!rift) return;
    // Too late to Seal: save (rift time left below the Seal time and the walk).
    const f32 left = static_cast<f32>(s.rift_end_tick - w.tick()) * kTick;
    const f32 dist = grim::length(rift->origin - p.pm.origin);
    const f32 need = rules.seal_time * 0.6f + dist / kRunSpeed;
    if (s.rift_end_tick > w.tick() && left < need && s.sealer != slot + 1) {
        set_goal(BotGoal::Save, ctx.ann.spawn_center(kTeamWardens));
        return;
    }
    const bool sealing = s.sealer == slot + 1;
    const f32 seal_time = (p.mode_flags & kModeHasSigil) != 0 ? rules.seal_time_sigil : rules.seal_time;
    seal_urgent_ = left < seal_time + dist / kRunSpeed + kSealMargin;
    const BotSite& site = ctx.ann.nearest_site(rift->origin);
    // The site is held: gather at the retake point nearest to the bot (the mapper's retake hints,
    // else the Wardens' entry), then go in together when the director says so (TeamPlan::retake_go).
    Vec3 threat;
    if (!sealing && !seal_urgent_ &&
        known_enemy_near(ctx, p, rift->origin, kRetakeClearRadius, kRetakeMemoryTicks, &threat)) {
        const bool go = ctx.plan.retake_go;
        set_goal(BotGoal::Retake, go ? threat : retake_point(site, bot_feet(p)));
        watch_ = go ? threat : rift->origin;
        return;
    }
    // Watch for the enemy where the team last knew one, else where the Covenant comes from.
    watch_ =
        known_enemy_near(ctx, p, rift->origin, kWatchRange, kWatchMemoryTicks, &threat) ? threat : site.route[0].stage;
    // One Warden Seals (the team's sealer, TeamPlan::sealer; or whoever is already sealing): the
    // others cover it from around the Rift.
    if (sealing || (s.sealer == 0 && ctx.plan.sealer == static_cast<i8>(slot))) {
        // The sealer walks right up to the Rift (channel() presses use once within reach).
        set_goal(BotGoal::Seal, rift->origin);
        return;
    }
    // Cover the sealer: the site's holds nearest to the Rift.
    Vec3 guard = rift->origin;
    f32 best = 1.0e9f;
    for (u32 k = 0; k < site.hold_count; ++k) {
        const f32 d = grim::length(site.hold[k].pos - rift->origin) + static_cast<f32>((k + slot) % 3) * 200.0f;
        if (d < best) {
            best = d;
            guard = site.hold[k].pos;
        }
    }
    set_goal(BotGoal::Retake, guard);
    watch_ = rift->origin;
}

// Retaking Wardens walk (+walk: silent footsteps) on the last stretch toward an enemy the team knows
// of, unless the Seal must start now (playtest 2026-12-16: the guards heard them coming).
bool SunderBot::sneaks(const BotContext& ctx, const PlayerComponent& p) const {
    if (p.team != kTeamWardens || ctx.world.sunder().phase != MatchPhase::RiftPlanted || seal_urgent_) return false;
    if (goal_ != BotGoal::Retake && goal_ != BotGoal::Seal) return false;
    Vec3 at;
    return known_enemy_near(ctx, p, bot_feet(p), kSneakRange, kRetakeMemoryTicks, &at);
}

// A Warden holding ground (holding or rotating before a plant) that sees two or more enemies at
// once while under fire (hit within kUnderFireTicks) falls back out of their sight, to a point that
// still sees its site (bot_find_cover), and holds the corner the nearest of them comes round for
// kCoverHoldTicks: they come to it one at a time, into its aim (headless matches: holders died to a
// second attacker while fighting the first). In cover and seen by several again, it looks for the
// next cover. Two enemies in sight that do not shoot at it are no crossfire: it holds its post.
void SunderBot::take_cover(const BotContext& ctx, const PlayerComponent& p) {
    const GameWorld& w = ctx.world;
    if (w.tick() < next_cover_tick_ || (goal_ != BotGoal::Hold && goal_ != BotGoal::Rotate)) return;
    const u32 hit = ctx.sight.hit_tick;
    if (hit == 0 || w.tick() - hit > kUnderFireTicks) return;  // not under fire: it holds and fights
    next_cover_tick_ = w.tick() + kCoverCheckTicks;
    Vec3 threats[kMaxPlayers];
    u32 count = 0;
    i32 nearest = -1;
    f32 nearest_d = 0.0f;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        if (!ctx.sight.visible[o] || !q || !q->alive) continue;
        threats[count++] = bot_eye(*q);
        const f32 d = grim::length(q->pm.origin - p.pm.origin);
        if (nearest < 0 || d < nearest_d) {
            nearest = static_cast<i32>(o);
            nearest_d = d;
        }
    }
    // The cover keeps a view of the site the bot holds (the plant is still contested from there).
    const char letter = goal_ == BotGoal::Rotate ? ctx.plan.rotate_to : ctx.plan.hold_site[p.slot];
    const BotSite* site = ctx.ann.site(letter);
    Vec3 at;
    if (count < 2 || !site || !bot_find_cover(w, bot_feet(p), threats, count, site->center, &at)) return;
    cover_ = at;
    cover_until_ = w.tick() + kCoverHoldTicks;
    next_cover_tick_ = w.tick() + kCoverAgainTicks;
    const Vec3 eye_height = bot_eye(p) - bot_feet(p);
    cover_watch_ = first_corner(w.nav(), at, bot_feet(*w.player(static_cast<u32>(nearest)))) + eye_height;
    goal_pos_ = at;
    walk_to_ = at;
    have_path_ = false;
}

// The last enemies alive: go where the team last knew one to be.
bool SunderBot::decide_hunt(const BotContext& ctx, const PlayerComponent& p) {
    const GameWorld& w = ctx.world;
    const u8 enemy_team = team_opponent(p.team);
    if (alive_count(w, enemy_team) > 1 || alive_count(w, p.team) < 2) return false;
    u32 best_tick = 0;
    Vec3 best;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        const EnemyInfo& e = ctx.know.enemy[o];
        if (!q || !q->alive || q->team != enemy_team || e.tick == 0 || e.tick < best_tick) continue;
        best_tick = e.tick;
        best = e.pos;
    }
    if (best_tick == 0 || w.tick() - best_tick > 64 * 20) return false;
    set_goal(BotGoal::Hunt, best);
    watch_ = best;
    return true;
}

// ---- Utilities -----------------------------------------------------------------------------------

// Starts a throw when the rules call for one (bot_utility.h) and runs it. True while throwing
// (the bot stands still and keeps the utility in hand).
bool SunderBot::throw_utility(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (!thrower_.active() && w.tick() >= next_throw_tick_ && goal_ != BotGoal::Plant && goal_ != BotGoal::Seal) {
        next_throw_tick_ = w.tick() + kThrowCheckTicks;
        BotThrowRequest request;
        if (bot_choose_throw(ctx, p, difficulty_, goal_, goal_pos_, &request)) {
            thrower_.start(request, w.tick());
            out->claim = request.kind;
            out->claim_at = request.target;
            next_throw_tick_ = w.tick() + kThrowAgainTicks;
        }
    }
    const bool throwing = thrower_.run(ctx, p, yaw_, pitch_, &want_yaw_, &want_pitch_, out);
    if (thrower_.released()) {
        grim::log_info("bots: %s (%s) throws %s", p.name.c_str(), bot_difficulty_name(difficulty_),
                       utility_kind_name(thrower_.last_kind()));
        log_use(ctx, p, thrower_.last_item(), false);
    }
    return throwing;
}

// Starts an alternate cast or an item wall when the rules call for one (bot_arsenal.h) and runs
// it. True while casting (the bot stands, the view on the point).
bool SunderBot::cast_alt(const BotContext& ctx, const PlayerComponent& p, bool fighting, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (!alt_.active() && !thrower_.active() && !barrier_.active() && w.tick() >= next_alt_tick_ &&
        goal_ != BotGoal::Plant) {
        next_alt_tick_ = w.tick() + kAltCheckTicks;
        BotAltRequest request;
        // The carrier's own wall goes up on the way onto its plant spot (choose_item_wall).
        if (bot_choose_alt(ctx, p, goal_, fighting, target_, last_alt_tick_, &request)) {
            alt_.start(request, w.tick());
            last_alt_tick_ = w.tick();
        }
    }
    if (!alt_.active() && goal_ == BotGoal::Plant && !fighting && w.tick() >= next_alt_tick_) {
        next_alt_tick_ = w.tick() + kAltCheckTicks;
        BotAltRequest request;
        if (bot_choose_alt(ctx, p, goal_, false, -1, last_alt_tick_, &request) &&
            request.kind == BotAltKind::ItemWall) {
            alt_.start(request, w.tick());
            last_alt_tick_ = w.tick();
        }
    }
    const bool casting = alt_.run(ctx, p, yaw_, pitch_, &want_yaw_, &want_pitch_, out);
    if (alt_.released()) log_use(ctx, p, alt_.request().item, alt_.request().cast == 1);
    return casting;
}

// Logs an item's use for the headless matches (tools/ci/bot_matches.py: purchases and uses per
// item): every alternate cast, every utility thrown or raised, and the first cast of a focus or
// wand in a round.
void SunderBot::log_use(const BotContext& ctx, const PlayerComponent& p, u16 item, bool alt) {
    const GameWorld& w = ctx.world;
    if (item >= w.items().count()) return;
    const bool once = !alt && w.items().at(item).slot != ItemSlot::Utility;
    if (once) {
        const u64 bit = item < 64 ? (1ull << item) : 0ull;
        if (used_items_ & bit) return;
        used_items_ |= bit;
    }
    grim::log_info("bots: %s (%s) uses %s%s", p.name.c_str(), bot_difficulty_name(difficulty_),
                   w.items().at(item).name.c_str(), alt ? " alt" : "");
}

// ---- Archetypes and signatures -----------------------------------------------------------------------

// While picks are open: the archetype the bot's role calls for (bot_signature.h), a few ticks apart.
void SunderBot::pick_archetype(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (w.tick() < next_pick_tick_) return;
    next_pick_tick_ = w.tick() + kPickCheckTicks;
    const u16 arg = bot_archetype_pick(ctx, p, slot);
    if (arg == 0) return;
    out->action = PlayerAction::Archetype;
    out->action_arg = arg;
}

// Starts a Barrier when the rules call for one and runs its cast. True while casting (the bot
// stands still, the view on the floor point).
bool SunderBot::raise_barrier(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (!barrier_.active() && !thrower_.active() && w.tick() >= next_barrier_tick_ && goal_ != BotGoal::Plant &&
        goal_ != BotGoal::Seal) {
        next_barrier_tick_ = w.tick() + kThrowCheckTicks;
        Vec3 at;
        if (bot_choose_barrier(ctx, p, goal_, goal_pos_, &at)) {
            barrier_.start(at, w.tick());
            next_barrier_tick_ = w.tick() + kThrowAgainTicks;
        }
    }
    const bool raising = barrier_.run(ctx, p, yaw_, pitch_, &want_yaw_, &want_pitch_, out);
    if (barrier_.released()) {
        ++stats_.barriers;
        grim::log_info("bots: %s (%s) raises the barrier", p.name.c_str(), bot_difficulty_name(difficulty_));
    }
    return raising;
}

// The Hex Mark on the enemy the bot has just started fighting: one press once the view is on it
// (the bolt flies at the press), released the next tick. True on the press.
bool SunderBot::hex_mark(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (spell_held_) {
        spell_held_ = false;
        return false;
    }
    const PlayerComponent* q = w.player(static_cast<u32>(target_));
    if (!q || hex_target_ == target_ || !bot_hex_mark_wanted(ctx, p, static_cast<u32>(target_))) return false;
    if (!on_target(w, p, *q)) return false;
    out->cmd.buttons |= kButtonSpell;
    spell_held_ = true;
    hex_target_ = target_;
    ++stats_.hex_marks;
    grim::log_info("bots: %s (%s) throws the hex_mark", p.name.c_str(), bot_difficulty_name(difficulty_));
    return true;
}

// ---- Buying --------------------------------------------------------------------------------------

// One purchase per call, a few ticks apart: the team's economy picks the list.
void SunderBot::buy(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (w.tick() < next_buy_tick_ || buy_step_ >= kBuySteps) return;
    next_buy_tick_ = w.tick() + 4 + (slot % 4);
    const BotBuyList& lists = ctx.defs.buy(p.team);
    const ItemTable& items = w.items();
    const auto affordable = [&](u16 id, u32 keep) {
        const ItemDef& d = items.at(id);
        return d.cost + keep <= p.gold && (d.sides & (p.team == kTeamWardens ? kItemSideWardens : kItemSideCovenant));
    };
    // A list is read from a place that depends on the slot and the round, so a team buys a mix of
    // foci (arsenal-v2 6: no focus is more than about a third of the purchases).
    const u32 start = slot + ctx.world.sunder().round_number;
    const auto pick = [&](const BotItemList& list, u32 keep) -> i32 {
        for (u32 k = 0; k < list.count; ++k) {
            const u16 id = list.ids[(k + start) % list.count];
            if (!owns(p, id) && affordable(id, keep)) return id;
        }
        return -1;
    };
    i32 item = -1;
    const BotEconomy eco = ctx.plan.economy;
    const bool has_primary = inventory_with(w, p, ItemSlot::Primary) >= 0;
    switch (buy_step_++) {
        case 0:  // primary
            if (has_primary || eco == BotEconomy::Eco || eco == BotEconomy::Pistol) break;
            item = pick(eco == BotEconomy::Full ? lists.primary : lists.force, eco == BotEconomy::Full ? 650u : 0u);
            if (item < 0 && eco == BotEconomy::Full) item = pick(lists.force, 0);
            break;
        case 1:  // armour
            if (eco == BotEconomy::Eco || (p.has_hood && p.ward > 0.0f)) break;
            item = pick(lists.armour, 0);
            break;
        case 2:  // a Sigil for a Warden with gold to spare
            if (eco == BotEconomy::Full) item = pick(lists.sigil, 1000);
            break;
        default:  // utilities with what is left (M6): those its level throws, from a slot's place in the list
            if (eco == BotEconomy::Full || eco == BotEconomy::Force)
                item = pick_utility(ctx, lists.utility, p, slot, difficulty_);
            break;
    }
    if (item < 0) return;
    out->action = PlayerAction::Buy;
    out->action_arg = static_cast<u16>(item + 1);
    ++stats_.buys;
    grim::log_info("bots: %s (%s) buys %s", p.name.c_str(), bot_difficulty_name(difficulty_),
                   items.at(static_cast<u32>(item)).name.c_str());
}

// ---- Movement ------------------------------------------------------------------------------------

void SunderBot::move(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    if (step_aside(ctx, p, out)) {
        track_stuck(ctx.world, p, false, out);
        return;
    }
    const Vec3 feet = bot_feet(p);
    const bool precise =
        goal_ == BotGoal::Plant || goal_ == BotGoal::Seal || goal_ == BotGoal::Pickup || covering(ctx.world.tick());
    const f32 dist = grim::length2d(goal_pos_ - feet);
    const bool crowded = !precise && dist < kAreaReach * 2.5f && stuck_ticks_ >= kCrowdedTicks;
    // A pickup is only done by touching the item: walk onto it.
    const f32 reach = goal_ == BotGoal::Pickup ? 0.0f : (precise ? kGoalReach : kAreaReach);
    const bool at_goal = dist < reach || crowded;
    const bool frozen = (p.mode_flags & (kModeFrozen | kModeRooted)) != 0;
    const bool wants_move = goal_ != BotGoal::Idle && goal_ != BotGoal::Buy && !at_goal && !frozen;
    Vec3 dir;
    if (wants_move) follow_path(ctx, p, &dir);
    // A timed gate ahead that is not open yet, the way blocked (the gate or teammates queueing at
    // it), or an Arcane Barrier across the way (the navmesh does not know it; it dissolves within its
    // duration): wait without counting as stuck or asking teammates to step aside (they cannot).
    if (wants_move && handle_wall(ctx, p, dir, out)) {
        track_stuck(ctx.world, p, false, out);
        return;
    }
    const bool waiting =
        wants_move && ((timed_gate_ahead(ctx.world, p.pm.origin, dir) && sweep_ahead(ctx.world, p).tr.hit()) ||
                       barrier_ahead(ctx.world, p));
    track_stuck(ctx.world, p, wants_move && !waiting, out);
    if (waiting) {
        if (!engaged_) {
            want_yaw_ = yaw_between(Vec3(), dir);
            want_pitch_ = 0.0f;
        }
        return;
    }
    if (wants_move && (dir.x != 0.0f || dir.y != 0.0f)) {
        const f32 move_yaw = yaw_between(Vec3(), dir);
        if (!engaged_) {
            // Look where it goes, a little ahead; on the last stretch look at what it will watch.
            const bool near_goal = grim::length2d(goal_pos_ - feet) < 256.0f && look_valid_;
            if (near_goal) {
                look_at(bot_eye(p), watch_);
            } else {
                want_yaw_ = move_yaw;
                want_pitch_ = 0.0f;
            }
        }
        run_along(dir, yaw_, &out->cmd);
        // Unsticking (track_stuck): the sidestep goes on top of the run (it was overwritten here,
        // and a bot pressed straight into a door trim the navmesh does not know for 10 s).
        if (out->cmd.tick < unstick_until_) out->cmd.side = static_cast<i8>(unstick_side_ * 127);
        if (sneaks(ctx, p)) out->cmd.buttons |= kButtonWalk;
        return;
    }
    if (!engaged_ && (goal_ == BotGoal::Hold || goal_ == BotGoal::Guard || goal_ == BotGoal::Stage ||
                      goal_ == BotGoal::Hunt || goal_ == BotGoal::Execute)) {
        look_at(bot_eye(p), watch_);
    }
    look_valid_ = true;
}

// What a bot does about a barrier across its way (arsenal-v2 6; a bot ran into an enemy wall that
// sealed a corridor and stood there): it breaks an enemy's wall it can break (little health left,
// or weak to the bot's held item), else it takes the way round when it is not much longer, else it
// waits for the wall to fall a little way back from it. It never pushes against it.
enum WallPlan : u8 { kWallNone = 0, kWallBreak, kWallDetour, kWallWait };

// Whether the held item breaks barrier `bc` well before it falls by itself: its health over the
// item's damage a second (more for a school it is weak to; a wand breaks an Ice Wall that is half
// gone, a fire focus a fresh one).
bool SunderBot::can_break(const BotContext& ctx, const PlayerComponent& p, const BarrierComponent& bc) const {
    const GameWorld& w = ctx.world;
    if (!ctx.spells || p.held_index >= p.inventory_count || bc.end_tick <= w.tick()) return false;
    const ItemSpellDef* held = ctx.spells->item(p.inventory[p.held_index]);
    const CastDef* def = primary_cast(ctx, p);
    if (!held || !def || !(def->damage > 0.0f)) return false;
    const bool weak =
        bc.weak_type != 0 && static_cast<u32>(spell_school_damage_type(held->school)) + 1u == bc.weak_type;
    const f32 dps = def->damage * (weak ? bc.weak_mult : 1.0f) / grim::max(def->interval, kWallCastGap);
    const f32 left = static_cast<f32>(bc.end_tick - w.tick()) * grim::kTickSecondsF;
    return bc.health / dps <= left * kWallBreakShare;
}

bool SunderBot::handle_wall(const BotContext& ctx, const PlayerComponent& p, Vec3 dir, BotOutput* out) {
    const GameWorld& w = ctx.world;
    const Vec3 feet = bot_feet(p);
    const Vec3 ahead = corner_ < corner_count_ ? corners_[corner_] : walk_to_;
    EntityHandle b = bot_barrier_across(w, feet, ahead, kWallReach);
    if (!b && grim::length2d(dir) > 0.0f)
        b = bot_barrier_across(w, feet, feet + dir * (kWallReach / grim::length2d(dir)), kWallReach);
    if (!b) {
        wall_ = EntityHandle();
        return false;
    }
    const BarrierComponent& bc = *w.barriers().get(b.index());
    const EntityCore& e = *w.entity(b);
    // A low wall that can be stood on (the Stone Bulwark, 40 u): a crouch-jump goes over it, unless
    // Grounded (headless match: a lone Warden waited 25 s behind one while the Rift erupted).
    if (bc.walkable && bc.half.z * 2.0f <= kWallJumpable &&
        !status_active(p.status_end_tick, kStatusGrounded, w.tick())) {
        wall_ = EntityHandle();
        const f32 gx = grim::max(std::fabs(feet.x - bc.base.x) - bc.half.x, 0.0f);
        const f32 gy = grim::max(std::fabs(feet.y - bc.base.y) - bc.half.y, 0.0f);
        const bool on_top = feet.z > bc.base.z + bc.half.z;  // standing on it (or over it): walk on
        if (!on_top && gx * gx + gy * gy < kWallJumpFrom * kWallJumpFrom) {
            if (pmove_on_ground(p.pm)) out->cmd.buttons |= kButtonJump;
            else out->cmd.buttons |= kButtonDuck;
        }
        return false;
    }
    if (b != wall_) {
        wall_ = b;
        wall_since_ = w.tick();
        const bool enemy = e.team != p.team;
        f32 length = 0.0f;
        const f32 direct = w.nav().path_length(feet, walk_to_);
        if (enemy && can_break(ctx, p, bc)) {
            wall_plan_ = kWallBreak;
        } else if (bot_find_detour_clear(w.nav(), feet, walk_to_, bc.base, grim::max(bc.half.x, bc.half.y) + 40.0f,
                                         &detour_, &length) &&
                   direct > 0.0f && length <= direct * kWallDetourStretch + kWallDetourSlack) {
            detour_goal_ = walk_to_;
            detour_until_ = w.tick() + kDetourTicks;
            have_path_ = false;
            wall_plan_ = kWallDetour;
        } else {
            wall_plan_ = kWallWait;
        }
    }
    if (wall_plan_ == kWallDetour) return false;
    if (wall_plan_ == kWallBreak && w.tick() - wall_since_ > kWallBreakTicks) wall_plan_ = kWallWait;
    const Vec3 middle = bc.base + Vec3(0.0f, 0.0f, bc.half.z);
    if (!engaged_) look_at(bot_eye(p), middle);
    const f32 gx = grim::max(std::fabs(feet.x - bc.base.x) - bc.half.x, 0.0f);
    const f32 gy = grim::max(std::fabs(feet.y - bc.base.y) - bc.half.y, 0.0f);
    const f32 gap = grim::det_sqrt(gx * gx + gy * gy);
    // Close enough first (from further back the casts hit the door frame the wall stands in, and a
    // waiting bot would stand far back in the corridor), then stand still (no accuracy on the move).
    const f32 near = wall_plan_ == kWallBreak ? kWallBreakNear : kWallWaitNear;
    if (gap > near && grim::length2d(dir) > 0.0f) {
        run_along(dir, yaw_, &out->cmd);
        return true;
    }
    if (wall_plan_ == kWallBreak) {
        if (!engaged_) cast(ctx, p, middle, aimed_at(p, middle), out);
        return true;
    }
    // Wait a little way back from it, out of the way of teammates coming through.
    Vec3 back = feet - Vec3(bc.base.x, bc.base.y, feet.z);
    back.z = 0.0f;
    if (gap < kWallWaitBack && grim::length(back) > 1.0f) run_along(back, yaw_, &out->cmd);
    return true;
}

// A teammate stuck behind this bot asked it to step aside: for a second it
// walks across the teammate's way (its right first, then left, then away),
// unless it is planting or Sealing at the spot.
bool SunderBot::step_aside(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (w.tick() >= ctx.yield.until) return false;
    const bool at_spot =
        (goal_ == BotGoal::Plant || goal_ == BotGoal::Seal) && grim::length2d(goal_pos_ - bot_feet(p)) < kGoalReach;
    if (at_spot || (p.mode_flags & (kModeFrozen | kModeRooted)) != 0) return false;
    Vec3 away = p.pm.origin - ctx.yield.from;
    away.z = 0.0f;
    const f32 len = grim::length(away);
    if (len < 1.0f) return false;
    away = away * (1.0f / len);
    // Only walls count: the teammate that asked is right next to this bot.
    const Vec3 lift(0.0f, 0.0f, 18.0f);
    const auto clear = [&](Vec3 d) {
        return !w.collision()
                    .trace(p.pm.origin + lift, p.pm.origin + lift + d * 48.0f, pmove_hull_mins(p.pm),
                           pmove_hull_maxs(p.pm), grim::gbsp::kMaskPlayerSolid)
                    .hit();
    };
    // The way out is chosen once per request (a bot on the edge of a wall's
    // reach must not flip between sides).
    if (yield_seen_ != ctx.yield.until) {
        yield_seen_ = ctx.yield.until;
        const Vec3 right(away.y, -away.x, 0.0f);
        const Vec3 left(-away.y, away.x, 0.0f);
        yield_dir_ = away;
        if (clear(right)) {
            yield_dir_ = right;
        } else if (clear(left)) {
            yield_dir_ = left;
        }
    }
    run_along(yield_dir_, yaw_, &out->cmd);
    have_path_ = false;
    return true;
}

// Steers along the navmesh path to walk_to_, or to a detour's point first (re-planned when the
// target moves, every 2 s, and when the corners run out). `move_dir` is the 2D direction.
void SunderBot::follow_path(const BotContext& ctx, const PlayerComponent& p, Vec3* move_dir) {
    const GameWorld& w = ctx.world;
    const Vec3 feet = bot_feet(p);
    const Vec3 target = path_target(w.tick(), feet);
    const bool stale = !have_path_ || grim::length(target - path_goal_) > kRepathMove ||
                       w.tick() - path_tick_ > kRepathTicks || corner_ >= corner_count_;
    if (stale) {
        const grim::NavPath path = w.nav().find_path(feet, target, grim::Span<Vec3>(corners_, kMaxCorners));
        corner_count_ = path.count;
        corner_ = corner_count_ > 1 ? 1 : 0;
        // Stuck for two seconds short of a corner it cannot reach (a fence post or a door jamb the
        // path hugs): aim past it at the one after (headless match, Mirewood seed 1004).
        if (stuck_ticks_ >= 2 * kStuckWindow && corner_count_ > 2 && grim::length2d(corners_[1] - feet) < kCornerSkip) {
            corner_ = 2;
        }
        path_goal_ = target;
        path_tick_ = w.tick();
        have_path_ = corner_count_ > 0;
    }
    if (!have_path_) {
        *move_dir = target - feet;  // off the mesh: straight at it
        move_dir->z = 0.0f;
        return;
    }
    while (corner_ + 1 < corner_count_) {
        const f32 d = grim::length2d(corners_[corner_] - feet);
        if (d >= kCornerSkip || (d >= kCornerReach && !hull_clear(w, p, corners_[corner_ + 1]))) break;
        ++corner_;
    }
    *move_dir = bot_slide_along_walls(w, p, wobble(w.tick(), corners_[corner_] - feet));
    move_dir->z = 0.0f;
    avoid_characters(w, p, move_dir);
}

// Where the path leads: walk_to_, or the point of a detour around a character first, until the
// bot is there, walk_to_ has moved or the detour's time is up.
Vec3 SunderBot::path_target(u32 tick, Vec3 feet) {
    if (tick >= detour_until_) return walk_to_;
    const bool there = grim::length2d(detour_ - feet) < kDetourReach && std::fabs(detour_.z - feet.z) < kViaHeight;
    if (there || grim::length(walk_to_ - detour_goal_) > kRepathMove) {
        detour_until_ = 0;
        return walk_to_;
    }
    return detour_;
}

// A character that is not a player stands in the way and the bot has not moved for a second (a
// Skeleton guarding a gap: it does not step aside, and steering past it found no room): the
// bot takes the way around it, when the navmesh has one.
void SunderBot::start_detour(const GameWorld& w, const PlayerComponent& p, EntityHandle blocker) {
    const EntityCore* e = w.entity(blocker);
    if (!e || !bot_find_detour(w.nav(), bot_feet(p), walk_to_, e->origin, &detour_)) return;
    detour_goal_ = walk_to_;
    detour_until_ = w.tick() + kDetourTicks;
}

// Local avoidance: a character (teammate, dummy) within 48 units along the
// way: steer to a side that is clear. Everyone keeps right first, so two
// bots meeting head-on pass each other instead of mirroring.
void SunderBot::avoid_characters(const GameWorld& w, const PlayerComponent& p, Vec3* dir) {
    const f32 len = grim::length2d(*dir);
    if (len < 1.0f) return;
    const Vec3 fwd = *dir * (1.0f / len);
    const Vec3 lift(0.0f, 0.0f, 18.0f);  // steps are not walls
    const auto sweep = [&](Vec3 d) {
        return w.trace_hull(p.pm.origin + lift, p.pm.origin + lift + d * 48.0f, pmove_hull_mins(p.pm),
                            pmove_hull_maxs(p.pm), w.player_handle(p.slot), grim::gbsp::kMaskPlayerSolid);
    };
    if (!sweep(fwd).hit_character) return;
    // A side is usable when nothing at all (character or wall) is in the way.
    const auto blocked = [&](Vec3 d) {
        const WorldTrace tr = sweep(d);
        return tr.hit_character || tr.tr.hit();
    };
    // 60 degrees each way, then square to the way (a bot pressed against
    // something slides along it).
    const f32 c = 0.5f;
    const f32 sn = 0.866f;
    const Vec3 candidates[4] = {
        Vec3(fwd.x * c + fwd.y * sn, -fwd.x * sn + fwd.y * c, 0.0f),  // right
        Vec3(fwd.x * c - fwd.y * sn, fwd.x * sn + fwd.y * c, 0.0f),   // left
        Vec3(fwd.y, -fwd.x, 0.0f),                                    // square right
        Vec3(-fwd.y, fwd.x, 0.0f),                                    // square left
    };
    // Keep the side chosen a moment ago while it stays clear: a bot whose
    // position jitters across a wall's reach must not flip every tick.
    const u32 tick = w.tick();
    if (tick < avoid_until_ && avoid_choice_ < 4 && !blocked(candidates[avoid_choice_])) {
        *dir = candidates[avoid_choice_] * len;
        return;
    }
    for (u8 i = 0; i < 4; ++i) {
        if (!blocked(candidates[i])) {
            avoid_choice_ = i;
            avoid_until_ = tick + kAvoidKeepTicks;
            *dir = candidates[i] * len;
            return;
        }
    }
}

// A little randomness in a walk: the way to the next corner turned by a drift of up to
// kWalkWobble degrees that eases toward a new value every 0.5-1.25 s; none near the corner,
// so doorways and corners are taken as planned.
Vec3 SunderBot::wobble(u32 tick, Vec3 dir) {
    if (tick >= wobble_next_tick_) {
        grim::Rng rng = grim::rng_stream(seed_, tick, 17);
        wobble_next_tick_ = tick + 32 + rng.next_below(48);
        wobble_goal_ = rng.range_f32(-kWalkWobble, kWalkWobble);
    }
    wobble_ += (wobble_goal_ - wobble_) * 0.05f;
    const f32 len = grim::length2d(dir);
    const f32 scale = grim::clamp((len - kWobbleNear) / kWobbleNear, 0.0f, 1.0f);
    const f32 a = wobble_ * scale * kDeg2Rad;
    const f32 c = grim::det_cos(a);
    const f32 sn = grim::det_sin(a);
    return Vec3(dir.x * c - dir.y * sn, dir.x * sn + dir.y * c, 0.0f);
}

// What is in the way of a bot: a hull sweep 48 units toward its next corner.
WorldTrace SunderBot::sweep_ahead(const GameWorld& w, const PlayerComponent& p) const {
    Vec3 dir = (corner_ < corner_count_ ? corners_[corner_] : walk_to_) - bot_feet(p);
    dir.z = 0.0f;
    const f32 len = grim::length(dir);
    const Vec3 end = p.pm.origin + (len > 0.0f ? dir * (48.0f / len) : Vec3());
    return w.trace_hull(p.pm.origin, end, pmove_hull_mins(p.pm), pmove_hull_maxs(p.pm), w.player_handle(p.slot),
                        grim::gbsp::kMaskPlayerSolid);
}

// An Arcane Barrier in the way of a bot that is barely moving (a hull sweep toward its next corner).
bool SunderBot::barrier_ahead(const GameWorld& w, const PlayerComponent& p) const {
    if (grim::length2d(p.pm.velocity) >= kBarrierCheckSpeed || w.barriers().size() == 0) return false;
    const WorldTrace tr = sweep_ahead(w, p);
    const BarrierComponent* b = tr.entity ? w.barriers().get(tr.entity.index()) : nullptr;
    // A low walkable wall is jumped (handle_wall), not waited for.
    return b && !(b->walkable && b->half.z * 2.0f <= kWallJumpable &&
                  !status_active(p.status_end_tick, kStatusGrounded, w.tick()));
}

// Whether another live player's hull overlaps this bot's; `away` is the 2D
// direction out of the first one found.
bool SunderBot::overlapped_by(const GameWorld& w, const PlayerComponent& p, Vec3* away) const {
    const Vec3 lo = p.pm.origin + pmove_hull_mins(p.pm);
    const Vec3 hi = p.pm.origin + pmove_hull_maxs(p.pm);
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* q = w.player(s);
        if (!q || !q->alive || s == p.slot) continue;
        const Vec3 qlo = q->pm.origin + pmove_hull_mins(q->pm);
        const Vec3 qhi = q->pm.origin + pmove_hull_maxs(q->pm);
        if (lo.x >= qhi.x || qlo.x >= hi.x || lo.y >= qhi.y || qlo.y >= hi.y || lo.z >= qhi.z || qlo.z >= hi.z) {
            continue;
        }
        *away = p.pm.origin - q->pm.origin;
        away->z = 0.0f;
        if (grim::length2d(*away) < 0.01f) *away = Vec3(s < p.slot ? 1.0f : -1.0f, 0.0f, 0.0f);
        return true;
    }
    return false;
}

// Reports a bot stuck for 10 s once (headless match checks), naming what is in the way.
void SunderBot::report_stuck(const GameWorld& w, const PlayerComponent& p, u32 tick) const {
    const WorldTrace tr = sweep_ahead(w, p);
    const i32 other = w.player_slot(tr.entity);
    char what[96];
    const EntityCore* hit = w.entity(tr.entity);
    if (other >= 0) {
        grim::str_format(what, sizeof(what), "player %s", w.player(static_cast<u32>(other))->name.c_str());
    } else if (hit && hit->type != EntityType::World) {
        // A character that is not a player (a Skeleton), a Barrier, a door: name what it is.
        grim::str_format(what, sizeof(what), "a %s of team %u at (%.0f %.0f %.0f)", entity_type_name(hit->type),
                         hit->team, static_cast<double>(hit->origin.x), static_cast<double>(hit->origin.y),
                         static_cast<double>(hit->origin.z));
    } else if (tr.tr.hit()) {
        grim::str_format(what, sizeof(what), "brush %d of model %d", tr.tr.brush, tr.tr.model);
    } else {
        grim::str_format(what, sizeof(what), "nothing in the next 48 u");
    }
    grim::log_warn("bots: %s stuck for 10 s at (%.0f %.0f %.0f), goal %s (%.0f %.0f %.0f), blocked by %s, tick %u",
                   p.name.c_str(), static_cast<double>(p.pm.origin.x), static_cast<double>(p.pm.origin.y),
                   static_cast<double>(p.pm.origin.z), bot_goal_name(goal_), static_cast<double>(goal_pos_.x),
                   static_cast<double>(goal_pos_.y), static_cast<double>(goal_pos_.z), what, tick);
}

void SunderBot::track_stuck(const GameWorld& w, const PlayerComponent& p, bool wants_move, BotOutput* out) {
    const u32 tick = out->cmd.tick;
    if (!wants_move) {
        stuck_ticks_ = 0;
        window_tick_ = tick;
        window_pos_ = p.pm.origin;
        return;
    }
    if (tick - window_tick_ >= kStuckWindow) {
        const bool moved = grim::length(p.pm.origin - window_pos_) > kStuckDistance;
        stuck_ticks_ = moved ? 0 : stuck_ticks_ + (tick - window_tick_);
        window_tick_ = tick;
        window_pos_ = p.pm.origin;
        if (stuck_ticks_ > stats_.max_stuck_ticks) stats_.max_stuck_ticks = stuck_ticks_;
        if (stuck_ticks_ >= kStuckReportTicks && stuck_ticks_ - kStuckWindow < kStuckReportTicks) {
            ++stats_.stuck_reports;
            report_stuck(w, p, tick);
        }
        if (!moved) {
            unstick_until_ = tick + 48;
            unstick_side_ = static_cast<i8>(-unstick_side_);
            have_path_ = false;
            // Behind a teammate: ask it to step aside (the director passes it on).
            const WorldTrace tr = sweep_ahead(w, p);
            const i32 other = w.player_slot(tr.entity);
            const PlayerComponent* q = other >= 0 ? w.player(static_cast<u32>(other)) : nullptr;
            if (q && q->team == p.team) out->blocked_by = static_cast<i8>(other);
            if (tr.hit_character && other < 0) start_detour(w, p, tr.entity);
            // Held by the world for three seconds (a fence post or a lip the path hugs): the way
            // round the spot just ahead, when the navmesh has one.
            if (!tr.hit_character && stuck_ticks_ >= 3 * kStuckWindow && tick >= detour_until_) {
                const Vec3 ahead = corner_ < corner_count_ ? corners_[corner_] : walk_to_;
                Vec3 d = ahead - bot_feet(p);
                d.z = 0.0f;
                const f32 len = grim::length(d);
                const Vec3 spot = bot_feet(p) + (len > 1.0f ? d * (32.0f / len) : Vec3());
                if (bot_find_detour(w.nav(), bot_feet(p), walk_to_, spot, &detour_)) {
                    detour_goal_ = walk_to_;
                    detour_until_ = tick + kDetourTicks;
                }
            }
        }
    }
    if (tick < unstick_until_) {
        Vec3 away;
        if (overlapped_by(w, p, &away)) {
            // Hulls that interpenetrate only separate by moving apart (pmove treats
            // a move that stays inside another hull as solid).
            run_along(away, yaw_, &out->cmd);
            return;
        }
        // Grounded (a Rime field, a Snare Glyph): the jump does nothing, so it only strafes.
        if ((tick & 16u) != 0 && !status_active(p.status_end_tick, kStatusGrounded, tick)) {
            out->cmd.buttons |= kButtonJump;
        }
        out->cmd.side = static_cast<i8>(unstick_side_ * 127);
    }
}

// ---- Fighting -------------------------------------------------------------------------------------

// The closest enemy this bot sees now; a new one restarts the reaction clock
// and draws a fresh aim error.
void SunderBot::choose_target(const BotContext& ctx, const PlayerComponent& p) {
    const GameWorld& w = ctx.world;
    i32 best = -1;
    f32 best_d = kMaxEngageRange;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        if (!ctx.sight.visible[o]) continue;
        const PlayerComponent* q = w.player(o);
        if (!q || !q->alive || q->team == p.team) continue;
        const f32 d = grim::length(q->pm.origin - p.pm.origin);
        if (d < best_d) {
            best_d = d;
            best = static_cast<i32>(o);
        }
    }
    if (best == target_) return;
    target_ = best;
    if (best < 0) return;
    const BotSkill& skill = ctx.defs.skill(difficulty_);
    grim::Rng rng = grim::rng_stream(seed_, w.tick(), static_cast<u64>(best) + 7);
    // Human reactions vary, with a longer tail on the slow side.
    const f32 reaction = skill.reaction * rng.range_f32(0.85f, 1.35f);
    const u32 seen = ctx.sight.first_seen[best];
    notice_tick_ = seen + seconds_to_ticks(reaction * 0.5f);
    ready_tick_ = seen + seconds_to_ticks(reaction);
    track_slot_ = -1;
    const f32 a = rng.range_f32(0.0f, grim::kTwoPi);
    const f32 r = skill.aim_error * rng.range_f32(0.5f, 1.0f);
    err_yaw_ = grim::det_cos(a) * r;
    err_pitch_ = grim::det_sin(a) * r * 0.6f;
    // Overshoot: the flick carries past the target by a share of its size.
    const PlayerComponent* q = w.player(static_cast<u32>(best));
    const f32 flick = wrap180(yaw_between(bot_eye(p), q->pm.origin) - yaw_);
    err_yaw_ += flick * skill.overshoot * 0.25f;
    aim_head_ = rng.next_f32() < skill.head_chance;
    stop_to_cast_ = rng.next_f32() < skill.stop_chance;
}

void SunderBot::fight(const BotContext& ctx, const PlayerComponent& p, u32 slot, BotOutput* out) {
    const GameWorld& w = ctx.world;
    const PlayerComponent* q = w.player(static_cast<u32>(target_));
    if (!q) return;
    // Aim point: head or chest, or the part of the target that shows over its cover (bot_aim_point), as
    // the aim tracks it (lagging a moving target), led for slow projectiles.
    const Vec3 point = bot_aim_point(w, p, static_cast<u32>(target_), aim_head_);
    track(ctx.defs.skill(difficulty_), *q, point);
    Vec3 aim_at = track_pos_;
    const CastDef* cast_def = primary_cast(ctx, p);
    if (cast_def && cast_def->delivery == CastDelivery::Projectile && cast_def->speed > 1.0f) {
        const f32 t = grim::length(aim_at - bot_eye(p)) / cast_def->speed;
        aim_at += track_vel_ * t;
    }
    look_at(bot_eye(p), aim_at);
    want_yaw_ += err_yaw_;
    want_pitch_ += err_pitch_;
    // Falling back to cover (take_cover): back off along the path, casting on the way. With only a
    // melee item left, close in (stood off out of reach, two bots waited out the round).
    const bool ready = w.tick() >= ready_tick_;
    const bool melee = cast_def && cast_def->delivery == CastDelivery::Melee;
    // A channel (a stream, a beam) that does not reach the target closes in (arsenal-v2 6).
    const bool close_in = cast_def && cast_def->channel && cast_def->range > 0.0f &&
                          grim::length(q->pm.origin - bot_eye(p)) > cast_def->range * kStreamClose;
    if ((melee && grim::length(q->pm.origin - bot_eye(p)) > cast_def->range) || close_in) {
        // Straight at the target while the way is clear, else along the navmesh path to it (the same
        // match: two Wardens with daggers pushed against a tomb between them and the carrier).
        Vec3 dir;
        if (hull_clear(w, p, bot_feet(*q))) {
            const Vec3 to = q->pm.origin - p.pm.origin;
            dir = bot_slide_along_walls(w, p, Vec3(to.x, to.y, 0.0f));
        } else {
            walk_to_ = bot_feet(*q);
            follow_path(ctx, p, &dir);
        }
        run_along(dir, yaw_, &out->cmd);
    } else if (covering(w.tick()) && grim::length2d(cover_ - bot_feet(p)) >= kGoalReach) {
        Vec3 dir;
        follow_path(ctx, p, &dir);
        run_along(dir, yaw_, &out->cmd);
    } else if (!(ready && stop_to_cast_)) {
        // Strafe while not ready, or always for bots that do not stop to cast; a strafe's speed
        // varies and one in five stands still.
        if (w.tick() >= strafe_until_) {
            grim::Rng rng = grim::rng_stream(seed_, w.tick(), slot);
            strafe_until_ = w.tick() + 24 + rng.next_below(28);
            strafe_dir_ = rng.next_bool() ? 1 : -1;
            const bool still = rng.next_below(5) == 0;
            strafe_amount_ = still ? 0 : static_cast<i8>(70 + rng.next_below(58));
        }
        out->cmd.side = static_cast<i8>(strafe_dir_ * strafe_amount_);
    }
    step_aside(ctx, p, out);  // a teammate behind still gets past a fighting bot
    track_stuck(w, p, false, out);
    if (hex_mark(ctx, p, out)) return;
    cast(ctx, p, q->pm.origin, on_target(w, p, *q), out);
}

// With no enemy player in sight, an enemy minion in sight within kMinionRange (looked for at the
// sight rate); a new one starts the skill's reaction time. Not while saving, planting or Sealing.
// False when there is none.
bool SunderBot::choose_minion(const BotContext& ctx, const PlayerComponent& p) {
    const GameWorld& w = ctx.world;
    if (goal_ == BotGoal::Save || goal_ == BotGoal::Plant || goal_ == BotGoal::Seal) {
        minion_ = EntityHandle();
        return false;
    }
    if (w.tick() >= next_minion_tick_) {
        next_minion_tick_ = w.tick() + kMinionCheckTicks;
        const EntityHandle seen = visible_enemy_minion(w, p, pitch_, yaw_);
        if (seen && seen != minion_) {
            minion_ready_tick_ = w.tick() + seconds_to_ticks(ctx.defs.skill(difficulty_).reaction);
        }
        minion_ = seen;
    }
    return live_enemy_minion(w, minion_, p.team) != nullptr;
}

// Shoots the enemy minion in sight at the head (any headshot kills a Skeleton), standing, once its
// reaction time has passed (headless matches: a Warden stood 10 s behind a Covenant Skeleton that
// guarded the only doorway on its way; bots shot only players).
void SunderBot::fight_minion(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    const MinionComponent* m = live_enemy_minion(w, minion_, p.team);
    if (!m) return;
    const Vec3 head = spell_eye(m->pm);
    look_at(bot_eye(p), head);
    track_stuck(w, p, false, out);
    cast(ctx, p, m->pm.origin, w.tick() >= minion_ready_tick_ && aimed_at(p, m->pm.origin), out);
}

// A bot saving its life on a lost round runs on unless the enemy is close.
bool SunderBot::avoids_fight(const GameWorld& w, const PlayerComponent& p) const {
    if (goal_ != BotGoal::Save) return false;
    const PlayerComponent* q = w.player(static_cast<u32>(target_));
    return q && grim::length(q->pm.origin - p.pm.origin) > kSaveFightRange;
}

// The aim follows a filtered estimate of the target's aim point and velocity: a human's aim lags
// a moving target by about the skill's track_lag (a strafing target is hard to stay on).
void SunderBot::track(const BotSkill& skill, const PlayerComponent& q, Vec3 point) {
    if (track_slot_ != target_) {
        track_slot_ = target_;
        track_pos_ = point;
        track_vel_ = Vec3();
    }
    const f32 k = skill.track_lag > kTick ? kTick / skill.track_lag : 1.0f;
    track_pos_ += (point - track_pos_) * k;
    track_vel_ += (q.pm.velocity - track_vel_) * k;
}

// A bot that sees nobody turns toward the enemy it heard (or was hit by) a moment ago; else toward
// an enemy its team saw or heard close to it (bots.md 3). It pre-aims where that enemy would come
// out: the first corner of the walking path toward it, not the wall in between. True when it turned.
bool SunderBot::face_alert(const BotContext& ctx, const PlayerComponent& p) {
    const GameWorld& w = ctx.world;
    const Vec3 feet = bot_feet(p);
    const Vec3 eye_height = bot_eye(p) - feet;
    Vec3 heard;
    if (alert_live(ctx, p, kAlertTicks)) {
        heard = ctx.sight.alert.pos - eye_height;
    } else if (!known_enemy_near(ctx, p, feet, kCalloutRange, kCalloutTicks, &heard)) {
        aware_ = false;
        return false;
    }
    // Placing a sound (or a call) takes a reaction: the view turns once the skill's reaction time has
    // passed since the bot became aware of an enemy it does not see.
    if (!aware_) {
        aware_ = true;
        react_tick_ = w.tick() + seconds_to_ticks(ctx.defs.skill(difficulty_).reaction);
    }
    if (w.tick() < react_tick_) return false;
    look_at(bot_eye(p), pre_aim(w, feet, heard) + eye_height);
    return true;
}

// Where an enemy at `at` (feet) would come into view of a bot at `feet` (first_corner),
// re-planned when the enemy moved kPreAimMove or every kPreAimTicks.
Vec3 SunderBot::pre_aim(const GameWorld& w, Vec3 feet, Vec3 at) {
    if (w.tick() < pre_aim_tick_ && grim::length(at - pre_aim_for_) < kPreAimMove) return pre_aim_;
    pre_aim_tick_ = w.tick() + kPreAimTicks;
    pre_aim_for_ = at;
    pre_aim_ = first_corner(w.nav(), feet, at);
    return pre_aim_;
}

// Turns the view toward want_* (plus the wander, `sway` degrees) at the skill's turn rate; the
// aim error settles. The wander drifts to a new point every 0.25-0.6 s, so a bot's aim never
// rests exactly on a target and its idle view moves like a hand on a mouse.
void SunderBot::aim(const BotContext& ctx, f32 dt, f32 sway) {
    const BotSkill& skill = ctx.defs.skill(difficulty_);
    const u32 tick = ctx.world.tick();
    if (tick >= noise_next_tick_) {
        grim::Rng rng = grim::rng_stream(seed_, tick, 13);
        noise_next_tick_ = tick + 16 + rng.next_below(24);
        const f32 a = rng.range_f32(0.0f, grim::kTwoPi);  // one draw per statement (argument order)
        const f32 r = rng.range_f32(0.3f, 1.0f);
        noise_goal_yaw_ = grim::det_cos(a) * r;
        noise_goal_pitch_ = grim::det_sin(a) * r * 0.6f;
    }
    const f32 ease = grim::min(1.0f, dt / kNoiseEase);
    noise_yaw_ += (noise_goal_yaw_ - noise_yaw_) * ease;
    noise_pitch_ += (noise_goal_pitch_ - noise_pitch_) * ease;
    sway_yaw_ = noise_yaw_ * sway;
    // A fight or a sound turns the view at the skill's rate; looking around on the way, slower.
    const f32 rate = (engaged_ || alerted_ || clearing_) ? skill.turn_rate : skill.turn_rate * 0.6f;
    yaw_ = step_toward(yaw_, wrap180(want_yaw_ + sway_yaw_), rate * dt);
    const f32 pitch_to = want_pitch_ + noise_pitch_ * sway;
    pitch_ = grim::clamp(pitch_ + grim::clamp(pitch_to - pitch_, -rate * dt, rate * dt), -80.0f, 80.0f);
    const f32 settle = 1.0f - dt / kSettleSeconds * 0.7f;
    err_yaw_ *= settle;
    err_pitch_ *= settle;
}

// Whether the trigger may be pressed this tick. Every item casts once per press and a press before
// it can cast again is wasted, so the bot presses when the item is ready, at a human rate: at most
// every tap_interval (varied), and up to half a tap_interval late after an item slower than that.
bool SunderBot::trigger_ready(const BotSkill& skill, const CastDef& def, const PlayerComponent& p, u32 tick) {
    if (tick < next_press_tick_ || p.spell.next_cast_tick >= (tick + 1) * kSubTicks) return false;
    grim::Rng rng = grim::rng_stream(seed_, tick, 19);
    const f32 tap = skill.tap_interval * rng.range_f32(0.85f, 1.3f);
    const f32 refire = def.interval + skill.tap_interval * rng.range_f32(0.0f, 0.5f);
    next_press_tick_ = tick + seconds_to_ticks(grim::max(tap, refire));
    return true;
}

// Casts at a target standing at `at` when `aimed` (the reaction time has passed and the view is on
// it) and, for a melee item, in reach: a fresh press per cast.
void SunderBot::cast(const BotContext& ctx, const PlayerComponent& p, Vec3 at, bool aimed, BotOutput* out) {
    const GameWorld& w = ctx.world;
    const CastDef* def = primary_cast(ctx, p);
    if (!def || (p.mode_flags & kModeNoCast) != 0) {
        attack_held_ = false;
        return;
    }
    // An item that uses charges and has none left recharges (melee items have no resource: they
    // never run out, and a bot left with only its dagger swings it).
    const ItemSpellDef* sd = p.held_index < p.inventory_count ? ctx.spells->item(p.inventory[p.held_index]) : nullptr;
    if (sd && sd->resource.type != ResourceType::None && p.spell.charges[p.held_index] == 0) {
        if (p.spell.reserve[p.held_index] > 0) out->cmd.buttons |= kButtonRecharge;
        attack_held_ = false;
        return;
    }
    const f32 dist = grim::length(at - bot_eye(p));
    if (def->delivery == CastDelivery::Melee && dist > def->range + 32.0f) {
        attack_held_ = false;
        return;
    }
    if (!aimed) {
        attack_held_ = false;
        return;
    }
    // A channelled cast (a stream, a beam) is held while the bot is on target and in its reach;
    // letting go ends it.
    if (def->channel) {
        // A channel starts only on a new press. A trigger that was already down when the bot drew the
        // item, or was pressed before the item could cast, runs no channel however long it is held:
        // it is let go and pressed again.
        const u32 now = w.tick() * kSubTicks;
        const bool ready =
            attack_held_ ? sd && spell_channel_cast(*sd, p.spell, now) >= 0 : p.spell.next_cast_tick < now + kSubTicks;
        if (!ready || (def->range > 0.0f && dist > def->range)) {
            attack_held_ = false;
            return;
        }
        if (!attack_held_) ++stats_.casts;
        if (!attack_held_ && p.held_index < p.inventory_count) log_use(ctx, p, p.inventory[p.held_index], false);
        out->cmd.buttons |= kButtonCast;
        attack_held_ = true;
        return;
    }
    // The trigger is released between presses.
    const BotSkill& skill = ctx.defs.skill(difficulty_);
    const bool press = !attack_held_ && trigger_ready(skill, *def, p, w.tick());
    if (!press) {
        attack_held_ = false;
        return;
    }
    out->cmd.buttons |= kButtonCast;
    attack_held_ = true;
    ++stats_.casts;
    if (p.held_index < p.inventory_count) log_use(ctx, p, p.inventory[p.held_index], false);
}

// The reaction time has passed and the view is on `q` (aimed_at).
bool SunderBot::on_target(const GameWorld& w, const PlayerComponent& p, const PlayerComponent& q) const {
    return w.tick() >= ready_tick_ && aimed_at(p, q.pm.origin);
}

// The view is on a character standing at `at` (within its size at that distance). Like a player,
// it fires when the view is close enough: the error and the wander make it miss.
bool SunderBot::aimed_at(const PlayerComponent& p, Vec3 at) const {
    const Vec3 eye = bot_eye(p);
    const f32 dist = grim::length(at - eye);
    const f32 tolerance = grim::det_atan2(18.0f, dist < 1.0f ? 1.0f : dist) * kRad2Deg + 0.75f;
    const f32 off = std::fabs(wrap180(yaw_between(eye, at) - yaw_));
    return off < tolerance + (std::fabs(err_yaw_) + std::fabs(sway_yaw_)) * 0.5f;
}

// Holds the best item that can cast: primary, wand, then melee. Recharges
// out of combat.
void SunderBot::select_item(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    i32 want = -1;
    for (const ItemSlot slot : {ItemSlot::Primary, ItemSlot::Secondary, ItemSlot::Melee}) {
        const i32 i = inventory_with(w, p, slot);
        if (i < 0) continue;
        const bool spent = slot != ItemSlot::Melee && p.spell.charges[i] == 0 && p.spell.reserve[i] == 0;
        if (!spent) {
            want = i;
            break;
        }
    }
    if (want < 0) return;
    if (p.held_index != static_cast<u32>(want)) {
        out->cmd.item_select = static_cast<u8>(want + 1);
        return;
    }
    // Not while breaking a wall either (a recharge between the casts held it to one in 2.5 s).
    const bool breaking = wall_.valid() && wall_plan_ == kWallBreak;
    if (target_ < 0 && !clearing_ && !breaking && p.held_index < p.inventory_count) {
        const CastDef* def = primary_cast(ctx, p);
        const ItemSpellDef* sd = ctx.spells ? ctx.spells->item(p.inventory[p.held_index]) : nullptr;
        if (def && sd && sd->resource.type == ResourceType::Charges &&
            p.spell.charges[p.held_index] < sd->resource.charges && p.spell.reserve[p.held_index] > 0) {
            out->cmd.buttons |= kButtonRecharge;
        }
    }
}

// Plant (carrier on its site) or Seal (Warden at the Rift): seed in hand,
// standing still, holding +use while no enemy is in sight.
void SunderBot::channel(const BotContext& ctx, const PlayerComponent& p, BotOutput* out) {
    const GameWorld& w = ctx.world;
    if (goal_ == BotGoal::Plant) {
        // The plant needs the feet inside the Nexus (sunder-rules.md 4.3), not just the hull touching it.
        const Vec3 feet = bot_feet(p) + Vec3(0.0f, 0.0f, 4.0f);
        const bool inside = w.nexus_site_at(grim::Bounds(feet - Vec3(1.0f), feet + Vec3(1.0f))) != 0;
        if (grim::length2d(goal_pos_ - bot_feet(p)) > kGoalReach * 1.5f && !inside) return;
        // Standing on a wall (its own Bulwark) above the spot: the plant would not start; walk off it
        // first (headless matches: carriers stood on their Bulwark for 10 s pressing +use).
        if (bot_feet(p).z - goal_pos_.z > kPlantAbove) return;
        const i32 seed = inventory_with(w, p, ItemSlot::Objective);
        if (seed < 0) return;
        out->cmd.forward = 0;
        out->cmd.side = 0;
        if (p.held_index != static_cast<u32>(seed)) {
            out->cmd.item_select = static_cast<u8>(seed + 1);
            return;
        }
        out->cmd.buttons |= kButtonUse;
        if ((p.mode_flags & kModePlanting) == 0) ++stats_.plants_started;
        return;
    }
    const EntityCore* rift = seed_entity(w);
    // At the Rift, on its floor (not on the gallery above it: a sealer stood there for 10 s).
    if (!rift || grim::length2d(rift->origin - p.pm.origin) > 56.0f) return;
    if (std::fabs(bot_feet(p).z - rift->origin.z) > kSealHeight) return;
    out->cmd.forward = 0;
    out->cmd.side = 0;
    // The Seal needs no aim: watch where the enemy comes from (face_alert turns to a sound).
    look_at(bot_eye(p), watch_ + (bot_eye(p) - bot_feet(p)));
    // An enemy heard close a moment ago: do not start a Seal into it, unless the clock says so.
    const bool heard_close = alert_live(ctx, p, kSealHoldTicks) && ctx.sight.alert.distance < kSealHoldRange;
    if (heard_close && !seal_urgent_ && w.sunder().sealer != p.slot + 1) return;
    out->cmd.buttons |= kButtonUse;
    if ((p.mode_flags & kModeSealing) == 0) ++stats_.seals_started;
}

}  // namespace game

// Bot utility use: the throw solver, the rules for when to throw what, and
// the throw (see bot_utility.h, docs/design/bots.md 6).
#include "game/server/bot_utility.h"

#include "game/server/bot_arsenal.h"
#include "game/server/bot_sunder.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_spell.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"
#include "game/shared/thrown.h"

namespace game {

namespace {

constexpr f32 kRad2Deg = 180.0f / grim::kPi;
constexpr f32 kMinThrowDistance = 32.0f;
constexpr f32 kLandHeight = 96.0f;           // a landing counts this far above or below the target
constexpr f32 kBurstHeight = 240.0f;         // ... a Sunburst bursting in the air this far
constexpr f32 kMaxThrowPitch = 75.0f;        // degrees: the steepest throw
constexpr u32 kAimCorrections = 4;           // flights per strength and arc: the arc, then secant corrections
constexpr f32 kAimTolerance = 1.0f;          // degrees: on the aim
constexpr f32 kStillSpeed = 20.0f;           // u/s: standing still enough to throw
constexpr u32 kHoldTicks = 4;                // buttons held before the release
constexpr u32 kKnowledgeTicks = 64 * 2;      // an enemy report this recent counts
constexpr f32 kPendingRadius = 300.0f;       // a utility of the same kind on its way or lying there: no second one
constexpr u32 kExecuteWindowTicks = 64 * 8;  // after the execute starts, fog goes on the entry
constexpr f32 kSiteReach = 1600.0f;          // a bot this close to the site (straight) throws for it
constexpr f32 kFlashMin = 300.0f;            // a Sunburst at enemies this far ...
constexpr f32 kFlashMax = 1200.0f;           // ... to this far, behind cover from the thrower
constexpr f32 kFlashShort = 140.0f;          // it bursts this far short of the enemy (toward the thrower)
constexpr f32 kFireGuard = 450.0f;           // enemies this close to a plant spot: fire on it
constexpr f32 kStackRadius = 450.0f;         // enemies this close together are stacked ...
constexpr u32 kStackTicks = 64 * 4;          // ... by reports this recent (they hold a spot)
constexpr f32 kHoldRadius = 500.0f;          // an enemy this close to the site or Rift holds it
constexpr f32 kFogOnGoal = 600.0f;           // an enemy fog cloud this close to the bot's goal is in the way
constexpr f32 kBlastSafe = 450.0f;           // Thunder only beyond the thrower's own blast
constexpr f32 kBlastMax = 1400.0f;
constexpr f32 kSummonMin = 400.0f;    // a Grave Bell lands this far ahead at least
constexpr f32 kHurt = 70.0f;          // a teammate below this health is hurt ...
constexpr f32 kHurtNear = 500.0f;     // ... and near the bot within this
constexpr u32 kQuietTicks = 64 * 3;   // no enemy known near the bot this recently: a heal
constexpr f32 kQuietRange = 1500.0f;  // ... within this
constexpr f32 kTrapEntry = 380.0f;    // a glyph goes on a site's entrance this far from its centre
constexpr f32 kTrapReach = 1400.0f;   // the bot this close to it
constexpr f32 kGlyphSeen = 1400.0f;   // an armed enemy glyph the bot sees this close: thunder clears it

const char* const kKindNames[] = {"none",       "fog",  "sunburst",  "fire", "thunder",
                                  "grave_bell", "rime", "sanctuary", "snare"};
static_assert(sizeof(kKindNames) / sizeof(kKindNames[0]) == static_cast<u32>(UtilityKind::Count), "kind names");

// The map's brushes for the throw solver (thrown items in flight ignore no character, but a plan
// cannot know where characters will be).
class BrushTraceWorld final : public SpellTraceWorld {
public:
    explicit BrushTraceWorld(const GameWorld& w) : w_(w) {}
    grim::TraceResult trace_brushes(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const override {
        return w_.collision().trace(start, end, mins, maxs, mask);
    }
    u32 point_contents(Vec3 p) const override { return w_.collision().point_contents(p); }
    u32 character_count() const override { return 0; }
    const CharacterHitboxSet& character_boxes(u32 /*i*/) const override { return none_; }
    u32 character_entity(u32 /*i*/) const override { return kNoEntity; }

private:
    const GameWorld& w_;
    CharacterHitboxSet none_;
};

// One throw at `aim` with speed `v` on the low or the high arc: where it goes off (false: out of
// reach, too steep for a view, or out of the world).
bool fly(const SpellTraceWorld& world, const CastDef& cd, f32 gravity, Vec3 eye, Vec3 aim, f32 v, bool high, u32 tick,
         u32 ignore_entity, ThrowAim* out) {
    const f32 dx = aim.x - eye.x;
    const f32 dy = aim.y - eye.y;
    const f32 d = grim::max(grim::det_sqrt(dx * dx + dy * dy), kMinThrowDistance);
    const f32 h = aim.z - eye.z;
    const f32 v2 = v * v;
    const f32 disc = v2 * v2 - gravity * (gravity * d * d + 2.0f * h * v2);
    if (disc < 0.0f) return false;
    const f32 root = grim::det_sqrt(disc);
    const f32 up = grim::det_atan((high ? v2 + root : v2 - root) / (gravity * d));
    out->yaw = grim::det_atan2(dy, dx) * kRad2Deg;
    out->pitch = -up * kRad2Deg;
    if (grim::abs(out->pitch) > kMaxThrowPitch) return false;
    const Vec3 dir = grim::angles_forward(grim::Angles(out->pitch, out->yaw, 0.0f));
    const ThrownBody body = thrown_launch(eye, dir, v, Vec3(), gravity, tick * kSubTicks);
    return thrown_simulate(world, cd.thrown, gravity, body, tick, ignore_entity, &out->lands);
}

const SpellWorld* spells_of(const GameWorld& w) { return sv_spell_world(w); }

const CastDef* utility_cast(const BotContext& ctx, u16 item) {
    const ItemSpellDef* def = ctx.spells ? ctx.spells->item(item) : nullptr;
    return def && cast_executable(def->cast[0]) && def->cast[0].delivery == CastDelivery::Thrown ? &def->cast[0]
                                                                                                 : nullptr;
}

i32 inventory_index(const PlayerComponent& p, u16 item) {
    for (u32 i = 0; i < p.inventory_count; ++i) {
        if (p.inventory[i] == item) return static_cast<i32>(i);
    }
    return -1;
}

// The bot's utility of `kind` that its skill level throws (ItemTable id), -1 when none.
i32 carried(const BotContext& ctx, const PlayerComponent& p, const BotSkill& skill, UtilityKind kind) {
    const BotItemList& allowed = skill.utility;
    for (u32 i = 0; i < allowed.count; ++i) {
        const u16 id = allowed.ids[i];
        const CastDef* cd = utility_cast(ctx, id);
        if (cd && utility_kind(*cd) == kind && inventory_index(p, id) >= 0) return id;
    }
    return -1;
}

// A utility of `kind` already on its way to `at` or lying there (anyone's): no second one.
bool pending_near(const BotContext& ctx, UtilityKind kind, Vec3 at) {
    const GameWorld& w = ctx.world;
    const u32 k = static_cast<u32>(kind);
    if (ctx.plan.claim_until[k] > w.tick() && grim::length2d(ctx.plan.claim_at[k] - at) < kPendingRadius) return true;
    const SpellWorld* sw = spells_of(w);
    if (!sw) return false;
    for (const FieldState& f : sw->fields) {
        if (!f.entity.valid() || f.end_tick <= w.tick()) continue;
        const ItemSpellDef* def = sw->spells.item(f.item - 1u);
        if (def && utility_kind(def->cast[0]) == kind && grim::length2d(f.center - at) < kPendingRadius) return true;
    }
    for (u32 i = 0; i < w.projectiles().size(); ++i) {
        const u32 e = w.projectiles().dense_entity(i);
        const ProjectileComponent* pc = w.projectiles().get(e);
        if (!pc || !(pc->flags & kProjectileThrown) || !pc->item) continue;
        const ItemSpellDef* def = sw->spells.item(pc->item - 1u);
        if (!def || utility_kind(def->cast[0]) != kind) continue;
        // One in flight at a time per kind; one lying on the ground (a glyph) only counts where it lies.
        if (!pc->user[2] || grim::length2d(w.entities().at(e).origin - at) < kPendingRadius) return true;
    }
    return false;
}

bool recent(const BotContext& ctx, u32 slot, u32 ticks = kKnowledgeTicks) {
    const EnemyInfo& e = ctx.know.enemy[slot];
    return e.tick != 0 && ctx.world.tick() - e.tick <= ticks;
}

bool alive_enemy(const BotContext& ctx, const PlayerComponent& p, u32 o) {
    const PlayerComponent* q = ctx.world.player(o);
    return q && q->alive && q->team == team_opponent(p.team);
}

// What the rules look at besides the context.
struct Thrower {
    const PlayerComponent& p;
    const BotSkill& skill;
    BotGoal goal;
    Vec3 goal_pos;
};

bool request(const BotContext& ctx, const Thrower& t, UtilityKind kind, Vec3 target, f32 tolerance,
             BotThrowRequest* out) {
    const i32 item = carried(ctx, t.p, t.skill, kind);
    if (item < 0 || pending_near(ctx, kind, target)) return false;
    // Beyond the throw's flat reach (v^2 / g) and the tolerance: no request (it would fail to aim and keep another kind from
    // going there; a Rime Rune reaches about 700 u, Dragonfire 1,100).
    const CastDef* cd = utility_cast(ctx, static_cast<u16>(item));
    const f32 g = cd ? projectile_gravity(*cd, ctx.world.move_vars().gravity) : 0.0f;
    if (cd && g > 0.0f && grim::length2d(target - t.p.pm.origin) > cd->speed * cd->speed / g + tolerance) return false;
    out->item = static_cast<u16>(item);
    out->kind = kind;
    out->target = target;
    out->tolerance = tolerance;
    out->height_tolerance = kind == UtilityKind::Flash ? kBurstHeight : kLandHeight;
    return true;
}

// Fog: the Covenant's execute (on the Wardens' entry), a Warden retake (on the Rift).
bool choose_fog(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    const BotGoal goal = t.goal;
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    if (p.team == kTeamCovenant && (goal == BotGoal::Execute || goal == BotGoal::Plant) &&
        s.phase == MatchPhase::Live && w.tick() >= ctx.plan.execute_tick &&
        w.tick() - ctx.plan.execute_tick < kExecuteWindowTicks) {
        const BotSite* site = ctx.ann.site(ctx.plan.play.site);
        if (!site || grim::length(site->center - p.pm.origin) > kSiteReach) return false;
        // A mapper's choke hint near the entry wins over the derived entry point.
        Vec3 at = site->warden_entry;
        for (u32 i = 0; i < ctx.ann.choke_count(); ++i) {
            if (grim::length(ctx.ann.choke(i).pos - site->warden_entry) < 600.0f) at = ctx.ann.choke(i).pos;
        }
        return request(ctx, t, UtilityKind::Fog, at, 200.0f, out);
    }
    if (p.team == kTeamWardens && s.phase == MatchPhase::RiftPlanted &&
        (goal == BotGoal::Retake || goal == BotGoal::Seal)) {
        const EntityCore* rift = w.entity(s.seed);
        if (!rift || grim::length(rift->origin - p.pm.origin) > kSiteReach) return false;
        return request(ctx, t, UtilityKind::Fog, rift->origin, 200.0f, out);
    }
    return false;
}

// Grave Bell: on the target site as the Covenant's execute starts (the Skeletons rise there and walk
// on along the throw, toward the Wardens' entry), on the Rift for a Warden retake.
bool choose_summon(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    Vec3 at;
    if (p.team == kTeamCovenant && (t.goal == BotGoal::Execute || t.goal == BotGoal::Plant) &&
        s.phase == MatchPhase::Live && w.tick() >= ctx.plan.execute_tick &&
        w.tick() - ctx.plan.execute_tick < kExecuteWindowTicks) {
        const BotSite* site = ctx.ann.site(ctx.plan.play.site);
        if (!site) return false;
        at = site->center;
    } else if (p.team == kTeamWardens && s.phase == MatchPhase::RiftPlanted && t.goal == BotGoal::Retake) {
        const EntityCore* rift = w.entity(s.seed);
        if (!rift) return false;
        at = rift->origin;
    } else {
        return false;
    }
    const f32 dist = grim::length(at - p.pm.origin);
    if (dist < kSummonMin || dist > kSiteReach) return false;
    return request(ctx, t, UtilityKind::Summon, at, 250.0f, out);
}

// Sunburst: an enemy the team knows about, out of sight behind cover, on the way in.
bool choose_flash(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    const BotGoal goal = t.goal;
    if (goal != BotGoal::Execute && goal != BotGoal::Retake && goal != BotGoal::Rotate && goal != BotGoal::Hunt) {
        return false;
    }
    const Vec3 eye = spell_eye(p.pm);
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        if (!alive_enemy(ctx, p, o) || !recent(ctx, o) || ctx.sight.visible[o]) continue;
        const Vec3 enemy = ctx.know.enemy[o].pos + Vec3(0.0f, 0.0f, 48.0f);
        const f32 dist = grim::length(enemy - eye);
        if (dist < kFlashMin || dist > kFlashMax) continue;
        const Vec3 burst = enemy + (eye - enemy) * (kFlashShort / dist);
        // Behind cover from the thrower: the burst must not blind the bot itself.
        const WorldTrace cover = ctx.world.trace_shot(eye, burst, ctx.world.player_handle(p.slot));
        if (!cover.tr.hit() && !cover.hit_character) continue;
        if (request(ctx, t, UtilityKind::Flash, burst, 160.0f, out)) return true;
    }
    return false;
}

// Dragonfire (and Rime): Wardens on a plant spot with Covenant near it (on the enemy when the spot is
// out of reach); the Covenant on the Rift while Sealed.
bool choose_fire_kind(const BotContext& ctx, const Thrower& t, UtilityKind kind, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    if (p.team == kTeamCovenant && s.phase == MatchPhase::RiftPlanted && s.sealer != 0) {
        const EntityCore* rift = w.entity(s.seed);
        if (!rift || grim::length(rift->origin - p.pm.origin) > kSiteReach) return false;
        return request(ctx, t, kind, rift->origin, 120.0f, out);
    }
    if (p.team != kTeamWardens || s.phase != MatchPhase::Live) return false;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        if (!alive_enemy(ctx, p, o) || !recent(ctx, o)) continue;
        const Vec3 enemy = ctx.know.enemy[o].pos;
        for (u32 k = 0; k < ctx.ann.site_count(); ++k) {
            const BotSite& site = ctx.ann.site_at(k);
            for (u32 i = 0; i < site.plant_count; ++i) {
                const Vec3 spot = site.plant[i].pos;
                if (grim::length(enemy - spot) > kFireGuard || grim::length(spot - p.pm.origin) > kSiteReach) continue;
                if (request(ctx, t, kind, spot, 120.0f, out)) return true;
                // The spot beyond this throw's reach (a Rime Rune's ~700 u): where the enemy was.
                if (request(ctx, t, kind, enemy, 160.0f, out)) return true;
            }
        }
    }
    return false;
}

// Fire or frost where fire would go (arsenal-v2 6: the Rime Rune where a bot would throw fire;
// the two do not go on the same spot: a frost field puts the fire out). A bot carrying both tries
// them in turns, by its slot and the round (a headless run threw fire first always: the Rime Rune
// was bought and never thrown).
bool choose_fire(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const bool frost_first = ((t.p.slot + ctx.world.sunder().round_number) & 1u) != 0;
    const UtilityKind first = frost_first ? UtilityKind::Frost : UtilityKind::Fire;
    const UtilityKind second = frost_first ? UtilityKind::Fire : UtilityKind::Frost;
    for (const UtilityKind kind : {first, second}) {
        if (choose_fire_kind(ctx, t, kind, out) &&
            !pending_near(ctx, kind == UtilityKind::Fire ? UtilityKind::Frost : UtilityKind::Fire, out->target)) {
            return true;
        }
    }
    return false;
}

// Sanctuary: two teammates near the bot are hurt and the team knows of no enemy near it.
bool choose_heal(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    const GameWorld& w = ctx.world;
    const MatchPhase phase = w.sunder().phase;
    if (phase != MatchPhase::Live && phase != MatchPhase::RiftPlanted) return false;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        if (!alive_enemy(ctx, p, o)) continue;
        if (ctx.sight.visible[o]) return false;
        if (recent(ctx, o, kQuietTicks) && grim::length(ctx.know.enemy[o].pos - p.pm.origin) < kQuietRange)
            return false;
    }
    Vec3 sum;
    u32 hurt = 0;
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        if (!q || !q->alive || q->team != p.team || q->health >= kHurt) continue;
        if (grim::length(q->pm.origin - p.pm.origin) > kHurtNear) continue;
        sum += bot_feet(*q);
        ++hurt;
    }
    if (hurt < 2) return false;
    const Vec3 at = sum * (1.0f / static_cast<f32>(hurt));
    if (grim::length2d(at - p.pm.origin) < 64.0f) return false;  // too close to aim a throw: none
    return request(ctx, t, UtilityKind::Heal, at, 120.0f, out);
}

// Snare Glyph: a Warden holding a site, on the entrance the Covenant comes through (a choke hint
// near the site, else the shortest route's way in); the Covenant guarding a planted Rift, on the Rift.
bool choose_trap(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    if (p.team == kTeamCovenant && s.phase == MatchPhase::RiftPlanted && t.goal == BotGoal::Guard) {
        const EntityCore* rift = w.entity(s.seed);
        if (!rift || grim::length(rift->origin - p.pm.origin) > kTrapReach) return false;
        return request(ctx, t, UtilityKind::Trap, rift->origin, 120.0f, out);
    }
    if (p.team != kTeamWardens || s.phase != MatchPhase::Live || t.goal != BotGoal::Hold) return false;
    const BotSite& site = ctx.ann.nearest_site(t.goal_pos);
    if (grim::length(site.center - p.pm.origin) > kTrapReach) return false;
    for (u32 r = 0; r < site.route_count; ++r) {
        Vec3 in = site.route[r].stage - site.center;
        in.z = 0.0f;
        const f32 len = grim::length(in);
        if (len < 1.0f) continue;
        Vec3 at = site.center + in * (grim::min(kTrapEntry, len) / len);
        for (u32 i = 0; i < ctx.ann.choke_count(); ++i) {
            const Vec3 c = ctx.ann.choke(i).pos;
            if (grim::length(c - site.center) < kTrapEntry * 2.0f && grim::length(c - at) < kTrapEntry) at = c;
        }
        if (!w.nav().find_nearest(at, &at)) continue;
        if (request(ctx, t, UtilityKind::Trap, at, 140.0f, out)) return true;
    }
    return false;
}

// Whether an enemy at `at` holds what the bot is going for: the target site during the Covenant's
// execute, the Rift during a Warden retake.
bool holds_objective(const BotContext& ctx, const Thrower& t, Vec3 at) {
    const GameWorld& w = ctx.world;
    if (t.goal == BotGoal::Execute) {
        const BotSite* site = ctx.ann.site(ctx.plan.play.site);
        return site && grim::length(at - site->center) < kHoldRadius;
    }
    if (t.goal == BotGoal::Retake || t.goal == BotGoal::Seal) {
        const EntityCore* rift = w.entity(w.sunder().seed);
        return rift && grim::length(at - rift->origin) < kHoldRadius;
    }
    return false;
}

// Thunder: two or more enemies the team knows about standing together, or one holding the site
// the bot goes for, out of the bot's own blast.
bool choose_blast(const BotContext& ctx, const Thrower& t, BotThrowRequest* out) {
    const PlayerComponent& p = t.p;
    for (u32 a = 0; a < kMaxPlayers; ++a) {
        if (!alive_enemy(ctx, p, a) || !recent(ctx, a, kStackTicks)) continue;
        Vec3 sum = ctx.know.enemy[a].pos;
        u32 n = 1;
        for (u32 b = 0; b < kMaxPlayers; ++b) {
            if (b == a || !alive_enemy(ctx, p, b) || !recent(ctx, b, kStackTicks)) continue;
            if (grim::length(ctx.know.enemy[b].pos - ctx.know.enemy[a].pos) > kStackRadius) continue;
            sum += ctx.know.enemy[b].pos;
            ++n;
        }
        if (n < 2 && !holds_objective(ctx, t, ctx.know.enemy[a].pos)) continue;
        const Vec3 center = sum * (1.0f / static_cast<f32>(n));
        const f32 dist = grim::length(center - p.pm.origin);
        if (dist < kBlastSafe || dist > kBlastMax) continue;
        if (request(ctx, t, UtilityKind::Blast, center, 150.0f, out)) return true;
    }
    // An armed enemy glyph the bot sees: the blast clears it (arsenal-v2 2.9).
    Vec3 glyph;
    f32 trigger = 0.0f;
    if (bot_enemy_glyph_near(ctx.world, p, p.pm.origin, kGlyphSeen, kGlyphSeen, &glyph, &trigger)) {
        const f32 dist = grim::length(glyph - p.pm.origin);
        if (dist >= kBlastSafe && request(ctx, t, UtilityKind::Blast, glyph, 120.0f, out)) return true;
    }
    // The other team's fog between the bot and its goal: part it.
    const SpellWorld* sw = spells_of(ctx.world);
    for (u32 i = 0; sw && i < kMaxFields; ++i) {
        const FieldState& f = sw->fields[i];
        const EntityCore* e = ctx.world.entity(f.entity);
        if (!e || !f.blocks_vision || e->team == p.team || f.parted_until > ctx.world.tick()) continue;
        const f32 dist = grim::length(f.center - p.pm.origin);
        if (dist < kBlastSafe || dist > kBlastMax || grim::length(f.center - t.goal_pos) > kFogOnGoal) continue;
        if (request(ctx, t, UtilityKind::Blast, f.center - Vec3(0.0f, 0.0f, 48.0f), 150.0f, out)) return true;
    }
    return false;
}

}  // namespace

UtilityKind utility_kind(const CastDef& cd) {
    if (cd.delivery != CastDelivery::Thrown) return UtilityKind::None;
    const ThrownDef& t = cd.thrown;
    if (t.summon.enabled) return UtilityKind::Summon;
    if (t.fuse == FuseKind::Proximity) return UtilityKind::Trap;
    if (t.field.enabled && t.field.blocks_vision) return UtilityKind::Fog;
    if (t.field.enabled && t.field.heal > 0.0f) return UtilityKind::Heal;
    if (t.field.enabled && (t.field.slow || t.field.no_jump)) return UtilityKind::Frost;
    if (t.blind.enabled) return UtilityKind::Flash;
    if (t.field.enabled && (t.field.tag & kFieldTagFire)) return UtilityKind::Fire;
    if (cd.splash.enabled) return UtilityKind::Blast;
    return UtilityKind::None;
}

namespace {

// A throw that flies straight (no gravity: the Rime Rune): at the target point itself, at the long
// throw's speed; it goes off where it first hits (2026-12-21: the arc solver refused these, and
// the Rime Rune was bought and never thrown).
bool aim_straight(const SpellTraceWorld& world, const CastDef& cd, Vec3 eye, Vec3 target, f32 tolerance,
                  f32 height_tolerance, u32 tick, u32 ignore_entity, ThrowAim* out) {
    const ThrowStrength s = ThrowStrength::Long;
    const f32 v = cd.speed * cd.thrown.strength[static_cast<u32>(s)];
    if (!(v > 0.0f)) return false;
    const grim::Angles a = grim::vec_to_angles(target - eye);
    if (grim::abs(a.pitch) > kMaxThrowPitch) return false;
    ThrowAim aim;
    aim.yaw = a.yaw;
    aim.pitch = a.pitch;
    aim.strength = s;
    const Vec3 dir = grim::angles_forward(grim::Angles(aim.pitch, aim.yaw, 0.0f));
    const ThrownBody body = thrown_launch(eye, dir, v, Vec3(), 0.0f, tick * kSubTicks);
    if (!thrown_simulate(world, cd.thrown, 0.0f, body, tick, ignore_entity, &aim.lands)) return false;
    const Vec3 miss(aim.lands.x - target.x, aim.lands.y - target.y, 0.0f);
    if (grim::length(miss) > tolerance || grim::abs(aim.lands.z - target.z) > height_tolerance) return false;
    *out = aim;
    return true;
}

}  // namespace

const char* utility_kind_name(UtilityKind kind) {
    const u32 i = static_cast<u32>(kind);
    return i < static_cast<u32>(UtilityKind::Count) ? kKindNames[i] : "?";
}

bool bot_aim_throw(const SpellTraceWorld& world, const CastDef& cd, f32 gravity, Vec3 eye, Vec3 target, f32 tolerance,
                   f32 height_tolerance, u32 tick, u32 ignore_entity, ThrowAim* out) {
    if (cd.delivery != CastDelivery::Thrown || gravity < 0.0f) return false;
    const Vec3 flat(target.x - eye.x, target.y - eye.y, 0.0f);
    const f32 want = grim::length(flat);
    if (want < 1.0f) return false;
    if (gravity == 0.0f)
        return aim_straight(world, cd, eye, target, tolerance, height_tolerance, tick, ignore_entity, out);
    const Vec3 dir = flat * (1.0f / want);
    for (const ThrowStrength s : {ThrowStrength::Short, ThrowStrength::Medium, ThrowStrength::Long}) {
        const f32 v = cd.speed * cd.thrown.strength[static_cast<u32>(s)];
        if (!(v > 0.0f)) continue;
        for (const bool high : {false, true}) {
            // Secant steps on the aimed distance along the line to the target: bounces, rolls and
            // fuses make where it goes off any function of it, even a falling one.
            f32 aim = want;
            f32 prev_aim = 0.0f;
            f32 prev_got = 0.0f;
            for (u32 k = 0; k < kAimCorrections; ++k) {
                ThrowAim a;
                const Vec3 at(eye.x + dir.x * aim, eye.y + dir.y * aim, target.z);
                if (!fly(world, cd, gravity, eye, at, v, high, tick, ignore_entity, &a)) break;
                const Vec3 miss(a.lands.x - target.x, a.lands.y - target.y, 0.0f);
                if (grim::length(miss) <= tolerance && grim::abs(a.lands.z - target.z) <= height_tolerance) {
                    a.strength = s;
                    *out = a;
                    return true;
                }
                const f32 got = grim::dot(Vec3(a.lands.x - eye.x, a.lands.y - eye.y, 0.0f), dir);
                f32 next = aim - (got - want);
                if (k > 0 && grim::abs(got - prev_got) > 1.0f)
                    next = aim + (want - got) * (aim - prev_aim) / (got - prev_got);
                prev_aim = aim;
                prev_got = got;
                aim = grim::clamp(next, kMinThrowDistance, want * 3.0f);
            }
        }
    }
    return false;
}

bool bot_choose_throw(const BotContext& ctx, const PlayerComponent& p, BotDifficulty difficulty, BotGoal goal,
                      Vec3 goal_pos, BotThrowRequest* out) {
    if (!ctx.spells || !p.alive || (p.mode_flags & (kModeNoCast | kModeFrozen)) != 0) return false;
    if (status_active(p.status_end_tick, kStatusBlind, ctx.world.tick())) return false;
    const Thrower t{p, ctx.defs.skill(difficulty), goal, goal_pos};
    return choose_fire(ctx, t, out) || choose_blast(ctx, t, out) || choose_fog(ctx, t, out) ||
           choose_summon(ctx, t, out) || choose_flash(ctx, t, out) || choose_heal(ctx, t, out) ||
           choose_trap(ctx, t, out);
}

// ---- The throw ---------------------------------------------------------------------------------

void BotThrower::start(const BotThrowRequest& request, u32 tick) {
    request_ = request;
    phase_ = Phase::Select;
    start_tick_ = tick;
}

bool BotThrower::plan(const BotContext& ctx, const PlayerComponent& p) {
    const CastDef* cd = utility_cast(ctx, request_.item);
    if (!cd) return false;
    const BrushTraceWorld world(ctx.world);
    const f32 gravity = projectile_gravity(*cd, ctx.world.move_vars().gravity);
    return bot_aim_throw(world, *cd, gravity, spell_eye(p.pm), request_.target, request_.tolerance,
                         request_.height_tolerance, ctx.world.tick(), ctx.world.player_handle(p.slot).index(), &aim_);
}

bool BotThrower::run(const BotContext& ctx, const PlayerComponent& p, f32 view_yaw, f32 view_pitch, f32* want_yaw,
                     f32* want_pitch, BotOutput* out) {
    released_ = false;
    if (phase_ == Phase::Idle) return false;
    const u32 tick = ctx.world.tick();
    const i32 index = inventory_index(p, request_.item);
    if (index < 0 || !p.alive || tick - start_tick_ > kThrowGiveUpTicks) {
        phase_ = Phase::Idle;
        return false;
    }
    const bool held = p.held_index == static_cast<u32>(index) && p.item_switch_tick <= tick;
    switch (phase_) {
        case Phase::Select:
            if (p.held_index != static_cast<u32>(index)) out->cmd.item_select = static_cast<u8>(index + 1);
            if (!held || grim::length2d(p.pm.velocity) > kStillSpeed) return true;
            if (!plan(ctx, p)) {
                phase_ = Phase::Idle;
                return false;
            }
            phase_ = Phase::Aim;
            [[fallthrough]];
        case Phase::Aim: {
            *want_yaw = aim_.yaw;
            *want_pitch = aim_.pitch;
            f32 dy = aim_.yaw - view_yaw;
            while (dy >= 180.0f) dy -= 360.0f;
            while (dy < -180.0f) dy += 360.0f;
            if (grim::abs(dy) > kAimTolerance || grim::abs(aim_.pitch - view_pitch) > kAimTolerance) return true;
            phase_ = Phase::Hold;
            hold_tick_ = tick;
            [[fallthrough]];
        }
        case Phase::Hold: {
            *want_yaw = aim_.yaw;
            *want_pitch = aim_.pitch;
            if (tick - hold_tick_ < kHoldTicks) {
                const bool primary = aim_.strength != ThrowStrength::Short;
                const bool alt = aim_.strength != ThrowStrength::Long;
                out->cmd.buttons |= static_cast<u16>((primary ? kButtonCast : 0) | (alt ? kButtonAlt : 0));
                return true;
            }
            // Released: the throw leaves this tick.
            ++thrown_[static_cast<u32>(request_.kind)];
            released_ = true;
            phase_ = Phase::Idle;
            return true;
        }
        case Phase::Idle: break;
    }
    return false;
}

}  // namespace game

// Bot archetypes and signature spells: the role's pick, the Barrier rules and
// cast, the Hex Mark rule (see bot_signature.h, docs/design/bots.md 9).
#include "game/server/bot_signature.h"

#include "game/server/bot_sunder.h"
#include "game/server/sv_archetypes.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kRad2Deg = 180.0f / grim::kPi;
constexpr u32 kKnowledgeTicks = 64 * 2;  // an enemy report this recent counts
constexpr f32 kThreatRadius = 1800.0f;   // a known enemy this close to the held site: raise the Barrier
constexpr f32 kSiteRadius = 1600.0f;     // a Warden's Barrier goes on a point this close to its site
constexpr f32 kApproachBack = 400.0f;    // without choke hints: on the Covenant's approach this far out
constexpr f32 kCoverDistance = 220.0f;   // a Covenant Barrier this far from the planter, toward the Wardens
constexpr f32 kMinDistance = 192.0f;     // the floor point at least this far from the caster
constexpr f32 kRangeShare = 0.85f;       // ... and within this share of the signature's range
constexpr f32 kTeamBarrierGap = 400.0f;  // no Barrier this close to one of the team's standing Barriers
constexpr f32 kPlaceTolerance = 96.0f;   // the placement the view gets lies this close to the point
constexpr f32 kAimTolerance = 1.5f;      // degrees: on the floor point
constexpr u32 kHoldTicks = 6;            // the key held (the ghost shows) before the release

f32 wrap180(f32 a) {
    while (a >= 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

f32 yaw_to(Vec3 from, Vec3 to) {
    const f32 dx = to.x - from.x;
    const f32 dy = to.y - from.y;
    return dx == 0.0f && dy == 0.0f ? 0.0f : grim::det_atan2(dy, dx) * kRad2Deg;
}

// Positive pitch looks down (the bots' view convention).
f32 pitch_to(Vec3 from, Vec3 to) {
    const f32 d = grim::length2d(to - from);
    return -grim::det_atan2(to.z - from.z, d < 1.0f ? 1.0f : d) * kRad2Deg;
}

// The player's signature, nullptr without an archetype.
const SignatureDef* signature(const PlayerComponent& p) {
    const ArchetypeTable& t = sv_archetypes();
    const ArchetypeDef* a = t.from_player(p.archetype);
    return a && a->playable ? t.signature_of(static_cast<i32>(p.archetype - 1u)) : nullptr;
}

// The player's signature when it is of `delivery` and can be cast now; nullptr otherwise.
const SignatureDef* castable(const BotContext& ctx, const PlayerComponent& p, SignatureDelivery delivery) {
    const GameWorld& w = ctx.world;
    if (!game_rules_archetypes(w.rules()) || !p.alive || p.signature_charges == 0) return nullptr;
    const SignatureDef* sig = signature(p);
    if (!sig || sig->delivery != delivery) return nullptr;
    const MatchPhase phase = w.sunder().phase;
    if (phase != MatchPhase::Live && phase != MatchPhase::RiftPlanted) return nullptr;
    if ((p.mode_flags & (kModeNoCast | kModeFrozen | kModePlanting | kModeSealing)) != 0) return nullptr;
    if (status_active(p.status_end_tick, kStatusBlind, w.tick())) return nullptr;
    return sig;
}

// The first playable archetype whose signature is of `delivery`, -1 when none.
i32 archetype_with(SignatureDelivery delivery) {
    const ArchetypeTable& t = sv_archetypes();
    for (u32 k = 0; k < t.playable_count(); ++k) {
        const i32 id = t.playable_id(k);
        const SignatureDef* sig = t.signature_of(id);
        if (sig && sig->delivery == delivery) return id;
    }
    return -1;
}

bool recent(const BotContext& ctx, u32 slot) {
    const EnemyInfo& e = ctx.know.enemy[slot];
    return e.tick != 0 && ctx.world.tick() - e.tick <= kKnowledgeTicks;
}

// A floor point the caster can raise a Barrier on from where it stands: in range, in sight, not
// next to one of its team's Barriers.
bool reachable(const BotContext& ctx, const PlayerComponent& p, const SignatureDef& sig, Vec3 at) {
    const GameWorld& w = ctx.world;
    const Vec3 eye = spell_eye(p.pm);
    const f32 d = grim::length2d(at - eye);
    if (d < kMinDistance || d > sig.range * kRangeShare) return false;
    if (w.collision().trace(eye, at + Vec3(0.0f, 0.0f, 8.0f), Vec3(), Vec3(), grim::gbsp::kMaskShot).hit())
        return false;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw && w.barriers().size() > 0; ++i) {
        const BarrierComponent* b = w.barriers().get(i);
        if (!b || !w.entities().live(i) || b->broken) continue;
        if (w.entities().at(i).team == p.team && grim::length2d(b->base - at) < kTeamBarrierGap) return false;
    }
    return true;
}

// A Warden holding or rotating to a site with an enemy the team knows about near it: a choke hint
// (or a point on the Covenant's approach) between the site and that enemy.
bool warden_barrier(const BotContext& ctx, const PlayerComponent& p, const SignatureDef& sig, BotGoal goal,
                    Vec3 goal_pos, Vec3* at) {
    const GameWorld& w = ctx.world;
    if (w.sunder().phase != MatchPhase::Live || (goal != BotGoal::Hold && goal != BotGoal::Rotate)) return false;
    const BotSite& site = ctx.ann.nearest_site(goal_pos);
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        if (!q || !q->alive || q->team != team_opponent(p.team) || !recent(ctx, o)) continue;
        const Vec3 enemy = ctx.know.enemy[o].pos;
        const f32 enemy_to_site = grim::length(enemy - site.center);
        if (enemy_to_site > kThreatRadius) continue;
        // Candidates: the map's choke hints near the site, then the approach from the staging point.
        f32 best = 1.0e9f;
        const u32 n = ctx.ann.choke_count();
        for (u32 i = 0; i <= n; ++i) {
            Vec3 c;
            if (i < n) {
                c = ctx.ann.choke(i).pos;
            } else {
                const Vec3 out = site.route[0].stage - site.center;
                const f32 len = grim::length(out);
                c = site.center + (len > 1.0f ? out * (grim::min(kApproachBack, len) / len) : Vec3());
                if (!w.nav().find_nearest(c, &c)) continue;
            }
            const f32 to_enemy = grim::length(c - enemy);
            if (grim::length(c - site.center) > kSiteRadius || to_enemy >= enemy_to_site || to_enemy >= best) continue;
            if (!reachable(ctx, p, sig, c)) continue;
            best = to_enemy;
            *at = c;
        }
        if (best < 1.0e9f) return true;
    }
    return false;
}

// A Covenant bot with a teammate planting or the Rift planted: between them and the Wardens' entry.
bool covenant_barrier(const BotContext& ctx, const PlayerComponent& p, const SignatureDef& sig, BotGoal goal,
                      Vec3* at) {
    const GameWorld& w = ctx.world;
    const SunderState& s = w.sunder();
    Vec3 base;
    bool found = false;
    if (s.phase == MatchPhase::RiftPlanted && goal == BotGoal::Guard) {
        const EntityCore* rift = w.entity(s.seed);
        found = rift != nullptr;
        if (rift) base = rift->origin;
    }
    for (u32 o = 0; o < kMaxPlayers && !found && s.phase == MatchPhase::Live; ++o) {
        const PlayerComponent* q = w.player(o);
        if (q && q->alive && q->team == p.team && (q->mode_flags & kModePlanting) != 0) {
            found = true;
            base = q->pm.origin;
        }
    }
    if (!found) return false;
    const BotSite& site = ctx.ann.nearest_site(base);
    Vec3 dir = site.warden_entry - base;
    dir.z = 0.0f;
    const f32 len = grim::length(dir);
    if (len < 1.0f) return false;
    Vec3 c = base + dir * (grim::min(kCoverDistance, len) / len);
    if (!w.nav().find_nearest(c, &c) || !reachable(ctx, p, sig, c)) return false;
    *at = c;
    return true;
}

}  // namespace

u16 bot_archetype_pick(const BotContext& ctx, const PlayerComponent& p, u32 slot) {
    const GameWorld& w = ctx.world;
    if (!sv_archetype_pick_open(w) || (p.team != kTeamCovenant && p.team != kTeamWardens)) return 0;
    // The roles (bots.md 9): the Warden rotator and the Covenant bots leading the execute (onto the
    // site centre, decide_covenant) throw the bolt; the site's holders and the others raise Barriers.
    const bool bolt = p.team == kTeamWardens ? ctx.plan.hold_site[slot] == 'M' : slot % 2 == 0;
    const SignatureDelivery want = bolt ? SignatureDelivery::Projectile : SignatureDelivery::Barrier;
    const SignatureDelivery other = bolt ? SignatureDelivery::Barrier : SignatureDelivery::Projectile;
    for (const SignatureDelivery d : {want, other}) {
        const i32 id = archetype_with(d);
        if (id < 0) continue;
        if (p.archetype == static_cast<u32>(id + 1)) return 0;
        if (sv_archetype_team_count(w, p.team, id, static_cast<i32>(slot)) < w.rules().archetype_limit) {
            return static_cast<u16>(id + 1);
        }
    }
    return 0;
}

bool bot_choose_barrier(const BotContext& ctx, const PlayerComponent& p, BotGoal goal, Vec3 goal_pos, Vec3* at) {
    if (!ctx.ann.ready()) return false;
    const SignatureDef* sig = castable(ctx, p, SignatureDelivery::Barrier);
    if (!sig) return false;
    if (p.team == kTeamWardens) return warden_barrier(ctx, p, *sig, goal, goal_pos, at);
    return p.team == kTeamCovenant && covenant_barrier(ctx, p, *sig, goal, at);
}

bool bot_hex_mark_wanted(const BotContext& ctx, const PlayerComponent& p, u32 target) {
    const SignatureDef* sig = castable(ctx, p, SignatureDelivery::Projectile);
    const PlayerComponent* q = ctx.world.player(target);
    if (!sig || !q || !q->alive || q->team == p.team) return false;
    return !status_active(q->status_end_tick, sig->status, ctx.world.tick());
}

// ---- The Barrier cast ------------------------------------------------------------------------------

void BotBarrierCaster::start(Vec3 at, u32 tick) {
    at_ = at;
    phase_ = Phase::Aim;
    start_tick_ = tick;
}

bool BotBarrierCaster::run(const BotContext& ctx, const PlayerComponent& p, f32 view_yaw, f32 view_pitch, f32* want_yaw,
                           f32* want_pitch, BotOutput* out) {
    released_ = false;
    if (phase_ == Phase::Idle) return false;
    const u32 tick = ctx.world.tick();
    const SignatureDef* sig = signature(p);
    if (!p.alive || !sig || p.signature_charges == 0 || tick - start_tick_ > kGiveUpTicks) {
        phase_ = Phase::Idle;
        return false;
    }
    const Vec3 eye = spell_eye(p.pm);
    *want_yaw = yaw_to(eye, at_);
    *want_pitch = pitch_to(eye, at_);
    if (phase_ == Phase::Aim) {
        if (grim::abs(wrap180(*want_yaw - view_yaw)) > kAimTolerance ||
            grim::abs(*want_pitch - view_pitch) > kAimTolerance)
            return true;
        // Press only on a placement the server takes: the release casts whatever the view has then.
        BarrierPlacement place;
        const Vec3 forward = grim::angles_forward(grim::Angles(view_pitch, view_yaw, 0.0f));
        if (!sv_barrier_placement(ctx.world, *sig, eye, forward, &place) ||
            grim::length2d(place.base - at_) > kPlaceTolerance) {
            phase_ = Phase::Idle;
            return false;
        }
        phase_ = Phase::Hold;
        hold_tick_ = tick;
    }
    if (tick - hold_tick_ < kHoldTicks) {
        out->cmd.buttons |= kButtonSpell;
        return true;
    }
    // Released: the Barrier rises this tick.
    ++raised_;
    released_ = true;
    phase_ = Phase::Idle;
    return true;
}

}  // namespace game

// Bots and the arsenal v2: the alternate-spell rules, the alternate cast, and walls, fields and
// glyphs in a bot's way (see bot_arsenal.h, docs/design/bots.md 10).
#include "game/server/bot_arsenal.h"

#include "engine/core/log.h"
#include "game/server/bot_sunder.h"
#include "game/server/sv_barrier.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_spell.h"
#include "game/shared/projectile.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kRad2Deg = 180.0f / grim::kPi;
constexpr u32 kRecentTicks = 64;         // under fire: hit this recently
constexpr u32 kSeenTicks = 64 * 3;       // a lob goes where an enemy was seen this recently
constexpr u32 kAltAgainTicks = 64 * 6;   // after an alternate cast, the next waits this long
constexpr f32 kWallHurt = 60.0f;         // a wall when the bot is below this health ...
constexpr f32 kWallMin = 250.0f;         // ... the enemy this far away at least ...
constexpr f32 kWallMax = 1500.0f;        // ... and at most
constexpr f32 kWallNear = 200.0f;        // the wall this far from the bot toward the enemy, at least ...
constexpr f32 kWallFar = 360.0f;         // ... at most
constexpr f32 kLobMin = 450.0f;          // a lob onto an enemy last seen this far ...
constexpr f32 kLobMax = 1200.0f;         // ... to this far
constexpr f32 kBombMin = 300.0f;         // a bomb on a target behind low cover this far ...
constexpr f32 kBombMax = 1200.0f;        // ... to this far
constexpr f32 kPlantNear = 420.0f;       // the carrier raises its wall this close to the plant spot
constexpr f32 kWallFromSpot = 200.0f;    // ... this far from the spot toward the Wardens' entry
constexpr f32 kPlaceTolerance = 112.0f;  // the placement the view gets lies this close to the point
constexpr f32 kAimTolerance = 1.5f;      // degrees: on the point
constexpr f32 kHullGrow = 20.0f;         // a barrier's box grown by about a hull's half width
constexpr f32 kMaxLobPitch = 80.0f;

const char* const kAltNames[] = {"none", "wall", "lob", "bomb", "item_wall"};
static_assert(sizeof(kAltNames) / sizeof(kAltNames[0]) == static_cast<u32>(BotAltKind::Count), "alt names");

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

f32 pitch_to(Vec3 from, Vec3 to) {
    const f32 d = grim::length2d(to - from);
    return -grim::det_atan2(to.z - from.z, d < 1.0f ? 1.0f : d) * kRad2Deg;
}

i32 inventory_index(const PlayerComponent& p, u16 item) {
    for (u32 i = 0; i < p.inventory_count; ++i) {
        if (p.inventory[i] == item) return static_cast<i32>(i);
    }
    return -1;
}

// The bot's item with a cast of `kind` it can cast now (charges for it): its id and cast.
bool carried_alt(const BotContext& ctx, const PlayerComponent& p, BotAltKind kind, u16* item, u8* cast) {
    if (!ctx.spells) return false;
    for (u32 i = 0; i < p.inventory_count; ++i) {
        const ItemSpellDef* def = ctx.spells->item(p.inventory[i]);
        if (!def) continue;
        for (u8 k = 0; k < 2; ++k) {
            const CastDef& cd = def->cast[k];
            if (!cd.defined || !cast_executable(cd) || bot_alt_kind(cd, k) != kind) continue;
            const bool charges = def->resource.type == ResourceType::None || p.spell.charges[i] >= cd.charges_used;
            if (!charges) continue;
            *item = p.inventory[i];
            *cast = k;
            return true;
        }
    }
    return false;
}

const CastDef* cast_of(const BotContext& ctx, const BotAltRequest& r) {
    const ItemSpellDef* def = ctx.spells ? ctx.spells->item(r.item) : nullptr;
    return def && r.cast < 2 ? &def->cast[r.cast] : nullptr;
}

// The floor point of a wall from `eye` looking at `at` (the server's own placement), when it
// lies close to `at`.
bool wall_lands(const GameWorld& w, const CastDef& cd, Vec3 eye, Vec3 at, BarrierPlacement* place) {
    const BarrierDef& b = cd.barrier;
    const Vec3 forward = grim::angles_forward(grim::Angles(pitch_to(eye, at), yaw_to(eye, at), 0.0f));
    return sv_barrier_placement(w, b.range, Vec3(b.width, b.height, b.thickness), eye, forward, place) &&
           grim::length2d(place->base - at) <= kPlaceTolerance;
}

bool request_wall(const BotContext& ctx, const PlayerComponent& p, BotAltKind kind, Vec3 from, Vec3 toward, f32 back,
                  BotAltRequest* out) {
    u16 item = 0;
    u8 cast = 0;
    if (!carried_alt(ctx, p, kind, &item, &cast)) return false;
    Vec3 dir = toward - from;
    dir.z = 0.0f;
    const f32 len = grim::length(dir);
    if (len < 1.0f) return false;
    Vec3 at = from + dir * (grim::min(back, len) / len);
    if (!ctx.world.nav().find_nearest(at, &at)) return false;
    const ItemSpellDef* def = ctx.spells->item(item);
    BarrierPlacement place;
    if (!def || !wall_lands(ctx.world, def->cast[cast], spell_eye(p.pm), at, &place)) return false;
    *out = BotAltRequest{kind, item, cast, at};
    return true;
}

// Wall: fighting and under fire, hurt or facing two or more: across the way to the enemy.
bool choose_wall(const BotContext& ctx, const PlayerComponent& p, i32 target, BotAltRequest* out) {
    const GameWorld& w = ctx.world;
    const PlayerComponent* q = target >= 0 ? w.player(static_cast<u32>(target)) : nullptr;
    if (!q || ctx.sight.hit_tick == 0 || w.tick() - ctx.sight.hit_tick > kRecentTicks) return false;
    u32 seen = 0;
    for (const bool v : ctx.sight.visible) seen += v ? 1u : 0u;
    if (p.health >= kWallHurt && seen < 2) return false;
    const f32 dist = grim::length2d(q->pm.origin - p.pm.origin);
    if (dist < kWallMin || dist > kWallMax) return false;
    const f32 back = grim::clamp(dist * 0.3f, kWallNear, kWallFar);
    return request_wall(ctx, p, BotAltKind::Wall, bot_feet(p), bot_feet(*q), back, out);
}

// Lob: an enemy the team saw a moment ago, out of sight now, at a lobbing distance.
bool choose_lob(const BotContext& ctx, const PlayerComponent& p, BotAltRequest* out) {
    const GameWorld& w = ctx.world;
    u16 item = 0;
    u8 cast = 0;
    if (!carried_alt(ctx, p, BotAltKind::Lob, &item, &cast)) return false;
    const CastDef& cd = ctx.spells->item(item)->cast[cast];
    const Vec3 eye = spell_eye(p.pm);
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        const EnemyInfo& e = ctx.know.enemy[o];
        if (!q || !q->alive || q->team == p.team || !e.seen || e.visible || e.tick == 0) continue;
        if (w.tick() - e.tick > kSeenTicks) continue;
        const Vec3 at = e.pos + Vec3(0.0f, 0.0f, 16.0f);
        const f32 dist = grim::length(at - eye);
        if (dist < kLobMin || dist > kLobMax) continue;
        f32 yaw = 0.0f;
        f32 pitch = 0.0f;
        if (!bot_lob_aim(cd, w.move_vars().gravity, eye, at, &yaw, &pitch)) continue;
        // A flat flight needs a clear line; an arc, a clear way up to its top and down from it.
        const Vec3 dir = grim::angles_forward(grim::Angles(pitch, yaw, 0.0f));
        const Vec3 mid = projectile_gravity(cd, w.move_vars().gravity) > 0.0f ? eye + dir * (dist * 0.5f) : at;
        const auto clear = [&](Vec3 a, Vec3 b) {
            return !w.collision().trace(a, b, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
        };
        if (!clear(eye, mid) || !clear(mid, at)) continue;
        *out = BotAltRequest{BotAltKind::Lob, item, cast, at};
        return true;
    }
    return false;
}

// Bomb: the target's body is behind low cover (its head in sight, its chest not).
bool choose_bomb(const BotContext& ctx, const PlayerComponent& p, i32 target, BotAltRequest* out) {
    const GameWorld& w = ctx.world;
    const PlayerComponent* q = target >= 0 ? w.player(static_cast<u32>(target)) : nullptr;
    u16 item = 0;
    u8 cast = 0;
    if (!q || !carried_alt(ctx, p, BotAltKind::Bomb, &item, &cast)) return false;
    const Vec3 eye = spell_eye(p.pm);
    const f32 dist = grim::length(q->pm.origin - eye);
    if (dist < kBombMin || dist > kBombMax) return false;
    const auto blocked = [&](Vec3 to) {
        return w.collision().trace(eye, to, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
    };
    if (blocked(bot_eye(*q)) || !blocked(q->pm.origin)) return false;
    f32 yaw = 0.0f;
    f32 pitch = 0.0f;
    const CastDef& cd = ctx.spells->item(item)->cast[cast];
    if (!bot_lob_aim(cd, w.move_vars().gravity, eye, bot_feet(*q), &yaw, &pitch)) return false;
    *out = BotAltRequest{BotAltKind::Bomb, item, cast, bot_feet(*q)};
    return true;
}

// Item wall: the Covenant's carrier close to its plant spot, or a teammate planting: between the
// plant spot and the Wardens' entry.
bool choose_item_wall(const BotContext& ctx, const PlayerComponent& p, BotGoal goal, BotAltRequest* out) {
    const GameWorld& w = ctx.world;
    if (p.team != kTeamCovenant || w.sunder().phase != MatchPhase::Live) return false;
    Vec3 spot;
    bool found = false;
    if (goal == BotGoal::Plant && bot_carries_seed(w, p)) {
        const BotSite& site = ctx.ann.nearest_site(p.pm.origin);
        for (u32 i = 0; i < site.plant_count && !found; ++i) {
            found = grim::length2d(site.plant[i].pos - bot_feet(p)) < kPlantNear;
            spot = site.plant[i].pos;
        }
    }
    for (u32 o = 0; o < kMaxPlayers && !found; ++o) {
        const PlayerComponent* q = w.player(o);
        if (q && q->alive && q->team == p.team && (q->mode_flags & kModePlanting) != 0) {
            found = true;
            spot = bot_feet(*q);
        }
    }
    if (!found) return false;
    const BotSite& site = ctx.ann.nearest_site(spot);
    return request_wall(ctx, p, BotAltKind::ItemWall, spot, site.warden_entry, kWallFromSpot, out);
}

}  // namespace

const char* bot_alt_kind_name(BotAltKind kind) {
    const u32 i = static_cast<u32>(kind);
    return i < static_cast<u32>(BotAltKind::Count) ? kAltNames[i] : "?";
}

BotAltKind bot_alt_kind(const CastDef& cd, u8 cast) {
    if (cd.delivery == CastDelivery::Barrier) return cast == 0 ? BotAltKind::ItemWall : BotAltKind::Wall;
    if (cast != 1 || cd.delivery != CastDelivery::Projectile) return BotAltKind::None;
    if (cd.thrown.field.enabled || cd.aura.enabled) return BotAltKind::Lob;
    if (cd.splash.enabled && cd.gravity > 0.0f) return BotAltKind::Bomb;
    return BotAltKind::None;
}

bool bot_choose_alt(const BotContext& ctx, const PlayerComponent& p, BotGoal goal, bool fighting, i32 target,
                    u32 last_alt_tick, BotAltRequest* out) {
    const GameWorld& w = ctx.world;
    if (!ctx.spells || !ctx.ann.ready() || !p.alive || (p.mode_flags & (kModeNoCast | kModeFrozen)) != 0) return false;
    if (last_alt_tick != 0 && w.tick() - last_alt_tick < kAltAgainTicks) return false;
    const MatchPhase phase = w.sunder().phase;
    if (phase != MatchPhase::Live && phase != MatchPhase::RiftPlanted) return false;
    if (status_active(p.status_end_tick, kStatusBlind, w.tick())) return false;
    if (goal == BotGoal::Seal || goal == BotGoal::Save) return false;
    if (fighting) return choose_wall(ctx, p, target, out) || choose_bomb(ctx, p, target, out);
    return choose_item_wall(ctx, p, goal, out) || choose_lob(ctx, p, out);
}

bool bot_lob_aim(const CastDef& cd, f32 world_gravity, Vec3 eye, Vec3 at, f32* yaw, f32* pitch) {
    *yaw = yaw_to(eye, at);
    const f32 g = projectile_gravity(cd, world_gravity);
    const f32 v = cd.speed;
    if (!(g > 0.0f)) {
        *pitch = pitch_to(eye, at);
        return true;
    }
    const f32 d = grim::max(grim::length2d(at - eye), 1.0f);
    const f32 h = at.z - eye.z;
    const f32 v2 = v * v;
    const f32 disc = v2 * v2 - g * (g * d * d + 2.0f * h * v2);
    if (disc < 0.0f) return false;
    const f32 up = grim::det_atan((v2 - grim::det_sqrt(disc)) / (g * d));
    *pitch = -up * kRad2Deg;
    return grim::abs(*pitch) <= kMaxLobPitch;
}

// ---- The cast ----------------------------------------------------------------------------------

void BotAltCaster::start(const BotAltRequest& request, u32 tick) {
    request_ = request;
    phase_ = Phase::Select;
    start_tick_ = tick;
}

bool BotAltCaster::run(const BotContext& ctx, const PlayerComponent& p, f32 view_yaw, f32 view_pitch, f32* want_yaw,
                       f32* want_pitch, BotOutput* out) {
    released_ = false;
    if (phase_ == Phase::Idle) return false;
    const GameWorld& w = ctx.world;
    const u32 tick = w.tick();
    const i32 index = inventory_index(p, request_.item);
    const CastDef* cd = cast_of(ctx, request_);
    if (index < 0 || !cd || !p.alive || tick - start_tick_ > kGiveUpTicks) {
        phase_ = Phase::Idle;
        return false;
    }
    const Vec3 eye = spell_eye(p.pm);
    if (cd->delivery == CastDelivery::Barrier) {
        *want_yaw = yaw_to(eye, request_.at);
        *want_pitch = pitch_to(eye, request_.at);
    } else if (!bot_lob_aim(*cd, w.move_vars().gravity, eye, request_.at, want_yaw, want_pitch)) {
        phase_ = Phase::Idle;
        return false;
    }
    if (phase_ == Phase::Select) {
        if (p.held_index != static_cast<u32>(index)) out->cmd.item_select = static_cast<u8>(index + 1);
        if (p.held_index != static_cast<u32>(index) || p.item_switch_tick > tick) return true;
        phase_ = Phase::Aim;
    }
    if (grim::abs(wrap180(*want_yaw - view_yaw)) > kAimTolerance ||
        grim::abs(*want_pitch - view_pitch) > kAimTolerance) {
        return true;
    }
    if (p.spell.next_cast_tick >= (tick + 1) * kSubTicks) return true;  // the item is not ready yet
    if (cd->delivery == CastDelivery::Barrier) {
        BarrierPlacement place;
        const Vec3 forward = grim::angles_forward(grim::Angles(view_pitch, view_yaw, 0.0f));
        const BarrierDef& b = cd->barrier;
        if (!sv_barrier_placement(w, b.range, Vec3(b.width, b.height, b.thickness), eye, forward, &place) ||
            grim::length2d(place.base - request_.at) > kPlaceTolerance) {
            phase_ = Phase::Idle;
            return false;
        }
    }
    out->cmd.buttons |= request_.cast == 0 ? kButtonCast : kButtonAlt;
    released_ = true;
    phase_ = Phase::Idle;
    return true;
}

// ---- What lies in the way ------------------------------------------------------------------------

EntityHandle bot_barrier_across(const GameWorld& w, Vec3 from, Vec3 to, f32 reach) {
    if (w.barriers().size() == 0) return EntityHandle();
    Vec3 d = to - from;
    d.z = 0.0f;
    const f32 len = grim::length(d);
    if (len < 1.0f) return EntityHandle();
    const f32 l = grim::min(len, reach);
    const Vec3 u = d * (1.0f / len);
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const BarrierComponent* b = w.barriers().get(i);
        const EntityCore& e = w.entities().at(i);
        if (!b || !w.entities().live(i) || b->broken || (e.effect_bits & kEfDead) || !e.has(kEntSolid)) continue;
        // The 2D segment against the box grown by a hull (slab test), on the same floor.
        if (std::fabs(b->base.z - from.z) > 96.0f) continue;
        f32 t0 = 0.0f;
        f32 t1 = l;
        bool hit = true;
        for (u32 k = 0; k < 2 && hit; ++k) {
            const f32 o = k == 0 ? from.x : from.y;
            const f32 v = k == 0 ? u.x : u.y;
            const f32 lo = (k == 0 ? b->base.x - b->half.x : b->base.y - b->half.y) - kHullGrow;
            const f32 hi = (k == 0 ? b->base.x + b->half.x : b->base.y + b->half.y) + kHullGrow;
            if (std::fabs(v) < 1e-6f) {
                hit = o >= lo && o <= hi;
                continue;
            }
            f32 a = (lo - o) / v;
            f32 c = (hi - o) / v;
            if (a > c) std::swap(a, c);
            t0 = grim::max(t0, a);
            t1 = grim::min(t1, c);
            hit = t0 <= t1;
        }
        if (hit) return w.entities().handle_of(i);
    }
    return EntityHandle();
}

bool bot_in_slow_field(const GameWorld& w, u8 team, Vec3 p, Vec3* center, f32* radius) {
    const SpellWorld* sw = sv_spell_world(w);
    if (!sw) return false;
    for (const FieldState& f : sw->fields) {
        const EntityCore* e = w.entity(f.entity);
        if (!e || f.end_tick <= w.tick() || !(f.slow || f.no_jump) || e->team != team) continue;
        if (grim::length2d(p - f.center) > f.radius + 16.0f || std::fabs(p.z - f.center.z) > 96.0f) continue;
        *center = f.center;
        *radius = f.radius;
        return true;
    }
    return false;
}

bool bot_enemy_glyph_near(const GameWorld& w, const PlayerComponent& p, Vec3 pos, f32 margin, f32 range, Vec3* at,
                          f32* trigger) {
    const SpellWorld* sw = sv_spell_world(w);
    if (!sw || w.projectiles().size() == 0) return false;
    const Vec3 eye = spell_eye(p.pm);
    for (u32 k = 0; k < w.projectiles().size(); ++k) {
        const u32 i = w.projectiles().dense_entity(k);
        const ProjectileComponent* pc = w.projectiles().get(i);
        if (!pc || !(pc->flags & kProjectileThrown) || !pc->item || !pc->user[kGlyphArmed]) continue;
        const EntityCore& e = w.entities().at(i);
        if (e.team == p.team && e.team != kTeamNone) continue;
        const ItemSpellDef* def = sw->spells.item(pc->item - 1u);
        if (!def || def->cast[0].thrown.fuse != FuseKind::Proximity) continue;
        const f32 r = def->cast[0].thrown.trigger_radius;
        if (grim::length(e.origin - pos) > r + margin || grim::length(e.origin - eye) > range) continue;
        if (w.collision().trace(eye, e.origin, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) continue;
        *at = e.origin;
        *trigger = r;
        return true;
    }
    return false;
}

}  // namespace game

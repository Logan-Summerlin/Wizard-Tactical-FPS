// The minions GameSystem: Grave Bell skeletons (see sv_minions.h; docs/design/minions.md).
#include "game/server/sv_minions.h"

#include "engine/core/log.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"
#include "game/server/game_system.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_spell.h"
#include "game/shared/spell_cast.h"

namespace game {

namespace {

constexpr f32 kSideBySide = 40.0f;      // summoned minions stand this far apart across the throw
constexpr f32 kCornerReached = 20.0f;   // a path corner counts as reached this close (2D)
constexpr f32 kHullReach = 16.0f;       // a swing reaches attack_range past the hull's edge
constexpr f32 kSwingMargin = 1.25f;     // the target must still be this close when the swing lands
constexpr f32 kEngageVertical = 72.0f;  // swings reach this far up or down
constexpr f32 kStuckDistance = 16.0f;   // slower than this (u/s) while walking for a second: re-plan
constexpr f32 kCorpseSeconds = 1.5f;    // a collapsed minion lies this long, then is removed
constexpr u32 kLoseTargetTicks = 128;   // a target out of sight this long is given up (2 s)
constexpr u32 kReplanTicks = 64;        // an engaging minion re-plans its path every second
// Making way (minions.md 3): a teammate this close (2D, between centres: two hull halves and a
// margin) whose command keeps walking into a minion that is not fighting, for kPressTicks, makes it
// step aside for kYieldTicks: right of the teammate's way, else left, else straight away.
constexpr f32 kPressContact = 44.0f;
constexpr f32 kPressHeight = 64.0f;  // ... and no further apart in height
constexpr f32 kPressAim = 0.5f;      // its walk points at the minion within 60 degrees
constexpr u8 kPressTicks = 16;       // a quarter second: a teammate brushing past is no reason
constexpr u32 kYieldTicks = 64;
constexpr f32 kYieldClear = 48.0f;  // a way aside needs this much room (walls only)
constexpr f32 kStepLift = 18.0f;    // walls are looked for a step above the feet

struct Registry {
    MinionTable defs;
    bool loaded = false;
    MinionTiming timing;
};

Registry& registry() {
    static Registry r;
    return r;
}

void load_defs() {
    Registry& r = registry();
    r.loaded = true;
    if (grim::fs_initialized() && grim::fs_exists("defs/items.gdf")) {
        grim::Result<grim::Blob> text = grim::fs_read_text("defs/items.gdf", grim::MemTag::Temp);
        if (text && r.defs.load(text->text(), "defs/items.gdf").ok() && r.defs.count() > 0) return;
    }
    r.defs.load_builtin();
}

u32 ticks_of(f32 seconds) {
    const u32 t = seconds_to_ticks(seconds);
    return t > 0 ? t : 1u;
}

Vec3 eye_of(const MinionComponent& m) { return spell_eye(m.pm); }

void sound(GameWorld& w, EntityHandle source, std::string_view name, Vec3 at) {
    if (!name.empty()) combat_sound_event(w, source, w.config_strings().sound_index(name), at);
}

// ---- Life and death -------------------------------------------------------------------------------------

// Lies down without a death event (lifetime over, the cap, the round ended).
void collapse(GameWorld& w, u32 index) {
    MinionComponent& m = *w.minions().get(index);
    if (m.dead) return;
    EntityCore& e = w.entities().at(index);
    m.dead = true;
    m.state = MinionState::Collapse;
    m.death_tick = w.tick();
    m.health = 0.0f;
    e.flags = static_cast<u16>((e.flags & ~(kEntSolid | kEntDamageable)) | kEntDead);
    e.effect_bits |= kEfDead;
    e.velocity = Vec3();
    sound(w, w.entities().handle_of(index), sv_minion_defs().at(m.kind).death_sound.view(), e.origin);
}

// Makes room for one more minion of `kind` for `team`: the oldest collapses when a cap is full.
void enforce_caps(GameWorld& w, u8 team, u32 kind) {
    const MinionDef& d = sv_minion_defs().at(kind);
    for (u32 pass = 0; pass < 2; ++pass) {
        u32 count = 0;
        i32 oldest = -1;
        u32 oldest_tick = 0xFFFFFFFFu;
        const u32 hw = w.entities().high_water();
        for (u32 i = 0; i < hw; ++i) {
            const MinionComponent* m = w.minions().get(i);
            if (!m || m->dead) continue;
            const EntityCore& e = w.entities().at(i);
            if (pass == 0 && (e.team != team || m->kind != kind)) continue;
            ++count;
            if (e.spawn_tick < oldest_tick) {
                oldest_tick = e.spawn_tick;
                oldest = static_cast<i32>(i);
            }
        }
        const u32 cap = pass == 0 ? d.cap_per_team : kMaxMinionsAlive;
        if (count >= cap && oldest >= 0) collapse(w, static_cast<u32>(oldest));
    }
}

// ---- Navigation ---------------------------------------------------------------------------------------------

// Without a navmesh: straight along `dir` until the hull meets a wall.
u32 plan_straight(const GameWorld& w, Vec3 from, Vec3 dir, f32 advance, Vec3* path) {
    const Vec3 lift(0.0f, 0.0f, -kHullStandMins.z + 1.0f);
    const grim::TraceResult tr = w.collision().trace(from + lift, from + lift + dir * advance, kHullStandMins,
                                                     kHullStandMaxs, grim::gbsp::kMaskPlayerSolid);
    if (tr.start_solid) return 0;
    path[0] = from;
    path[1] = tr.end_pos - lift;
    return 2;
}

// The point `advance` walking units along `dir` from `from`: straight along the mesh while that
// is clear, else the end of a path toward the point the throw points at, cut at that length.
// A map without a navmesh: straight until a wall (plan_straight).
u32 plan_advance(const GameWorld& w, Vec3 from, Vec3 dir, f32 advance, Vec3* path) {
    const grim::NavMesh& nav = w.nav();
    if (!nav.loaded()) return plan_straight(w, from, dir, advance, path);
    Vec3 start;
    if (!nav.find_nearest(from, &start)) return 0;
    const Vec3 far = start + dir * advance;
    f32 frac = 0.0f;
    nav.raycast(start, far, &frac);
    Vec3 corners[kMaxMinionPath];
    Vec3 goal;
    const bool have_goal = nav.find_nearest(far, Vec3(256.0f, 256.0f, 192.0f), &goal);
    const grim::NavPath p =
        have_goal ? nav.find_path(start, goal, grim::Span<Vec3>(corners, kMaxMinionPath)) : grim::NavPath{};
    if (p.count < 2 || frac >= 0.95f || grim::dot(corners[p.count - 1] - start, dir) < advance * frac) {
        path[0] = start;
        path[1] = start + (far - start) * frac;
        return 2;
    }
    // Walk the corners up to `advance`.
    f32 left = advance;
    u32 n = 1;
    path[0] = corners[0];
    for (u32 k = 1; k < p.count && n < kMaxMinionPath; ++k) {
        const f32 seg = grim::length(corners[k] - corners[k - 1]);
        if (seg >= left) {
            path[n++] = corners[k - 1] + (corners[k] - corners[k - 1]) * (left / (seg > 0.0f ? seg : 1.0f));
            break;
        }
        left -= seg;
        path[n++] = corners[k];
    }
    return n;
}

void plan_to(GameWorld& w, MinionComponent& m, Vec3 goal) {
    m.path_count = 0;
    m.path_index = 1;
    m.path_tick = w.tick();
    Vec3 corners[kMaxMinionPath];
    const grim::NavPath p = w.nav().loaded()
                                ? w.nav().find_path(m.pm.origin, goal, grim::Span<Vec3>(corners, kMaxMinionPath))
                                : grim::NavPath{};
    if (p.count < 2) {
        m.path[0] = m.pm.origin;
        m.path[1] = goal;
        m.path_count = 2;
        return;
    }
    for (u32 k = 0; k < p.count; ++k) m.path[k] = corners[k];
    m.path_count = static_cast<u8>(p.count);
}

// ---- Perception ------------------------------------------------------------------------------------------------

bool can_see(const GameWorld& w, Vec3 eye, Vec3 at) {
    if (w.collision().trace(eye, at, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) return false;
    return !sv_vision_blocked(w, eye, at);
}

// The nearest living enemy player in sight within sight_range (invalid when none).
EntityHandle find_enemy(const GameWorld& w, const MinionComponent& m, u8 team, f32 sight_range) {
    const Vec3 eye = eye_of(m);
    EntityHandle best;
    f32 best_d = sight_range;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !p->alive || p->team == team || p->team == kTeamNone || (p->cheats & kEntNoclip)) continue;
        const f32 d = grim::length(p->pm.origin - m.pm.origin);
        if (d > best_d) continue;
        if (!can_see(w, eye, spell_eye(p->pm)) && !can_see(w, eye, p->pm.origin)) continue;
        best_d = d;
        best = w.player_handle(slot);
    }
    return best;
}

// ---- Making way --------------------------------------------------------------------------------------------------

// The horizontal direction player `p`'s last command walks in (zero when it stands).
Vec3 wish_dir(const PlayerComponent& p) {
    const UserCmd& c = p.last_cmd;
    if (c.forward == 0 && c.side == 0) return Vec3();
    const f32 yaw = usercmd_yaw(c) * grim::kPi / 180.0f;
    const Vec3 fwd(grim::det_cos(yaw), grim::det_sin(yaw), 0.0f);
    const Vec3 right(fwd.y, -fwd.x, 0.0f);  // a positive side move walks right
    return grim::normalize_or(fwd * static_cast<f32>(c.forward) + right * static_cast<f32>(c.side), Vec3());
}

// A living teammate of `team` in contact with the minion whose command walks into it; its slot, or -1.
i32 pressing_teammate(const GameWorld& w, const MinionComponent& m, u8 team) {
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !p->alive || p->team != team || (p->cheats & kEntNoclip)) continue;
        Vec3 to = m.pm.origin - p->pm.origin;
        if (grim::abs(to.z) > kPressHeight) continue;
        to.z = 0.0f;
        const f32 d = grim::length(to);
        if (d > kPressContact || d < 0.01f) continue;
        if (grim::dot(wish_dir(*p), to * (1.0f / d)) > kPressAim) return static_cast<i32>(slot);
    }
    return -1;
}

// The way aside from a teammate at `from`: right of its way, else left, else straight away; only
// walls count (the teammate is right there).
Vec3 way_aside(const GameWorld& w, const MinionComponent& m, Vec3 from) {
    Vec3 away = m.pm.origin - from;
    away.z = 0.0f;
    away = grim::normalize_or(away, Vec3(1.0f, 0.0f, 0.0f));
    const Vec3 right(away.y, -away.x, 0.0f);
    const Vec3 start = m.pm.origin + Vec3(0.0f, 0.0f, kStepLift);
    for (const Vec3 dir : {right, right * -1.0f}) {
        const grim::TraceResult tr = w.collision().trace(start, start + dir * kYieldClear, pmove_hull_mins(m.pm),
                                                         pmove_hull_maxs(m.pm), grim::gbsp::kMaskPlayerSolid);
        if (!tr.hit()) return dir;
    }
    return away;
}

// A minion advancing or guarding that a teammate keeps walking into steps aside for kYieldTicks
// (a Skeleton guarding a doorway kept a bot from its way for 10 s: bots.md 5). Afterwards a
// guarding minion guards where it stands (back on its spot it would block the way again); an
// advancing one walks on to its route's end.
void update_yield(GameWorld& w, u32 index) {
    MinionComponent& m = *w.minions().get(index);
    const u32 tick = w.tick();
    if (m.state == MinionState::Engage) m.yield_until = 0;  // an enemy in sight comes first
    if (m.yield_until != 0 && tick >= m.yield_until) {
        m.yield_until = 0;
        if (m.state == MinionState::Guard) m.goal = m.pm.origin;
        if (m.state == MinionState::Advance) plan_to(w, m, m.goal);
    }
    const bool can_yield = m.state == MinionState::Advance || m.state == MinionState::Guard;
    const i32 presser = can_yield && m.yield_until == 0 ? pressing_teammate(w, m, w.entities().at(index).team) : -1;
    if (presser < 0) {
        m.pressed = 0;
        return;
    }
    if (++m.pressed < kPressTicks) return;
    m.pressed = 0;
    m.yield_dir = way_aside(w, m, w.player(static_cast<u32>(presser))->pm.origin);
    m.yield_until = tick + kYieldTicks;
}

// ---- Thinking (think_rate) -------------------------------------------------------------------------------------

void think(GameWorld& w, u32 index, const MinionDef& d) {
    MinionComponent& m = *w.minions().get(index);
    const EntityCore& e = w.entities().at(index);
    const u32 tick = w.tick();
    m.next_think_tick = tick + ticks_of(1.0f / d.think_rate);
    if (m.state == MinionState::Rise) {
        if (tick < m.state_tick + ticks_of(d.rise_time)) return;
        m.state = MinionState::Advance;
        m.state_tick = tick;
    }
    const EntityHandle enemy = find_enemy(w, m, e.team, d.sight_range);
    if (enemy) {
        // Engage: state_tick is the last tick the target was seen.
        const bool fresh = m.target != enemy || m.state != MinionState::Engage;
        m.target = enemy;
        m.state = MinionState::Engage;
        m.state_tick = tick;
        if (fresh || tick >= m.path_tick + kReplanTicks) plan_to(w, m, w.entity(enemy)->origin);
        return;
    }
    if (m.state == MinionState::Engage && tick >= m.state_tick + kLoseTargetTicks) {
        // Lost: back to the advance's end (it guards there).
        m.target = kNullEntity;
        m.state = MinionState::Advance;
        m.state_tick = tick;
        plan_to(w, m, m.goal);
    }
    if (m.state == MinionState::Advance && m.path_index >= m.path_count) {
        m.state = MinionState::Guard;
        m.state_tick = tick;
    }
    // Walking but barely moving for a second (a teammate or a Barrier in the way): plan again.
    const bool walking = m.state == MinionState::Advance || m.state == MinionState::Engage;
    if (walking && tick >= m.path_tick + grim::kTickRate && grim::length2d(m.pm.velocity) < kStuckDistance) {
        const EntityCore* t = w.entity(m.target);
        plan_to(w, m, m.state == MinionState::Engage && t ? t->origin : m.goal);
    }
}

// ---- Moving and swinging (every tick) --------------------------------------------------------------------------

// Where the minion walks this tick (false: it stands).
bool steer_point(const GameWorld& w, MinionComponent& m, Vec3* out) {
    if (m.yield_until > w.tick()) {
        *out = m.pm.origin + m.yield_dir * kYieldClear;
        return true;
    }
    if (m.state == MinionState::Rise || m.state == MinionState::Collapse || m.state == MinionState::Guard) return false;
    if (m.state == MinionState::Engage) {
        const EntityCore* t = w.entity(m.target);
        if (t && can_see(w, eye_of(m), t->origin)) {
            *out = t->origin;
            return true;
        }
    }
    while (m.path_index < m.path_count && grim::length2d(m.path[m.path_index] - m.pm.origin) < kCornerReached) {
        ++m.path_index;
    }
    if (m.path_index >= m.path_count) return false;
    *out = m.path[m.path_index];
    return true;
}

void swing(GameWorld& w, u32 index, const MinionDef& d) {
    MinionComponent& m = *w.minions().get(index);
    const u32 tick = w.tick();
    const PlayerComponent* t = w.player(static_cast<u32>(w.player_slot(m.target)));
    const bool live = w.player_slot(m.target) >= 0 && t && t->alive;
    const f32 reach = d.attack_range + kHullReach;
    const Vec3 to = live ? t->pm.origin - m.pm.origin : Vec3();
    const bool in_reach = live && grim::length2d(to) <= reach && grim::abs(to.z) <= kEngageVertical;
    if (m.swing_tick != 0 && tick >= m.swing_tick) {
        // The swing lands only on a target still in reach (backpedalling out of the wind-up works).
        m.swing_tick = 0;
        if (live && grim::length2d(to) <= reach * kSwingMargin && grim::abs(to.z) <= kEngageVertical) {
            DamageInfo info;
            info.amount = d.damage;
            info.attacker = w.entity(m.owner) ? m.owner : kNullEntity;
            info.inflictor = w.entities().handle_of(index);
            info.type = DamageType::Martial;
            info.item = m.item;
            info.point = t->pm.origin;
            info.direction = grim::normalize_or(to, Vec3(1.0f, 0.0f, 0.0f));
            w.apply_damage(m.target, info);
        }
        return;
    }
    if (m.swing_tick == 0 && in_reach && tick >= m.next_swing_tick) {
        m.swing_tick = tick + ticks_of(d.windup);
        m.next_swing_tick = tick + ticks_of(d.attack_interval);
        sound(w, w.entities().handle_of(index), d.swing_sound.view(), m.pm.origin);
    }
}

void move(GameWorld& w, u32 index, const MinionDef& d) {
    MinionComponent& m = *w.minions().get(index);
    EntityCore& e = w.entities().at(index);
    const EntityHandle self = w.entities().handle_of(index);
    UserCmd cmd;
    Angles view(0.0f, e.angles.yaw, 0.0f);
    Vec3 point;
    const bool walk = m.swing_tick == 0 && steer_point(w, m, &point);
    if (walk) {
        const Vec3 to(point.x - m.pm.origin.x, point.y - m.pm.origin.y, 0.0f);
        if (grim::length_sq(to) > 1.0f) view = grim::vec_to_angles(to);
        // Close enough to swing: stop at the target instead of pushing into it.
        const EntityCore* t = m.state == MinionState::Engage ? w.entity(m.target) : nullptr;
        const bool arrived = t && grim::length2d(t->origin - m.pm.origin) <= d.attack_range;
        cmd.forward = arrived ? i8{0} : kMoveAxisMax;
    } else if (const EntityCore* t = w.entity(m.target); t && m.state == MinionState::Engage) {
        view = grim::vec_to_angles(t->origin - m.pm.origin);  // face the swing
        view.pitch = 0.0f;
    }
    usercmd_set_angles(cmd, view);
    PmoveBox boxes[kMaxCharacters + kMaxBarriers];
    u32 owners[kMaxCharacters + kMaxBarriers];
    const u32 n = w.build_character_boxes(self, boxes, owners, kMaxCharacters + kMaxBarriers);
    CollisionPmoveWorld pw(&w.collision());
    pw.set_boxes(grim::Span<const PmoveBox>(boxes, n));
    PmoveInput in;
    in.cmd = &cmd;
    in.max_speed = d.move_speed;
    pmove_run(m.pm, in, w.move_vars(), pw, nullptr);
    e.origin = m.pm.origin;
    e.velocity = m.pm.velocity;
    e.mins = pmove_hull_mins(m.pm);
    e.maxs = pmove_hull_maxs(m.pm);
    e.angles = Angles(0.0f, usercmd_yaw(cmd), 0.0f);
    // The client animates from the state: anim_seq = MinionState, anim_cycle = 255 during a wind-up.
    e.anim_seq = static_cast<u16>(m.state);
    e.anim_cycle = m.swing_tick != 0 ? u8{255} : u8{0};
}

void run_minion(GameWorld& w, u32 index) {
    MinionComponent& m = *w.minions().get(index);
    const MinionDef& d = sv_minion_defs().at(m.kind);
    const u32 tick = w.tick();
    if (m.dead) {
        if (tick >= m.death_tick + ticks_of(kCorpseSeconds)) w.free_entity(w.entities().handle_of(index));
        return;
    }
    const bool round_over = game_rules_sunder(w.rules()) && w.sunder().phase != MatchPhase::Live &&
                            w.sunder().phase != MatchPhase::RiftPlanted && w.sunder().phase != MatchPhase::Warmup;
    if (tick >= m.end_tick || round_over) {
        collapse(w, index);
        return;
    }
    if (tick >= m.next_think_tick) think(w, index, d);
    update_yield(w, index);
    if (m.state == MinionState::Engage) swing(w, index, d);
    move(w, index, d);
}

// ---- Hooks ----------------------------------------------------------------------------------------------------------

void hook_map_load(GameWorld& w, void*) {
    if (!registry().loaded) load_defs();
    registry().timing = MinionTiming{};
    GRIM_UNUSED(w);
}

void hook_tick_end(GameWorld& w, void*) {
    if (w.minions().size() == 0) {
        registry().timing.alive = 0;
        return;
    }
    const f64 start = grim::time_seconds();
    u32 alive = 0;
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const MinionComponent* m = w.minions().get(i);
        if (!m || !w.entities().live(i)) continue;
        alive += m->dead ? 0u : 1u;
        run_minion(w, i);
    }
    MinionTiming& t = registry().timing;
    t.alive = alive;
    t.last_ms = (grim::time_seconds() - start) * 1000.0;
    t.max_ms = t.last_ms > t.max_ms ? t.last_ms : t.max_ms;
    t.total_ms += t.last_ms;
    ++t.ticks;
}

}  // namespace

const MinionTable& sv_minion_defs() {
    if (!registry().loaded) load_defs();
    return registry().defs;
}

const MinionTiming& sv_minion_timing() { return registry().timing; }

u32 sv_minions_summon(GameWorld& w, EntityHandle owner, u16 item, const SummonDef& summon, Vec3 at, Vec3 dir) {
    const MinionTable& defs = sv_minion_defs();
    const i32 kind = defs.find_id(summon.minion.view());
    if (kind < 0) {
        game_log(w, grim::LogLevel::Warn, "minions: unknown minion '%s'", summon.minion.c_str());
        return 0;
    }
    const MinionDef& d = defs.at(static_cast<u32>(kind));
    const EntityCore* oe = w.entity(owner);
    const u8 team = oe ? oe->team : static_cast<u8>(kTeamNone);
    Vec3 path[kMaxMinionPath];
    const u32 path_count = plan_advance(w, at, dir, summon.advance, path);
    const Vec3 side(-dir.y, dir.x, 0.0f);
    u32 raised = 0;
    for (u32 k = 0; k < summon.count; ++k) {
        enforce_caps(w, team, static_cast<u32>(kind));
        const EntityHandle h = w.spawn_entity(EntityType::Minion, "minion_skeleton");
        MinionComponent* m = h ? w.minions().add(h.index()) : nullptr;
        if (!m) {
            if (h) w.free_entity(h);
            break;
        }
        const f32 offset = (static_cast<f32>(k) - 0.5f * static_cast<f32>(summon.count - 1)) * kSideBySide;
        Vec3 spot = at + side * offset;
        if (w.nav().loaded()) w.nav().find_nearest(spot, &spot);
        *m = MinionComponent{};
        m->kind = static_cast<u8>(kind);
        m->health = d.health;
        m->max_health = d.health;
        m->kill_reward = d.kill_reward;
        m->item = item;
        m->owner = owner;
        m->state_tick = w.tick();
        m->end_tick = w.tick() + ticks_of(summon.lifetime);
        m->next_think_tick = w.tick() + (h.index() % 6u);  // staggered thinking
        m->dir = dir;
        m->goal = path_count > 0 ? path[path_count - 1] : at;
        m->path_count = static_cast<u8>(path_count);
        m->path_index = 1;
        for (u32 i = 0; i < path_count; ++i) m->path[i] = path[i] + side * offset;
        m->pm = pmove_spawn_state(spot + Vec3(0.0f, 0.0f, -kHullStandMins.z + 1.0f));
        CollisionPmoveWorld pw(&w.collision());
        pmove_drop_to_floor(m->pm, w.move_vars(), pw, 128.0f);
        EntityCore& e = *w.entity(h);
        e.flags = static_cast<u16>(e.flags | kEntSolid | kEntDamageable);
        e.team = team;
        e.owner = owner;
        e.origin = m->pm.origin;
        e.mins = kHullStandMins;
        e.maxs = kHullStandMaxs;
        e.angles = grim::vec_to_angles(dir);
        if (!d.model.empty()) e.model_id = w.config_strings().model_index(d.model.view());
        ++raised;
    }
    if (raised) sound(w, kNullEntity, d.rise_sound.view(), at);
    return raised;
}

void sv_minions_init() {
    GameSystem s;
    s.name = "minions";
    s.order = 120;
    s.on_map_load = hook_map_load;
    s.on_tick_end = hook_tick_end;
    register_game_system(s);
}

void sv_minions_shutdown() { unregister_game_system("minions"); }

}  // namespace game

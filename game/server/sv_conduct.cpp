// The signs of the conduct monitor (see sv_conduct.h).
#include "game/server/sv_conduct.h"

#include <cmath>
#include <cstring>

#include "engine/core/log.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_spell.h"
#include "game/shared/effect_events.h"

namespace game {

namespace {

struct SignRule {
    const char* name;
    u32 seen;   // occasions before anything is said
    f32 share;  // of them that show the pattern
};
// Between what tests/unit/spells/conduct_test.cpp measures for hands, good, slow and on a slow computer, and for
// programs. They are asked after every command, so hands must not reach them at any moment of a match.
constexpr SignRule kRules[kConductSignCount] = {
    {"round trips", 20, 0.1f}, {"one-tick snaps", 10, 0.75f}, {"instant reactions", 8, 0.6f},
    {"same point", 12, 0.5f},  {"locked aim", 96, 0.4f},
};

constexpr f32 kNearAim = 15.0f;       // degrees from the aim within which an enemy counts as the target
constexpr f32 kRoundTrip = 3.0f;      // the least jump of a round trip
constexpr f32 kFlick = 5.0f;          // the least turn before a cast that makes it a flick ...
constexpr u32 kFlickSamples = 16;     // ... within this many commands
constexpr u32 kPauseSamples = 16;     // commands without a cast before one that starts a burst
constexpr u32 kSnapNeighbours = 4;    // commands around a snap in which the view stands still
constexpr f32 kStillTurn = 0.5f;      // degrees a view held still may move in all
constexpr u32 kStillSamples = 8;      // commands it has been still before an enemy appears
constexpr u32 kReactionSamples = 32;  // a cast later than that is not a reaction
constexpr u32 kInstantSamples = 7;    // 109 ms: nobody sees, decides and presses in that time
constexpr f32 kSamePoint = 0.2f;      // radii of a head between the ends of two flicks
constexpr f32 kLockTurn = 0.15f;      // degrees an enemy has to move in a tick
constexpr f32 kExact = 0.1f;          // the same angle: within this share of it ...
constexpr f32 kAngleSteps = 0.011f;   // ... and two steps of a command's angles
constexpr f32 kBodyMiddle = 40.0f;    // units above the feet ...
constexpr f32 kBodyTop = 70.0f;
constexpr f32 kBodySide = 14.0f;  // ... and to the side of the middle

// The turn from direction `a` to direction `b` (pitch, yaw), as seen: a yaw counts less near the poles.
struct Turn {
    f32 pitch = 0.0f, yaw = 0.0f;
    f32 size() const { return std::sqrt(pitch * pitch + yaw * yaw); }
};
Turn turn_between(const f32 (&a)[2], const f32 (&b)[2]) {
    const f32 scale = std::cos(grim::deg_to_rad(0.5f * (a[0] + b[0])));
    return {b[0] - a[0], grim::angle_normalize180(b[1] - a[1]) * scale};
}
bool same_turn(const Turn& turn, const Turn& want) {
    const Turn rest{turn.pitch - want.pitch, turn.yaw - want.yaw};
    return rest.size() <= kExact * want.size() + kAngleSteps;
}

void set_direction(f32 (&out)[2], Vec3 dir) {
    const grim::Angles a = grim::vec_to_angles(dir);
    out[0] = grim::angle_normalize180(a.pitch);
    out[1] = a.yaw;
}

bool cast_this_tick(const GameWorld& w, EntityHandle player) {
    for (const GameEvent& e : w.events()) {
        if (e.type == GameEventType::Spell && e.entity == player && (e.flags & kSpellEvKindMask) == kSpellEvCast)
            return true;
    }
    return false;
}

bool wall_between(const GameWorld& w, Vec3 a, Vec3 b) {
    return w.collision().trace_model(0, a, b, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
}

// Whether the head, the middle or a side of a body at `feet` can be seen from `eye`.
bool body_in_sight(const GameWorld& w, Vec3 eye, Vec3 feet) {
    const Vec3 middle = feet + Vec3(0.0f, 0.0f, kBodyMiddle);
    const Vec3 to = middle - eye;
    const Vec3 side = grim::normalize_or(Vec3(-to.y, to.x, 0.0f), Vec3(0.0f, 1.0f, 0.0f)) * kBodySide;
    for (const Vec3 at : {middle, middle - side, middle + side, feet + Vec3(0.0f, 0.0f, kBodyTop)}) {
        if (!wall_between(w, eye, at)) return true;
    }
    return false;
}

// The enemy of `p` nearest to the direction `aim` at time `t`, as their client showed them.
bool nearest_enemy(const GameWorld& w, const SpellWorld& sw, const PlayerComponent& p, Vec3 eye, Vec3 aim, f64 t,
                   LagCompRecord* out) {
    f32 best = std::cos(grim::deg_to_rad(kNearAim));
    bool found = false;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* e = w.player(slot);
        if (!e || slot == p.slot || (e->team == p.team && p.team != kTeamNone)) continue;
        LagCompRecord r;
        if (!sw.history.sample(GameWorld::player_entity_index(slot), w.player_handle(slot).value, t, &r)) continue;
        if (!r.alive) continue;
        const f32 along = grim::dot(grim::normalize_or(r.feet + Vec3(0.0f, 0.0f, kBodyMiddle) - eye, Vec3(0.0f)), aim);
        if (along <= best) continue;
        best = along;
        found = true;
        *out = r;
    }
    return found;
}

}  // namespace

bool conduct_stands_out(ConductSign sign, const ConductCount& count) {
    const SignRule& rule = kRules[static_cast<u32>(sign)];
    return count.seen >= rule.seen && static_cast<f32>(count.odd) >= rule.share * static_cast<f32>(count.seen);
}

u32 conduct_signs(const Conduct& conduct) {
    u32 n = 0;
    for (u32 i = 0; i < kConductSignCount; ++i) {
        n += conduct_stands_out(static_cast<ConductSign>(i), conduct.signs[i]) ? 1u : 0u;
    }
    return n;
}

namespace {

void log_conduct(const char* name, const Conduct& conduct) {
    char line[320] = "";
    for (u32 i = 0; i < kConductSignCount; ++i) {
        const ConductCount& c = conduct.signs[i];
        const usize used = std::strlen(line);
        grim::str_format(line + used, sizeof(line) - used, "%s%s %u/%u%s", i ? ", " : "", kRules[i].name, c.odd, c.seen,
                         conduct_stands_out(static_cast<ConductSign>(i), c) ? " (!)" : "");
    }
    const u32 signs = conduct_signs(conduct);
    if (signs >= kConductKick) {
        grim::log_warn("conduct: %s: aims like a program, %u signs stand out: %s", name, signs, line);
    } else {
        grim::log_info("conduct: %s: %s", name, line);
    }
}

}  // namespace

// ---- One command ----

// Fills in what the command was aimed at, in the world that the player's client showed them. `still`: the view has not
// moved, so it matters since when the enemy can be seen.
void ConductMonitor::observe(const GameWorld& w, const PlayerComponent& p, bool still, Sample& s) {
    const UserCmd& cmd = p.last_cmd;
    s.cast = cast_this_tick(w, w.player_handle(p.slot));
    const SpellWorld* sw = sv_spell_world(w);
    if (!sw || !sw->hitboxes) return;
    const u32 now = w.tick() - 1;
    const f64 t = sw->settings.unlag
                      ? LagCompensator::target_time(cmd, now, sw->settings.max_unlag, s.cast ? cmd.fire_fraction : 0u)
                      : static_cast<f64>(now);
    const Vec3 eye = spell_eye(p.pm);
    const f32 aim[2] = {s.view[0] - s.drift[0], s.view[1] - s.drift[1]};
    const Vec3 dir = grim::angles_forward(grim::Angles(aim[0], aim[1], 0.0f));
    LagCompRecord enemy;
    if (!nearest_enemy(w, *sw, p, eye, dir, t, &enemy)) return;
    s.enemy = enemy.handle;
    const Vec3 middle = enemy.feet + Vec3(0.0f, 0.0f, kBodyMiddle);
    set_direction(s.to_enemy, middle - eye);
    CharacterHitboxSet set;
    sw->hitboxes->place(static_cast<HitboxPose>(enemy.pose), enemy.feet, enemy.yaw, set);
    const Vec3 end = eye + dir * (grim::length(middle - eye) + 64.0f);
    HitboxHit hit;
    s.on = trace_hitbox_set(eye, end, set, 0.0f, &hit) && !wall_between(w, eye, eye + (end - eye) * hit.fraction);
    s.in_sight = s.on || !still || body_in_sight(w, eye, enemy.feet);
    for (u32 i = 0; i < set.count; ++i) {
        if (set.groups[i] != kHitHead) continue;
        const grim::Obb& head = set.boxes[i];
        f32 to_head[2];
        set_direction(to_head, head.center - eye);
        const f32 radius = grim::length(head.half_extents) / std::sqrt(3.0f);
        const f32 degrees = grim::rad_to_deg(radius / grim::max(grim::length(head.center - eye), 1.0f));
        const Turn off = turn_between(to_head, aim);
        s.from_head[0] = off.pitch / degrees;
        s.from_head[1] = off.yaw / degrees;
        break;
    }
}

// ---- The signs ----

// A cast that starts a burst and ends a turn: did the view snap there, and to where on the body?
void ConductMonitor::judge_flick(Track& t) {
    const Sample& cast = t.at(0);
    if (!cast.on || t.size() <= kFlickSamples + 1) return;
    f32 turns[kFlickSamples];
    f32 total = 0.0f;
    u32 biggest = 0;
    for (u32 i = 0; i < kFlickSamples; ++i) {
        turns[i] = turn_between(t.at(i + 1).view, t.at(i).view).size();
        total += turns[i];
        if (turns[i] > turns[biggest]) biggest = i;
    }
    if (total < kFlick) return;
    f32 beside = 0.0f;
    for (u32 i = 0; i < kFlickSamples; ++i) {
        const u32 apart = i > biggest ? i - biggest : biggest - i;
        if (apart != 0 && apart <= kSnapNeighbours) beside = grim::max(beside, turns[i]);
    }
    ConductCount& snaps = t[ConductSign::Snap];
    ++snaps.seen;
    const bool arrived = t.at(biggest).on && !t.at(biggest + 1).on;
    if (turns[biggest] >= kFlick && beside <= 0.2f * turns[biggest] && arrived) ++snaps.odd;

    if (t.has_point) {
        ConductCount& points = t[ConductSign::SamePoint];
        ++points.seen;
        const Turn apart{cast.from_head[0] - t.point[0], cast.from_head[1] - t.point[1]};
        if (apart.size() <= kSamePoint) ++points.odd;
    }
    t.has_point = true;
    t.point[0] = cast.from_head[0];
    t.point[1] = cast.from_head[1];
}

// A cast that starts a burst from a view held still: since when could the enemy be seen?
void ConductMonitor::judge_reaction(Track& t) {
    const Sample& cast = t.at(0);
    if (!cast.on) return;
    u32 age = 1;
    while (age < t.size() && t.at(age).in_sight && t.at(age).enemy == cast.enemy) ++age;
    if (age > kReactionSamples || t.size() <= age + kStillSamples) return;
    f32 total = 0.0f;
    for (u32 i = 0; i < age + kStillSamples; ++i) total += turn_between(t.at(i + 1).view, t.at(i).view).size();
    if (total > kStillTurn) return;
    ConductCount& c = t[ConductSign::Reaction];
    ++c.seen;
    if (age <= kInstantSamples) ++c.odd;
}

void ConductMonitor::judge(Track& t) {
    // One command late: the view after the cast is part of the sign.
    if (t.size() >= 3 && t.at(1).cast && t.at(1).on) {
        ConductCount& c = t[ConductSign::RoundTrip];
        ++c.seen;
        const f32 there = turn_between(t.at(2).view, t.at(1).view).size();
        const f32 back = turn_between(t.at(1).view, t.at(0).view).size();
        const f32 left = turn_between(t.at(2).view, t.at(0).view).size();
        if (grim::min(there, back) >= kRoundTrip && left <= 0.25f * grim::min(there, back)) ++c.odd;
    }
    if (t.size() < 2) return;
    const Sample& now = t.at(0);
    const Sample& last = t.at(1);
    if (now.on && last.on && now.enemy == last.enemy) {
        const Turn moved = turn_between(last.to_enemy, now.to_enemy);
        if (moved.size() >= kLockTurn) {
            ConductCount& c = t[ConductSign::Lock];
            ++c.seen;
            const f32 from[2] = {last.view[0] - last.drift[0], last.view[1] - last.drift[1]};
            const f32 to[2] = {now.view[0] - now.drift[0], now.view[1] - now.drift[1]};
            if (same_turn(turn_between(from, to), moved)) ++c.odd;
        }
    }
    if (!now.cast) return;
    u32 pause = 1;
    while (pause < t.size() && pause <= kPauseSamples && !t.at(pause).cast) ++pause;
    if (pause > kPauseSamples) {
        judge_flick(t);
        judge_reaction(t);
    }
}

// ---- The monitor ----

void ConductMonitor::end(Track& t) {
    if (t.player && conduct_signs(t.conduct) > 0) log_conduct(t.name.c_str(), t.conduct);
    t = Track{};
}

const Conduct* ConductMonitor::of(u32 slot) const {
    return slot < kMaxPlayers && tracks_[slot].player ? &tracks_[slot].conduct : nullptr;
}

void ConductMonitor::report() const {
    u32 humans = 0;
    for (const Track& t : tracks_) {
        if (!t.player) continue;
        ++humans;
        log_conduct(t.name.c_str(), t.conduct);
    }
    if (humans == 0) grim::log_info("conduct: no human has played");
}

void ConductMonitor::after_tick(const GameWorld& w) {
    GRIM_PROFILE_SCOPE("conduct");
    if (world_ != &w || w.tick() <= tick_) {
        for (Track& t : tracks_) end(t);
        world_ = &w;
    }
    tick_ = w.tick();
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        Track& t = tracks_[slot];
        const PlayerComponent* p = w.player(slot);
        const u32 player = p && !p->bot ? w.player_handle(slot).value : 0;
        if (t.player != player) {
            end(t);
            if (!player) continue;
            t.player = player;
            t.name = p->name;
        }
        if (!player) continue;
        const UserCmd& cmd = p->last_cmd;
        if (!p->alive || p->forced_angles_seq != t.forced_angles) {
            t.forced_angles = p->forced_angles_seq;  // a spawn or a teleporter turned the view
            t.count = 0;
            continue;
        }
        // The server repeats the last command while the next one is late; one that was lost leaves a gap.
        if (t.count && cmd.command_number == t.at(0).number) continue;
        if (t.count && cmd.command_number != t.at(0).number + 1) t.count = 0;
        Sample s;
        s.number = cmd.command_number;
        s.drift[0] = t.drift[0];
        s.drift[1] = t.drift[1];
        t.drift[0] = p->spell.drift_pitch;
        t.drift[1] = p->spell.drift_yaw;
        s.view[0] = usercmd_pitch(cmd);
        s.view[1] = usercmd_yaw(cmd);
        const bool still = t.count && turn_between(t.at(0).view, s.view).size() <= kStillTurn;
        observe(w, *p, still, s);
        t.add(s);
        judge(t);
    }
}

}  // namespace game

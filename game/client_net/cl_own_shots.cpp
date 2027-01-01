// The own player's projectiles (see cl_own_shots.h).
#include "game/client_net/cl_own_shots.h"

#include "game/shared/projectile.h"
#include "game/shared/thrown.h"

namespace game {

namespace {

// A shot is ahead of the others' time by the round trip and the buffers. It loses that lead over this many times as
// long, so it flies at four fifths of its speed meanwhile.
constexpr f64 kLeadShare = 5.0;
constexpr f64 kUnconfirmedTicks = 4.0;  // how long after its launch in the others' time the server may stay silent

const EntityState* find(grim::Span<const SnapshotEntity> entities, u32 handle) {
    for (const SnapshotEntity& e : entities) {
        if (e.state.handle == handle) return &e.state;
    }
    return nullptr;
}

}  // namespace

Vec3 stop_at_walls(const grim::CollisionWorld& world, grim::Span<const SnapshotEntity> entities, Vec3 from, Vec3 to) {
    const grim::TraceResult tr = world.trace(from, to, Vec3(), Vec3(), grim::gbsp::kMaskShot);
    if (tr.start_solid) return to;
    Vec3 end = tr.end_pos;
    for (const SnapshotEntity& e : entities) {
        const EntityState& s = e.state;
        if (s.type != static_cast<u8>(EntityType::Barrier) || s.solid != static_cast<u8>(SolidKind::Box)) continue;
        const f32 way = grim::length(end - from);
        if (!(way > 0.0f)) break;
        const Vec3 dir = (end - from) * (1.0f / way);
        const Vec3 mins(s.mins[0], s.mins[1], s.mins[2]), maxs(s.maxs[0], s.maxs[1], s.maxs[2]);
        f32 t = 0.0f;
        Vec3 normal;
        if (grim::ray_vs_aabb(from, dir, way, s.origin + mins, s.origin + maxs, &t, &normal)) end = from + dir * t;
    }
    return end;
}

void OwnShots::launch(const ItemSpellDef& def, const SpellShot& shot, Vec3 velocity, const MoveVars& vars,
                      u16 flight_fx) {
    const CastDef& cd = def.cast[shot.cast];
    const f32 gravity = projectile_gravity(cd, vars.gravity);
    Shot& s = shots_[next_];
    const u32 place = next_;
    next_ = (next_ + 1) % kMaxOwnShots;
    s = Shot{};
    s.command = shot.command_number;
    s.start_tick = static_cast<u32>(shot.time / kSubTicks);
    EntityState& e = s.state;
    e.number = static_cast<u16>(kOwnShotEntityBase + place);
    e.type = static_cast<u8>(EntityType::Projectile);
    e.handle = shot.command_number;  // a new shot in the same place is a new entity
    e.anim_seq = flight_fx;
    if (shot.delivery == CastDelivery::Thrown) {
        e.pos = thrown_launch(shot.origin, shot.dir, cd.speed * shot.power, velocity, gravity, shot.time).traj;
    } else {
        const f32 speed = cd.draw.time > 0.0f ? grim::lerp(cd.draw.speed_min, cd.speed, shot.power) : cd.speed;
        e.pos = projectile_trajectory(shot.origin, shot.dir, speed, gravity, shot.time);
    }
    e.origin = shot.origin;
    e.velocity = trajectory_velocity(e.pos, s.start_tick);
}

void OwnShots::confirm(const GameEvent& e) {
    for (Shot& s : shots_) {
        if (s.command && s.command == e.command) s.handle = e.other.value;
    }
}

bool OwnShots::shows(u32 handle) const {
    for (const Shot& s : shots_) {
        if (s.command && s.handle == handle) return true;
    }
    return false;
}

void OwnShots::move(Shot& s, f64 shown, f64 own, grim::Span<const SnapshotEntity> newest,
                    const grim::CollisionWorld& world) {
    EntityState& e = s.state;
    const f64 lead = own - shown;
    const f64 age = own - static_cast<f64>(s.start_tick);
    const f64 kept = lead > 0.0 ? grim::clamp(1.0 - age / (lead * kLeadShare), 0.0, 1.0) : 0.0;
    const f64 at = shown + lead * kept;
    const Vec3 to = trajectory_position_at(e.pos, static_cast<f32>(at));
    e.velocity = trajectory_velocity(e.pos, at > 0.0 ? static_cast<u32>(at) : 0u);
    if (kept == 0.0) {
        e.origin = to;  // the server's place
        return;
    }
    // Never through a wall: it waits there until the server says what came of it.
    e.origin = stop_at_walls(world, newest, e.origin, to);
}

void OwnShots::advance(f64 shown, f64 own, grim::Span<const SnapshotEntity> newest,
                       grim::Span<const SnapshotEntity> current, const grim::CollisionWorld& world) {
    for (Shot& s : shots_) {
        if (!s.command) continue;
        const EntityState* now = s.handle ? find(newest, s.handle) : nullptr;
        const EntityState* then = s.handle ? find(current, s.handle) : nullptr;
        // Over when the others' time has reached a moment without it: it went off, or the server never cast it.
        const bool launched = shown > static_cast<f64>(s.start_tick) + (s.handle ? 1.0 : kUnconfirmedTicks);
        if (launched && !then) {
            s = Shot{};
            continue;
        }
        if (const EntityState* known = now ? now : then) {
            EntityState e = *known;
            e.number = s.state.number;
            e.handle = s.state.handle;
            e.origin = s.state.origin;
            // At rest it is a thing on the floor like any other, once everybody can see it there.
            if (e.pos.type == TrajectoryType::Stationary && then && then->pos.type == TrajectoryType::Stationary) {
                s = Shot{};
                continue;
            }
            s.state = e;
        }
        move(s, shown, own, newest, world);
    }
}

}  // namespace game

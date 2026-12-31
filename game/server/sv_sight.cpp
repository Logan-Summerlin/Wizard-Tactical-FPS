// Occlusion between characters (see sv_sight.h).
#include "game/server/sv_sight.h"

#include "engine/core/memory.h"
#include "engine/core/profile.h"

namespace game {

namespace {

// What passes before a client shows a snapshot, apart from the way there: two ticks of interpolation, up to three
// commands waiting at the server, a lost snapshot and the ticks between two looks.
constexpr f32 kShowSeconds = 8.0f / 64.0f;
constexpr f32 kMaxDelaySeconds = 0.15f;  // of the network; a client cannot see further ahead by lagging more
constexpr u32 kSeenTicks = 8;            // how long an answer "could be seen" holds
constexpr u32 kHiddenTicks = 2;          // ... and "could not"
constexpr f32 kTouchDistance = 64.0f;    // bodies this close collide: prediction needs them
constexpr f32 kEyeRoom = 4.0f;           // half the box an eye is swept with
constexpr f32 kJumpRise = 45.0f;         // how much a jump lifts the eye at most
constexpr f32 kBodyMargin = 20.0f;       // a focus and an arm reach out of the hull
constexpr f32 kHeadMargin = 16.0f;       // so does a staff at the top
constexpr u32 kExtraRays = 8;            // rays of a look that change from look to look: they find narrow gaps

// How far a player can move from where they stand within `seconds`, starting with `speed`.
f32 reach(const MoveVars& vars, f32 speed, f32 top_speed, f32 seconds) {
    const f32 gained = 0.5f * vars.accelerate * top_speed * seconds * seconds;
    return grim::min(speed * seconds + gained, grim::max(speed, top_speed) * seconds) + kEyeRoom;
}

// Sweeps an eye from `from` by `move` through the walls of the map; it slides along the first one it meets.
Vec3 sweep_eye(const GameWorld& w, Vec3 from, Vec3 move) {
    const Vec3 box(kEyeRoom);
    const grim::CollisionWorld& collision = w.collision();
    const grim::TraceResult tr = collision.trace_model(0, from, from + move, -box, box, grim::gbsp::kMaskPlayerSolid);
    if (!tr.hit() || tr.all_solid) return tr.end_pos;
    Vec3 rest = move * (1.0f - tr.fraction);
    rest -= tr.normal * grim::dot(rest, tr.normal);
    return collision.trace_model(0, tr.end_pos, tr.end_pos + rest, -box, box, grim::gbsp::kMaskPlayerSolid).end_pos;
}

// Element `i` of a sequence that fills [0, 1) evenly, whatever its length (the golden ratio's).
f32 spread_01(u32 i, f32 step) {
    const f32 x = static_cast<f32>(i & 0xFFFu) * step;
    return x - static_cast<f32>(static_cast<i32>(x));
}

}  // namespace

void CharacterSight::release() {
    if (map_) grim::mem_delete(map_);
    map_ = nullptr;
}

void CharacterSight::reset(const GameWorld& w) {
    release();
    map_ = grim::mem_new<MapSight>(grim::MemTag::Network, w, grim::MemTag::Network);
    for (Eyes& e : eyes_) e.tick = 0xFFFFFFFFu;
    for (auto& row : pairs_) {
        for (Pair& p : row) p = Pair{};
    }
    stats_ = SightStats{};
}

const CharacterSight::Eyes& CharacterSight::eyes_of(const GameWorld& w, u32 viewer_slot) {
    Eyes& e = eyes_[viewer_slot];
    if (e.tick == w.tick()) return e;
    e.tick = w.tick();
    const PlayerComponent& p = *w.player(viewer_slot);
    const MoveVars& vars = w.move_vars();
    const f32 seconds = grim::min(delay_[viewer_slot], kMaxDelaySeconds) + kShowSeconds;
    const f32 run = reach(vars, grim::length2d(p.pm.velocity), w.player_max_speed(p), seconds);
    const Vec3 eye = pmove_eye_position(p.pm);
    e.at[0] = eye;
    for (u32 i = 0; i < kDirections; ++i) {
        const f32 angle = static_cast<f32>(i) * (grim::kTwoPi / static_cast<f32>(kDirections));
        e.at[1 + i] = sweep_eye(w, eye, Vec3(grim::det_cos(angle) * run, grim::det_sin(angle) * run, 0.0f));
    }
    // Standing up and jumping; crouching and falling.
    const f32 fall = grim::max(-p.pm.velocity.z, 0.0f) * seconds;
    const f32 rise = grim::max(p.pm.velocity.z * seconds, kJumpRise);
    const f32 stand = kHullStandMaxs.z - kHullDuckMaxs.z;
    e.at[1 + kDirections] = sweep_eye(w, eye, Vec3(0.0f, 0.0f, rise + (pmove_ducked(p.pm) ? stand : 0.0f)));
    e.at[2 + kDirections] = sweep_eye(w, eye, Vec3(0.0f, 0.0f, -(fall + (pmove_ducked(p.pm) ? 0.0f : stand))));
    return e;
}

bool CharacterSight::look(const Eyes& eyes, const EntityCore& target, u32 tick) {
    ++stats_.tested;
    const auto sees = [&](Vec3 from, Vec3 to) {
        ++stats_.rays;
        return map_->clear_of_walls(from, to);
    };
    const Vec3 eye = eyes.at[0];
    const Vec3 body = target.origin;
    const Vec3 ahead = grim::normalize_or(Vec3(body.x - eye.x, body.y - eye.y, 0.0f), Vec3(1.0f, 0.0f, 0.0f));
    const Vec3 side(-ahead.y, ahead.x, 0.0f);
    const Vec3 wide = side * (target.maxs.x + kBodyMargin);
    const Vec3 head = body + Vec3(0.0f, 0.0f, target.maxs.z + kHeadMargin);
    const Vec3 feet = body + Vec3(0.0f, 0.0f, target.mins.z + 4.0f);
    // From where the player stands.
    for (const Vec3 to : {head, body, body - wide, body + wide, feet, head - wide, head + wide}) {
        if (sees(eye, to)) return true;
    }
    // From the ends of a sidestep, a jump and a crouch.
    u32 left = 1;
    u32 right = 1;
    for (u32 i = 2; i <= kDirections; ++i) {
        if (grim::dot(eyes.at[i] - eye, side) > grim::dot(eyes.at[left] - eye, side)) left = i;
        if (grim::dot(eyes.at[i] - eye, side) < grim::dot(eyes.at[right] - eye, side)) right = i;
    }
    for (const u32 i : {left, right}) {
        for (const Vec3 to : {body, head, body - wide, body + wide}) {
            if (sees(eyes.at[i], to)) return true;
        }
    }
    const Vec3 high = eyes.at[1 + kDirections];
    if (sees(high, head) || sees(high, body) || sees(eyes.at[2 + kDirections], feet)) return true;
    // Other pairs of points at each look, half way out and anywhere on the body: together they leave no gap.
    for (u32 k = 0; k < kExtraRays; ++k) {
        const u32 n = (tick / kHiddenTicks) * kExtraRays + k;
        const Vec3 from = eye + (eyes.at[1 + n % kDirections] - eye) * spread_01(n, 0.7548777f);
        const f32 up = spread_01(n, 0.5698403f);
        const f32 across = spread_01(n, 0.6180340f) * 2.0f - 1.0f;
        if (sees(from, feet + (head - feet) * up + wide * across)) return true;
    }
    return false;
}

bool CharacterSight::may_see(const GameWorld& w, u32 viewer_slot, u32 target) {
    const PlayerComponent* p = w.player(viewer_slot);
    const EntityCore& t = w.entities().at(target);
    if (!map_ || !p || !p->alive) return true;
    if (grim::length_sq(t.origin - p->pm.origin) < kTouchDistance * kTouchDistance) return true;
    const u32 tick = w.tick();
    const u32 handle = w.entities().handle_of(target).value;
    Pair& pair = pairs_[viewer_slot][target % kTargets];
    // A jump through a teleporter or a new life makes the last answer worthless.
    if (pair.handle != handle || (t.flags & kEntTeleported) ||
        (w.entities().at(GameWorld::player_entity_index(viewer_slot)).flags & kEntTeleported)) {
        pair = Pair{handle, 0, 0};
    }
    if (tick < pair.seen_until) return true;
    if (tick < pair.hidden_until) return false;
    if (look(eyes_of(w, viewer_slot), t, tick)) {
        pair.seen_until = tick + kSeenTicks;
        return true;
    }
    pair.hidden_until = tick + kHiddenTicks;
    return false;
}

}  // namespace game

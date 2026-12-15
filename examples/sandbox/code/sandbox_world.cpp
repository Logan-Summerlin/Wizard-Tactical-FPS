// SandboxWorld: loading a map's entities, the fixed tick, movement and the state hash (see sandbox_world.h).
#include "examples/sandbox/code/sandbox_world.h"

#include <iterator>

#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"
#include "engine/core/hash.h"
#include "engine/core/string_util.h"

namespace sandbox {

namespace {

grim::i32 clamp_i32(grim::i32 v, grim::i32 lo, grim::i32 hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct FirstError {
    char message[256] = {};
    bool set = false;
};

void keep_first_error(const grim::SchemaDiagnostic& d, void* user) {
    auto& e = *static_cast<FirstError*>(user);
    if (e.set || d.severity != grim::SchemaSeverity::Error) return;
    e.set = true;
    grim::str_format(e.message, sizeof(e.message), "entity %u (%.*s): %.*s%s%s", d.entity,
                     static_cast<int>(d.classname.size()), d.classname.data(), static_cast<int>(d.key.size()),
                     d.key.data(), d.key.empty() ? "" : ": ", d.message);
}

}  // namespace

// ---- The spawn table ----------------------------------------------------------------------
struct SandboxSpawner {
    SandboxWorld& w;
    const grim::EntityList& ents;
    grim::Status status;

    void worldspawn(u32 i) { w.title_.assign(ents.value(i, "message")); }
    void player_start(u32 i) {
        if (w.has_spawn_) return;  // the first one wins
        w.has_spawn_ = true;
        w.origin_ = ents.origin(i);
    }
    void coin(u32 i) {
        if (w.coins_.size() >= kMaxCoins) {
            status = grim::make_error(grim::ErrorCode::LimitExceeded, "more than %u coins", kMaxCoins);
            return;
        }
        Coin c;
        c.origin = ents.origin(i);
        // The schema limits value to 1..100; clamp anyway (load() never trusts content).
        c.value = static_cast<u32>(clamp_i32(ents.value_i32(i, "value", 1), 1, 100));
        w.coins_.push_back(c);
    }
};

namespace {

using SpawnFn = void (*)(SandboxSpawner& s, u32 i);
struct SpawnClass {
    std::string_view classname;
    SpawnFn fn;
};

constexpr SpawnClass kSpawnClasses[] = {
    {"worldspawn", [](SandboxSpawner& s, u32 i) { s.worldspawn(i); }},
    {"info_player_start", [](SandboxSpawner& s, u32 i) { s.player_start(i); }},
    {"item_coin", [](SandboxSpawner& s, u32 i) { s.coin(i); }},
    {"light", [](SandboxSpawner&, u32) {}},  // baked by the map compiler
};

}  // namespace

u32 SandboxWorld::spawn_class_count() { return static_cast<u32>(std::size(kSpawnClasses)); }

std::string_view SandboxWorld::spawn_class_name(u32 index) {
    return index < spawn_class_count() ? kSpawnClasses[index].classname : std::string_view();
}

// ---- Loading ----------------------------------------------------------------------------------

grim::Status SandboxWorld::load(std::span<const grim::u8> gbsp, const grim::EntitySchema& schema, std::string_view name,
                                u32 tick_rate) {
    coins_.clear();
    collision_.clear();
    tick_ = score_ = coins_left_ = detour_ticks_ = 0;
    origin_ = velocity_ = Vec3();
    on_ground_ = has_spawn_ = false;
    title_.clear();
    if (tick_rate == 0) return grim::make_error(grim::ErrorCode::InvalidArgument, "tick rate 0");
    dt_ = 1.0f / static_cast<f32>(tick_rate);

    GRIM_TRY(map_.load(gbsp, grim::MemTag::Map, name));
    grim::CollisionData data;
    data.planes = map_.planes();
    data.brushes = map_.brushes();
    data.sides = map_.brush_sides();
    data.models = map_.models();
    GRIM_TRY(collision_.build(data));

    grim::EntityList ents;
    GRIM_TRY(ents.parse(map_.entities_text(), grim::MemTag::Map));
    FirstError first;
    const grim::SchemaValidation v =
        grim::entity_schema_validate(schema, grim::EntityListSource(ents), &keep_first_error, &first);
    if (!v.ok()) {
        return grim::make_error(grim::ErrorCode::Corrupt, "%.*s: %u entity error(s); first: %s",
                                static_cast<int>(name.size()), name.data(), v.errors, first.message);
    }

    SandboxSpawner s{*this, ents, {}};
    for (u32 i = 0; i < ents.count(); ++i) {
        const std::string_view cls = ents.classname(i);
        for (const SpawnClass& c : kSpawnClasses) {
            if (c.classname == cls) c.fn(s, i);
        }
        GRIM_TRY(s.status);
    }
    if (!has_spawn_) return grim::make_error(grim::ErrorCode::NotFound, "map has no info_player_start");
    coins_left_ = static_cast<u32>(coins_.size());
    return {};
}

// ---- Simulation -------------------------------------------------------------------------------

i32 SandboxWorld::nearest_coin() const {
    i32 best = -1;
    f32 best_d2 = 0.0f;
    for (u32 i = 0; i < coins_.size(); ++i) {
        if (coins_[i].taken) continue;
        Vec3 d = coins_[i].origin - origin_;
        d.z = 0.0f;
        const f32 d2 = grim::dot(d, d);
        if (best < 0 || d2 < best_d2) {  // ties: the lower index (deterministic)
            best = static_cast<i32>(i);
            best_d2 = d2;
        }
    }
    return best;
}

void SandboxWorld::move(f32 dt) {
    // Steer toward the nearest coin on the horizontal plane; gravity on z.
    // While detouring (blocked head-on last time), run to the left of it.
    const i32 target = nearest_coin();
    Vec3 wish;
    if (target >= 0) {
        Vec3 to = coins_[static_cast<u32>(target)].origin - origin_;
        to.z = 0.0f;
        const f32 len = grim::length(to);
        if (len > 1.0f) wish = to * (kRunSpeed / len);
    }
    if (detour_ticks_ > 0) {
        wish = Vec3(-wish.y, wish.x, 0.0f);
        --detour_ticks_;
    }
    const Vec3 start = origin_;
    velocity_.x = wish.x;
    velocity_.y = wish.y;
    velocity_.z -= kGravity * dt;

    // Collide and slide: up to four clipping planes per tick.
    Vec3 delta = velocity_ * dt;
    on_ground_ = false;
    for (int bump = 0; bump < 4; ++bump) {
        if (grim::dot(delta, delta) < 1e-8f) break;
        const grim::TraceResult tr =
            collision_.trace(origin_, origin_ + delta, kHullMins, kHullMaxs, grim::gbsp::kContentsSolid);
        if (tr.all_solid) {
            velocity_ = Vec3();  // stuck inside a brush: stand still
            break;
        }
        origin_ = tr.end_pos;
        if (!tr.hit()) break;
        if (tr.normal.z > 0.7f) on_ground_ = true;
        delta = delta * (1.0f - tr.fraction);
        delta = delta - tr.normal * grim::dot(delta, tr.normal);
        velocity_ = velocity_ - tr.normal * grim::dot(velocity_, tr.normal);
    }

    // Blocked head-on (less than a quarter of the wished horizontal step
    // made): detour to the left for kDetourSeconds.
    Vec3 moved = origin_ - start;
    moved.z = 0.0f;
    const f32 wished = grim::length(Vec3(wish.x, wish.y, 0.0f)) * dt;
    if (detour_ticks_ == 0 && wished > 0.0f && grim::length(moved) < 0.25f * wished) {
        detour_ticks_ = static_cast<u32>(kDetourSeconds / dt + 0.5f);
    }
}

void SandboxWorld::tick() {
    if (finished()) return;
    move(dt_);
    for (Coin& c : coins_) {
        if (c.taken) continue;
        Vec3 d = c.origin - origin_;
        const f32 dz = d.z;
        d.z = 0.0f;
        if (grim::dot(d, d) <= kPickupRadius * kPickupRadius && dz > -64.0f && dz < 64.0f) {
            c.taken = true;
            score_ += c.value;
            --coins_left_;
        }
    }
    ++tick_;
}

u64 SandboxWorld::state_hash() const {
    u64 h = grim::hash_bytes(&origin_, sizeof(origin_));
    h = grim::hash_bytes(&velocity_, sizeof(velocity_), h);
    h = grim::hash_combine(h, (static_cast<u64>(tick_) << 32) | score_);
    h = grim::hash_combine(h, detour_ticks_);
    for (const Coin& c : coins_) h = grim::hash_combine(h, c.taken ? 1u : 0u);
    return h;
}

}  // namespace sandbox

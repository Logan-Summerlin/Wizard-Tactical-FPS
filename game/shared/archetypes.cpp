// Archetype definitions: the archetypes.gdf parser and the built-in table (see archetypes.h).
#include "game/shared/archetypes.h"

#include <cstdarg>
#include <cstring>

#include "engine/core/gdf.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/shared/status.h"

namespace game {

namespace {

// The playable blocks of content/defs/archetypes.gdf, compiled in (unit_game: archetypes_test).
constexpr std::string_view kBuiltin = R"GDF(
archetype_rules default {
    limit_per_team  2
}
archetype wizard {
    display_name    "Wizard"
    school          arcane
    signature       arcane_barrier
    passive {
        name                "Studious"
        recharge_time_mult  0.85
    }
}
archetype warlock {
    display_name    "Warlock"
    school          death
    signature       hex_mark
    passive {
        name                "Soul Siphon"
        heal_on_kill        15
        heal_max_health     100
    }
}
signature arcane_barrier {
    display_name    "Arcane Barrier"
    delivery        barrier
    charges         1
    kill_reward     300
    range           900
    size            256 128 16
    rise_time       0.75
    health          600
    duration        10
    dissolve_time   0.5
    cast_sound      "spells/barrier_rise"
    end_sound       "spells/barrier_break"
    model           "models/props/barrier"
}
signature hex_mark {
    display_name    "Hex Mark"
    delivery        projectile
    charges         1
    max_charges     2
    refund_on_kill  true
    kill_reward     300
    speed           3000
    radius          4
    lifetime        1.0
    status          marked
    status_duration 4.0
    damage_taken_mult 1.10
    cast_sound      "spells/hex_mark_cast"
    end_sound       "spells/hex_mark_hit"
    flight_fx       hex_mark_bolt
    impact_fx       hex_mark_hit
}
)GDF";

constexpr u32 kMaxLoggedWarnings = 32;

// Keys of the archetypes and signatures of later phases: parsed, not applied (no warning).
constexpr std::string_view kLaterKeys[] = {"fantasy",
                                           "melee",
                                           "utility_slots",
                                           "minion_lifetime_mult",
                                           "grave_bell_cost",
                                           "ward_cost_mult",
                                           "ward_hood_cost_mult",
                                           "walk_scale",
                                           "landing_volume_mult",
                                           "bow_draw_time_mult",
                                           "blocks",
                                           "gravity",
                                           "visible_through_walls",
                                           "distance",
                                           "travel_time",
                                           "keep_horizontal_speed",
                                           "audible",
                                           "flash",
                                           "corpse_range",
                                           "line_of_sight",
                                           "minion",
                                           "fallback_minion",
                                           "fallback_count",
                                           "max_active_time",
                                           "block_projectiles",
                                           "block_melee",
                                           "block_hitscan",
                                           "move_speed",
                                           "allow_casting",
                                           "bash",
                                           "spot_on_radar",
                                           "dive",
                                           "enabled_cvar",
                                           "limit_cvar",
                                           "change_window"};

// Archetype and signature names are keys (FixedString<32>): never empty, never truncated.
bool valid_name(std::string_view name) { return !name.empty() && name.size() < 32; }

bool later_key(std::string_view key) {
    for (const std::string_view k : kLaterKeys) {
        if (k == key) return true;
    }
    return false;
}

SignatureDelivery delivery_from_name(std::string_view name) {
    if (name == "barrier") return SignatureDelivery::Barrier;
    if (name == "projectile") return SignatureDelivery::Projectile;
    if (name == "blink") return SignatureDelivery::Blink;
    if (name == "summon") return SignatureDelivery::Summon;
    if (name == "shield") return SignatureDelivery::Shield;
    if (name == "familiar") return SignatureDelivery::Familiar;
    return SignatureDelivery::None;
}

struct DefHasher {
    grim::Hasher64 h{0x4152434854595045ull};  // "ARCHTYPE"
    void f(f32 v) {
        u32 bits = 0;
        std::memcpy(&bits, &v, 4);
        h.update(&bits, 4);
    }
    void u(u32 v) { h.update(&v, 4); }
    void v3(Vec3 v) {
        f(v.x);
        f(v.y);
        f(v.z);
    }
};

void hash_signature(DefHasher& s, const SignatureDef& d) {
    s.h.update(d.name.view());
    s.u(static_cast<u32>(d.delivery));
    s.u(d.charges);
    s.u(d.max_charges);
    s.u(d.refund_on_kill ? 1u : 0u);
    s.u(d.kill_reward);
    s.f(d.range);
    s.v3(d.size);
    s.f(d.rise_time);
    s.f(d.health);
    s.f(d.duration);
    s.f(d.dissolve_time);
    s.f(d.speed);
    s.f(d.radius);
    s.f(d.lifetime);
    s.u(d.status);
    s.f(d.status_duration);
    s.f(d.damage_taken_mult);
}

}  // namespace

const char* signature_delivery_name(SignatureDelivery d) {
    switch (d) {
        case SignatureDelivery::None: return "none";
        case SignatureDelivery::Barrier: return "barrier";
        case SignatureDelivery::Projectile: return "projectile";
        case SignatureDelivery::Blink: return "blink";
        case SignatureDelivery::Summon: return "summon";
        case SignatureDelivery::Shield: return "shield";
        case SignatureDelivery::Familiar: return "familiar";
    }
    return "?";
}

bool barrier_placement(const grim::CollisionWorld& world, const SignatureDef& sig, f32 standable_normal, Vec3 eye,
                       Vec3 forward, BarrierPlacement* out) {
    return barrier_placement(world, sig.range, sig.size, standable_normal, eye, forward, out);
}

bool barrier_placement(const grim::CollisionWorld& world, f32 range, Vec3 size, f32 standable_normal, Vec3 eye,
                       Vec3 forward, BarrierPlacement* out) {
    constexpr f32 kDrop = 512.0f;    // aimed at a wall or the air: the floor this far below at most
    constexpr f32 kPullBack = 8.0f;  // ... measured this far back from the wall
    const Vec3 end = eye + forward * range;
    const grim::TraceResult tr = world.trace(eye, end, Vec3(), Vec3(), grim::gbsp::kMaskShot);
    if (tr.start_solid) return false;
    Vec3 base = tr.end_pos;
    if (!tr.hit() || tr.normal.z < standable_normal) {
        const Vec3 from = tr.hit() ? tr.end_pos - forward * kPullBack : end;
        const grim::TraceResult down =
            world.trace(from, from - Vec3(0.0f, 0.0f, kDrop), Vec3(), Vec3(), grim::gbsp::kMaskShot);
        if (!down.hit() || down.start_solid || down.normal.z < standable_normal) return false;
        base = down.end_pos;
    }
    if (grim::length2d(base - eye) > range) return false;
    const bool along_x = grim::abs(forward.x) >= grim::abs(forward.y);
    const f32 w = size.x * 0.5f;
    const f32 t = size.z * 0.5f;
    const f32 height = size.y;
    out->half = along_x ? Vec3(t, w, height * 0.5f) : Vec3(w, t, height * 0.5f);
    out->yaw = along_x ? 0.0f : 90.0f;
    out->base = base;
    const grim::TraceResult up = world.trace(base + Vec3(0.0f, 0.0f, 1.0f), base + Vec3(0.0f, 0.0f, height), Vec3(),
                                             Vec3(), grim::gbsp::kMaskShot);
    return !up.hit();
}

void ArchetypeTable::clear() { *this = ArchetypeTable{}; }

void ArchetypeTable::warn(const char* source, u32 line, const char* fmt, ...) {
    ++warnings_;
    if (warnings_ > kMaxLoggedWarnings) return;
    char text[256];
    va_list args;
    va_start(args, fmt);
    grim::str_formatv(text, sizeof(text), fmt, args);
    va_end(args);
    grim::log_warn("%s:%u: %s", source, line, text);
}

f32 ArchetypeTable::num(const grim::GdfNode& node, f32 fallback, f32 lo, f32 hi, const char* source) {
    f32 v = fallback;
    if (!grim::parse_f32(node.value(0), &v)) {
        warn(source, node.line, "'%.*s' expects a number", static_cast<int>(node.key.size()), node.key.data());
        return fallback;
    }
    if (!(v >= lo && v <= hi)) {
        warn(source, node.line, "'%.*s' %g is outside %g..%g", static_cast<int>(node.key.size()), node.key.data(),
             static_cast<double>(v), static_cast<double>(lo), static_cast<double>(hi));
        return grim::clamp(v, lo, hi);
    }
    return v;
}

void ArchetypeTable::parse_passive(const grim::GdfNode& node, const char* source, PassiveDef& p) {
    for (const grim::GdfNode& c : node.children()) {
        if (c.key == "name") {
            p.name.assign(c.value(0));
        } else if (c.key == "recharge_time_mult") {
            p.recharge_time_mult = num(c, 1.0f, 0.1f, 4.0f, source);
        } else if (c.key == "heal_on_kill") {
            p.heal_on_kill = num(c, 0.0f, 0.0f, 1000.0f, source);
        } else if (c.key == "heal_max_health") {
            p.heal_max_health = num(c, 100.0f, 1.0f, 1000.0f, source);
        } else if (!later_key(c.key)) {
            warn(source, c.line, "passive: unknown key '%.*s'", static_cast<int>(c.key.size()), c.key.data());
        }
    }
}

void ArchetypeTable::parse_archetype(const grim::GdfNode& node, const char* source) {
    if (!valid_name(node.value(0))) {
        warn(source, node.line, "archetype name missing or longer than 31 characters, ignored");
        return;
    }
    if (count_ >= kMaxArchetypes) {
        warn(source, node.line, "more than %u archetypes", kMaxArchetypes);
        return;
    }
    ArchetypeDef& a = archetypes_[count_];
    a = ArchetypeDef{};
    a.name.assign(node.value(0));
    a.display_name.assign(node.value(0));
    a.gdf_line = node.line;
    for (const grim::GdfNode& c : node.children()) {
        if (c.key == "display_name") {
            a.display_name.assign(c.value(0));
        } else if (c.key == "school") {
            a.school = spell_school_from_name(c.value(0));
        } else if (c.key == "signature") {
            signature_refs_[count_].assign(c.value(0));
        } else if (c.key == "passive") {
            parse_passive(c, source, a.passive);
        } else if (!later_key(c.key)) {
            warn(source, c.line, "archetype %s: unknown key '%.*s'", a.name.c_str(), static_cast<int>(c.key.size()),
                 c.key.data());
        }
    }
    ++count_;
}

void ArchetypeTable::parse_signature(const grim::GdfNode& node, const char* source) {
    if (!valid_name(node.value(0))) {
        warn(source, node.line, "signature name missing or longer than 31 characters, ignored");
        return;
    }
    if (signature_count_ >= kMaxSignatures) {
        warn(source, node.line, "more than %u signatures", kMaxSignatures);
        return;
    }
    SignatureDef& d = signatures_[signature_count_++];
    d = SignatureDef{};
    d.name.assign(node.value(0));
    d.display_name.assign(node.value(0));
    d.gdf_line = node.line;
    for (const grim::GdfNode& c : node.children()) {
        const std::string_view k = c.key;
        if (k == "display_name") {
            d.display_name.assign(c.value(0));
        } else if (k == "delivery") {
            d.delivery = delivery_from_name(c.value(0));
            if (d.delivery == SignatureDelivery::None) warn(source, c.line, "%s: unknown delivery", d.name.c_str());
        } else if (k == "school") {
            d.school = spell_school_from_name(c.value(0));
        } else if (k == "charges") {
            d.charges = static_cast<u8>(num(c, 1.0f, 0.0f, 9.0f, source));
        } else if (k == "max_charges") {
            d.max_charges = static_cast<u8>(num(c, 1.0f, 1.0f, 9.0f, source));
        } else if (k == "refund_on_kill") {
            d.refund_on_kill = c.value(0) == "true";
        } else if (k == "kill_reward") {
            d.kill_reward = static_cast<u32>(num(c, 300.0f, 0.0f, 16000.0f, source));
        } else if (k == "range") {
            d.range = num(c, 900.0f, 64.0f, 8192.0f, source);
        } else if (k == "size") {
            Vec3 v = d.size;
            for (u32 i = 0; i < 3; ++i) {
                f32 x = 0.0f;
                if (grim::parse_f32(c.value(i), &x) && x >= 1.0f && x <= 2048.0f) v[i] = x;
            }
            d.size = v;
        } else if (k == "rise_time") {
            d.rise_time = num(c, 0.75f, 0.0f, 10.0f, source);
        } else if (k == "health") {
            d.health = num(c, 600.0f, 1.0f, 100000.0f, source);
        } else if (k == "duration") {
            d.duration = num(c, 10.0f, 0.1f, 600.0f, source);
        } else if (k == "dissolve_time") {
            d.dissolve_time = num(c, 0.5f, 0.0f, 10.0f, source);
        } else if (k == "speed") {
            d.speed = num(c, 3000.0f, 1.0f, 100000.0f, source);
        } else if (k == "radius") {
            d.radius = num(c, 4.0f, 0.0f, 64.0f, source);
        } else if (k == "lifetime") {
            d.lifetime = num(c, 1.0f, 0.05f, 30.0f, source);
        } else if (k == "status") {
            const i32 s = status_from_name(c.value(0));
            if (s < 0) {
                warn(source, c.line, "%s: unknown status", d.name.c_str());
            } else {
                d.status = static_cast<u8>(s);
            }
        } else if (k == "status_duration") {
            d.status_duration = num(c, 4.0f, 0.0f, 60.0f, source);
        } else if (k == "damage_taken_mult") {
            d.damage_taken_mult = num(c, 1.1f, 1.0f, 4.0f, source);
        } else if (k == "cast_sound") {
            d.cast_sound.assign(c.value(0));
        } else if (k == "end_sound") {
            d.end_sound.assign(c.value(0));
        } else if (k == "flight_fx") {
            d.flight_fx.assign(c.value(0));
        } else if (k == "impact_fx") {
            d.impact_fx.assign(c.value(0));
        } else if (k == "model") {
            d.model.assign(c.value(0));
        } else if (!later_key(k)) {
            warn(source, c.line, "signature %s: unknown key '%.*s'", d.name.c_str(), static_cast<int>(k.size()),
                 k.data());
        }
    }
    if (d.max_charges < d.charges) d.max_charges = d.charges;
}

grim::Status ArchetypeTable::load_gdf(std::string_view text, const char* source_name) {
    clear();
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key == "archetype_rules") {
            if (const grim::GdfNode* l = n.find("limit_per_team")) {
                limit_per_team_ = static_cast<u32>(num(*l, 2.0f, 1.0f, 5.0f, source_name));
            }
        } else if (n.key == "archetype") {
            parse_archetype(n, source_name);
        } else if (n.key == "signature") {
            parse_signature(n, source_name);
        } else {
            warn(source_name, n.line, "unknown key '%.*s'", static_cast<int>(n.key.size()), n.key.data());
        }
    }
    for (u32 i = 0; i < count_; ++i) {
        ArchetypeDef& a = archetypes_[i];
        a.signature = find_signature(signature_refs_[i].view());
        if (a.signature < 0 && !signature_refs_[i].empty()) {
            warn(source_name, a.gdf_line, "archetype %s: unknown signature '%s'", a.name.c_str(),
                 signature_refs_[i].c_str());
        }
        a.playable = a.signature >= 0 && signatures_[a.signature].executable();
    }
    return {};
}

void ArchetypeTable::load_builtin() {
    const grim::Status st = load_gdf(kBuiltin, "archetypes.gdf (built-in)");
    GRIM_ASSERT(st.ok());
}

i32 ArchetypeTable::find_id(std::string_view name) const {
    for (u32 i = 0; i < count_; ++i) {
        if (archetypes_[i].name.view() == name) return static_cast<i32>(i);
    }
    return -1;
}

i32 ArchetypeTable::find_signature(std::string_view name) const {
    for (u32 i = 0; i < signature_count_; ++i) {
        if (signatures_[i].name.view() == name) return static_cast<i32>(i);
    }
    return -1;
}

const SignatureDef* ArchetypeTable::signature_of(i32 archetype_id) const {
    if (archetype_id < 0 || static_cast<u32>(archetype_id) >= count_) return nullptr;
    const i32 s = archetypes_[archetype_id].signature;
    return s >= 0 ? &signatures_[s] : nullptr;
}

u32 ArchetypeTable::playable_count() const {
    u32 n = 0;
    for (u32 i = 0; i < count_; ++i) n += archetypes_[i].playable ? 1u : 0u;
    return n;
}

i32 ArchetypeTable::playable_id(u32 n) const {
    for (u32 i = 0; i < count_; ++i) {
        if (!archetypes_[i].playable) continue;
        if (n == 0) return static_cast<i32>(i);
        --n;
    }
    return -1;
}

u64 ArchetypeTable::sim_hash() const {
    DefHasher s;
    s.u(limit_per_team_);
    for (u32 i = 0; i < count_; ++i) {
        const ArchetypeDef& a = archetypes_[i];
        if (!a.playable) continue;
        s.h.update(a.name.view());
        s.f(a.passive.recharge_time_mult);
        s.f(a.passive.heal_on_kill);
        s.f(a.passive.heal_max_health);
        hash_signature(s, signatures_[a.signature]);
    }
    return s.h.digest();
}

}  // namespace game

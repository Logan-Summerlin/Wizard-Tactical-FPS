// Spell definitions from items.gdf.
#include "game/shared/spell_defs.h"

#include <cstdarg>
#include <cstring>
#include <type_traits>

#include "engine/core/bit_equal.h"
#include "engine/core/gdf.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/shared/builtin_defs.h"
#include "game/shared/status.h"

namespace game {

// ---- Names ----

const char* spell_school_name(SpellSchool school) {
    switch (school) {
        case SpellSchool::None: return "none";
        case SpellSchool::Fire: return "fire";
        case SpellSchool::Frost: return "frost";
        case SpellSchool::Storm: return "storm";
        case SpellSchool::Arcane: return "arcane";
        case SpellSchool::Death: return "death";
        case SpellSchool::Martial: return "martial";
        case SpellSchool::Wind: return "wind";
    }
    return "?";
}

SpellSchool spell_school_from_name(std::string_view name) {
    if (name == "fire") return SpellSchool::Fire;
    if (name == "frost") return SpellSchool::Frost;
    if (name == "storm") return SpellSchool::Storm;
    if (name == "arcane") return SpellSchool::Arcane;
    if (name == "death") return SpellSchool::Death;
    if (name == "martial") return SpellSchool::Martial;
    if (name == "wind") return SpellSchool::Wind;
    return SpellSchool::None;
}

DamageType spell_school_damage_type(SpellSchool school) {
    switch (school) {
        case SpellSchool::Fire: return DamageType::Fire;
        case SpellSchool::Frost: return DamageType::Frost;
        case SpellSchool::Storm: return DamageType::Storm;
        case SpellSchool::Arcane: return DamageType::Arcane;
        case SpellSchool::Death: return DamageType::Death;
        case SpellSchool::Martial: return DamageType::Martial;
        case SpellSchool::Wind:
        case SpellSchool::None: return DamageType::Generic;
    }
    return DamageType::Generic;
}

const char* resource_type_name(ResourceType type) {
    switch (type) {
        case ResourceType::None: return "none";
        case ResourceType::Charges: return "charges";
        case ResourceType::PerCharge: return "per_charge";
        case ResourceType::Heat: return "heat";
        case ResourceType::Round: return "round";
    }
    return "?";
}

const char* cast_delivery_name(CastDelivery delivery) {
    switch (delivery) {
        case CastDelivery::None: return "none";
        case CastDelivery::Hitscan: return "hitscan";
        case CastDelivery::Projectile: return "projectile";
        case CastDelivery::Melee: return "melee";
        case CastDelivery::Cone: return "cone";
        case CastDelivery::Beam: return "beam";
        case CastDelivery::Thrown: return "thrown";
        case CastDelivery::Action: return "action";
        case CastDelivery::Stream: return "stream";
        case CastDelivery::Barrier: return "barrier";
        case CastDelivery::Leap: return "leap";
    }
    return "?";
}

const char* spell_move_state_name(SpellMoveState state) {
    switch (state) {
        case SpellMoveState::Stand: return "stand";
        case SpellMoveState::Crouch: return "crouch";
        case SpellMoveState::Walk: return "walk";
        case SpellMoveState::Run: return "run";
        case SpellMoveState::Air: return "air";
        case SpellMoveState::Count: break;
    }
    return "?";
}

namespace {

// ---- Schema (keys known to the loader) ----
// Keys that are part of the items.gdf schema. Keys the game uses are read below; the rest are accepted silently
// (they belong to primitives of later phases). Anything else is a typo and warns.
constexpr const char* kItemKeys[] = {
    "display_name",
    "slot",
    "school",
    "side",
    "cost",
    "kill_reward",
    "spellbook_pages",
    "move_speed",
    "move_speed_zoomed",
    "droppable",
    "viewmodel",
    "worldmodel",
    "archetype",
    "role",
    "max_carry",
    "ward_points",
    "coverage",
    "upgrade_cost",
    "seal_time",
    "resource",
    "primary_cast",
    "alt_cast",
};

// Cast keys the game accepts but does not use yet. The cosmetic ones and fog's parted_by / parted_time (the blast's
// parts_fog is the rule) change nothing; a cast with one of kLaterCastKeys is parsed but not executed (not for sale).
constexpr const char* kUnusedCastKeys[] = {"beam_fx", "trail", "parted_by", "parted_time"};
constexpr const char* kLaterCastKeys[] = {"health", "reveal", "pulse_times"};

constexpr const char* kTopLevelKeys[] = {"item", "minion", "drift"};

template <usize N>
bool known(const char* const (&keys)[N], std::string_view key) {
    for (const char* k : keys) {
        if (key == k) return true;
    }
    return false;
}

}  // namespace

// ---- Settings ----
// The plain settings of items.gdf: a key that sets one number or switch of a struct. One row here is all a new setting
// needs in code besides its member: the tables drive the parser, the unknown-key warning and the hash
// (hash_settings). defschema.gdf describes the same keys to the tools (`dev.py validate`).
template <typename T>
struct SpellSetting {
    std::string_view key;
    f32 T::*f = nullptr;  // exactly one of the members is set
    u8 T::*n8 = nullptr;
    u16 T::*n16 = nullptr;
    bool T::*flag = nullptr;
    f32 lo = 0.0f;
    f32 hi = 0.0f;
    f32 fallback = kDefault;  // when the value is not a number; kDefault: the member's default

    static constexpr f32 kDefault = -1000.0f;
    constexpr SpellSetting(std::string_view k, f32 T::*m, f32 min, f32 max, f32 bad = kDefault)
        : key(k), f(m), lo(min), hi(max), fallback(bad) {}
    constexpr SpellSetting(std::string_view k, u8 T::*m, f32 min, f32 max, f32 bad = kDefault)
        : key(k), n8(m), lo(min), hi(max), fallback(bad) {}
    constexpr SpellSetting(std::string_view k, u16 T::*m, f32 min, f32 max, f32 bad = kDefault)
        : key(k), n16(m), lo(min), hi(max), fallback(bad) {}
    constexpr SpellSetting(std::string_view k, bool T::*m) : key(k), flag(m) {}

    f32 value(const T& object) const {
        if (f) return object.*f;
        if (n8) return static_cast<f32>(object.*n8);
        if (n16) return static_cast<f32>(object.*n16);
        return object.*flag ? 1.0f : 0.0f;
    }
};

namespace {

constexpr SpellSetting<CastDef> kCastSettings[] = {
    {"automatic", &CastDef::automatic},
    {"telegraph", &CastDef::telegraph},
    {"channel", &CastDef::channel},
    {"pass_through", &CastDef::pass_through},
    {"interval", &CastDef::interval, 0.015625f, 60.0f},
    {"burst", &CastDef::burst, 1.0f, 16.0f},
    {"burst_interval", &CastDef::burst_interval, 0.0f, 10.0f, 0.05f},
    {"charge_time", &CastDef::charge_time, 0.0f, 60.0f},
    {"charges_used", &CastDef::charges_used, 0.0f, 255.0f},
    {"windup", &CastDef::windup, 0.0f, 10.0f},
    {"range", &CastDef::range, 1.0f, 65536.0f},
    {"damage", &CastDef::damage, 0.0f, 10000.0f},
    {"direct_damage", &CastDef::damage, 0.0f, 10000.0f},
    {"backstab_damage", &CastDef::backstab_damage, 0.0f, 10000.0f},
    {"backstab_mult", &CastDef::backstab_mult, 0.0f, 100.0f},
    {"headshot_mult", &CastDef::headshot_mult, 0.0f, 100.0f, 4.0f},
    {"ward_pen", &CastDef::ward_pen, 0.0f, 1.0f},
    {"falloff_range", &CastDef::falloff_range, 1.0f, 100000.0f},
    {"penetration", &CastDef::penetration, 0.0f, 16.0f},
    {"pellets", &CastDef::pellets, 1.0f, static_cast<f32>(kMaxPellets)},
    {"cone_angle", &CastDef::cone_angle, 0.0f, 90.0f},
    {"knockback", &CastDef::knockback, 0.0f, 10000.0f},
    {"bounces", &CastDef::bounces, 0.0f, 16.0f},
    {"bounce_mult", &CastDef::bounce_mult, 0.0f, 1.0f},
    {"self_impulse", &CastDef::self_impulse, 0.0f, 2000.0f},
    {"view_kick", &CastDef::view_kick, 0.0f, 45.0f},
    {"speed", &CastDef::speed, 1.0f, 100000.0f, 1000.0f},
    {"throw_speed", &CastDef::speed, 1.0f, 4000.0f, 750.0f},
    {"gravity", &CastDef::gravity, 0.0f, 10.0f},
    {"radius", &CastDef::radius, 0.0f, 128.0f},
    {"lifetime", &CastDef::lifetime, 0.015625f, 120.0f},
};

// Also keys of a cast block, of its nested structs.
constexpr SpellSetting<DrawDef> kDrawSettings[] = {
    {"draw_time", &DrawDef::time, 0.0f, 10.0f},
    {"min_draw", &DrawDef::min_time, 0.0f, 10.0f},
    {"speed_min_draw", &DrawDef::speed_min, 0.0f, 100000.0f},
    {"damage_min_draw", &DrawDef::damage_min, 0.0f, 10000.0f},
};
constexpr SpellSetting<ZoomDef> kZoomSettings[] = {{"glint", &ZoomDef::glint}};
constexpr SpellSetting<ThrownDef> kThrownSettings[] = {
    {"stick", &ThrownDef::stick},
    {"bounce", &ThrownDef::bounce, 0.0f, 1.0f},
    {"airburst", &ThrownDef::airburst, 0.0f, 30.0f},
    {"arm_time", &ThrownDef::arm_time, 0.0f, 30.0f, 1.5f},
    {"trigger_radius", &ThrownDef::trigger_radius, 1.0f, 1024.0f, 96.0f},
    {"parts_fog", &ThrownDef::parts_fog, 0.0f, 30.0f},
};

// Blocks of a cast.
constexpr SpellSetting<CastDef> kFirstCastSettings[] = {
    {"idle_time", &CastDef::first_cast_idle, 0.0f, 60.0f, 0.4f},
    {"spread", &CastDef::first_cast_spread, 0.0f, 90.0f},
};
constexpr SpellSetting<SplashDef> kSplashSettings[] = {
    {"radius", &SplashDef::radius, 0.0f, 4096.0f},
    {"damage", &SplashDef::damage, 0.0f, 10000.0f},
    {"self_damage_scale", &SplashDef::self_damage_scale, 0.0f, 10.0f},
    {"knockback", &SplashDef::knockback, 0.0f, 10000.0f},
    {"self_knockback", &SplashDef::self_knockback, 0.0f, 10000.0f},
};
constexpr SpellSetting<ChainDef> kChainSettings[] = {
    {"count", &ChainDef::count, 0.0f, 8.0f, 1.0f},
    {"radius", &ChainDef::radius, 0.0f, 2048.0f},
    {"damage_mult", &ChainDef::damage_mult, 0.0f, 1.0f},
};
constexpr SpellSetting<AuraDef> kAuraSettings[] = {
    {"radius", &AuraDef::radius, 0.0f, 2048.0f},
    {"damage", &AuraDef::damage, 0.0f, 1000.0f},
    {"interval", &AuraDef::interval, 0.015625f, 10.0f},
};
constexpr SpellSetting<BarrierDef> kBarrierSettings[] = {
    {"walkable", &BarrierDef::walkable},
    {"width", &BarrierDef::width, 8.0f, 1024.0f},
    {"height", &BarrierDef::height, 8.0f, 512.0f},
    {"thickness", &BarrierDef::thickness, 2.0f, 256.0f},
    {"health", &BarrierDef::health, 1.0f, 10000.0f},
    {"duration", &BarrierDef::duration, 0.1f, 300.0f},
    {"rise_time", &BarrierDef::rise_time, 0.0f, 10.0f},
    {"range", &BarrierDef::range, 32.0f, 4096.0f},
};
constexpr SpellSetting<FieldDef> kFieldSettings[] = {
    {"blocks_vision", &FieldDef::blocks_vision},
    {"slow", &FieldDef::slow},
    {"no_jump", &FieldDef::no_jump},
    {"radius", &FieldDef::radius, 0.0f, 2048.0f},
    {"duration", &FieldDef::duration, 0.0f, 120.0f},
    {"dps", &FieldDef::dps, 0.0f, 1000.0f},
    {"heal", &FieldDef::heal, 0.0f, 400.0f},
};
constexpr SpellSetting<BlindDef> kBlindSettings[] = {
    {"max_duration", &BlindDef::max_duration, 0.0f, 30.0f},
    {"range", &BlindDef::range, 1.0f, 16384.0f},
    {"min_dot", &BlindDef::min_dot, -1.0f, 0.49f},
};
constexpr SpellSetting<SummonDef> kSummonSettings[] = {
    {"count", &SummonDef::count, 1.0f, 8.0f, 2.0f},
    {"lifetime", &SummonDef::lifetime, 0.1f, 600.0f},
    {"advance", &SummonDef::advance, 0.0f, 8192.0f},
};

// Other blocks of items.gdf.
constexpr SpellSetting<ResourceDef> kResourceSettings[] = {
    {"charges", &ResourceDef::charges, 0.0f, 1000.0f, 1.0f},
    {"reserve", &ResourceDef::reserve, 0.0f, 10000.0f},
    {"recharge_time", &ResourceDef::recharge_time, 0.0f, 60.0f, 2.0f},
    {"recharge_start", &ResourceDef::recharge_start, 0.0f, 60.0f},
    {"overheat_time", &ResourceDef::overheat_time, 0.0f, 60.0f, 4.0f},
    {"lockout", &ResourceDef::lockout, 0.0f, 60.0f, 2.5f},
    {"cool_rate", &ResourceDef::cool_rate, 0.0f, 100.0f, 1.0f},
};
constexpr SpellSetting<DriftPattern> kDriftSettings[] = {
    {"view_punch", &DriftPattern::view_punch, 0.0f, 1.0f},
    {"wander", &DriftPattern::wander, 0.0f, 10.0f},
    {"recovery", &DriftPattern::recovery, 0.0f, 1000.0f},
};

bool parse_number(std::string_view s, f32* out) {
    f32 v = 0.0f;
    if (!grim::parse_f32(s, &v) || !grim::is_finite(v)) return false;
    *out = v;
    return true;
}

u8 field_tag_bit(std::string_view name) {
    if (name == "fog") return kFieldTagFog;
    if (name == "fire") return kFieldTagFire;
    if (name == "frost") return kFieldTagFrost;
    if (name == "holy") return kFieldTagHoly;
    return 0;
}

u8 material_bit(std::string_view name) {
    if (name == "wood") return kMaterialWood;
    if (name == "glass") return kMaterialGlass;
    if (name == "stone") return kMaterialStone;
    if (name == "metal") return kMaterialMetal;
    if (name == "plaster") return kMaterialPlaster;
    return 0;
}

// ---- Deterministic pow for falloff ----
// ln(x) for x in (0, 2]: 2 atanh((x - 1) / (x + 1)), series in z^2 (|z| <= 1/3).
f64 det_log_unit(f64 x) {
    const f64 z = (x - 1.0) / (x + 1.0);
    const f64 z2 = z * z;
    f64 term = z;
    f64 sum = 0.0;
    for (int k = 0; k < 40; ++k) {
        sum += term / static_cast<f64>(2 * k + 1);
        term *= z2;
    }
    return 2.0 * sum;
}

// exp(y) for y <= 0: y = k ln2 + r with |r| <= ln2/2, Taylor series for e^r, exact scaling by 2^k.
f64 det_exp_neg(f64 y) {
    constexpr f64 kLn2 = 0.6931471805599453094;
    if (y < -700.0) return 0.0;
    const f64 kf = y / kLn2;
    const i32 k = static_cast<i32>(kf < 0.0 ? kf - 0.5 : kf + 0.5);
    const f64 r = y - static_cast<f64>(k) * kLn2;
    f64 term = 1.0;
    f64 sum = 1.0;
    for (int n = 1; n < 24; ++n) {
        term *= r / static_cast<f64>(n);
        sum += term;
    }
    // Multiply by 2^k exactly (repeated halving/doubling is exact in binary).
    if (k < 0) {
        for (i32 i = 0; i < -k; ++i) sum *= 0.5;
    } else {
        for (i32 i = 0; i < k; ++i) sum *= 2.0;
    }
    return sum;
}

constexpr u32 kMaxLoggedWarnings = 48;

}  // namespace

// ---- Flash ----

f32 spell_flash_duration(const BlindDef& b, f32 distance, f32 dot) {
    constexpr f32 kFullDistance = 0.25f;  // share of the range at full strength
    constexpr f32 kFullDot = 0.5f;        // within 60 degrees of the view: full strength
    constexpr f32 kMinSeconds = 0.25f;
    if (!b.enabled || !(distance < b.range) || !(dot > b.min_dot)) return 0.0f;
    const f32 near = b.range * kFullDistance;
    const f32 dist_factor = distance <= near ? 1.0f : (b.range - distance) / (b.range - near);
    const f32 angle_factor = dot >= kFullDot ? 1.0f : (dot - b.min_dot) / (kFullDot - b.min_dot);
    const f32 seconds = b.max_duration * dist_factor * angle_factor;
    return seconds < kMinSeconds ? 0.0f : seconds;
}

// ---- Falloff ----

f32 spell_falloff(f32 base, f32 distance, f32 range) {
    if (!(base < 1.0f) || !(range > 0.0f) || !(distance > 0.0f)) return 1.0f;
    if (!(base > 0.0f)) return 0.0f;
    const f64 y = static_cast<f64>(distance) / static_cast<f64>(range) * det_log_unit(static_cast<f64>(base));
    return static_cast<f32>(det_exp_neg(y));
}

// ---- Penetration table ----

void PenetrationTable::load_builtin() {
    const grim::Status st = load_gdf(builtin_surfaces_gdf(), "surfaces.gdf (built-in)");
    GRIM_ASSERT(st.ok());
}

grim::Status PenetrationTable::load_gdf(std::string_view text, const char* source_name) {
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    constexpr f32 kUnknown = 4.0f;  // as stone
    *this = PenetrationTable{};
    resistance[count++] = kUnknown;
    for (const grim::GdfNode& node : doc.root().children()) {
        if (node.key != "surface") continue;
        if (count >= kMaxPenetrationSurfaces) break;
        const f32 v = node.get_f32("penetration", kUnknown);
        resistance[count++] = grim::is_finite(v) && v > 0.0f ? grim::clamp(v, 0.01f, 1000.0f) : kUnknown;
    }
    return {};
}

// ---- SpellTable ----

void SpellTable::clear() {
    for (ItemSpellDef& d : defs_) d = ItemSpellDef{};
    for (DriftPattern& p : drifts_) p = DriftPattern{};
    drift_count_ = 0;
    item_count_ = 0;
    warnings_ = 0;
}

void SpellTable::warn(const char* source, u32 line, const char* fmt, ...) {
    ++warnings_;
    if (warnings_ > kMaxLoggedWarnings) {
        if (warnings_ == kMaxLoggedWarnings + 1)
            grim::log_warn("%s: more spell definition warnings (not shown)", source);
        return;
    }
    char text[512];
    va_list args;
    va_start(args, fmt);
    grim::str_formatv(text, sizeof(text), fmt, args);
    va_end(args);
    grim::log_warn("%s:%u: %s", source, line, text);
}

f32 SpellTable::num(const grim::GdfNode& node, usize index, f32 fallback, f32 lo, f32 hi, const char* source,
                    const char* what) {
    const std::string_view s = node.value(index);
    if (s.empty()) {
        warn(source, node.line, "%s: '%.*s' needs a number, using %g", what, static_cast<int>(node.key.size()),
             node.key.data(), static_cast<double>(fallback));
        return fallback;
    }
    f32 v = 0.0f;
    if (!parse_number(s, &v)) {
        warn(source, node.line, "%s: '%.*s' value '%.*s' is not a number, using %g", what,
             static_cast<int>(node.key.size()), node.key.data(), static_cast<int>(s.size()), s.data(),
             static_cast<double>(fallback));
        return fallback;
    }
    if (v < lo || v > hi) {
        const f32 c = grim::clamp(v, lo, hi);
        warn(source, node.line, "%s: '%.*s' %g outside [%g, %g], using %g", what, static_cast<int>(node.key.size()),
             node.key.data(), static_cast<double>(v), static_cast<double>(lo), static_cast<double>(hi),
             static_cast<double>(c));
        return c;
    }
    return v;
}

void SpellTable::warn_unknown_key(const grim::GdfNode& k, const char* source, const char* what) {
    warn(source, k.line, "%s: unknown key '%.*s'", what, static_cast<int>(k.key.size()), k.key.data());
}

bool SpellTable::parse_flag(const grim::GdfNode& k, const char* source, const char* what) {
    bool v = false;
    if (!grim::parse_bool(k.value(0), &v)) {
        warn(source, k.line, "%s: '%.*s' needs true or false", what, static_cast<int>(k.key.size()), k.key.data());
    }
    return v;
}

template <typename T, usize N>
bool SpellTable::parse_setting(const SpellSetting<T> (&settings)[N], const grim::GdfNode& k, const char* source,
                               const char* what, T& out) {
    for (const SpellSetting<T>& s : settings) {
        if (k.key != s.key) continue;
        if (s.flag) {
            out.*s.flag = parse_flag(k, source, what);
            return true;
        }
        static const T kDefaults{};
        const f32 fallback = s.fallback == SpellSetting<T>::kDefault ? s.value(kDefaults) : s.fallback;
        const f32 v = num(k, 0, fallback, s.lo, s.hi, source, what);
        if (s.f) out.*s.f = v;
        if (s.n8) out.*s.n8 = static_cast<u8>(v);
        if (s.n16) out.*s.n16 = static_cast<u16>(v);
        return true;
    }
    return false;
}

template <typename T, usize N, typename Other>
void SpellTable::parse_block(const SpellSetting<T> (&settings)[N], const grim::GdfNode& block, const char* source,
                             const char* what, T& out, Other&& other) {
    char where[160];
    grim::str_format(where, sizeof(where), "%s %.*s", what, static_cast<int>(block.key.size()), block.key.data());
    for (const grim::GdfNode& k : block.children()) {
        if (parse_setting(settings, k, source, where, out) || other(k)) continue;
        warn_unknown_key(k, source, where);
    }
}

i32 SpellTable::find_drift(std::string_view name) const {
    for (u32 i = 0; i < drift_count_; ++i) {
        if (drifts_[i].name.view() == name) return static_cast<i32>(i);
    }
    return -1;
}

void SpellTable::parse_drift(const grim::GdfNode& node, const char* source) {
    const std::string_view name = node.value(0);
    if (name.empty() || name.size() >= kSpellNameLength) {
        warn(source, node.line, "drift block without a valid name, ignored");
        return;
    }
    if (find_drift(name) >= 0) {
        warn(source, node.line, "duplicate drift '%.*s' ignored", static_cast<int>(name.size()), name.data());
        return;
    }
    if (drift_count_ >= kMaxDriftPatterns) {
        warn(source, node.line, "more than %u drift patterns, '%.*s' ignored", kMaxDriftPatterns,
             static_cast<int>(name.size()), name.data());
        return;
    }
    DriftPattern& p = drifts_[drift_count_++];
    p = DriftPattern{};
    p.name.assign(name);
    for (const grim::GdfNode& c : node.children()) {
        if (parse_setting(kDriftSettings, c, source, "drift", p)) continue;
        if (c.key == "pattern") {
            const usize n = c.list.size() / 2;
            if (c.list.size() % 2 != 0)
                warn(source, c.line, "drift pattern has an odd number of values; the last is ignored");
            if (n > kMaxDriftPoints)
                warn(source, c.line, "drift pattern longer than %u points; truncated", kMaxDriftPoints);
            p.count = 0;
            for (usize i = 0; i < n && p.count < kMaxDriftPoints; ++i) {
                f32 up = 0.0f, right = 0.0f;
                if (!parse_number(c.list[2 * i], &up) || !parse_number(c.list[2 * i + 1], &right) ||
                    grim::abs(up) > 45.0f || grim::abs(right) > 45.0f) {
                    warn(source, c.line,
                         "drift pattern point %u is not a pair of numbers within 45 degrees; pattern cut",
                         static_cast<u32>(i));
                    break;
                }
                p.up[p.count] = up;
                p.right[p.count] = right;
                ++p.count;
            }
        } else {
            warn_unknown_key(c, source, p.name.c_str());
        }
    }
}

void SpellTable::parse_resource(const grim::GdfNode& node, const char* source, const char* item, ResourceDef& r) {
    r = ResourceDef{};
    const std::string_view type = node.get_str("type", "charges");
    if (type == "charges") {
        r.type = ResourceType::Charges;
    } else if (type == "per_charge") {
        r.type = ResourceType::PerCharge;
    } else if (type == "heat") {
        r.type = ResourceType::Heat;
    } else if (type == "round") {
        r.type = ResourceType::Round;
    } else {
        warn(source, node.line, "%s: unknown resource type '%.*s', using charges", item, static_cast<int>(type.size()),
             type.data());
        r.type = ResourceType::Charges;
    }
    parse_block(kResourceSettings, node, source, item, r, [](const grim::GdfNode& k) { return k.key == "type"; });
    if ((r.type == ResourceType::Charges || r.type == ResourceType::PerCharge) && r.charges == 0) {
        warn(source, node.line, "%s: resource with 0 charges, using 1", item);
        r.charges = 1;
    }
    if (r.type == ResourceType::Round && r.charges == 0) r.charges = 1;
}

void SpellTable::parse_sound(const grim::GdfNode& c, const char* source, const char* what, SoundRef& s) {
    s = SoundRef{};
    if (!c.has_block) {
        s.name.assign(c.value(0));
        return;
    }
    static constexpr SpellSetting<SoundRef> kSettings[] = {{"audible", &SoundRef::audible, 0.0f, 65536.0f}};
    parse_block(kSettings, c, source, what, s, [&](const grim::GdfNode& k) {
        if (k.key == "sound") s.name.assign(k.value(0));
        else if (k.key == "far_layer") s.far_layer.assign(k.value(0));
        else return false;
        return true;
    });
}

// What parse_cast settles after the last key of a cast block.
struct SpellTable::CastKeysSeen {
    bool have_interval = false;
    bool have_falloff_range = false;
    f32 falloff_range_inline = 0.0f;  // the distance of "falloff <base> per <distance>" (0 = not given)
};

// Cast keys with a row in a settings table.
bool SpellTable::parse_cast_setting(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                                    CastKeysSeen& seen) {
    if (k.key == "interval") seen.have_interval = true;
    if (k.key == "falloff_range") seen.have_falloff_range = true;
    if (k.key == "headshot_mult") c.hit_groups = true;
    return parse_setting(kCastSettings, k, source, what, c) || parse_setting(kDrawSettings, k, source, what, c.draw) ||
           parse_setting(kZoomSettings, k, source, what, c.zoom) ||
           parse_setting(kThrownSettings, k, source, what, c.thrown);
}

// Cast keys: the kind of cast, its rate and its falloff.
bool SpellTable::parse_cast_delivery_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                                         CastKeysSeen& seen) {
    const std::string_view key = k.key;
    if (key == "delivery") {
        const std::string_view d = k.value(0);
        if (d == "hitscan") c.delivery = CastDelivery::Hitscan;
        else if (d == "projectile") c.delivery = CastDelivery::Projectile;
        else if (d == "melee") c.delivery = CastDelivery::Melee;
        else if (d == "cone") c.delivery = CastDelivery::Cone;
        else if (d == "beam") c.delivery = CastDelivery::Beam;
        else if (d == "thrown") c.delivery = CastDelivery::Thrown;
        else if (d == "stream") c.delivery = CastDelivery::Stream;
        else if (d == "barrier") c.delivery = CastDelivery::Barrier;
        else if (d == "leap") c.delivery = CastDelivery::Leap;
        else warn(source, k.line, "%s: unknown delivery '%.*s'", what, static_cast<int>(d.size()), d.data());
    } else if (key == "action") {
        if (c.delivery == CastDelivery::None) c.delivery = CastDelivery::Action;
        if (k.value(0) != "zoom") {
            warn(source, k.line, "%s: unknown action '%.*s' (zoom)", what, static_cast<int>(k.value(0).size()),
                 k.value(0).data());
        }
    } else if (key == "tick_rate") {
        // Ticks per second: the interval's other spelling.
        c.interval = 1.0f / num(k, 0, 16.0f, 1.0f, 64.0f, source, what);
        seen.have_interval = true;
    } else if (key == "falloff") {
        c.falloff_base = num(k, 0, 1.0f, 0.0f, 1.0f, source, what);
        // The plan's form: "falloff 0.98 per 500".
        if (k.value_count() >= 3 && k.value(1) == "per") {
            seen.falloff_range_inline = num(k, 2, 500.0f, 1.0f, 100000.0f, source, what);
        } else if (k.value_count() > 1) {
            warn(source, k.line, "%s: falloff expects '<base>' or '<base> per <distance>'", what);
        }
    } else {
        return false;
    }
    return true;
}

// Cast keys: spread by movement state, first-cast accuracy and the drift pattern.
bool SpellTable::parse_cast_accuracy_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "spread" || key == "spread_zoomed") {
        static constexpr const char* kStates[] = {"stand", "crouch", "walk", "run", "air"};
        SpreadTable& table = key == "spread" ? c.spread : c.spread_zoomed;
        if (key == "spread_zoomed") c.has_spread_zoomed = true;
        for (const grim::GdfNode& s : k.children()) {
            bool found = false;
            for (u32 i = 0; i < 5; ++i) {
                if (s.key == kStates[i]) {
                    table.deg[i] = num(s, 0, 0.0f, 0.0f, 90.0f, source, what);
                    found = true;
                }
            }
            if (!found) {
                warn(source, s.line, "%s spread: unknown state '%.*s'", what, static_cast<int>(s.key.size()),
                     s.key.data());
            }
        }
    } else if (key == "first_cast") {
        c.has_first_cast = true;
        parse_block(kFirstCastSettings, k, source, what, c, [](const grim::GdfNode&) { return false; });
    } else if (key == "zoom_levels") {
        c.zoom.count = 0;
        for (usize i = 0; i < k.list.size() && c.zoom.count < kMaxZoomLevels; ++i) {
            f32 v = 0.0f;
            if (!grim::parse_f32(k.list[i], &v) || !grim::is_finite(v) || v < 1.0f || v > 16.0f) {
                warn(source, k.line, "%s: zoom level '%.*s' outside [1, 16]", what, static_cast<int>(k.list[i].size()),
                     k.list[i].data());
                continue;
            }
            c.zoom.levels[c.zoom.count++] = v;
        }
    } else if (key == "drift") {
        const std::string_view d = k.value(0);
        c.drift = find_drift(d);
        if (c.drift < 0) {
            // Drift blocks may follow the items: resolved after the whole file is read.
            c.drift = -2 - static_cast<i32>(k.line);
        }
    } else {
        return false;
    }
    return true;
}

// on_hit [ status <name> [<seconds>] | decal <name> | fx <name> | sound <name> ... ]: what a hit adds.
void SpellTable::parse_on_hit(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    c.on_hit_count = 0;
    const usize n = k.list.size();
    for (usize i = 0; i < n;) {
        const std::string_view kind = k.list[i];
        if (c.on_hit_count >= kMaxOnHitEffects) {
            warn(source, k.line, "%s: more than %u on_hit effects", what, kMaxOnHitEffects);
            break;
        }
        OnHitEffect& e = c.on_hit[c.on_hit_count];
        e = OnHitEffect{};
        if (kind == "status" && i + 1 < n) {
            const i32 s = status_from_name(k.list[i + 1]);
            f32 seconds = 0.0f;
            const bool has_time = i + 2 < n && parse_number(k.list[i + 2], &seconds);
            if (s < 0) {
                warn(source, k.line, "%s: unknown status '%.*s'", what, static_cast<int>(k.list[i + 1].size()),
                     k.list[i + 1].data());
            } else {
                e.kind = OnHitKind::Status;
                e.status = static_cast<u8>(s);
                e.seconds = grim::clamp(seconds, 0.0f, 60.0f);
                e.name.assign(k.list[i + 1]);
                ++c.on_hit_count;
            }
            i += has_time ? 3 : 2;
        } else if ((kind == "decal" || kind == "fx" || kind == "sound") && i + 1 < n && k.list[i + 1] != "status" &&
                   k.list[i + 1] != "decal" && k.list[i + 1] != "fx" && k.list[i + 1] != "sound") {
            e.kind = kind == "decal" ? OnHitKind::Decal : (kind == "fx" ? OnHitKind::Fx : OnHitKind::Sound);
            e.name.assign(k.list[i + 1]);
            ++c.on_hit_count;
            i += 2;
        } else {
            warn(source, k.line, "%s: on_hit entry '%.*s' not understood", what, static_cast<int>(kind.size()),
                 kind.data());
            ++i;
        }
    }
}

// Cast keys: what a hit adds (on_hit) and what the cast does to water (on_water).
bool SpellTable::parse_cast_effect_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "on_hit") {
        parse_on_hit(k, source, what, c);
    } else if (key == "on_water") {
        for (usize i = 0; i < k.list.size(); ++i) {
            if (k.list[i] == "electrify") {
                c.electrify.enabled = true;
            } else if (k.list[i] == "radius" && i + 1 < k.list.size()) {
                f32 v = 0.0f;
                if (parse_number(k.list[++i], &v)) c.electrify.radius = grim::clamp(v, 0.0f, 4096.0f);
            } else if (k.list[i] == "damage" && i + 1 < k.list.size()) {
                f32 v = 0.0f;
                if (parse_number(k.list[++i], &v)) c.electrify.damage = grim::clamp(v, 0.0f, 1000.0f);
            }
        }
    } else {
        return false;
    }
    return true;
}

// dlight { color 1.0 0.55 0.2  radius 220  time 0.05 }
void SpellTable::parse_dlight(const grim::GdfNode& k, const char* source, const char* what, DlightDef& d) {
    static constexpr SpellSetting<DlightDef> kSettings[] = {
        {"radius", &DlightDef::radius, 0.0f, 4096.0f},
        {"time", &DlightDef::time, 0.0f, 60.0f},
    };
    d.enabled = true;
    parse_block(kSettings, k, source, what, d, [&](const grim::GdfNode& c) {
        if (c.key != "color") return false;
        for (u32 i = 0; i < 3; ++i) d.color[i] = num(c, i, 1.0f, 0.0f, 16.0f, source, what);
        return true;
    });
}

// tracer { beam storm_bolt  segments 12  noise 6 }
void SpellTable::parse_tracer(const grim::GdfNode& k, const char* source, const char* what, TracerDef& t) {
    static constexpr SpellSetting<TracerDef> kSettings[] = {
        {"segments", &TracerDef::segments, 1.0f, 64.0f, 8.0f},
        {"noise", &TracerDef::noise, 0.0f, 256.0f},
    };
    t.segments = 8;
    parse_block(kSettings, k, source, what, t, [&](const grim::GdfNode& c) {
        if (c.key != "beam") return false;
        t.beam.name.assign(c.value(0));
        return true;
    });
}

// projectile_fx { sprite fireball  effect ball_lightning  trail ember  rest glyph_armed  scale 1.0 }
void SpellTable::parse_projectile_fx(const grim::GdfNode& k, const char* source, const char* what, ProjectileFxDef& p) {
    static constexpr SpellSetting<ProjectileFxDef> kSettings[] = {{"scale", &ProjectileFxDef::scale, 0.01f, 100.0f}};
    parse_block(kSettings, k, source, what, p, [&](const grim::GdfNode& c) {
        FxRef* const ref = c.key == "sprite"   ? &p.sprite
                           : c.key == "trail"  ? &p.trail
                           : c.key == "effect" ? &p.effect
                           : c.key == "rest"   ? &p.rest
                                               : nullptr;
        if (ref) ref->name.assign(c.value(0));
        return ref != nullptr;
    });
}

// Cast keys: what the clients show and play (fx, sounds, decal, dynamic light, tracer).
bool SpellTable::parse_cast_cosmetic_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "cast_fx") {
        c.cast_fx.name.assign(k.value(0));
    } else if (key == "cast_sound") {
        parse_sound(k, source, what, c.cast_sound);
    } else if (key == "loop_sound") {
        parse_sound(k, source, what, c.loop_sound);
    } else if (key == "impact_sound") {
        parse_sound(k, source, what, c.impact_sound);
    } else if (key == "hit_sound") {
        parse_sound(k, source, what, c.hit_sound);
    } else if (key == "impact_fx") {
        c.impact_fx.name.assign(k.value(0));
    } else if (key == "decal") {
        c.decal.name.assign(k.value(0));
    } else if (key == "dlight") {
        parse_dlight(k, source, what, c.dlight);
    } else if (key == "tracer") {
        parse_tracer(k, source, what, c.tracer);
    } else if (key == "channel_fx") {
        c.channel_fx.name.assign(k.value(0));
    } else if (key == "projectile_fx") {
        parse_projectile_fx(k, source, what, c.projectile_fx);
    } else {
        return false;
    }
    return true;
}

// splash { radius 160  damage 27.5  falloff linear  self_damage_scale 0.45  knockback 300  self_knockback 400 }
void SpellTable::parse_splash(const grim::GdfNode& k, const char* source, const char* what, SplashDef& s) {
    parse_block(kSplashSettings, k, source, what, s, [&](const grim::GdfNode& c) {
        if (c.key != "falloff") return false;
        if (c.value(0) != "linear") warn(source, c.line, "%s: only 'falloff linear' is supported", what);
        return true;
    });
    s.enabled = s.radius > 0.0f;
}

// Cast keys: what the impact does around it (splash) and which breakable materials it destroys (breaks).
bool SpellTable::parse_cast_impact_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "splash") {
        parse_splash(k, source, what, c.splash);
    } else if (key == "breaks") {
        for (const std::string_view m : k.list) {
            const u8 bit = material_bit(m);
            if (!bit)
                warn(source, k.line, "%s: unknown material '%.*s' in breaks", what, static_cast<int>(m.size()),
                     m.data());
            c.breaks |= bit;
        }
    } else {
        return false;
    }
    return true;
}

// field { radius 144  duration 18  blocks_vision true  dps 35  tag fog  fx fog_cloud }
void SpellTable::parse_field(const grim::GdfNode& k, const char* source, const char* what, FieldDef& f) {
    f.enabled = true;
    parse_block(kFieldSettings, k, source, what, f, [&](const grim::GdfNode& c) {
        if (c.key == "fx") {
            f.fx.name.assign(c.value(0));
        } else if (c.key == "tag") {
            f.tag = field_tag_bit(c.value(0));
            if (!f.tag)
                warn(source, c.line, "%s field: unknown tag '%.*s'", what, static_cast<int>(c.value(0).size()),
                     c.value(0).data());
        } else if (c.key == "loud_footsteps") {
            f.later_phase = true;  // an effect of a later phase: the cast waits for it
        } else {
            return false;
        }
        return true;
    });
    if (!(f.radius > 0.0f) || !(f.duration > 0.0f)) f.enabled = false;
}

// blind { max_duration 4.5  range 2048  min_dot -0.2  afterimage 1.0  muffle true }
void SpellTable::parse_blind(const grim::GdfNode& k, const char* source, const char* what, BlindDef& b) {
    b.enabled = true;
    parse_block(kBlindSettings, k, source, what, b, [](const grim::GdfNode& c) {
        return c.key == "afterimage" || c.key == "muffle";  // schema only (after the MVP)
    });
}

// Cast keys of the thrown delivery: strengths, fuse, bounce, and what it does when it goes off.
bool SpellTable::parse_cast_thrown_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    ThrownDef& t = c.thrown;
    if (key == "throw") {
        for (const grim::GdfNode& tk : k.children()) {
            const u32 i = tk.key == "long" ? 0u : (tk.key == "medium" ? 1u : (tk.key == "short" ? 2u : 3u));
            if (i < 3) t.strength[i] = num(tk, 0, t.strength[i], 0.05f, 2.0f, source, what);
            else
                warn(source, tk.line, "%s throw: unknown strength '%.*s'", what, static_cast<int>(tk.key.size()),
                     tk.key.data());
        }
    } else if (key == "fuse") {
        if (k.value(0) == "rest") t.fuse = FuseKind::Rest;
        else if (k.value(0) == "impact") t.fuse = FuseKind::Impact;
        else if (k.value(0) == "proximity") t.fuse = FuseKind::Proximity;
        else {
            t.fuse = FuseKind::Timer;
            t.fuse_time = num(k, 0, 1.6f, 0.0f, 30.0f, source, what);
        }
    } else if (key == "field") {
        parse_field(k, source, what, t.field);
    } else if (key == "on_touch") {
        // on_touch [ status burn 3.0 ]: the field's status on characters inside.
        const i32 s = k.list.size() >= 2 && k.list[0] == "status" ? status_from_name(k.list[1]) : -1;
        f32 seconds = 0.0f;
        if (s < 0 || k.list.size() < 3 || !parse_number(k.list[2], &seconds)) {
            warn(source, k.line, "%s: on_touch expects [ status <name> <seconds> ]", what);
        } else {
            t.field.touch_status = static_cast<u8>(s);
            t.field.touch_seconds = grim::clamp(seconds, 0.0f, 60.0f);
        }
    } else if (key == "blind") {
        parse_blind(k, source, what, t.blind);
    } else if (key == "explosion") {
        // explosion { radius 350  damage 98  falloff linear  ward_pen 0.6  self_damage_scale 1.0 }: the splash, with the
        // ward penetration of the cast.
        SplashDef& s = c.splash;
        parse_block(kSplashSettings, k, source, what, s, [&](const grim::GdfNode& e) {
            if (e.key == "ward_pen") {
                c.ward_pen = num(e, 0, 0.0f, 0.0f, 1.0f, source, what);
            } else if (e.key != "falloff") {
                return false;
            } else if (e.value(0) != "linear") {
                warn(source, e.line, "%s explosion: only 'falloff linear' is supported", what);
            }
            return true;
        });
        s.enabled = s.radius > 0.0f;
    } else if (key == "on_blast") {
        parse_on_blast(k, source, what, t);
    } else if (key == "summon") {
        SummonDef& m = t.summon;
        m.enabled = true;
        parse_block(kSummonSettings, k, source, what, m, [&](const grim::GdfNode& s) {
            if (s.key != "minion") return false;
            m.minion.assign(s.value(0));
            return true;
        });
        if (m.minion.empty() || m.count == 0) {
            warn(source, k.line, "%s: summon needs a minion and a count", what);
            m.enabled = false;
        }
    } else if (key == "extinguishes") {
        for (const std::string_view tag : k.list) {
            const u8 bit = field_tag_bit(tag);
            if (!bit)
                warn(source, k.line, "%s: unknown tag '%.*s' in extinguishes", what, static_cast<int>(tag.size()),
                     tag.data());
            t.extinguishes |= bit;
        }
    } else {
        return false;
    }
    return true;
}

// chain { count 1  radius 220  damage_mult 0.5 }
void SpellTable::parse_chain(const grim::GdfNode& k, const char* source, const char* what, ChainDef& chain) {
    chain = ChainDef{};
    parse_block(kChainSettings, k, source, what, chain, [](const grim::GdfNode&) { return false; });
    if (!(chain.radius > 0.0f)) chain.count = 0;
}

// aura { radius 150  damage 8  interval 0.25 }
void SpellTable::parse_aura(const grim::GdfNode& k, const char* source, const char* what, AuraDef& aura) {
    aura = AuraDef{};
    parse_block(kAuraSettings, k, source, what, aura, [](const grim::GdfNode&) { return false; });
    aura.enabled = aura.radius > 0.0f && aura.damage > 0.0f;
}

// barrier { width 192  height 112  thickness 16  health 250  duration 6  rise_time 0.5  range 600
//           walkable false  weak_to fire 2.0 }
void SpellTable::parse_barrier(const grim::GdfNode& k, const char* source, const char* what, BarrierDef& b) {
    b = BarrierDef{};
    b.enabled = true;
    parse_block(kBarrierSettings, k, source, what, b, [&](const grim::GdfNode& c) {
        if (c.key == "model") {
            b.model.assign(c.value(0));
        } else if (c.key == "weak_to") {
            b.weak_school = spell_school_from_name(c.value(0));
            b.weak_mult = num(c, 1, 1.0f, 0.0f, 10.0f, source, what);
            if (b.weak_school == SpellSchool::None)
                warn(source, c.line, "%s barrier: unknown school '%.*s' in weak_to", what,
                     static_cast<int>(c.value(0).size()), c.value(0).data());
        } else {
            return false;
        }
        return true;
    });
}

// on_blast [ status rime 2.5  status grounded 2.5 ]: statuses of a thrown item's blast.
void SpellTable::parse_on_blast(const grim::GdfNode& k, const char* source, const char* what, ThrownDef& t) {
    t.on_blast_count = 0;
    const usize n = k.list.size();
    for (usize i = 0; i < n;) {
        f32 seconds = 0.0f;
        const i32 s = i + 1 < n && k.list[i] == "status" ? status_from_name(k.list[i + 1]) : -1;
        if (s < 0 || i + 2 >= n || !parse_number(k.list[i + 2], &seconds)) {
            warn(source, k.line, "%s: on_blast expects [ status <name> <seconds> ... ]", what);
            return;
        }
        if (t.on_blast_count >= kMaxOnBlast) {
            warn(source, k.line, "%s: more than %u on_blast statuses", what, kMaxOnBlast);
            return;
        }
        t.on_blast_status[t.on_blast_count] = static_cast<u8>(s);
        t.on_blast_seconds[t.on_blast_count] = grim::clamp(seconds, 0.0f, 60.0f);
        ++t.on_blast_count;
        i += 3;
    }
}

// Cast keys with a block of their own: chains, auras and barriers.
bool SpellTable::parse_cast_arsenal_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    if (k.key == "chain") parse_chain(k, source, what, c.chain);
    else if (k.key == "aura") parse_aura(k, source, what, c.aura);
    else if (k.key == "barrier") parse_barrier(k, source, what, c.barrier);
    else return false;
    return true;
}

void SpellTable::check_cast_arsenal(const grim::GdfNode& node, const char* source, const char* what, CastDef& c) {
    const bool ray = c.delivery == CastDelivery::Hitscan || c.delivery == CastDelivery::Beam;
    const bool projectile = c.delivery == CastDelivery::Projectile;
    if (c.channel && c.delivery != CastDelivery::Beam && c.delivery != CastDelivery::Stream) {
        warn(source, node.line, "%s: only a beam or a stream can be channelled", what);
        c.channel = false;
    }
    if (c.channel) c.automatic = true;  // a channel repeats while held
    if (c.chain.count && !ray) {
        warn(source, node.line, "%s: a chain needs a hitscan or beam delivery", what);
        c.chain = ChainDef{};
    }
    // A thrown item's `bounces` belongs to a later phase (the Scrying Eye): kept, unused.
    const bool bounces = c.bounces && c.delivery != CastDelivery::Thrown;
    if ((c.aura.enabled || c.pass_through || bounces) && !projectile && c.delivery != CastDelivery::Thrown) {
        warn(source, node.line, "%s: aura, pass_through and bounces need a projectile delivery", what);
        c.aura = AuraDef{};
        c.pass_through = false;
        c.bounces = 0;
    }
    if (c.delivery == CastDelivery::Beam) c.penetration = 0;  // a beam stops at the first wall
    if (c.delivery == CastDelivery::Barrier && !c.barrier.enabled) {
        warn(source, node.line, "%s: a barrier delivery needs a barrier block; using the defaults", what);
        c.barrier.enabled = true;
    }
    if (c.delivery == CastDelivery::Leap && !(c.self_impulse > 0.0f)) {
        warn(source, node.line, "%s: a leap needs a self_impulse above 0, using 400", what);
        c.self_impulse = 400.0f;
    }
    if (c.thrown.fuse == FuseKind::Proximity &&
        (c.delivery != CastDelivery::Thrown || !(c.thrown.trigger_radius > 0.0f))) {
        if (c.delivery != CastDelivery::Thrown)
            warn(source, node.line, "%s: fuse proximity needs a thrown delivery", what);
        if (!(c.thrown.trigger_radius > 0.0f)) c.thrown.trigger_radius = 96.0f;
    }
    if (c.delivery == CastDelivery::Stream) {
        c.spread = SpreadTable{};
        if (c.cone_angle <= 0.0f) c.cone_angle = 5.0f;
        if (c.range > 4096.0f) {
            warn(source, node.line, "%s: a stream reaches at most 4096 units", what);
            c.range = 4096.0f;
        }
    }
}

void SpellTable::parse_cast(const grim::GdfNode& node, const char* source, const char* item, CastDef& c) {
    c = CastDef{};
    c.defined = true;
    c.gdf_line = node.line;
    char what[96];
    grim::str_format(what, sizeof(what), "%s %.*s", item, static_cast<int>(node.key.size()), node.key.data());
    CastKeysSeen seen;

    for (const grim::GdfNode& k : node.children()) {
        // Each group returns true when the key is one of its own.
        if (parse_cast_setting(k, source, what, c, seen)) continue;
        if (parse_cast_delivery_key(k, source, what, c, seen)) continue;
        if (parse_cast_accuracy_key(k, source, what, c)) continue;
        if (parse_cast_effect_key(k, source, what, c)) continue;
        if (parse_cast_cosmetic_key(k, source, what, c)) continue;
        if (parse_cast_impact_key(k, source, what, c)) continue;
        if (parse_cast_thrown_key(k, source, what, c)) continue;
        if (parse_cast_arsenal_key(k, source, what, c)) continue;
        if (known(kLaterCastKeys, k.key)) c.later_phase = true;
        else if (!known(kUnusedCastKeys, k.key)) warn_unknown_key(k, source, what);
    }
    if (c.thrown.field.later_phase) c.later_phase = true;
    if (seen.falloff_range_inline > 0.0f && !seen.have_falloff_range) c.falloff_range = seen.falloff_range_inline;
    if (c.delivery == CastDelivery::None) {
        warn(source, node.line, "%s: no delivery; the cast is ignored", what);
        c.defined = false;
        return;
    }
    // On every cast, actions included (their draw keys are hashed with the table).
    if (c.draw.time > 0.0f && c.draw.min_time > c.draw.time) {
        warn(source, node.line, "%s: min_draw %.2f > draw_time %.2f, using draw_time", what,
             static_cast<double>(c.draw.min_time), static_cast<double>(c.draw.time));
        c.draw.min_time = c.draw.time;
    }
    if (c.delivery == CastDelivery::Action) {
        if (c.zoom.count == 0) warn(source, node.line, "%s: an action without zoom_levels does nothing", what);
        check_cast_arsenal(node, source, what, c);
        return;
    }
    if (c.draw.time > 0.0f) {
        // A draw: the release casts, so the refire gap is one tick unless given.
        if (!seen.have_interval) c.interval = grim::kTickSecondsF;
        if (!(c.draw.speed_min > 0.0f)) c.draw.speed_min = c.speed;
        if (!(c.draw.damage_min > 0.0f)) c.draw.damage_min = c.damage;
    } else if (!seen.have_interval && c.charge_time <= 0.0f) {
        // Casts without an interval (charge-ups) still need a refire gap.
        c.interval = c.delivery == CastDelivery::Projectile ? 1.0f : 0.5f;
    }
    if (c.delivery == CastDelivery::Projectile && !(c.speed > 0.0f)) {
        warn(source, node.line, "%s: projectile without a speed, using 1000", what);
        c.speed = 1000.0f;
    }
    if (c.delivery == CastDelivery::Melee) {
        c.spread = SpreadTable{};  // melee never spreads
        if (c.range > 256.0f) c.range = 256.0f;
    }
    if (c.delivery == CastDelivery::Cone && c.cone_angle <= 0.0f) c.cone_angle = 5.0f;
    check_cast_arsenal(node, source, what, c);
    if (c.burst > 1 && c.burst_interval <= 0.0f) c.burst_interval = grim::kTickSecondsF;
}

void SpellTable::parse_item(const grim::GdfNode& node, const char* source, u32 item_id) {
    ItemSpellDef& d = defs_[item_id];
    d = ItemSpellDef{};
    d.item_id = static_cast<u16>(item_id);
    d.name.assign(node.value(0));
    const char* item = d.name.c_str();
    for (const grim::GdfNode& c : node.children()) {
        if (!known(kItemKeys, c.key)) {
            warn(source, c.line, "item %s: unknown key '%.*s'", item, static_cast<int>(c.key.size()), c.key.data());
            continue;
        }
        if (c.key == "school") {
            d.school = spell_school_from_name(c.value(0));
            if (d.school == SpellSchool::None && c.value(0) != "none") {
                warn(source, c.line, "item %s: unknown school '%.*s'", item, static_cast<int>(c.value(0).size()),
                     c.value(0).data());
            }
        } else if (c.key == "resource") {
            parse_resource(c, source, item, d.resource);
        } else if (c.key == "primary_cast" || c.key == "alt_cast") {
            CastDef& cast = d.cast[c.key == "primary_cast" ? 0 : 1];
            if (cast.defined)
                warn(source, c.line, "item %s: second '%.*s' block ignored", item, static_cast<int>(c.key.size()),
                     c.key.data());
            else parse_cast(c, source, item, cast);
        }
    }
    d.damage_type = spell_school_damage_type(d.school);
    d.defined = (d.cast[0].defined && d.cast[0].delivery != CastDelivery::Action) ||
                (d.cast[1].defined && d.cast[1].delivery != CastDelivery::Action);
    if (d.defined) ++item_count_;
}

grim::Status SpellTable::load_gdf(std::string_view text, const char* source_name, const ItemTable& items) {
    clear();
    grim::GdfDocument doc(grim::MemTag::Temp);
    if (grim::Status st = grim::gdf_parse(text, source_name, doc); !st) return st;
    // Drift patterns first (items refer to them by name).
    for (const grim::GdfNode& node : doc.root().children()) {
        if (node.key == "drift") parse_drift(node, source_name);
    }
    for (const grim::GdfNode& node : doc.root().children()) {
        if (!known(kTopLevelKeys, node.key)) {
            warn(source_name, node.line, "unknown top-level statement '%.*s'", static_cast<int>(node.key.size()),
                 node.key.data());
            continue;
        }
        if (node.key != "item") continue;
        const std::string_view name = node.value(0);
        const i32 id = items.find_id(name);
        if (id < 0) {
            grim::log_debug("%s:%u: item '%.*s' is not in the item table; no spell definition", source_name, node.line,
                            static_cast<int>(name.size()), name.data());
            continue;
        }
        if (defs_[id].defined || !defs_[id].name.empty()) {
            warn(source_name, node.line, "duplicate item '%.*s' ignored", static_cast<int>(name.size()), name.data());
            continue;
        }
        parse_item(node, source_name, static_cast<u32>(id));
    }
    // Resolve drift names that were not known yet (none in practice: drifts are read first).
    for (ItemSpellDef& d : defs_) {
        for (CastDef& c : d.cast) {
            if (c.drift <= -2) {
                warn(source_name, static_cast<u32>(-2 - c.drift), "item %s: unknown drift pattern", d.name.c_str());
                c.drift = -1;
            }
        }
    }
    grim::log_info("%s: spell definitions for %u item(s), %u drift pattern(s), %u warning(s)", source_name, item_count_,
                   drift_count_, warnings_);
    return {};
}

void SpellTable::load_builtin(const ItemTable& items) {
    const grim::Status st = load_gdf(builtin_items_gdf(), "items.gdf (built-in)", items);
    GRIM_ASSERTF(st.ok(), "built-in spell definitions must parse");
    GRIM_UNUSED(st);
}

namespace {

template <typename Fn>
void for_each_ref(ItemSpellDef& d, Fn&& fn) {
    for (CastDef& c : d.cast) {
        if (!c.defined) continue;
        fn(c.cast_fx);
        fn(c.impact_fx);
        fn(c.decal);
        fn(c.projectile_fx.sprite);
        fn(c.projectile_fx.trail);
        fn(c.projectile_fx.effect);
        fn(c.projectile_fx.rest);
        fn(c.thrown.field.fx);
        fn(c.tracer.beam);
        fn(c.channel_fx);
        fn(c.cast_sound);
        fn(c.loop_sound);
        fn(c.impact_sound);
        fn(c.hit_sound);
        for (u32 i = 0; i < c.on_hit_count; ++i) fn(c.on_hit[i]);
    }
}

}  // namespace

void SpellTable::register_ids(ConfigStrings& cs) {
    for (ItemSpellDef& d : defs_) {
        if (!d.defined) continue;
        for_each_ref(d, [&](auto& ref) {
            using T = std::remove_reference_t<decltype(ref)>;
            if constexpr (std::is_same_v<T, FxRef>) {
                ref.id = ref.name.empty() ? 0 : cs.fx_index(ref.name.view());
            } else if constexpr (std::is_same_v<T, SoundRef>) {
                ref.id = ref.name.empty() ? 0 : cs.sound_index(ref.name.view());
                ref.far_id = ref.far_layer.empty() ? 0 : cs.sound_index(ref.far_layer.view());
            } else {
                if (ref.kind == OnHitKind::Fx || ref.kind == OnHitKind::Decal) ref.id = cs.fx_index(ref.name.view());
                if (ref.kind == OnHitKind::Sound) ref.id = cs.sound_index(ref.name.view());
            }
        });
    }
}

namespace {

// The simulation hash: every value that differs from its default, under its name. So a new setting changes the hash of
// the items that use it and of no other.
struct DefHasher {
    grim::Hasher64 h{0x5350454C4C444546ull};  // "SPELLDEF"
    void f(std::string_view name, f32 v, f32 fallback = 0.0f) {
        if (grim::bit_equal(v, fallback)) return;
        h.update(name);
        h.update(&v, 4);
    }
    void u(std::string_view name, u32 v) {
        if (v == 0) return;
        h.update(name);
        h.update(&v, 4);
    }
    // Every setting of one struct.
    template <typename T, usize N>
    void settings(const SpellSetting<T> (&table)[N], const T& object) {
        static const T kDefaults{};
        for (const SpellSetting<T>& s : table) f(s.key, s.value(object), s.value(kDefaults));
    }
};

void hash_drift(DefHasher& s, const DriftPattern& p) {
    s.u("drift", p.count + 1u);
    s.settings(kDriftSettings, p);
    for (u32 k = 0; k < p.count; ++k) {
        s.h.update(&p.up[k], 4);
        s.h.update(&p.right[k], 4);
    }
}

void hash_spread(DefHasher& s, std::string_view name, const SpreadTable& t) {
    s.h.update(name);
    s.h.update(t.deg, sizeof(t.deg));
}

void hash_field(DefHasher& s, const FieldDef& f) {
    if (!f.enabled) return;
    s.u("field", 1);
    s.settings(kFieldSettings, f);
    s.u("tag", f.tag);
    s.u("touch_status", f.touch_seconds > 0.0f ? f.touch_status + 1u : 0u);
    s.f("touch_seconds", f.touch_seconds);
}

void hash_barrier(DefHasher& s, const BarrierDef& b) {
    if (!b.enabled) return;
    s.u("barrier", 1);
    s.settings(kBarrierSettings, b);
    s.u("weak_school", static_cast<u32>(b.weak_school));
    s.f("weak_mult", b.weak_mult, 1.0f);
}

void hash_thrown(DefHasher& s, const ThrownDef& t) {
    s.settings(kThrownSettings, t);
    s.u("fuse", static_cast<u32>(t.fuse));
    s.u("extinguishes", t.extinguishes);
    hash_field(s, t.field);  // also on projectiles
    if (t.blind.enabled) {
        s.u("blind", 1);
        s.settings(kBlindSettings, t.blind);
    }
    s.f("fuse_time", t.fuse_time, ThrownDef().fuse_time);
    for (u32 i = 0; i < static_cast<u32>(ThrowStrength::Count); ++i) {
        static constexpr std::string_view kNames[] = {"long", "medium", "short"};
        s.f(kNames[i], t.strength[i], ThrownDef().strength[i]);
    }
    s.u("on_blast", t.on_blast_count);
    for (u32 i = 0; i < t.on_blast_count; ++i) {
        s.h.update(&t.on_blast_status[i], 1);
        s.h.update(&t.on_blast_seconds[i], 4);
    }
    if (t.summon.enabled) {
        s.u("summon", 1);
        s.settings(kSummonSettings, t.summon);
        s.h.update(t.summon.minion.view());
    }
}

void hash_cast(DefHasher& s, const CastDef& c, const DriftPattern* drift) {
    s.u("delivery", static_cast<u32>(c.delivery));
    s.settings(kCastSettings, c);
    s.u("hit_groups", c.hit_groups ? 1u : 0u);
    s.u("breaks", c.breaks);
    s.f("falloff", c.falloff_base, 1.0f);
    hash_spread(s, "spread", c.spread);
    if (c.has_spread_zoomed) hash_spread(s, "spread_zoomed", c.spread_zoomed);
    if (c.has_first_cast) {
        s.u("first_cast", 1);
        s.settings(kFirstCastSettings, c);
    }
    if (drift) hash_drift(s, *drift);
    s.settings(kDrawSettings, c.draw);
    s.settings(kZoomSettings, c.zoom);
    s.u("zoom_levels", c.zoom.count);
    s.h.update(c.zoom.levels, c.zoom.count * sizeof(f32));
    if (c.splash.enabled) {
        s.u("splash", 1);
        s.settings(kSplashSettings, c.splash);
    }
    if (c.electrify.enabled) {
        s.u("electrify", 1);
        s.f("electrify_radius", c.electrify.radius);
        s.f("electrify_damage", c.electrify.damage);
    }
    if (c.chain.count) s.settings(kChainSettings, c.chain);
    if (c.aura.enabled) {
        s.u("aura", 1);
        s.settings(kAuraSettings, c.aura);
    }
    hash_barrier(s, c.barrier);
    hash_thrown(s, c.thrown);
    s.u("on_hit", c.on_hit_count);
    for (u32 i = 0; i < c.on_hit_count; ++i) {
        s.u("kind", static_cast<u32>(c.on_hit[i].kind));
        s.u("status", c.on_hit[i].status);
        s.f("seconds", c.on_hit[i].seconds);
    }
}

}  // namespace

u64 SpellTable::item_hash(u32 item_id) const {
    if (item_id >= kMaxItemDefs || !defs_[item_id].defined) return 0;
    const ItemSpellDef& d = defs_[item_id];
    DefHasher s;
    s.u("school", static_cast<u32>(d.school));
    s.u("resource", static_cast<u32>(d.resource.type));
    s.settings(kResourceSettings, d.resource);
    for (u32 k = 0; k < 2; ++k) {
        if (!d.cast[k].defined) continue;
        s.u("cast", k + 1u);
        hash_cast(s, d.cast[k], drift(d.cast[k].drift));
    }
    return s.h.digest();
}

u64 SpellTable::sim_hash() const {
    DefHasher s;
    for (u32 id = 0; id < kMaxItemDefs; ++id) {
        if (!defs_[id].defined) continue;
        s.u("item", id + 1u);
        const u64 h = item_hash(id);
        s.h.update(&h, 8);
    }
    return s.h.digest();
}

}  // namespace game

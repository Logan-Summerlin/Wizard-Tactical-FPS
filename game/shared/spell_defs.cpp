// Spell definitions from items.gdf (docs/design/spells.md 3).
#include "game/shared/spell_defs.h"

#include <cstdarg>
#include <cstring>
#include <type_traits>

#include "engine/core/gdf.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/shared/status.h"

namespace game {

// ---- Names ----------------------------------------------------------------------------------------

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

// ---- Schema (keys known to the loader) --------------------------------------------------------------
// Keys that are part of the items.gdf schema (PROJECT_PLAN 10.2-10.3,
// spell-list-v1.md). Keys parsed for Phase 1 are read below; the rest are
// accepted silently (they belong to primitives of later phases). Anything
// else is a typo and warns.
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

constexpr const char* kCastKeys[] = {
    // Phase 1 (parsed)
    "delivery",
    "interval",
    "automatic",
    "range",
    "damage",
    "direct_damage",
    "backstab_damage",
    "backstab_mult",
    "ward_pen",
    "falloff",
    "falloff_range",
    "headshot_mult",
    "penetration",
    "spread",
    "first_cast",
    "drift",
    "on_hit",
    "on_water",
    "cast_fx",
    "cast_sound",
    "dlight",
    "tracer",
    "burst",
    "burst_interval",
    "speed",
    "gravity",
    "radius",
    "lifetime",
    "projectile_fx",
    "view_kick",
    "windup",
    "telegraph",
    "charges_used",
    "splash",
    "breaks",
    "loop_sound",
    "impact_sound",
    "impact_fx",
    "decal",
    "charge_time",
    "pellets",
    "cone_angle",
    "knockback",
    "hit_sound",
    // MVP M2 (parsed)
    "spread_zoomed",
    "draw_time",
    "min_draw",
    "speed_min_draw",
    "damage_min_draw",
    "action",
    "zoom_levels",
    "glint",
    // MVP M6 (parsed): the thrown delivery, fields, the flash, the blast
    "throw",
    "throw_speed",
    "fuse",
    "bounce",
    "stick",
    "airburst",
    "field",
    "on_touch",
    "blind",
    "explosion",
    "parts_fog",
    "extinguishes",
    // Arsenal v2 stage A (parsed): channels, streams, beams, chains, auras, ricochets
    "channel",
    "tick_rate",
    "chain",
    "aura",
    "pass_through",
    "bounces",
    "bounce_mult",
    "channel_fx",
    // Arsenal v2 stage B (parsed): barriers, leaps, the proximity fuse, blast statuses
    "barrier",
    "self_impulse",
    "arm_time",
    "trigger_radius",
    "on_blast",
    // Later phases (schema only; kLaterCastKeys mark the cast later_phase)
    "beam_fx",
    "trail",
    "parted_by",
    "parted_time",
    "summon",
    "health",
    "reveal",
    "pulse_times",
};

// Gameplay keys of later phases: a cast that uses one is parsed but not executed (not for sale).
// Cosmetic keys (trail, beam_fx) and fog's parted_by / parted_time (the blast's parts_fog is the
// rule) do not count.
constexpr const char* kLaterCastKeys[] = {"health", "reveal", "pulse_times"};

constexpr const char* kResourceKeys[] = {"type",           "charges",       "reserve", "recharge_time",
                                         "recharge_start", "overheat_time", "lockout", "cool_rate"};

constexpr const char* kTopLevelKeys[] = {"item", "minion", "drift"};

template <usize N>
bool known(const char* const (&keys)[N], std::string_view key) {
    for (const char* k : keys) {
        if (key == k) return true;
    }
    return false;
}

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

// ---- Deterministic pow for falloff -------------------------------------------------------------------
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

// ---- Built-in definitions (verbatim copies of the content/defs/items.gdf blocks) ----------------------
constexpr const char kBuiltinGdf[] = R"GDF(
item dagger {
    school          martial
    move_speed      250
    primary_cast {
        delivery        melee
        interval        0.4
        range           48
        damage          12.5
        backstab_damage 45
        ward_pen        0.85
        hit_sound       "spells/bolt_impact"
    }
    alt_cast {
        delivery        melee
        interval        1.0
        range           32
        damage          32.5
        backstab_damage 90
        ward_pen        0.85
        hit_sound       "spells/bolt_impact"
    }
}

item hex_wand {
    school          death
    move_speed      240
    resource { type charges   charges 10   reserve 60   recharge_time 2.2 }
    primary_cast {
        delivery        hitscan
        interval        0.375
        automatic       false
        range           8192
        damage          28
        falloff         0.85
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.47
        penetration     1
        spread          { stand 0.45  crouch 0.35  walk 1.40  run 3.50  air 10.0 }
        first_cast      { idle_time 0.2  spread 0.20 }
        on_hit          [ decal scorch  fx bolt_impact ]
        cast_fx         hex_cast
        cast_sound      { sound "spells/hex_cast"  audible 2000 }
        dlight          { color 0.55 0.85 0.35  radius 120  time 0.05 }
        tracer          { beam hex_bolt  segments 6  noise 2 }
    }
}

item warden_wand {
    school          arcane
    move_speed      240
    resource { type charges   charges 6   reserve 12   recharge_time 2.2 }
    primary_cast {
        delivery        hitscan
        interval        0.43
        automatic       false
        range           8192
        damage          36
        falloff         0.88
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.50
        penetration     1
        spread          { stand 0.35  crouch 0.25  walk 1.20  run 3.20  air 10.0 }
        first_cast      { idle_time 0.2  spread 0.0 }
        on_hit          [ decal scorch  fx bolt_impact ]
        cast_fx         arcane_cast
        cast_sound      { sound "spells/warden_cast"  audible 1800 }
        dlight          { color 0.70 0.55 1.0  radius 110  time 0.05 }
        tracer          { beam arcane_bolt  segments 6  noise 1 }
    }
}

item fireball_staff {
    school          fire
    move_speed      215
    resource { type charges   charges 4   reserve 12   recharge_time 2.8 }
    primary_cast {
        delivery        projectile
        interval        0.75
        automatic       false
        charges_used    1
        speed           1650
        gravity         0.0
        radius          8
        lifetime        6.0
        direct_damage   32.5
        ward_pen        0.70
        on_hit          [ status burn 3.0 ]
        splash          { radius 160  damage 27.5  falloff linear  self_damage_scale 0.45  knockback 300  self_knockback 400 }
        breaks          [ wood ]
        cast_fx         fire_cast
        cast_sound      { sound "spells/fireball_cast"  audible 2400 }
        loop_sound      "spells/fireball_loop"
        impact_sound    "spells/fireball_explode"
        projectile_fx   { sprite fireball  scale 1.0  trail ember }
        impact_fx       explosion_fire
        decal           scorch
        dlight          { color 1.0 0.55 0.2  radius 220  time 0.0 }
    }
    alt_cast {
        delivery        projectile
        interval        0.9
        automatic       false
        charges_used    1
        speed           1000
        gravity         0.7
        radius          6
        lifetime        6.0
        direct_damage   25
        ward_pen        0.70
        on_hit          [ status burn 2.0 ]
        splash          { radius 140  damage 30  falloff linear  self_damage_scale 0.45  knockback 240  self_knockback 300 }
        breaks          [ wood ]
        cast_fx         fire_cast
        cast_sound      { sound "spells/cinder_cast"  audible 2400 }
        loop_sound      "spells/fireball_loop"
        impact_sound    "spells/fireball_explode"
        projectile_fx   { sprite fireball  scale 0.6  trail ember }
        impact_fx       explosion_fire
        decal           scorch
        dlight          { color 1.0 0.55 0.2  radius 160  time 0.0 }
    }
}

item stormcaller_staff {
    school          storm
    move_speed      221
    resource { type charges   charges 10   reserve 30   recharge_time 2.5 }
    primary_cast {
        delivery        hitscan
        interval        0.5
        automatic       false
        range           8192
        damage          56
        falloff         0.98
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.775
        penetration     2
        spread          { stand 0.30  crouch 0.20  walk 1.10  run 6.0  air 14.0 }
        first_cast      { idle_time 0.2  spread 0.0 }
        drift           "drift/storm_arc_v1"
        chain           { count 1  radius 200  damage_mult 0.4 }
        on_hit          [ status shock 0.10  decal scorch  fx bolt_impact ]
        on_water        [ electrify radius 96 damage 7.5 ]
        cast_fx         storm_cast
        cast_sound      { sound "spells/storm_cast"  audible 2600  far_layer "spells/storm_cast_far" }
        dlight          { color 0.55 0.65 1.0  radius 180  time 0.06 }
        tracer          { beam storm_bolt  segments 12  noise 6 }
    }
    alt_cast {
        delivery        projectile
        interval        1.5
        automatic       false
        charges_used    3
        speed           650
        gravity         0.0
        radius          10
        lifetime        3.5
        damage          0
        ward_pen        0.70
        pass_through    true
        aura            { radius 150  damage 8  interval 0.25 }
        splash          { radius 120  damage 20  falloff linear }
        cast_fx         storm_cast
        cast_sound      { sound "spells/ball_cast"  audible 2600 }
        loop_sound      "spells/ball_loop"
        hit_sound       "spells/ball_zap"
        impact_sound    "spells/thunder_blast"
        projectile_fx   { sprite glow_soft  scale 1.0  effect ball_lightning }
        impact_fx       bolt_impact
        dlight          { color 0.55 0.65 1.0  radius 220  time 0.0 }
        tracer          { beam storm_bolt  segments 8  noise 6 }
    }
}

drift "drift/storm_arc_v1" {
    view_punch      0.5
    wander          0.35
    recovery        7.0
    pattern         [ 0 0  0.35 0  0.80 0.05  1.35 0.10  1.95 0.05  2.55 -0.05  3.10 -0.20  3.55 -0.35  3.90 -0.20  4.15 0.15  4.30 0.55  4.40 0.95  4.45 1.25  4.50 1.40  4.55 1.30  4.60 0.95  4.60 0.50  4.65 0.10  4.70 -0.30  4.75 -0.60 ]
}
)GDF";

constexpr u32 kMaxLoggedWarnings = 48;

}  // namespace

std::string_view SpellTable::builtin_gdf() { return std::string_view(kBuiltinGdf, sizeof(kBuiltinGdf) - 1); }

// ---- Flash -----------------------------------------------------------------------------------------------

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

// ---- Falloff -------------------------------------------------------------------------------------------

f32 spell_falloff(f32 base, f32 distance, f32 range) {
    if (!(base < 1.0f) || !(range > 0.0f) || !(distance > 0.0f)) return 1.0f;
    if (!(base > 0.0f)) return 0.0f;
    const f64 y = static_cast<f64>(distance) / static_cast<f64>(range) * det_log_unit(static_cast<f64>(base));
    return static_cast<f32>(det_exp_neg(y));
}

// ---- Penetration table -------------------------------------------------------------------------------

void PenetrationTable::load_builtin() {
    static constexpr f32 kBuiltin[] = {4.0f /*unknown*/, 4.0f /*stone*/, 1.0f /*wood*/,    2.0f /*metal*/,
                                       4.0f /*dirt*/,    4.0f /*grass*/, 1.0f /*plaster*/, 0.5f /*water*/};
    *this = PenetrationTable{};
    for (f32 v : kBuiltin) resistance[count++] = v;
}

grim::Status PenetrationTable::load_gdf(std::string_view text, const char* source_name) {
    load_builtin();
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    count = 1;
    for (const grim::GdfNode& node : doc.root().children()) {
        if (node.key != "surface") continue;
        if (count >= kMaxPenetrationSurfaces) break;
        f32 r = 4.0f;
        const std::string_view name = node.value(0);
        if (name == "wood" || name == "plaster") r = 1.0f;
        if (name == "metal") r = 2.0f;
        if (name == "glass" || name == "water") r = 0.5f;
        const f32 v = node.get_f32("penetration", r);
        resistance[count++] = grim::is_finite(v) && v > 0.0f ? grim::clamp(v, 0.01f, 1000.0f) : r;
    }
    return {};
}

// ---- SpellTable --------------------------------------------------------------------------------------------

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
        if (c.key == "view_punch") {
            p.view_punch = num(c, 0, 0.5f, 0.0f, 1.0f, source, "drift");
        } else if (c.key == "wander") {
            p.wander = num(c, 0, 0.0f, 0.0f, 10.0f, source, "drift");
        } else if (c.key == "recovery") {
            p.recovery = num(c, 0, 7.0f, 0.0f, 1000.0f, source, "drift");
        } else if (c.key == "pattern") {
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
            warn(source, c.line, "drift '%.*s': unknown key '%.*s'", static_cast<int>(name.size()), name.data(),
                 static_cast<int>(c.key.size()), c.key.data());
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
    for (const grim::GdfNode& c : node.children()) {
        if (!known(kResourceKeys, c.key)) {
            warn(source, c.line, "%s resource: unknown key '%.*s'", item, static_cast<int>(c.key.size()), c.key.data());
            continue;
        }
        if (c.key == "charges") r.charges = static_cast<u16>(num(c, 0, 1.0f, 0.0f, 1000.0f, source, item));
        if (c.key == "reserve") r.reserve = static_cast<u16>(num(c, 0, 0.0f, 0.0f, 10000.0f, source, item));
        if (c.key == "recharge_time") r.recharge_time = num(c, 0, 2.0f, 0.0f, 60.0f, source, item);
        if (c.key == "recharge_start") r.recharge_start = num(c, 0, 0.0f, 0.0f, 60.0f, source, item);
        if (c.key == "overheat_time") r.overheat_time = num(c, 0, 4.0f, 0.0f, 60.0f, source, item);
        if (c.key == "lockout") r.lockout = num(c, 0, 2.5f, 0.0f, 60.0f, source, item);
        if (c.key == "cool_rate") r.cool_rate = num(c, 0, 1.0f, 0.0f, 100.0f, source, item);
    }
    if ((r.type == ResourceType::Charges || r.type == ResourceType::PerCharge) && r.charges == 0) {
        warn(source, node.line, "%s: resource with 0 charges, using 1", item);
        r.charges = 1;
    }
    if (r.type == ResourceType::Round && r.charges == 0) r.charges = 1;
}

namespace {

void parse_sound(const grim::GdfNode& c, SoundRef& s) {
    s = SoundRef{};
    if (c.has_block) {
        s.name.assign(c.get_str("sound"));
        s.far_layer.assign(c.get_str("far_layer"));
        const f32 a = c.get_f32("audible", 0.0f);
        s.audible = grim::is_finite(a) ? grim::clamp(a, 0.0f, 65536.0f) : 0.0f;
    } else {
        s.name.assign(c.value(0));
    }
}

}  // namespace

// What parse_cast settles after the last key of a cast block.
struct SpellTable::CastKeysSeen {
    bool have_interval = false;
    bool have_falloff_range = false;
    f32 falloff_range_inline = 0.0f;  // the distance of "falloff <base> per <distance>" (0 = not given)
};

// Cast keys: the kind of cast and how its trigger works.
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
    } else if (key == "interval") {
        c.interval = num(k, 0, 1.0f, 0.015625f, 60.0f, source, what);
        seen.have_interval = true;
    } else if (key == "automatic" || key == "telegraph") {
        bool v = false;
        if (!grim::parse_bool(k.value(0), &v)) {
            warn(source, k.line, "%s: '%.*s' needs true or false", what, static_cast<int>(key.size()), key.data());
        }
        (key == "automatic" ? c.automatic : c.telegraph) = v;
    } else {
        return false;
    }
    return true;
}

// Cast keys: reach and damage of a hit.
bool SpellTable::parse_cast_damage_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                                       CastKeysSeen& seen) {
    const std::string_view key = k.key;
    if (key == "range") {
        c.range = num(k, 0, 8192.0f, 1.0f, 65536.0f, source, what);
    } else if (key == "damage" || key == "direct_damage") {
        c.damage = num(k, 0, 0.0f, 0.0f, 10000.0f, source, what);
    } else if (key == "backstab_damage") {
        c.backstab_damage = num(k, 0, 0.0f, 0.0f, 10000.0f, source, what);
    } else if (key == "backstab_mult") {
        c.backstab_mult = num(k, 0, 1.0f, 0.0f, 100.0f, source, what);
    } else if (key == "ward_pen") {
        c.ward_pen = num(k, 0, 0.0f, 0.0f, 1.0f, source, what);
    } else if (key == "falloff") {
        c.falloff_base = num(k, 0, 1.0f, 0.0f, 1.0f, source, what);
        // The plan's form: "falloff 0.98 per 500".
        if (k.value_count() >= 3 && k.value(1) == "per") {
            seen.falloff_range_inline = num(k, 2, 500.0f, 1.0f, 100000.0f, source, what);
        } else if (k.value_count() > 1) {
            warn(source, k.line, "%s: falloff expects '<base>' or '<base> per <distance>'", what);
        }
    } else if (key == "falloff_range") {
        c.falloff_range = num(k, 0, 500.0f, 1.0f, 100000.0f, source, what);
        seen.have_falloff_range = true;
    } else if (key == "headshot_mult") {
        c.headshot_mult = num(k, 0, 4.0f, 0.0f, 100.0f, source, what);
        c.hit_groups = true;
    } else if (key == "penetration") {
        c.penetration = static_cast<u8>(num(k, 0, 0.0f, 0.0f, 16.0f, source, what));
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
        for (const grim::GdfNode& s : k.children()) {
            if (s.key == "idle_time") {
                c.first_cast_idle = num(s, 0, 0.4f, 0.0f, 60.0f, source, what);
            } else if (s.key == "spread") {
                c.first_cast_spread = num(s, 0, 0.0f, 0.0f, 90.0f, source, what);
            } else {
                warn(source, s.line, "%s first_cast: unknown key '%.*s'", what, static_cast<int>(s.key.size()),
                     s.key.data());
            }
        }
    } else if (key == "draw_time") {
        c.draw.time = num(k, 0, 0.0f, 0.0f, 10.0f, source, what);
    } else if (key == "min_draw") {
        c.draw.min_time = num(k, 0, 0.0f, 0.0f, 10.0f, source, what);
    } else if (key == "speed_min_draw") {
        c.draw.speed_min = num(k, 0, 0.0f, 0.0f, 100000.0f, source, what);
    } else if (key == "damage_min_draw") {
        c.draw.damage_min = num(k, 0, 0.0f, 0.0f, 10000.0f, source, what);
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
    } else if (key == "glint") {
        bool v = false;
        if (!grim::parse_bool(k.value(0), &v)) warn(source, k.line, "%s: 'glint' needs true or false", what);
        c.zoom.glint = v;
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

// Cast keys: what the clients show and play (fx, sounds, decal, dynamic light, tracer).
bool SpellTable::parse_cast_cosmetic_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "cast_fx") {
        c.cast_fx.name.assign(k.value(0));
    } else if (key == "cast_sound") {
        parse_sound(k, c.cast_sound);
    } else if (key == "loop_sound") {
        parse_sound(k, c.loop_sound);
    } else if (key == "impact_sound") {
        parse_sound(k, c.impact_sound);
    } else if (key == "hit_sound") {
        parse_sound(k, c.hit_sound);
    } else if (key == "impact_fx") {
        c.impact_fx.name.assign(k.value(0));
    } else if (key == "decal") {
        c.decal.name.assign(k.value(0));
    } else if (key == "dlight") {
        c.dlight.enabled = true;
        if (const grim::GdfNode* col = k.find("color")) {
            c.dlight.color =
                Vec3(num(*col, 0, 1.0f, 0.0f, 16.0f, source, what), num(*col, 1, 1.0f, 0.0f, 16.0f, source, what),
                     num(*col, 2, 1.0f, 0.0f, 16.0f, source, what));
        }
        if (const grim::GdfNode* r = k.find("radius")) c.dlight.radius = num(*r, 0, 0.0f, 0.0f, 4096.0f, source, what);
        if (const grim::GdfNode* t = k.find("time")) c.dlight.time = num(*t, 0, 0.0f, 0.0f, 60.0f, source, what);
    } else if (key == "tracer") {
        c.tracer.beam.name.assign(k.get_str("beam"));
        c.tracer.segments = static_cast<u8>(grim::clamp(k.get_i32("segments", 8), 1, 64));
        const f32 noise = k.get_f32("noise", 0.0f);
        c.tracer.noise = grim::is_finite(noise) ? grim::clamp(noise, 0.0f, 256.0f) : 0.0f;
    } else if (key == "channel_fx") {
        c.channel_fx.name.assign(k.value(0));
    } else if (key == "projectile_fx") {
        c.projectile_fx.sprite.name.assign(k.get_str("sprite"));
        c.projectile_fx.trail.name.assign(k.get_str("trail"));
        c.projectile_fx.effect.name.assign(k.get_str("effect"));
        c.projectile_fx.rest.name.assign(k.get_str("rest"));
        const f32 scale = k.get_f32("scale", 1.0f);
        c.projectile_fx.scale = grim::is_finite(scale) ? grim::clamp(scale, 0.01f, 100.0f) : 1.0f;
    } else {
        return false;
    }
    return true;
}

// Cast keys with one plain number: bursts, projectile flight, view kick, charge-up, cone and knockback.
bool SpellTable::parse_cast_number_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "burst") {
        c.burst = static_cast<u8>(num(k, 0, 1.0f, 1.0f, 16.0f, source, what));
    } else if (key == "burst_interval") {
        c.burst_interval = num(k, 0, 0.05f, 0.0f, 10.0f, source, what);
    } else if (key == "speed") {
        c.speed = num(k, 0, 1000.0f, 1.0f, 100000.0f, source, what);
    } else if (key == "gravity") {
        c.gravity = num(k, 0, 0.0f, 0.0f, 10.0f, source, what);
    } else if (key == "radius") {
        c.radius = num(k, 0, 0.0f, 0.0f, 128.0f, source, what);
    } else if (key == "lifetime") {
        c.lifetime = num(k, 0, 5.0f, 0.015625f, 120.0f, source, what);
    } else if (key == "view_kick") {
        c.view_kick = num(k, 0, 0.0f, 0.0f, 45.0f, source, what);
    } else if (key == "windup") {
        c.windup = num(k, 0, 0.0f, 0.0f, 10.0f, source, what);
    } else if (key == "charges_used") {
        c.charges_used = static_cast<u8>(num(k, 0, 1.0f, 0.0f, 255.0f, source, what));
    } else if (key == "charge_time") {
        c.charge_time = num(k, 0, 0.0f, 0.0f, 60.0f, source, what);
    } else if (key == "pellets") {
        c.pellets = static_cast<u8>(num(k, 0, 1.0f, 1.0f, static_cast<f32>(kMaxPellets), source, what));
    } else if (key == "cone_angle") {
        c.cone_angle = num(k, 0, 0.0f, 0.0f, 90.0f, source, what);
    } else if (key == "knockback") {
        c.knockback = num(k, 0, 0.0f, 0.0f, 10000.0f, source, what);
    } else {
        return false;
    }
    return true;
}

// Cast keys: what the impact does around it (splash) and which breakable materials it destroys (breaks).
bool SpellTable::parse_cast_impact_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c) {
    const std::string_view key = k.key;
    if (key == "splash") {
        SplashDef& s = c.splash;
        s.enabled = true;
        for (const grim::GdfNode& sk : k.children()) {
            if (sk.key == "radius") s.radius = num(sk, 0, 0.0f, 0.0f, 4096.0f, source, what);
            else if (sk.key == "damage") s.damage = num(sk, 0, 0.0f, 0.0f, 10000.0f, source, what);
            else if (sk.key == "self_damage_scale") s.self_damage_scale = num(sk, 0, 1.0f, 0.0f, 10.0f, source, what);
            else if (sk.key == "knockback") s.knockback = num(sk, 0, 0.0f, 0.0f, 10000.0f, source, what);
            else if (sk.key == "self_knockback") s.self_knockback = num(sk, 0, 0.0f, 0.0f, 10000.0f, source, what);
            else if (sk.key == "falloff") {
                if (sk.value(0) != "linear")
                    warn(source, sk.line, "%s splash: only 'falloff linear' is supported", what);
            } else {
                warn(source, sk.line, "%s splash: unknown key '%.*s'", what, static_cast<int>(sk.key.size()),
                     sk.key.data());
            }
        }
        if (!(s.radius > 0.0f)) s.enabled = false;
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
    for (const grim::GdfNode& fk : k.children()) {
        if (fk.key == "radius") f.radius = num(fk, 0, 0.0f, 0.0f, 2048.0f, source, what);
        else if (fk.key == "duration") f.duration = num(fk, 0, 0.0f, 0.0f, 120.0f, source, what);
        else if (fk.key == "dps") f.dps = num(fk, 0, 0.0f, 0.0f, 1000.0f, source, what);
        else if (fk.key == "blocks_vision") f.blocks_vision = fk.value(0) == "true";
        else if (fk.key == "fx") f.fx.name.assign(fk.value(0));
        else if (fk.key == "tag") {
            f.tag = field_tag_bit(fk.value(0));
            if (!f.tag)
                warn(source, fk.line, "%s field: unknown tag '%.*s'", what, static_cast<int>(fk.value(0).size()),
                     fk.value(0).data());
        } else if (fk.key == "heal") {
            f.heal = num(fk, 0, 0.0f, 0.0f, 400.0f, source, what);
        } else if (fk.key == "slow" || fk.key == "no_jump") {
            // true / false (a number above 0, the old spelling of the slow, counts as true).
            bool v = false;
            f32 n = 0.0f;
            if (!grim::parse_bool(fk.value(0), &v)) {
                v = parse_number(fk.value(0), &n) && n > 0.0f;
                if (!v && n == 0.0f && fk.value(0) != "0")
                    warn(source, fk.line, "%s field: '%.*s' needs true or false", what, static_cast<int>(fk.key.size()),
                         fk.key.data());
            }
            (fk.key == "slow" ? f.slow : f.no_jump) = v;
        } else if (fk.key == "loud_footsteps") {
            // An effect of a later phase: the cast waits for it.
            f.later_phase = true;
        } else {
            warn(source, fk.line, "%s field: unknown key '%.*s'", what, static_cast<int>(fk.key.size()), fk.key.data());
        }
    }
    if (!(f.radius > 0.0f) || !(f.duration > 0.0f)) f.enabled = false;
}

// blind { max_duration 4.5  range 2048  min_dot -0.2  afterimage 1.0  muffle true }
void SpellTable::parse_blind(const grim::GdfNode& k, const char* source, const char* what, BlindDef& b) {
    b.enabled = true;
    for (const grim::GdfNode& bk : k.children()) {
        if (bk.key == "max_duration") b.max_duration = num(bk, 0, 4.5f, 0.0f, 30.0f, source, what);
        else if (bk.key == "range") b.range = num(bk, 0, 2048.0f, 1.0f, 16384.0f, source, what);
        else if (bk.key == "min_dot") b.min_dot = num(bk, 0, -0.2f, -1.0f, 0.49f, source, what);
        else if (bk.key != "afterimage" && bk.key != "muffle")  // schema only (after the MVP)
            warn(source, bk.line, "%s blind: unknown key '%.*s'", what, static_cast<int>(bk.key.size()), bk.key.data());
    }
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
    } else if (key == "throw_speed") {
        c.speed = num(k, 0, 750.0f, 1.0f, 4000.0f, source, what);
    } else if (key == "fuse") {
        if (k.value(0) == "rest") t.fuse = FuseKind::Rest;
        else if (k.value(0) == "impact") t.fuse = FuseKind::Impact;
        else if (k.value(0) == "proximity") t.fuse = FuseKind::Proximity;
        else {
            t.fuse = FuseKind::Timer;
            t.fuse_time = num(k, 0, 1.6f, 0.0f, 30.0f, source, what);
        }
    } else if (key == "bounce") {
        t.bounce = num(k, 0, 0.45f, 0.0f, 1.0f, source, what);
    } else if (key == "stick") {
        t.stick = k.value(0) == "true";
    } else if (key == "airburst") {
        t.airburst = num(k, 0, 0.0f, 0.0f, 30.0f, source, what);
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
        // explosion { radius 350  damage 98  falloff linear  ward_pen 0.6  self_damage_scale 1.0 }: the splash.
        SplashDef& s = c.splash;
        s.enabled = true;
        for (const grim::GdfNode& ek : k.children()) {
            if (ek.key == "radius") s.radius = num(ek, 0, 0.0f, 0.0f, 4096.0f, source, what);
            else if (ek.key == "damage") s.damage = num(ek, 0, 0.0f, 0.0f, 10000.0f, source, what);
            else if (ek.key == "ward_pen") c.ward_pen = num(ek, 0, 0.0f, 0.0f, 1.0f, source, what);
            else if (ek.key == "self_damage_scale") s.self_damage_scale = num(ek, 0, 1.0f, 0.0f, 10.0f, source, what);
            else if (ek.key == "falloff") {
                if (ek.value(0) != "linear")
                    warn(source, ek.line, "%s explosion: only 'falloff linear' is supported", what);
            } else {
                warn(source, ek.line, "%s explosion: unknown key '%.*s'", what, static_cast<int>(ek.key.size()),
                     ek.key.data());
            }
        }
        if (!(s.radius > 0.0f)) s.enabled = false;
    } else if (key == "arm_time") {
        t.arm_time = num(k, 0, 1.5f, 0.0f, 30.0f, source, what);
    } else if (key == "trigger_radius") {
        t.trigger_radius = num(k, 0, 96.0f, 1.0f, 1024.0f, source, what);
    } else if (key == "on_blast") {
        parse_on_blast(k, source, what, t);
    } else if (key == "parts_fog") {
        t.parts_fog = num(k, 0, 0.0f, 0.0f, 30.0f, source, what);
    } else if (key == "summon") {
        SummonDef& m = t.summon;
        m.enabled = true;
        for (const grim::GdfNode& mk : k.children()) {
            if (mk.key == "minion") m.minion.assign(mk.value(0));
            else if (mk.key == "count") m.count = static_cast<u8>(num(mk, 0, 2.0f, 1.0f, 8.0f, source, what));
            else if (mk.key == "lifetime") m.lifetime = num(mk, 0, 20.0f, 0.1f, 600.0f, source, what);
            else if (mk.key == "advance") m.advance = num(mk, 0, 1500.0f, 0.0f, 8192.0f, source, what);
            else
                warn(source, mk.line, "%s summon: unknown key '%.*s'", what, static_cast<int>(mk.key.size()),
                     mk.key.data());
        }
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
    for (const grim::GdfNode& ck : k.children()) {
        if (ck.key == "count") chain.count = static_cast<u8>(num(ck, 0, 1.0f, 0.0f, 8.0f, source, what));
        else if (ck.key == "radius") chain.radius = num(ck, 0, 0.0f, 0.0f, 2048.0f, source, what);
        else if (ck.key == "damage_mult") chain.damage_mult = num(ck, 0, 0.5f, 0.0f, 1.0f, source, what);
        else
            warn(source, ck.line, "%s chain: unknown key '%.*s'", what, static_cast<int>(ck.key.size()), ck.key.data());
    }
    if (!(chain.radius > 0.0f)) chain.count = 0;
}

// aura { radius 150  damage 8  interval 0.25 }
void SpellTable::parse_aura(const grim::GdfNode& k, const char* source, const char* what, AuraDef& aura) {
    aura = AuraDef{};
    for (const grim::GdfNode& ak : k.children()) {
        if (ak.key == "radius") aura.radius = num(ak, 0, 0.0f, 0.0f, 2048.0f, source, what);
        else if (ak.key == "damage") aura.damage = num(ak, 0, 0.0f, 0.0f, 1000.0f, source, what);
        else if (ak.key == "interval") aura.interval = num(ak, 0, 0.25f, 0.015625f, 10.0f, source, what);
        else warn(source, ak.line, "%s aura: unknown key '%.*s'", what, static_cast<int>(ak.key.size()), ak.key.data());
    }
    aura.enabled = aura.radius > 0.0f && aura.damage > 0.0f;
}

// barrier { width 192  height 112  thickness 16  health 250  duration 6  rise_time 0.5  range 600
//           walkable false  weak_to fire 2.0 }
void SpellTable::parse_barrier(const grim::GdfNode& k, const char* source, const char* what, BarrierDef& b) {
    b = BarrierDef{};
    b.enabled = true;
    for (const grim::GdfNode& bk : k.children()) {
        if (bk.key == "width") b.width = num(bk, 0, 192.0f, 8.0f, 1024.0f, source, what);
        else if (bk.key == "height") b.height = num(bk, 0, 112.0f, 8.0f, 512.0f, source, what);
        else if (bk.key == "thickness") b.thickness = num(bk, 0, 16.0f, 2.0f, 256.0f, source, what);
        else if (bk.key == "health") b.health = num(bk, 0, 250.0f, 1.0f, 10000.0f, source, what);
        else if (bk.key == "duration") b.duration = num(bk, 0, 6.0f, 0.1f, 300.0f, source, what);
        else if (bk.key == "rise_time") b.rise_time = num(bk, 0, 0.5f, 0.0f, 10.0f, source, what);
        else if (bk.key == "range") b.range = num(bk, 0, 600.0f, 32.0f, 4096.0f, source, what);
        else if (bk.key == "walkable") {
            if (!grim::parse_bool(bk.value(0), &b.walkable))
                warn(source, bk.line, "%s barrier: 'walkable' needs true or false", what);
        } else if (bk.key == "model") {
            b.model.assign(bk.value(0));
        } else if (bk.key == "weak_to") {
            b.weak_school = spell_school_from_name(bk.value(0));
            b.weak_mult = num(bk, 1, 1.0f, 0.0f, 10.0f, source, what);
            if (b.weak_school == SpellSchool::None)
                warn(source, bk.line, "%s barrier: unknown school '%.*s' in weak_to", what,
                     static_cast<int>(bk.value(0).size()), bk.value(0).data());
        } else {
            warn(source, bk.line, "%s barrier: unknown key '%.*s'", what, static_cast<int>(bk.key.size()),
                 bk.key.data());
        }
    }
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

// Cast keys of arsenal v2 stage A: channels, tick rates, chains, auras and ricochets.
bool SpellTable::parse_cast_arsenal_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                                        CastKeysSeen& seen) {
    const std::string_view key = k.key;
    if (key == "channel" || key == "pass_through") {
        bool v = false;
        if (!grim::parse_bool(k.value(0), &v)) {
            warn(source, k.line, "%s: '%.*s' needs true or false", what, static_cast<int>(key.size()), key.data());
        }
        (key == "channel" ? c.channel : c.pass_through) = v;
    } else if (key == "tick_rate") {
        // Ticks per second: the interval's other spelling.
        c.interval = 1.0f / num(k, 0, 16.0f, 1.0f, 64.0f, source, what);
        seen.have_interval = true;
    } else if (key == "chain") {
        parse_chain(k, source, what, c.chain);
    } else if (key == "aura") {
        parse_aura(k, source, what, c.aura);
    } else if (key == "bounces") {
        c.bounces = static_cast<u8>(num(k, 0, 0.0f, 0.0f, 16.0f, source, what));
    } else if (key == "bounce_mult") {
        c.bounce_mult = num(k, 0, 1.0f, 0.0f, 1.0f, source, what);
    } else if (key == "self_impulse") {
        c.self_impulse = num(k, 0, 0.0f, 0.0f, 2000.0f, source, what);
    } else if (key == "barrier") {
        parse_barrier(k, source, what, c.barrier);
    } else {
        return false;
    }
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
    if (c.delivery == CastDelivery::Beam) c.penetration = 0;  // a beam stops at the first wall (arsenal-v2 2.3)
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
        const std::string_view key = k.key;
        if (!known(kCastKeys, key)) {
            warn(source, k.line, "%s: unknown key '%.*s'", what, static_cast<int>(key.size()), key.data());
            continue;
        }
        // Each group returns true when the key is one of its own.
        if (parse_cast_delivery_key(k, source, what, c, seen)) continue;
        if (parse_cast_damage_key(k, source, what, c, seen)) continue;
        if (parse_cast_accuracy_key(k, source, what, c)) continue;
        if (parse_cast_effect_key(k, source, what, c)) continue;
        if (parse_cast_cosmetic_key(k, source, what, c)) continue;
        if (parse_cast_number_key(k, source, what, c)) continue;
        if (parse_cast_impact_key(k, source, what, c)) continue;
        if (parse_cast_thrown_key(k, source, what, c)) continue;
        if (parse_cast_arsenal_key(k, source, what, c, seen)) continue;
        // Remaining schema keys belong to later phases and are accepted as is.
        if (known(kLaterCastKeys, key)) c.later_phase = true;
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
    const grim::Status st = load_gdf(builtin_gdf(), "builtin_spells.gdf", items);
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

void SpellTable::lookup_ids(const ConfigStrings& cs) {
    for (ItemSpellDef& d : defs_) {
        if (!d.defined) continue;
        for_each_ref(d, [&](auto& ref) {
            using T = std::remove_reference_t<decltype(ref)>;
            if constexpr (std::is_same_v<T, FxRef>) {
                ref.id = ref.name.empty() ? 0 : cs.find_fx(ref.name.view());
            } else if constexpr (std::is_same_v<T, SoundRef>) {
                ref.id = ref.name.empty() ? 0 : cs.find_sound(ref.name.view());
                ref.far_id = ref.far_layer.empty() ? 0 : cs.find_sound(ref.far_layer.view());
            } else {
                if (ref.kind == OnHitKind::Fx || ref.kind == OnHitKind::Decal) ref.id = cs.find_fx(ref.name.view());
                if (ref.kind == OnHitKind::Sound) ref.id = cs.find_sound(ref.name.view());
            }
        });
    }
}

namespace {

struct DefHasher {
    grim::Hasher64 h{0x5350454C4C444546ull};  // "SPELLDEF"
    void f(f32 v) {
        u32 bits = 0;
        std::memcpy(&bits, &v, 4);
        h.update(&bits, 4);
    }
    void u(u32 v) { h.update(&v, 4); }
};

}  // namespace

namespace {

void hash_drift(DefHasher& s, const DriftPattern& p) {
    s.f(p.view_punch);
    s.f(p.wander);
    s.f(p.recovery);
    s.u(p.count);
    for (u32 k = 0; k < p.count; ++k) {
        s.f(p.up[k]);
        s.f(p.right[k]);
    }
}

void hash_field(DefHasher& s, const FieldDef& f) {
    s.u((f.enabled ? 1u : 0u) | (f.blocks_vision ? 2u : 0u) | (static_cast<u32>(f.tag) << 8) |
        (static_cast<u32>(f.touch_status) << 16));
    for (f32 v : {f.radius, f.duration, f.dps, f.touch_seconds}) s.f(v);
    // Arsenal v2 stage B effects, hashed only when used (the other fields keep their hashes).
    if (f.heal > 0.0f || f.slow || f.no_jump) {
        s.u((f.slow ? 1u : 0u) | (f.no_jump ? 2u : 0u));
        s.f(f.heal);
    }
}

void hash_barrier(DefHasher& s, const BarrierDef& b) {
    s.u((b.walkable ? 1u : 0u) | (static_cast<u32>(b.weak_school) << 8));
    for (f32 v : {b.weak_mult, b.width, b.height, b.thickness, b.health, b.duration, b.rise_time, b.range}) s.f(v);
}

// Arsenal v2 stage A values, hashed only when a cast uses one (the other items keep their hashes).
void hash_arsenal(DefHasher& s, const CastDef& c) {
    const bool used = c.channel || c.pass_through || c.bounces || c.chain.count || c.aura.enabled ||
                      (c.delivery != CastDelivery::Thrown && c.thrown.field.enabled);
    if (!used) return;
    s.u((c.channel ? 1u : 0u) | (c.pass_through ? 2u : 0u) | (static_cast<u32>(c.bounces) << 8) |
        (static_cast<u32>(c.chain.count) << 16));
    for (f32 v : {c.bounce_mult, c.chain.radius, c.chain.damage_mult}) s.f(v);
    s.u(c.aura.enabled ? 1u : 0u);
    for (f32 v : {c.aura.radius, c.aura.damage, c.aura.interval}) s.f(v);
    if (c.delivery != CastDelivery::Thrown) {
        hash_field(s, c.thrown.field);
        s.u(c.thrown.extinguishes);
    }
}

// Arsenal v2 stage B values of a cast (barriers, leaps), hashed only when used.
void hash_stage_b(DefHasher& s, const CastDef& c) {
    if (c.barrier.enabled) hash_barrier(s, c.barrier);
    if (c.self_impulse > 0.0f) s.f(c.self_impulse);
}

void hash_thrown(DefHasher& s, const ThrownDef& t) {
    s.u(static_cast<u32>(t.fuse) | (t.stick ? 0x100u : 0u) | (static_cast<u32>(t.extinguishes) << 16));
    for (f32 v : t.strength) s.f(v);
    for (f32 v : {t.fuse_time, t.bounce, t.airburst, t.parts_fog}) s.f(v);
    hash_field(s, t.field);
    const BlindDef& b = t.blind;
    s.u(b.enabled ? 1u : 0u);
    for (f32 v : {b.max_duration, b.range, b.min_dot}) s.f(v);
    if (t.fuse == FuseKind::Proximity || t.on_blast_count) {
        s.f(t.arm_time);
        s.f(t.trigger_radius);
        s.u(t.on_blast_count);
        for (u32 i = 0; i < t.on_blast_count; ++i) {
            s.u(t.on_blast_status[i]);
            s.f(t.on_blast_seconds[i]);
        }
    }
    const SummonDef& m = t.summon;
    if (!m.enabled) return;  // items without one keep their hashes
    s.u(m.count);
    for (f32 v : {m.lifetime, m.advance}) s.f(v);
    s.h.update(m.minion.view());
}

}  // namespace

u64 SpellTable::item_hash(u32 item_id) const {
    DefHasher s;
    if (item_id >= kMaxItemDefs || !defs_[item_id].defined) return 0;
    const ItemSpellDef& d = defs_[item_id];
    s.u(static_cast<u32>(d.school));
    const ResourceDef& r = d.resource;
    s.u(static_cast<u32>(r.type));
    s.u(r.charges);
    s.u(r.reserve);
    s.f(r.recharge_time);
    s.f(r.recharge_start);
    s.f(r.overheat_time);
    s.f(r.lockout);
    s.f(r.cool_rate);
    for (const CastDef& c : d.cast) {
        s.u(c.defined ? 1u : 0u);
        if (!c.defined) continue;
        s.u(static_cast<u32>(c.delivery) | (c.automatic ? 0x100u : 0u) | (c.hit_groups ? 0x200u : 0u));
        s.u(c.charges_used | (static_cast<u32>(c.burst) << 8) | (static_cast<u32>(c.penetration) << 16) |
            (static_cast<u32>(c.pellets) << 24));
        s.u(c.breaks);
        for (f32 v : {c.interval,
                      c.burst_interval,
                      c.charge_time,
                      c.damage,
                      c.backstab_damage,
                      c.backstab_mult,
                      c.headshot_mult,
                      c.ward_pen,
                      c.falloff_base,
                      c.falloff_range,
                      c.range,
                      c.knockback,
                      c.cone_angle,
                      c.first_cast_idle,
                      c.first_cast_spread,
                      c.view_kick,
                      c.speed,
                      c.gravity,
                      c.radius,
                      c.lifetime,
                      c.splash.radius,
                      c.splash.damage,
                      c.splash.self_damage_scale,
                      c.splash.knockback,
                      c.splash.self_knockback,
                      c.electrify.radius,
                      c.electrify.damage}) {
            s.f(v);
        }
        for (f32 v : c.spread.deg) s.f(v);
        s.u((c.has_first_cast ? 1u : 0u) | (c.splash.enabled ? 2u : 0u) | (c.electrify.enabled ? 4u : 0u) |
            (c.drift >= 0 ? 8u : 0u));
        if (const DriftPattern* p = drift(c.drift)) hash_drift(s, *p);
        // MVP M2 values, hashed only when used (Phase 1 definitions keep their hash).
        if (c.draw.time > 0.0f) {
            for (f32 v : {c.draw.time, c.draw.min_time, c.draw.speed_min, c.draw.damage_min}) s.f(v);
        }
        if (c.has_spread_zoomed) {
            for (f32 v : c.spread_zoomed.deg) s.f(v);
        }
        if (c.zoom.count) {
            s.u(c.zoom.count | (c.zoom.glint ? 0x100u : 0u));
            for (u32 i = 0; i < c.zoom.count; ++i) s.f(c.zoom.levels[i]);
        }
        // MVP M6 values, hashed only for thrown casts (the other items keep their hash).
        if (c.delivery == CastDelivery::Thrown) hash_thrown(s, c.thrown);
        hash_arsenal(s, c);
        hash_stage_b(s, c);
        s.u(c.on_hit_count);
        for (u32 i = 0; i < c.on_hit_count; ++i) {
            s.u(static_cast<u32>(c.on_hit[i].kind) | (static_cast<u32>(c.on_hit[i].status) << 8));
            s.f(c.on_hit[i].seconds);
        }
    }
    return s.h.digest();
}

u64 SpellTable::sim_hash() const {
    DefHasher s;
    s.u(drift_count_);
    for (u32 i = 0; i < drift_count_; ++i) hash_drift(s, drifts_[i]);
    for (u32 id = 0; id < kMaxItemDefs; ++id) {
        if (!defs_[id].defined) continue;
        s.u(id);
        const u64 h = item_hash(id);
        s.h.update(&h, 8);
    }
    return s.h.digest();
}

}  // namespace game

// Netfield tables and the field delta codec (see net_fields.h).
#include "game/shared/net_fields.h"

#include <bit>
#include <cstring>
#include <type_traits>

#include "engine/core/log.h"
#include "engine/core/math.h"

namespace game {

namespace {

static_assert(sizeof(Vec3) == 12, "Vec3 must be three packed floats");
static_assert(std::is_standard_layout_v<PmoveState>, "PmoveState must be standard layout for netfields");
static_assert(std::is_standard_layout_v<PlayerSpellState>, "PlayerSpellState must be standard layout");
static_assert(std::is_standard_layout_v<Trajectory>, "Trajectory must be standard layout");
static_assert(std::is_standard_layout_v<GameEvent>, "GameEvent must be standard layout for netfields");
static_assert(std::is_standard_layout_v<UserCmd>, "UserCmd must be standard layout for netfields");

// Float compaction: integers in [-kFloatIntBias, kFloatIntBias) travel in 13 bits.
constexpr u32 kFloatIntBits = 13;
constexpr i32 kFloatIntBias = 1 << (kFloatIntBits - 1);

constexpr NetField field(const char* name, usize offset, usize size, NetFieldKind kind, u32 bits = 0,
                         f32 scale = 0.0f) {
    return NetField{name, static_cast<u32>(offset), static_cast<u8>(size), static_cast<u8>(bits), kind, scale};
}

// Shorthands for the tables.
constexpr NetField f_float(const char* n, usize o) { return field(n, o, 4, NetFieldKind::Float); }
constexpr NetField f_uint(const char* n, usize o, usize size, u32 bits) {
    return field(n, o, size, NetFieldKind::UInt, bits);
}
constexpr NetField f_sint(const char* n, usize o, usize size, u32 bits) {
    return field(n, o, size, NetFieldKind::SInt, bits);
}
constexpr NetField f_fixed(const char* n, usize o, u32 bits, f32 scale) {
    return field(n, o, 4, NetFieldKind::Fixed, bits, scale);
}
constexpr NetField f_angle16(const char* n, usize o) { return field(n, o, 4, NetFieldKind::Angle16, 16); }
constexpr NetField f_var(const char* n, usize o) { return field(n, o, 4, NetFieldKind::VarUInt); }
constexpr NetField f_vdelta(const char* n, usize o) { return field(n, o, 4, NetFieldKind::VarDelta); }

constexpr u32 lc_bits_for(u32 count) {
    u32 bits = 1;
    while ((1u << bits) <= count) ++bits;
    return bits;
}

// Position and velocity quantisation (PROJECT_PLAN 8.4).
constexpr u32 kPosBits = 18;
constexpr f32 kPosScale = 8.0f;
constexpr u32 kVelBits = 16;
constexpr f32 kVelScale = 8.0f;

// ---- EntityState ----------------------------------------------------------------------------------
// NOLINTBEGIN(cppcoreguidelines-macro-usage): table shorthand for offsetof, defined and undefined around one table
#define ES(member) offsetof(EntityState, member)
#define ESV(member, i) (offsetof(EntityState, member) + 4 * (i))
#define ESP(member) (offsetof(EntityState, pos) + offsetof(Trajectory, member))
#define ESPV(member, i) (offsetof(EntityState, pos) + offsetof(Trajectory, member) + 4 * (i))
// NOLINTEND(cppcoreguidelines-macro-usage)

const NetField kEntityStateFields[] = {
    f_fixed("origin.x", ESV(origin, 0), kPosBits, kPosScale),
    f_fixed("origin.y", ESV(origin, 1), kPosBits, kPosScale),
    f_fixed("origin.z", ESV(origin, 2), kPosBits, kPosScale),
    f_fixed("velocity.x", ESV(velocity, 0), kVelBits, kVelScale),
    f_fixed("velocity.y", ESV(velocity, 1), kVelBits, kVelScale),
    f_fixed("velocity.z", ESV(velocity, 2), kVelBits, kVelScale),
    f_angle16("angles.yaw", ESV(angles, 1)),
    f_angle16("angles.pitch", ESV(angles, 0)),
    f_uint("anim_cycle", ES(anim_cycle), 1, 8),
    f_uint("effect_bits", ES(effect_bits), 2, 16),
    f_uint("duck_frac", ES(duck_frac), 1, 8),
    f_uint("event_seq", ES(event_seq), 1, 8),
    f_uint("event_type", ES(event_type), 1, 8),
    f_uint("event_parm", ES(event_parm), 1, 8),
    f_uint("anim_seq", ES(anim_seq), 2, 16),
    f_uint("health_frac", ES(health_frac), 1, 8),
    f_uint("held_item", ES(held_item), 2, 16),
    f_uint("item_slot", ES(item_slot), 1, 8),
    f_sint("mins.x", ES(mins) + 0, 2, 16),
    f_sint("mins.y", ES(mins) + 2, 2, 16),
    f_sint("mins.z", ES(mins) + 4, 2, 16),
    f_sint("maxs.x", ES(maxs) + 0, 2, 16),
    f_sint("maxs.y", ES(maxs) + 2, 2, 16),
    f_sint("maxs.z", ES(maxs) + 4, 2, 16),
    f_uint("solid", ES(solid), 1, 8),
    f_angle16("angles.roll", ESV(angles, 2)),
    f_uint("model_id", ES(model_id), 2, 16),
    f_uint("owner", ES(owner), 2, 16),
    f_uint("team", ES(team), 1, 8),
    f_uint("type", ES(type), 1, 8),
    f_sint("brush_model", ES(brush_model), 2, 16),
    f_uint("loop_sound", ES(loop_sound), 2, 16),
    f_uint("handle", ES(handle), 4, 32),
    f_uint("pos.type", ESP(type), 1, 8),
    f_uint("pos.start_tick", ESP(start_tick), 4, 32),
    f_var("pos.duration", ESP(duration)),
    f_float("pos.gravity", ESP(gravity)),
    f_float("pos.base.x", ESPV(base, 0)),
    f_float("pos.base.y", ESPV(base, 1)),
    f_float("pos.base.z", ESPV(base, 2)),
    f_float("pos.delta.x", ESPV(delta, 0)),
    f_float("pos.delta.y", ESPV(delta, 1)),
    f_float("pos.delta.z", ESPV(delta, 2)),
    f_uint("mode_bits", ES(mode_bits), 2, 16),
};
#undef ES
#undef ESV
#undef ESP
#undef ESPV

// ---- PlayerState ----------------------------------------------------------------------------------
// NOLINTBEGIN(cppcoreguidelines-macro-usage): table shorthand for offsetof, defined and undefined around one table
#define PS(member) offsetof(PlayerState, member)
#define PSA(member, i, stride) (offsetof(PlayerState, member) + (stride) * (i))
#define PM(member) (offsetof(PlayerState, pm) + offsetof(PmoveState, member))
#define PMV(member, i) (offsetof(PlayerState, pm) + offsetof(PmoveState, member) + 4 * (i))
#define SP(member) (offsetof(PlayerState, spell) + offsetof(PlayerSpellState, member))
#define SPA(member, i, stride) (offsetof(PlayerState, spell) + offsetof(PlayerSpellState, member) + (stride) * (i))
// NOLINTEND(cppcoreguidelines-macro-usage)

const NetField kPlayerStateFields[] = {
    // Every tick while moving.
    f_float("pm.origin.x", PMV(origin, 0)), f_float("pm.origin.y", PMV(origin, 1)),
    f_float("pm.origin.z", PMV(origin, 2)), f_float("pm.velocity.x", PMV(velocity, 0)),
    f_float("pm.velocity.y", PMV(velocity, 1)), f_float("pm.velocity.z", PMV(velocity, 2)),
    f_vdelta("command_number", PS(command_number)), f_float("pm.step_distance", PM(step_distance)),
    f_float("pm.fall_speed", PM(fall_speed)), f_vdelta("pm.air_ticks", PM(air_ticks)),
    f_float("pm.duck_press_age[0]", PMV(duck_press_age, 0)), f_float("pm.duck_press_age[1]", PMV(duck_press_age, 1)),
    f_var("pm.flags", PM(flags)), f_float("pm.view_offset", PM(view_offset)), f_float("view_height", PS(view_height)),
    f_float("pm.duck_amount", PM(duck_amount)), f_float("pm.ground_normal.x", PMV(ground_normal, 0)),
    f_float("pm.ground_normal.y", PMV(ground_normal, 1)), f_float("pm.ground_normal.z", PMV(ground_normal, 2)),
    f_vdelta("pm.ground_model", PM(ground_model)), f_vdelta("pm.ground_brush", PM(ground_brush)),
    f_var("pm.ground_contents", PM(ground_contents)), f_float("pm.landing_timer", PM(landing_timer)),
    f_float("pm.tag_timer", PM(tag_timer)), f_float("pm.duck_fatigue_timer", PM(duck_fatigue_timer)),
    f_var("pm.water_level", PM(water_level)), f_var("pm.water_contents", PM(water_contents)),
    f_float("pm.water_jump_timer", PM(water_jump_timer)),
    f_float("pm.water_jump_velocity.x", PMV(water_jump_velocity, 0)),
    f_float("pm.water_jump_velocity.y", PMV(water_jump_velocity, 1)),
    f_float("pm.water_jump_velocity.z", PMV(water_jump_velocity, 2)),
    f_float("pm.ladder_cooldown", PM(ladder_cooldown)),
    // Spell state and view effects (Spike D: change per cast).
    f_float("punch_angles.x", PSA(punch_angles, 0, 4)), f_float("punch_angles.y", PSA(punch_angles, 1, 4)),
    f_float("punch_angles.z", PSA(punch_angles, 2, 4)), f_float("spell.heat", SP(heat)),
    f_float("spell.drift_pitch", SP(drift_pitch)), f_float("spell.drift_yaw", SP(drift_yaw)),
    f_uint("spell.drift_index", SP(drift_index), 2, 16), f_vdelta("spell.next_cast_tick", SP(next_cast_tick)),
    f_vdelta("spell.cast_seq", SP(cast_seq)), f_uint("spell.burst_remaining", SP(burst_remaining), 1, 8),
    f_vdelta("spell.charge_start_tick", SP(charge_start_tick)),
    f_vdelta("spell.recharge_end_tick", SP(recharge_end_tick)), f_uint("spell.flags", SP(flags), 1, 8),
    f_uint("spell.charges[0]", SPA(charges, 0, 2), 2, 16), f_uint("spell.charges[1]", SPA(charges, 1, 2), 2, 16),
    f_uint("spell.charges[2]", SPA(charges, 2, 2), 2, 16), f_uint("spell.charges[3]", SPA(charges, 3, 2), 2, 16),
    f_uint("spell.charges[4]", SPA(charges, 4, 2), 2, 16), f_uint("spell.charges[5]", SPA(charges, 5, 2), 2, 16),
    f_uint("spell.charges[6]", SPA(charges, 6, 2), 2, 16), f_uint("spell.charges[7]", SPA(charges, 7, 2), 2, 16),
    f_uint("spell.reserve[0]", SPA(reserve, 0, 2), 2, 16), f_uint("spell.reserve[1]", SPA(reserve, 1, 2), 2, 16),
    f_uint("spell.reserve[2]", SPA(reserve, 2, 2), 2, 16), f_uint("spell.reserve[3]", SPA(reserve, 3, 2), 2, 16),
    f_uint("spell.reserve[4]", SPA(reserve, 4, 2), 2, 16), f_uint("spell.reserve[5]", SPA(reserve, 5, 2), 2, 16),
    f_uint("spell.reserve[6]", SPA(reserve, 6, 2), 2, 16), f_uint("spell.reserve[7]", SPA(reserve, 7, 2), 2, 16),
    // Health, items, status.
    f_sint("health", PS(health), 2, 16), f_sint("ward", PS(ward), 2, 16), f_uint("held_index", PS(held_index), 1, 8),
    f_float("item_move_speed", PS(item_move_speed)), f_float("speed_scale", PS(speed_scale)),
    f_vdelta("item_switch_tick", PS(item_switch_tick)), f_vdelta("status_end_tick[0]", PSA(status_end_tick, 0, 4)),
    f_vdelta("status_end_tick[1]", PSA(status_end_tick, 1, 4)),
    f_vdelta("status_end_tick[2]", PSA(status_end_tick, 2, 4)),
    f_vdelta("status_end_tick[3]", PSA(status_end_tick, 3, 4)),
    f_vdelta("status_end_tick[4]", PSA(status_end_tick, 4, 4)),
    f_vdelta("status_end_tick[5]", PSA(status_end_tick, 5, 4)),
    f_vdelta("status_end_tick[6]", PSA(status_end_tick, 6, 4)),
    f_vdelta("status_end_tick[7]", PSA(status_end_tick, 7, 4)), f_uint("alive", PS(alive), 1, 1),
    f_uint("flags", PS(flags), 2, 16), f_vdelta("respawn_tick", PS(respawn_tick)),
    f_float("forced_angles.pitch", PSA(forced_angles, 0, 4)), f_float("forced_angles.yaw", PSA(forced_angles, 1, 4)),
    f_float("forced_angles.roll", PSA(forced_angles, 2, 4)), f_vdelta("forced_angles_seq", PS(forced_angles_seq)),
    f_uint("kills", PS(kills), 2, 16), f_uint("deaths", PS(deaths), 2, 16), f_uint("has_hood", PS(has_hood), 1, 1),
    f_uint("inventory_count", PS(inventory_count), 1, 8), f_uint("inventory[0]", PSA(inventory, 0, 2), 2, 16),
    f_uint("inventory[1]", PSA(inventory, 1, 2), 2, 16), f_uint("inventory[2]", PSA(inventory, 2, 2), 2, 16),
    f_uint("inventory[3]", PSA(inventory, 3, 2), 2, 16), f_uint("inventory[4]", PSA(inventory, 4, 2), 2, 16),
    f_uint("inventory[5]", PSA(inventory, 5, 2), 2, 16), f_uint("inventory[6]", PSA(inventory, 6, 2), 2, 16),
    f_uint("inventory[7]", PSA(inventory, 7, 2), 2, 16), f_uint("entity", PS(entity), 2, 16),
    f_uint("slot", PS(slot), 1, 8), f_uint("team", PS(team), 1, 8),
    // Game modes and zoom.
    f_uint("spell.zoom", SP(zoom), 1, 8), f_uint("gold", PS(gold), 2, 16), f_uint("mode_flags", PS(mode_flags), 2, 16),
    f_uint("assists", PS(assists), 2, 16),
    // server_tick travels in the snapshot header; the pads are not sent.
};
#undef PS
#undef PSA
#undef PM
#undef PMV
#undef SP
#undef SPA

// ---- GameEvent ----------------------------------------------------------------------------------------
// NOLINTBEGIN(cppcoreguidelines-macro-usage): table shorthand for offsetof, defined and undefined around one table
#define EV(member) offsetof(GameEvent, member)
#define EVV(member, i) (offsetof(GameEvent, member) + 4 * (i))
// NOLINTEND(cppcoreguidelines-macro-usage)

const NetField kGameEventFields[] = {
    f_uint("type", EV(type), 1, 8),
    f_uint("entity", EV(entity), 4, 32),
    f_fixed("position.x", EVV(position, 0), kPosBits, kPosScale),
    f_fixed("position.y", EVV(position, 1), kPosBits, kPosScale),
    f_fixed("position.z", EVV(position, 2), kPosBits, kPosScale),
    f_var("id", EV(id)),
    f_vdelta("iparam", EV(iparam)),
    f_float("fparam", EV(fparam)),
    f_uint("other", EV(other), 4, 32),
    f_float("normal.x", EVV(normal, 0)),
    f_float("normal.y", EVV(normal, 1)),
    f_float("normal.z", EVV(normal, 2)),
    f_uint("id2", EV(id2), 2, 16),
    f_uint("flags", EV(flags), 1, 8),
    f_float("fparam2", EV(fparam2)),
    // tick is written per tick group; pad is not sent.
};
#undef EV
#undef EVV

// ---- UserCmd ------------------------------------------------------------------------------------------
// NOLINTBEGIN(cppcoreguidelines-macro-usage): table shorthand for offsetof, defined and undefined around one table
#define UC(member) offsetof(UserCmd, member)
// NOLINTEND(cppcoreguidelines-macro-usage)

const NetField kUserCmdFields[] = {
    f_vdelta("command_number", UC(command_number)),
    f_vdelta("tick", UC(tick)),
    f_uint("yaw", UC(yaw), 2, 16),
    f_uint("pitch", UC(pitch), 2, 16),
    f_sint("forward", UC(forward), 1, 8),
    f_sint("side", UC(side), 1, 8),
    f_uint("buttons", UC(buttons), 2, 16),
    f_uint("fire_fraction", UC(fire_fraction), 1, 8),
    f_sint("up", UC(up), 1, 8),
    f_uint("item_select", UC(item_select), 1, 8),
    f_uint("interp_ticks", UC(interp_ticks), 1, 8),
};
#undef UC

const NetFieldTable kEntityStateTable{"EntityState", kEntityStateFields, GRIM_ARRAY_COUNT(kEntityStateFields),
                                      sizeof(EntityState), lc_bits_for(GRIM_ARRAY_COUNT(kEntityStateFields))};
const NetFieldTable kPlayerStateTable{"PlayerState", kPlayerStateFields, GRIM_ARRAY_COUNT(kPlayerStateFields),
                                      sizeof(PlayerState), lc_bits_for(GRIM_ARRAY_COUNT(kPlayerStateFields))};
const NetFieldTable kGameEventTable{"GameEvent", kGameEventFields, GRIM_ARRAY_COUNT(kGameEventFields),
                                    sizeof(GameEvent), lc_bits_for(GRIM_ARRAY_COUNT(kGameEventFields))};
const NetFieldTable kUserCmdTable{"UserCmd", kUserCmdFields, GRIM_ARRAY_COUNT(kUserCmdFields), sizeof(UserCmd),
                                  lc_bits_for(GRIM_ARRAY_COUNT(kUserCmdFields))};

// ---- Raw field access -------------------------------------------------------------------------------------

u32 load_unsigned(const u8* p, u32 size) {
    switch (size) {
        case 1: return p[0];
        case 2: {
            u16 v;
            std::memcpy(&v, p, 2);
            return v;
        }
        default: {
            u32 v;
            std::memcpy(&v, p, 4);
            return v;
        }
    }
}

i32 load_signed(const u8* p, u32 size) {
    switch (size) {
        case 1: return static_cast<i8>(p[0]);
        case 2: {
            i16 v;
            std::memcpy(&v, p, 2);
            return v;
        }
        default: {
            i32 v;
            std::memcpy(&v, p, 4);
            return v;
        }
    }
}

void store_bits(u8* p, u32 size, u32 value) {
    switch (size) {
        case 1: p[0] = static_cast<u8>(value); break;
        case 2: {
            const u16 v = static_cast<u16>(value);
            std::memcpy(p, &v, 2);
            break;
        }
        default: std::memcpy(p, &value, 4); break;
    }
}

f32 load_f32(const u8* p) {
    f32 v;
    std::memcpy(&v, p, 4);
    return v;
}

void store_f32(u8* p, f32 v) { std::memcpy(p, &v, 4); }

constexpr u32 mask_bits(u32 bits) { return bits >= 32 ? 0xFFFFFFFFu : ((1u << bits) - 1u); }

i32 sign_extend(u32 value, u32 bits) {
    if (bits >= 32) return static_cast<i32>(value);
    const u32 m = 1u << (bits - 1);
    value &= mask_bits(bits);
    return static_cast<i32>((value ^ m) - m);
}

i64 signed_min(u32 bits) { return -(static_cast<i64>(1) << (bits - 1)); }
i64 signed_max(u32 bits) { return (static_cast<i64>(1) << (bits - 1)) - 1; }

// Exact-float compaction test: returns true and the small integer when the
// bit pattern of `bits` equals that of a float made from an integer in range.
bool float_as_small_int(u32 bits, i32* out) {
    const f32 v = std::bit_cast<f32>(bits);
    if (!(v >= -static_cast<f32>(kFloatIntBias) && v < static_cast<f32>(kFloatIntBias))) return false;
    const i32 i = static_cast<i32>(v);
    if (std::bit_cast<u32>(static_cast<f32>(i)) != bits) return false;  // fractional, or -0.0
    *out = i;
    return true;
}

void write_value(grim::BitWriter& w, const NetField& f, u32 wire, u32 base_wire) {
    switch (f.kind) {
        case NetFieldKind::UInt:
        case NetFieldKind::SInt:
        case NetFieldKind::Fixed: w.write_bits(wire, f.bits); break;
        case NetFieldKind::Angle16: w.write_bits(wire, 16); break;
        case NetFieldKind::Angle8: w.write_bits(wire, 8); break;
        case NetFieldKind::Float: {
            i32 small = 0;
            if (float_as_small_int(wire, &small)) {
                w.write_bool(false);
                w.write_bits(static_cast<u32>(small + kFloatIntBias), kFloatIntBits);
            } else {
                w.write_bool(true);
                w.write_bits(wire, 32);
            }
            break;
        }
        case NetFieldKind::VarUInt: w.write_var_u32(wire); break;
        case NetFieldKind::VarDelta: w.write_var_i32(static_cast<i32>(wire - base_wire)); break;
    }
}

// Reads a non-zero value. `current_wire` is the field's present (base) wire value.
u32 read_value(grim::BitReader& r, const NetField& f, u32 current_wire) {
    switch (f.kind) {
        case NetFieldKind::UInt:
        case NetFieldKind::SInt:
        case NetFieldKind::Fixed: return r.read_bits(f.bits);
        case NetFieldKind::Angle16: return r.read_bits(16);
        case NetFieldKind::Angle8: return r.read_bits(8);
        case NetFieldKind::Float: {
            if (!r.read_bool()) {
                const i32 small = static_cast<i32>(r.read_bits(kFloatIntBits)) - kFloatIntBias;
                return std::bit_cast<u32>(static_cast<f32>(small));
            }
            return r.read_bits(32);
        }
        case NetFieldKind::VarUInt: return r.read_var_u32();
        case NetFieldKind::VarDelta: return current_wire + static_cast<u32>(r.read_var_i32());
    }
    r.set_error();
    return 0;
}

}  // namespace

const char* net_field_kind_name(NetFieldKind kind) {
    switch (kind) {
        case NetFieldKind::UInt: return "uint";
        case NetFieldKind::SInt: return "sint";
        case NetFieldKind::Float: return "float";
        case NetFieldKind::Fixed: return "fixed";
        case NetFieldKind::Angle16: return "angle16";
        case NetFieldKind::Angle8: return "angle8";
        case NetFieldKind::VarUInt: return "var";
        case NetFieldKind::VarDelta: return "vardelta";
    }
    return "?";
}

const NetFieldTable& entity_state_fields() { return kEntityStateTable; }
const NetFieldTable& player_state_fields() { return kPlayerStateTable; }
const NetFieldTable& game_event_fields() { return kGameEventTable; }
const NetFieldTable& usercmd_fields() { return kUserCmdTable; }

// ---- Field helpers ----------------------------------------------------------------------------------------------

u32 net_field_wire(const NetField& f, const void* object) {
    const u8* p = static_cast<const u8*>(object) + f.offset;
    switch (f.kind) {
        case NetFieldKind::UInt: {
            const u32 v = load_unsigned(p, f.size);
            const u32 m = mask_bits(f.bits);
            return v > m ? m : v;
        }
        case NetFieldKind::SInt: {
            i64 v = load_signed(p, f.size);
            const i64 lo = signed_min(f.bits);
            const i64 hi = signed_max(f.bits);
            v = v < lo ? lo : (v > hi ? hi : v);
            return static_cast<u32>(static_cast<i32>(v)) & mask_bits(f.bits);
        }
        case NetFieldKind::Float: return load_unsigned(p, 4);
        case NetFieldKind::Fixed: {
            const f32 v = load_f32(p);
            if (!grim::is_finite(v)) return 0;
            const f64 scaled = static_cast<f64>(v) * static_cast<f64>(f.scale);
            const f64 lo = static_cast<f64>(signed_min(f.bits));
            const f64 hi = static_cast<f64>(signed_max(f.bits));
            const f64 clamped = scaled < lo ? lo : (scaled > hi ? hi : scaled);
            // Round half away from zero (deterministic, no FP environment dependence).
            const i64 q = static_cast<i64>(clamped < 0.0 ? clamped - 0.5 : clamped + 0.5);
            const i64 qc =
                q < signed_min(f.bits) ? signed_min(f.bits) : (q > signed_max(f.bits) ? signed_max(f.bits) : q);
            return static_cast<u32>(static_cast<i32>(qc)) & mask_bits(f.bits);
        }
        case NetFieldKind::Angle16: {
            const f32 v = load_f32(p);
            return grim::is_finite(v) ? grim::angle_to_u16(v) : 0u;
        }
        case NetFieldKind::Angle8: {
            const f32 v = load_f32(p);
            return grim::is_finite(v) ? ((static_cast<u32>(grim::angle_to_u16(v)) + 128u) >> 8) & 0xFFu : 0u;
        }
        case NetFieldKind::VarUInt:
        case NetFieldKind::VarDelta: return load_unsigned(p, 4);
    }
    return 0;
}

bool net_field_store(const NetField& f, void* object, u32 wire) {
    u8* p = static_cast<u8*>(object) + f.offset;
    switch (f.kind) {
        case NetFieldKind::UInt: store_bits(p, f.size, wire & mask_bits(f.bits)); return true;
        case NetFieldKind::SInt: store_bits(p, f.size, static_cast<u32>(sign_extend(wire, f.bits))); return true;
        case NetFieldKind::Float: {
            const f32 v = std::bit_cast<f32>(wire);
            if (!grim::is_finite(v)) return false;
            store_f32(p, v);
            return true;
        }
        case NetFieldKind::Fixed: store_f32(p, static_cast<f32>(sign_extend(wire, f.bits)) / f.scale); return true;
        case NetFieldKind::Angle16: store_f32(p, grim::u16_to_angle(static_cast<u16>(wire & 0xFFFFu))); return true;
        case NetFieldKind::Angle8: store_f32(p, static_cast<f32>(wire & 0xFFu) * (360.0f / 256.0f)); return true;
        case NetFieldKind::VarUInt:
        case NetFieldKind::VarDelta: store_bits(p, 4, wire); return true;
    }
    return false;
}

bool net_fields_self_check() {
    const NetFieldTable* tables[] = {&kEntityStateTable, &kPlayerStateTable, &kGameEventTable, &kUserCmdTable};
    bool ok = true;
    for (const NetFieldTable* t : tables) {
        if ((1u << t->lc_bits) <= t->count) {
            grim::log_error("netfields: %s: lc_bits %u too small for %u fields", t->name, t->lc_bits, t->count);
            ok = false;
        }
        for (u32 i = 0; i < t->count; ++i) {
            const NetField& f = t->fields[i];
            if (f.size != 1 && f.size != 2 && f.size != 4) {
                grim::log_error("netfields: %s.%s: bad size %u", t->name, f.name, f.size);
                ok = false;
            }
            if (f.offset + f.size > t->struct_size) {
                grim::log_error("netfields: %s.%s: outside the struct", t->name, f.name);
                ok = false;
            }
            switch (f.kind) {
                case NetFieldKind::UInt:
                case NetFieldKind::SInt:
                    if (f.bits < 1 || f.bits > 32 || f.bits > f.size * 8u) {
                        grim::log_error("netfields: %s.%s: bad bit count %u", t->name, f.name, f.bits);
                        ok = false;
                    }
                    break;
                case NetFieldKind::Fixed:
                    if (f.size != 4 || f.bits < 2 || f.bits > 32 || !(f.scale > 0.0f)) {
                        grim::log_error("netfields: %s.%s: bad fixed field", t->name, f.name);
                        ok = false;
                    }
                    break;
                default:
                    if (f.size != 4) {
                        grim::log_error("netfields: %s.%s: %s needs a 4-byte field", t->name, f.name,
                                        net_field_kind_name(f.kind));
                        ok = false;
                    }
                    break;
            }
            for (u32 j = 0; j < i; ++j) {
                const NetField& g = t->fields[j];
                if (f.offset < g.offset + g.size && g.offset < f.offset + f.size) {
                    grim::log_error("netfields: %s: %s overlaps %s", t->name, f.name, g.name);
                    ok = false;
                }
            }
        }
    }
    return ok;
}

// ---- Delta codec -------------------------------------------------------------------------------------------------

u32 net_delta_last_changed(const NetFieldTable& table, const void* base, const void* next) {
    u32 lc = 0;
    for (u32 i = 0; i < table.count; ++i) {
        if (net_field_wire(table.fields[i], base) != net_field_wire(table.fields[i], next)) lc = i + 1;
    }
    return lc;
}

u32 net_delta_changed_fields(const NetFieldTable& table, const void* base, const void* next) {
    u32 n = 0;
    for (u32 i = 0; i < table.count; ++i) {
        if (net_field_wire(table.fields[i], base) != net_field_wire(table.fields[i], next)) ++n;
    }
    return n;
}

u32 net_delta_write(grim::BitWriter& w, const NetFieldTable& table, const void* base, const void* next) {
    // Wire values are computed once; tables have < 128 fields.
    u32 base_wire[128];
    u32 next_wire[128];
    GRIM_ASSERT(table.count <= 128);
    u32 lc = 0;
    for (u32 i = 0; i < table.count; ++i) {
        base_wire[i] = net_field_wire(table.fields[i], base);
        next_wire[i] = net_field_wire(table.fields[i], next);
        if (base_wire[i] != next_wire[i]) lc = i + 1;
    }
    w.write_bits(lc, table.lc_bits);
    u32 changed = 0;
    for (u32 i = 0; i < lc; ++i) {
        if (base_wire[i] == next_wire[i]) {
            w.write_bool(false);
            continue;
        }
        ++changed;
        w.write_bool(true);
        if (next_wire[i] == 0) {
            w.write_bool(false);
            continue;
        }
        w.write_bool(true);
        write_value(w, table.fields[i], next_wire[i], base_wire[i]);
    }
    return changed;
}

bool net_delta_read(grim::BitReader& r, const NetFieldTable& table, const void* base, void* out) {
    if (out != base) std::memmove(out, base, table.struct_size);
    const u32 lc = r.read_bits(table.lc_bits);
    if (r.has_error()) return false;
    if (lc > table.count) {
        r.set_error();
        return false;
    }
    for (u32 i = 0; i < lc; ++i) {
        if (!r.read_bool()) continue;
        const NetField& f = table.fields[i];
        u32 wire = 0;
        if (r.read_bool()) wire = read_value(r, f, net_field_wire(f, out));
        if (r.has_error()) return false;
        if (!net_field_store(f, out, wire)) {
            r.set_error();
            return false;
        }
    }
    return !r.has_error();
}

void net_quantize_copy(const NetFieldTable& table, const void* src, void* out) {
    if (out != src) std::memmove(out, src, table.struct_size);
    for (u32 i = 0; i < table.count; ++i) {
        const NetField& f = table.fields[i];
        const u32 wire = net_field_wire(f, out);
        if (!net_field_store(f, out, wire)) net_field_store(f, out, 0);  // non-finite floats: what a decoder rejects
    }
}

const NetField* net_first_difference(const NetFieldTable& table, const void* a, const void* b) {
    for (u32 i = 0; i < table.count; ++i) {
        if (net_field_wire(table.fields[i], a) != net_field_wire(table.fields[i], b)) return &table.fields[i];
    }
    return nullptr;
}

// ---- BitMark ------------------------------------------------------------------------------------------------------

void BitMark::restore(grim::BitWriter& writer) const {
    writer = saved_;
    const usize pos = saved_.bits_written();
    if (buffer_ && (pos & 7) != 0) {
        buffer_[pos >> 3] = static_cast<u8>(buffer_[pos >> 3] & ((1u << (pos & 7)) - 1u));
    }
}

}  // namespace game

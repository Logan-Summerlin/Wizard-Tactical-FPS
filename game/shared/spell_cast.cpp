// The cast step (docs/design/spells.md 4).
#include "game/shared/spell_cast.h"

#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kMaxDriftDegrees = 30.0f;
constexpr u64 kSpellSeedSalt = 0x5350454C4C524E47ull;  // "SPELLRNG"

u32 interval_subticks(f32 seconds) {
    const u32 s = spell_seconds_to_subticks(seconds);
    return s > 0 ? s : 1u;
}

u32 ticks_at_least_one(f32 seconds) {
    const u32 t = seconds_to_ticks(seconds);
    return t > 0 ? t : 1u;
}

bool uses_charges(const ResourceDef& r) {
    return r.type == ResourceType::Charges || r.type == ResourceType::PerCharge || r.type == ResourceType::Round;
}

// Sub-tick time of the last cast of the held item (0 = none since the switch).
bool last_cast_time(const ItemSpellDef& def, const PlayerSpellState& st, u32* out) {
    if (st.next_cast_tick == 0) return false;
    const CastDef& c = def.cast[(st.flags & kSpellFlagLastAlt) ? 1 : 0];
    const u32 iv = interval_subticks(c.interval);
    *out = st.next_cast_tick > iv ? st.next_cast_tick - iv : 0u;
    return true;
}

// True once the aim has recovered all of its drift (recover_drift zeroes all three together).
bool drift_settled(const PlayerSpellState& st) {
    return st.drift_pitch == 0.0f && st.drift_yaw == 0.0f && st.drift_index == 0;
}

const DriftPattern* held_drift(const SpellTable& spells, const ItemSpellDef& def, u32 cast) {
    const DriftPattern* p = spells.drift(def.cast[cast].drift);
    return p ? p : spells.drift(def.cast[0].drift);
}

}  // namespace

u32 spell_seconds_to_subticks(f32 seconds) {
    if (!(seconds > 0.0f)) return 0;
    const f32 t = seconds * static_cast<f32>(grim::kTickRate * kSubTicks) + 0.5f;
    return t >= 4294967040.0f ? 0xFFFFFF00u : static_cast<u32>(t);
}

grim::Rng spell_rng(u64 seed, u32 slot, u32 command_number) {
    return grim::rng_stream(seed ^ kSpellSeedSalt, slot, command_number);
}

i32 spell_channel_cast(const ItemSpellDef& def, const PlayerSpellState& st, u32 now) {
    const u32 k = (st.flags & kSpellFlagLastAlt) ? 1u : 0u;
    const CastDef& cd = def.cast[k];
    const u8 down = k ? kSpellFlagAltDown : kSpellFlagPrimaryDown;
    if (!cd.defined || !cd.channel || !(st.flags & down) || st.next_cast_tick == 0) return -1;
    return st.next_cast_tick >= now ? static_cast<i32>(k) : -1;
}

bool spell_item_has_channel(const ItemSpellDef& def) {
    return (def.cast[0].defined && def.cast[0].channel) || (def.cast[1].defined && def.cast[1].channel);
}

SpellCaster spell_caster_from_player_state(const PlayerState& ps) {
    SpellCaster c;
    c.slot = ps.slot;
    c.alive = ps.alive != 0;
    c.pm = ps.pm;
    c.inventory_count = ps.inventory_count <= kMaxInventory ? ps.inventory_count : static_cast<u8>(kMaxInventory);
    c.held_index = ps.held_index;
    for (u32 i = 0; i < kMaxInventory; ++i)
        c.inventory[i] = ps.inventory[i] ? static_cast<u16>(ps.inventory[i] - 1) : 0;
    c.item_switch_tick = ps.item_switch_tick;
    c.item_speed = ps.item_move_speed;
    for (u32 i = 0; i < kStatusCount; ++i) c.status_end_tick[i] = ps.status_end_tick[i];
    return c;
}

void spell_state_reset(const SpellTable& spells, const u16* inventory, u32 inventory_count, u8 held_index,
                       PlayerSpellState& state) {
    state = PlayerSpellState{};
    const u32 n = inventory_count < kMaxInventory ? inventory_count : kMaxInventory;
    for (u32 i = 0; i < n; ++i) {
        const ItemSpellDef* def = spells.item(inventory[i]);
        if (!def || !uses_charges(def->resource)) continue;
        state.charges[i] = def->resource.charges;
        state.reserve[i] = def->resource.reserve;
    }
    state.flags = static_cast<u8>(kSpellFlagReady | (held_index < n ? held_index + 1u : 0u));
}

SpellMoveState spell_move_state(const PmoveState& pm, f32 item_speed, const MoveVars& vars) {
    if ((pm.flags & kPmOnLadder) || pm.water_level >= 2) return SpellMoveState::Run;
    if (!pmove_on_ground(pm)) return SpellMoveState::Air;
    const f32 speed = grim::length2d(pm.velocity);
    const f32 accurate = item_speed * kAccurateSpeedFraction;
    const f32 walk = item_speed * (vars.walk_scale + kWalkSpreadMargin);
    if (pmove_ducked(pm)) {
        if (speed <= accurate + kAccurateSpeedTolerance) return SpellMoveState::Crouch;
        return speed <= walk ? SpellMoveState::Walk : SpellMoveState::Run;
    }
    if (speed <= accurate + kAccurateSpeedTolerance) return SpellMoveState::Stand;
    return speed <= walk ? SpellMoveState::Walk : SpellMoveState::Run;
}

f32 spell_spread(const CastDef& cast, SpellMoveState state, bool first_cast, bool zoomed) {
    if (first_cast && cast.has_first_cast) return cast.first_cast_spread;
    const u32 i = static_cast<u32>(state);
    const SpreadTable& table = zoomed && cast.has_spread_zoomed ? cast.spread_zoomed : cast.spread;
    return i < static_cast<u32>(SpellMoveState::Count) ? table.deg[i] : 0.0f;
}

f32 spell_draw_power(const DrawDef& draw, u32 held_ticks) {
    const u32 min_ticks = ticks_at_least_one(draw.min_time);
    const u32 full_ticks = ticks_at_least_one(draw.time);
    if (full_ticks <= min_ticks || held_ticks >= full_ticks) return 1.0f;
    if (held_ticks <= min_ticks) return 0.0f;
    return static_cast<f32>(held_ticks - min_ticks) / static_cast<f32>(full_ticks - min_ticks);
}

ThrowStrength spell_throw_strength(bool primary, bool alt) {
    if (primary && alt) return ThrowStrength::Medium;
    return alt ? ThrowStrength::Short : ThrowStrength::Long;
}

f32 spell_zoom_factor(const ItemSpellDef& def, u8 zoom) {
    const ZoomDef& z = def.cast[1].zoom;
    if (zoom == 0 || zoom > z.count) return 1.0f;
    return z.levels[zoom - 1u];
}

Vec3 spell_spread_dir(Vec3 forward, Vec3 right, Vec3 up, f32 spread_deg, grim::Rng& rng) {
    // Always draw two numbers so the stream position does not depend on the spread.
    const f32 u1 = rng.next_f32();
    const f32 u2 = rng.next_f32();
    if (!(spread_deg > 0.0f)) return forward;
    const f32 r = grim::deg_to_rad(spread_deg) * grim::det_sqrt(u1);  // uniform over the cone's disk
    const f32 theta = grim::kTwoPi * u2;
    f32 sr = 0.0f, cr = 1.0f, st = 0.0f, ct = 1.0f;
    grim::det_sincos(r, &sr, &cr);
    grim::det_sincos(theta, &st, &ct);
    return grim::normalize(forward * cr + (right * ct + up * st) * sr);
}

namespace {

// One command's cast step with the held item: what the step reads (the definitions, the caster,
// the command, the tick's sub-tick window and the trigger states) and what it updates (the
// player's spell state, the held item's counters in it and the step's result).
struct CastStep {
    const SpellStepParams& params;
    const SpellTable& spells;
    const SpellCaster& caster;
    const UserCmd& cmd;
    PlayerSpellState& st;
    SpellStepResult* out;
    u32 tick;                 // the tick that executes the command
    u32 now;                  // the tick's first sub-tick
    u32 tick_end;             // the next tick's first sub-tick
    bool p_down;              // the primary trigger is held
    bool a_down;              // the alt trigger is held
    bool p_edge;              // the primary trigger went down on this command
    bool a_edge;              // the alt trigger went down on this command
    const ItemSpellDef* def;  // the held item
    u32 idx;                  // its inventory index
    const ResourceDef& r;     // its resource
    u16& ch;                  // its charges
    u16& rs;                  // its reserve
    bool charges;             // the resource is counted in charges
    bool cast_now;            // a cast happened on this command
    f32 power = 1.0f;         // draw power of the cast being made (draws only)
};

// What the shots of one command share: the command's random stream and where the caster stands
// and looks.
struct ShotSource {
    grim::Rng rng;
    SpellMoveState move_state;
    Angles view;
    f32 flinch;  // Shock flinch added to the pitch
    Vec3 eye;
};

// Item switch: cancels recharge, charge-up and bursts; resets the refire and the drift.
void switch_item(u8 held_code, PlayerSpellState& st, SpellStepResult* out) {
    if (st.recharge_end_tick) out->events |= kStepRechargeCancel;
    if (st.charge_start_tick) out->events |= kStepChargeCancel;
    st.recharge_end_tick = 0;
    st.charge_start_tick = 0;
    st.burst_remaining = 0;
    st.next_cast_tick = 0;
    st.drift_pitch = 0.0f;
    st.drift_yaw = 0.0f;
    st.drift_index = 0;
    st.zoom = 0;
    st.flags = static_cast<u8>((st.flags & ~(kSpellFlagHeldMask | kSpellFlagLastAlt)) | held_code);
    out->events |= kStepSwitched;
}

// The recharge time has passed: a per-charge item gains one charge and keeps refilling while
// charges are missing and the reserve lasts; any other item refills from the reserve at once.
void finish_recharge(CastStep& step) {
    const ResourceDef& r = step.r;
    PlayerSpellState& st = step.st;
    if (r.type == ResourceType::PerCharge) {
        if (step.rs > 0 && step.ch < r.charges) {
            ++step.ch;
            --step.rs;
        }
        if (step.ch < r.charges && step.rs > 0) {
            st.recharge_end_tick = step.tick + ticks_at_least_one(r.recharge_time * step.caster.recharge_scale);
        } else {
            st.recharge_end_tick = 0;
            step.out->events |= kStepRechargeDone;
        }
    } else {
        const u16 room = step.ch < r.charges ? static_cast<u16>(r.charges - step.ch) : static_cast<u16>(0);
        const u16 moved = room < step.rs ? room : step.rs;
        step.ch = static_cast<u16>(step.ch + moved);
        step.rs = static_cast<u16>(step.rs - moved);
        st.recharge_end_tick = 0;
        step.out->events |= kStepRechargeDone;
    }
}

// Starts a recharge when the item recharges, charges are missing, the reserve is not empty and
// no recharge is running.
void start_recharge(CastStep& step) {
    const ResourceDef& r = step.r;
    PlayerSpellState& st = step.st;
    if (r.type != ResourceType::Charges && r.type != ResourceType::PerCharge) return;
    if (step.ch >= r.charges || step.rs == 0 || st.recharge_end_tick != 0) return;
    const f32 secs = r.type == ResourceType::PerCharge ? r.recharge_start + r.recharge_time : r.recharge_time;
    const u32 n = ticks_at_least_one(secs * step.caster.recharge_scale);
    st.recharge_end_tick = step.tick + n;
    st.zoom = 0;  // recharging takes the scope down
    step.out->recharge_ticks = n;
    step.out->events |= kStepRechargeStart;
}

// Adds the shots of cast k at sub-tick time t to the result (one, or the pellets of a cone).
// The aim is the view plus the drift and the flinch; each shot is spread around it.
void emit_shots(CastStep& step, ShotSource& src, u32 k, u32 t, bool first) {
    const PlayerSpellState& st = step.st;
    SpellStepResult* out = step.out;
    const CastDef& cd = step.def->cast[k];
    const Angles aim(grim::clamp(src.view.pitch - st.drift_pitch + src.flinch, -89.0f, 89.0f),
                     src.view.yaw - st.drift_yaw, 0.0f);
    Vec3 fwd, right, up;
    grim::angle_vectors(aim, &fwd, &right, &up);
    const u32 shots = cd.delivery == CastDelivery::Cone ? cd.pellets : 1u;
    const f32 spread = cd.delivery == CastDelivery::Melee  ? 0.0f
                       : cd.delivery == CastDelivery::Cone ? cd.cone_angle
                                                           : spell_spread(cd, src.move_state, first, st.zoom > 0);
    for (u32 i = 0; i < shots && out->shot_count < kMaxSpellShots; ++i) {
        SpellShot& s = out->shots[out->shot_count];
        s.delivery = cd.delivery;
        s.cast = static_cast<u8>(k);
        s.index = static_cast<u8>(out->shot_count);
        s.item_id = step.def->item_id;
        s.inventory_index = static_cast<u8>(step.idx);
        s.move_state = src.move_state;
        s.first_cast = first;
        s.time = t;
        s.command_number = step.cmd.command_number;
        s.predict_id = spell_predict_id(step.cmd.command_number, step.caster.slot);
        s.spread = spread;
        s.power = step.power;
        s.origin = src.eye;
        s.aim = fwd;
        s.dir = spell_spread_dir(fwd, right, up, spread, src.rng);
        ++out->shot_count;
    }
}

// Moves the drift on after a cast: one point along the pattern, a random wander once the pattern
// has ended, or the view kick of a cast without a pattern.
void advance_drift(const CastDef& cd, const DriftPattern* dp, grim::Rng& rng, PlayerSpellState& st) {
    if (dp && dp->count > 0) {
        const u32 i = st.drift_index;
        if (i + 1 < dp->count) {
            st.drift_pitch += dp->up[i + 1] - dp->up[i];
            st.drift_yaw += dp->right[i + 1] - dp->right[i];
        } else {
            st.drift_pitch += rng.range_f32(-dp->wander, dp->wander);
            st.drift_yaw += rng.range_f32(-dp->wander, dp->wander);
        }
    } else if (cd.view_kick > 0.0f) {
        st.drift_pitch += cd.view_kick;
    }
    if ((dp && dp->count > 0) || cd.view_kick > 0.0f) {
        st.drift_pitch = grim::clamp(st.drift_pitch, -kMaxDriftDegrees, kMaxDriftDegrees);
        st.drift_yaw = grim::clamp(st.drift_yaw, -kMaxDriftDegrees, kMaxDriftDegrees);
        if (st.drift_index < 0xFFFF) ++st.drift_index;
    }
}

// Executes cast k at sub-tick time t (charges are checked by the caller).
void do_cast(CastStep& step, ShotSource& src, u32 k, u32 t, bool trigger) {
    PlayerSpellState& st = step.st;
    SpellStepResult* out = step.out;
    const CastDef& cd = step.def->cast[k];
    // First-cast accuracy: standing or crouching, idle for first_cast_idle and the drift (or view
    // kick) settled, so the perfect cast also goes where the crosshair points.
    bool first = false;
    if (trigger && cd.has_first_cast && drift_settled(st) &&
        (src.move_state == SpellMoveState::Stand || src.move_state == SpellMoveState::Crouch)) {
        u32 last = 0;
        first = !last_cast_time(*step.def, st, &last) || t >= last + spell_seconds_to_subticks(cd.first_cast_idle);
    }
    if (step.charges) {
        step.ch = step.ch >= cd.charges_used ? static_cast<u16>(step.ch - cd.charges_used) : static_cast<u16>(0);
    }
    ++st.cast_seq;
    st.flags = static_cast<u8>(k ? (st.flags | kSpellFlagLastAlt) : (st.flags & ~kSpellFlagLastAlt));
    // Drift pattern start (the first cast sits at pattern point 0).
    const DriftPattern* dp = step.spells.drift(cd.drift);
    if (dp && dp->count > 0 && st.drift_index == 0) {
        st.drift_pitch = dp->up[0];
        st.drift_yaw = dp->right[0];
    }
    emit_shots(step, src, k, t, first);
    advance_drift(cd, dp, src.rng, st);
    out->events |= kStepCast;
    out->cast = static_cast<u8>(k);
    ++out->casts;
    step.cast_now = true;
}

// A running burst: its remaining casts follow at the burst interval; it ends early when the
// charges run out.
void continue_burst(CastStep& step, ShotSource& src) {
    PlayerSpellState& st = step.st;
    while (st.burst_remaining > 0 && step.out->casts < kMaxCastsPerStep) {
        const u32 k = (st.flags & kSpellFlagLastAlt) ? 1u : 0u;
        const CastDef& cd = step.def->cast[k];
        const u32 t = st.next_cast_tick > step.now ? st.next_cast_tick : step.now;
        if (t >= step.tick_end) break;
        if (step.charges && step.ch < cd.charges_used) {
            st.burst_remaining = 0;
            st.next_cast_tick = t + interval_subticks(cd.interval);
            break;
        }
        do_cast(step, src, k, t, false);
        --st.burst_remaining;
        st.next_cast_tick =
            t + (st.burst_remaining > 0 ? interval_subticks(cd.burst_interval) : interval_subticks(cd.interval));
    }
}

// Cast k when it is a charge-up cast (hold, release to cast: Greater Fireball): starts the
// charge on a held trigger, casts on a release after charge_time, and cancels on an early
// release or when the charges are gone.
void step_charge_up(CastStep& step, ShotSource& src, u32 k) {
    PlayerSpellState& st = step.st;
    SpellStepResult* out = step.out;
    const CastDef& cd = step.def->cast[k];
    if (!cd.defined || !spell_cast_is_charged(cd) || !cast_executable(cd)) return;
    const bool down = k ? step.a_down : step.p_down;
    const bool this_cast = ((st.flags & kSpellFlagLastAlt) != 0) == (k == 1);
    // A draw casts from its minimum draw on; a charge-up only when fully charged.
    const bool draw = cd.draw.time > 0.0f;
    const u32 need_ticks = ticks_at_least_one(draw ? cd.draw.min_time : cd.charge_time);
    if (st.charge_start_tick != 0 && this_cast) {
        if (down) {
            if (step.charges && step.ch < cd.charges_used) {
                st.charge_start_tick = 0;
                out->events |= kStepChargeCancel;
            }
        } else {
            const u32 held = step.tick + 1 - st.charge_start_tick;
            st.charge_start_tick = 0;
            if (held >= need_ticks && (!step.charges || step.ch >= cd.charges_used)) {
                const u32 t = st.next_cast_tick > step.now ? st.next_cast_tick : step.now;
                step.power = draw ? spell_draw_power(cd.draw, held) : 1.0f;
                do_cast(step, src, k, t < step.tick_end ? t : step.now, true);
                step.power = 1.0f;
                st.next_cast_tick = (t < step.tick_end ? t : step.now) + interval_subticks(cd.interval);
            } else {
                out->events |= kStepChargeCancel;
            }
        }
    } else if (st.charge_start_tick == 0 && down && out->casts == 0 && st.burst_remaining == 0 &&
               st.recharge_end_tick == 0 && (st.next_cast_tick < step.tick_end) &&
               (!step.charges || step.ch >= cd.charges_used)) {
        st.charge_start_tick = step.tick + 1;
        st.flags = static_cast<u8>(k ? (st.flags | kSpellFlagLastAlt) : (st.flags & ~kSpellFlagLastAlt));
        out->charge_ticks = need_ticks;
        out->events |= kStepChargeStart;
    }
}

// Casts k for its held trigger at max(press, next cast time), and again while the next cast
// time of an automatic cast still falls inside this tick. `edge`: the trigger went down on this
// command.
void cast_from_trigger(CastStep& step, ShotSource& src, u32 k, bool edge) {
    PlayerSpellState& st = step.st;
    SpellStepResult* out = step.out;
    const CastDef& cd = step.def->cast[k];
    const u32 press = edge ? step.now + step.cmd.fire_fraction : step.now;
    while (out->casts < kMaxCastsPerStep) {
        const u32 t = st.next_cast_tick > press ? st.next_cast_tick : press;
        if (t >= step.tick_end) break;
        if (st.recharge_end_tick != 0) {
            // A per-charge refill can be interrupted to cast; a reload cannot.
            if (step.r.type == ResourceType::PerCharge && step.ch >= cd.charges_used) {
                st.recharge_end_tick = 0;
                out->events |= kStepRechargeCancel;
            } else {
                break;
            }
        }
        if (step.charges && step.ch < cd.charges_used) {
            if (edge && out->casts == 0) out->events |= kStepDryFire;
            break;
        }
        do_cast(step, src, k, t, out->casts == 0);
        if (cd.burst > 1) {
            st.burst_remaining = static_cast<u8>(cd.burst - 1);
            st.next_cast_tick = t + interval_subticks(cd.burst_interval);
            break;
        }
        st.next_cast_tick = t + interval_subticks(cd.interval);
        if (!cd.automatic) break;
    }
}

// Triggers: primary first, then alt. The first held trigger of an instant cast is the only one
// served; a cast that is not automatic needs a new press.
void pull_trigger(CastStep& step, ShotSource& src) {
    for (u32 k = 0; k < 2; ++k) {
        const CastDef& cd = step.def->cast[k];
        if (!cd.defined || !cast_executable(cd) || spell_cast_is_charged(cd) || cd.delivery == CastDelivery::Thrown) {
            continue;
        }
        const bool down = k ? step.a_down : step.p_down;
        const bool edge = k ? step.a_edge : step.p_edge;
        if (!down) continue;
        if (!cd.automatic && !edge) break;
        // A channel starts on a press and goes on while its ticks keep coming (fuel left).
        if (cd.channel && !edge && spell_channel_cast(*step.def, step.st, step.now) != static_cast<i32>(k)) break;
        cast_from_trigger(step, src, k, edge);
        break;  // one trigger per command
    }
}

// A thrown item (MVP M6; docs/design/utilities.md 2): holding the primary, the alt or both
// winds up (charge_start_tick); letting go of every button throws the item with the strength of
// the buttons the previous command held: the primary alone long, the alt alone short, both
// medium. The shot's power is the strength's speed factor.
void step_throw(CastStep& step, ShotSource& src) {
    PlayerSpellState& st = step.st;
    const CastDef& cd = step.def->cast[0];
    if (!cast_executable(cd)) return;
    if (step.p_down || step.a_down) {
        if (st.charge_start_tick == 0 && st.next_cast_tick < step.tick_end && step.out->casts == 0) {
            st.charge_start_tick = step.tick + 1;
            step.out->events |= kStepChargeStart;
        }
        return;
    }
    if (st.charge_start_tick == 0) return;
    st.charge_start_tick = 0;
    const bool was_primary = (st.flags & kSpellFlagPrimaryDown) != 0;
    const bool was_alt = (st.flags & kSpellFlagAltDown) != 0;
    step.power = cd.thrown.strength[static_cast<u32>(spell_throw_strength(was_primary, was_alt))];
    do_cast(step, src, 0, step.now, true);
    step.power = 1.0f;
    st.next_cast_tick = step.now + interval_subticks(cd.interval);
}

// Casting with a deployed item: a running burst, charge-up casts and the triggers, then the
// automatic recharge of an empty item.
void step_casts(CastStep& step) {
    PlayerSpellState& st = step.st;
    ShotSource src{.rng = spell_rng(step.params.seed, step.caster.slot, step.cmd.command_number),
                   .move_state = spell_move_state(step.caster.pm, step.caster.item_speed, *step.params.move_vars),
                   .view = usercmd_angles(step.cmd),
                   .flinch = status_flinch_pitch(step.caster.status_end_tick, step.tick),
                   .eye = spell_eye(step.caster.pm)};

    // Thrown items wind up and throw on release; nothing else applies to them.
    if (step.def->cast[0].delivery == CastDelivery::Thrown) {
        step_throw(step, src);
        return;
    }
    // 3. A running burst.
    continue_burst(step, src);
    // 4. Charge-up casts (hold, release to cast: Greater Fireball).
    for (u32 k = 0; k < 2; ++k) step_charge_up(step, src, k);
    // 5. Triggers: primary first, then alt; not while charging or in a burst.
    if (st.charge_start_tick == 0 && st.burst_remaining == 0 && step.out->casts == 0) pull_trigger(step, src);
    // 6. Empty: recharge automatically once the refire time has passed. Fuel (the per-charge
    // resource of an item with a channel) refills whenever the item is not casting.
    const bool fuel = step.r.type == ResourceType::PerCharge && spell_item_has_channel(*step.def);
    if (step.charges && (step.ch == 0 || (fuel && !step.cast_now)) && st.next_cast_tick < step.tick_end &&
        st.charge_start_tick == 0 && st.burst_remaining == 0) {
        start_recharge(step);
    }
}

// Lets the drift settle back towards zero by one tick of the pattern's recovery rate.
void recover_drift(const SpellTable& spells, const ItemSpellDef& def, PlayerSpellState& st) {
    const DriftPattern* dp = held_drift(spells, def, (st.flags & kSpellFlagLastAlt) ? 1u : 0u);
    const f32 rate = dp ? dp->recovery : kViewKickRecovery;
    const f32 dec = rate * grim::kTickSecondsF;
    const f32 mag = grim::det_sqrt(st.drift_pitch * st.drift_pitch + st.drift_yaw * st.drift_yaw);
    if (mag <= dec) {
        st.drift_pitch = 0.0f;
        st.drift_yaw = 0.0f;
        st.drift_index = 0;
    } else {
        const f32 s = (mag - dec) / mag;
        st.drift_pitch *= s;
        st.drift_yaw *= s;
    }
}

// The step of a caster who holds a spell item: recharge, the casts (once the item is deployed)
// and drift recovery.
void step_held_item(CastStep& step) {
    PlayerSpellState& st = step.st;
    SpellStepResult* out = step.out;
    const bool deployed = step.tick >= step.caster.item_switch_tick;
    out->held_valid = true;
    out->item_id = step.def->item_id;
    out->inventory_index = static_cast<u8>(step.idx);

    // 1. Recharge progress.
    if (st.recharge_end_tick != 0 && step.tick >= st.recharge_end_tick) finish_recharge(step);
    // Zoom: each alt press steps to the next zoom level, then back out (Void Lance, Longbow).
    const CastDef& alt = step.def->cast[1];
    if (deployed && step.a_edge && alt.defined && alt.delivery == CastDelivery::Action && alt.zoom.count) {
        st.zoom = st.zoom >= alt.zoom.count ? u8{0} : static_cast<u8>(st.zoom + 1u);
    }
    // 2. Manual recharge (kButtonRecharge, "R").
    if (deployed && (step.cmd.buttons & kButtonRecharge) && st.charge_start_tick == 0 && st.burst_remaining == 0) {
        start_recharge(step);
    }
    // 3.-6. Casts and the automatic recharge.
    if (deployed) step_casts(step);
    // 7. Drift recovery while ready and not casting.
    if (!step.cast_now && st.next_cast_tick < step.tick_end &&
        (st.drift_pitch != 0.0f || st.drift_yaw != 0.0f || st.drift_index)) {
        recover_drift(step.spells, *step.def, st);
    }
    out->charges = step.ch;
}

}  // namespace

void spell_step(const SpellStepParams& params, const SpellCaster& caster, const UserCmd& cmd, PlayerSpellState& st,
                SpellStepResult* out) {
    *out = SpellStepResult{};
    if (!params.spells || !params.move_vars) return;
    const SpellTable& spells = *params.spells;
    const u32 tick = params.tick;
    const u32 now = tick * kSubTicks;
    const u32 tick_end = now + kSubTicks;
    const bool p_down = (cmd.buttons & kButtonCast) != 0;
    const bool a_down = (cmd.buttons & kButtonAlt) != 0;
    const bool p_edge = p_down && !(st.flags & kSpellFlagPrimaryDown);
    const bool a_edge = a_down && !(st.flags & kSpellFlagAltDown);
    const u32 count = caster.inventory_count < kMaxInventory ? caster.inventory_count : kMaxInventory;
    const u8 held_code = caster.held_index < count ? static_cast<u8>(caster.held_index + 1u) : static_cast<u8>(0);

    if ((st.flags & kSpellFlagHeldMask) != held_code) switch_item(held_code, st, out);

    const ItemSpellDef* def = nullptr;
    if (caster.alive && held_code) def = spells.item(caster.inventory[caster.held_index]);
    if (def) {
        const u32 idx = caster.held_index;
        CastStep step{.params = params,
                      .spells = spells,
                      .caster = caster,
                      .cmd = cmd,
                      .st = st,
                      .out = out,
                      .tick = tick,
                      .now = now,
                      .tick_end = tick_end,
                      .p_down = p_down,
                      .a_down = a_down,
                      .p_edge = p_edge,
                      .a_edge = a_edge,
                      .def = def,
                      .idx = idx,
                      .r = def->resource,
                      .ch = st.charges[idx],
                      .rs = st.reserve[idx],
                      .charges = uses_charges(def->resource),
                      .cast_now = false};
        step_held_item(step);
    }

    st.flags = static_cast<u8>((st.flags & ~(kSpellFlagPrimaryDown | kSpellFlagAltDown)) |
                               (p_down ? kSpellFlagPrimaryDown : 0) | (a_down ? kSpellFlagAltDown : 0));
    if (st.charge_start_tick) out->events |= kStepCharging;
    if (st.recharge_end_tick) out->events |= kStepRecharging;
    if (def) {
        const i32 channel = spell_channel_cast(*def, st, tick_end);
        if (channel >= 0) {
            out->events |= kStepChanneling;
            out->channel_cast = static_cast<u8>(channel);
        }
    }

    // View punch: part of the drift moves the camera; Shock flinches it.
    f32 vp = 0.0f;
    if (def) {
        const DriftPattern* dp = held_drift(spells, *def, (st.flags & kSpellFlagLastAlt) ? 1u : 0u);
        vp = dp ? dp->view_punch : (def->cast[0].view_kick > 0.0f ? 1.0f : 0.0f);
    }
    out->punch =
        Vec3(-st.drift_pitch * vp + status_flinch_pitch(caster.status_end_tick, tick), -st.drift_yaw * vp, 0.0f);
}

}  // namespace game

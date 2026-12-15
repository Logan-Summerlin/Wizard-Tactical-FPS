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
        if (speed <= accurate + 1.0f) return SpellMoveState::Crouch;
        return speed <= walk ? SpellMoveState::Walk : SpellMoveState::Run;
    }
    if (speed <= accurate) return SpellMoveState::Stand;
    return speed <= walk ? SpellMoveState::Walk : SpellMoveState::Run;
}

f32 spell_spread(const CastDef& cast, SpellMoveState state, bool first_cast) {
    if (first_cast && cast.has_first_cast) return cast.first_cast_spread;
    const u32 i = static_cast<u32>(state);
    return i < static_cast<u32>(SpellMoveState::Count) ? cast.spread.deg[i] : 0.0f;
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

    // Item switch: cancels recharge, charge-up and bursts; resets the refire and the drift.
    if ((st.flags & kSpellFlagHeldMask) != held_code) {
        if (st.recharge_end_tick) out->events |= kStepRechargeCancel;
        if (st.charge_start_tick) out->events |= kStepChargeCancel;
        st.recharge_end_tick = 0;
        st.charge_start_tick = 0;
        st.burst_remaining = 0;
        st.next_cast_tick = 0;
        st.drift_pitch = 0.0f;
        st.drift_yaw = 0.0f;
        st.drift_index = 0;
        st.flags = static_cast<u8>((st.flags & ~(kSpellFlagHeldMask | kSpellFlagLastAlt)) | held_code);
        out->events |= kStepSwitched;
    }

    const ItemSpellDef* def = nullptr;
    if (caster.alive && held_code) def = spells.item(caster.inventory[caster.held_index]);
    bool cast_now = false;
    if (def) {
        const u32 idx = caster.held_index;
        const ResourceDef& r = def->resource;
        u16& ch = st.charges[idx];
        u16& rs = st.reserve[idx];
        const bool charges = uses_charges(r);
        const bool deployed = tick >= caster.item_switch_tick;
        out->held_valid = true;
        out->item_id = def->item_id;
        out->inventory_index = static_cast<u8>(idx);

        // 1. Recharge progress.
        if (st.recharge_end_tick != 0 && tick >= st.recharge_end_tick) {
            if (r.type == ResourceType::PerCharge) {
                if (rs > 0 && ch < r.charges) {
                    ++ch;
                    --rs;
                }
                if (ch < r.charges && rs > 0) {
                    st.recharge_end_tick = tick + ticks_at_least_one(r.recharge_time);
                } else {
                    st.recharge_end_tick = 0;
                    out->events |= kStepRechargeDone;
                }
            } else {
                const u16 room = ch < r.charges ? static_cast<u16>(r.charges - ch) : static_cast<u16>(0);
                const u16 moved = room < rs ? room : rs;
                ch = static_cast<u16>(ch + moved);
                rs = static_cast<u16>(rs - moved);
                st.recharge_end_tick = 0;
                out->events |= kStepRechargeDone;
            }
        }
        auto start_recharge = [&]() {
            if (r.type != ResourceType::Charges && r.type != ResourceType::PerCharge) return;
            if (ch >= r.charges || rs == 0 || st.recharge_end_tick != 0) return;
            const f32 secs = r.type == ResourceType::PerCharge ? r.recharge_start + r.recharge_time : r.recharge_time;
            const u32 n = ticks_at_least_one(secs);
            st.recharge_end_tick = tick + n;
            out->recharge_ticks = n;
            out->events |= kStepRechargeStart;
        };
        // 2. Manual recharge (kButtonRecharge, "R").
        if (deployed && (cmd.buttons & kButtonRecharge) && st.charge_start_tick == 0 && st.burst_remaining == 0) {
            start_recharge();
        }

        if (deployed) {
            grim::Rng rng = spell_rng(params.seed, caster.slot, cmd.command_number);
            const SpellMoveState move_state = spell_move_state(caster.pm, caster.item_speed, *params.move_vars);
            const Angles view = usercmd_angles(cmd);
            const f32 flinch = status_flinch_pitch(caster.status_end_tick, tick);
            const Vec3 eye = spell_eye(caster.pm);

            // Executes cast k at sub-tick time t (charges are checked by the caller).
            auto do_cast = [&](u32 k, u32 t, bool trigger) {
                const CastDef& cd = def->cast[k];
                // First-cast accuracy: standing or crouching and idle for first_cast_idle.
                bool first = false;
                if (trigger && cd.has_first_cast &&
                    (move_state == SpellMoveState::Stand || move_state == SpellMoveState::Crouch)) {
                    u32 last = 0;
                    first =
                        !last_cast_time(*def, st, &last) || t >= last + spell_seconds_to_subticks(cd.first_cast_idle);
                }
                if (charges) ch = ch >= cd.charges_used ? static_cast<u16>(ch - cd.charges_used) : static_cast<u16>(0);
                ++st.cast_seq;
                st.flags = static_cast<u8>(k ? (st.flags | kSpellFlagLastAlt) : (st.flags & ~kSpellFlagLastAlt));
                // Drift pattern start (the first cast sits at pattern point 0).
                const DriftPattern* dp = spells.drift(cd.drift);
                if (dp && dp->count > 0 && st.drift_index == 0) {
                    st.drift_pitch = dp->up[0];
                    st.drift_yaw = dp->right[0];
                }
                const Angles aim(grim::clamp(view.pitch - st.drift_pitch + flinch, -89.0f, 89.0f),
                                 view.yaw - st.drift_yaw, 0.0f);
                Vec3 fwd, right, up;
                grim::angle_vectors(aim, &fwd, &right, &up);
                const u32 shots = cd.delivery == CastDelivery::Cone ? cd.pellets : 1u;
                const f32 spread = cd.delivery == CastDelivery::Melee  ? 0.0f
                                   : cd.delivery == CastDelivery::Cone ? cd.cone_angle
                                                                       : spell_spread(cd, move_state, first);
                for (u32 i = 0; i < shots && out->shot_count < kMaxSpellShots; ++i) {
                    SpellShot& s = out->shots[out->shot_count];
                    s.delivery = cd.delivery;
                    s.cast = static_cast<u8>(k);
                    s.index = static_cast<u8>(out->shot_count);
                    s.item_id = def->item_id;
                    s.inventory_index = static_cast<u8>(idx);
                    s.move_state = move_state;
                    s.first_cast = first;
                    s.time = t;
                    s.command_number = cmd.command_number;
                    s.predict_id = spell_predict_id(cmd.command_number, caster.slot);
                    s.spread = spread;
                    s.origin = eye;
                    s.aim = fwd;
                    s.dir = spell_spread_dir(fwd, right, up, spread, rng);
                    ++out->shot_count;
                }
                // Advance the drift.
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
                out->events |= kStepCast;
                out->cast = static_cast<u8>(k);
                ++out->casts;
                cast_now = true;
            };

            // 3. A running burst.
            while (st.burst_remaining > 0 && out->casts < kMaxCastsPerStep) {
                const u32 k = (st.flags & kSpellFlagLastAlt) ? 1u : 0u;
                const CastDef& cd = def->cast[k];
                const u32 t = st.next_cast_tick > now ? st.next_cast_tick : now;
                if (t >= tick_end) break;
                if (charges && ch < cd.charges_used) {
                    st.burst_remaining = 0;
                    st.next_cast_tick = t + interval_subticks(cd.interval);
                    break;
                }
                do_cast(k, t, false);
                --st.burst_remaining;
                st.next_cast_tick = t + (st.burst_remaining > 0 ? interval_subticks(cd.burst_interval)
                                                                : interval_subticks(cd.interval));
            }

            // 4. Charge-up casts (hold, release to cast: Greater Fireball).
            for (u32 k = 0; k < 2; ++k) {
                const CastDef& cd = def->cast[k];
                if (!cd.defined || !(cd.charge_time > 0.0f) || !cast_delivery_executable(cd.delivery)) continue;
                const bool down = k ? a_down : p_down;
                const bool this_cast = ((st.flags & kSpellFlagLastAlt) != 0) == (k == 1);
                const u32 need_ticks = ticks_at_least_one(cd.charge_time);
                if (st.charge_start_tick != 0 && this_cast) {
                    if (down) {
                        if (charges && ch < cd.charges_used) {
                            st.charge_start_tick = 0;
                            out->events |= kStepChargeCancel;
                        }
                    } else {
                        const u32 held = tick + 1 - st.charge_start_tick;
                        st.charge_start_tick = 0;
                        if (held >= need_ticks && (!charges || ch >= cd.charges_used)) {
                            const u32 t = st.next_cast_tick > now ? st.next_cast_tick : now;
                            do_cast(k, t < tick_end ? t : now, true);
                            st.next_cast_tick = (t < tick_end ? t : now) + interval_subticks(cd.interval);
                        } else {
                            out->events |= kStepChargeCancel;
                        }
                    }
                } else if (st.charge_start_tick == 0 && down && out->casts == 0 && st.burst_remaining == 0 &&
                           st.recharge_end_tick == 0 && (st.next_cast_tick < tick_end) &&
                           (!charges || ch >= cd.charges_used)) {
                    st.charge_start_tick = tick + 1;
                    st.flags = static_cast<u8>(k ? (st.flags | kSpellFlagLastAlt) : (st.flags & ~kSpellFlagLastAlt));
                    out->charge_ticks = need_ticks;
                    out->events |= kStepChargeStart;
                }
            }

            // 5. Triggers: primary first, then alt; not while charging or in a burst.
            if (st.charge_start_tick == 0 && st.burst_remaining == 0 && out->casts == 0) {
                for (u32 k = 0; k < 2; ++k) {
                    const CastDef& cd = def->cast[k];
                    if (!cd.defined || !cast_delivery_executable(cd.delivery) || cd.charge_time > 0.0f) continue;
                    const bool down = k ? a_down : p_down;
                    const bool edge = k ? a_edge : p_edge;
                    if (!down) continue;
                    if (!cd.automatic && !edge) break;
                    const u32 press = edge ? now + cmd.fire_fraction : now;
                    while (out->casts < kMaxCastsPerStep) {
                        const u32 t = st.next_cast_tick > press ? st.next_cast_tick : press;
                        if (t >= tick_end) break;
                        if (st.recharge_end_tick != 0) {
                            // A per-charge refill can be interrupted to cast; a reload cannot.
                            if (r.type == ResourceType::PerCharge && ch >= cd.charges_used) {
                                st.recharge_end_tick = 0;
                                out->events |= kStepRechargeCancel;
                            } else {
                                break;
                            }
                        }
                        if (charges && ch < cd.charges_used) {
                            if (edge && out->casts == 0) out->events |= kStepDryFire;
                            break;
                        }
                        do_cast(k, t, out->casts == 0);
                        if (cd.burst > 1) {
                            st.burst_remaining = static_cast<u8>(cd.burst - 1);
                            st.next_cast_tick = t + interval_subticks(cd.burst_interval);
                            break;
                        }
                        st.next_cast_tick = t + interval_subticks(cd.interval);
                        if (!cd.automatic) break;
                    }
                    break;  // one trigger per command
                }
            }

            // 6. Empty: recharge automatically once the refire time has passed.
            if (charges && ch == 0 && st.next_cast_tick < tick_end && st.charge_start_tick == 0 &&
                st.burst_remaining == 0) {
                start_recharge();
            }
        }

        // 7. Drift recovery while ready and not casting.
        if (!cast_now && st.next_cast_tick < tick_end &&
            (st.drift_pitch != 0.0f || st.drift_yaw != 0.0f || st.drift_index)) {
            const DriftPattern* dp = held_drift(spells, *def, (st.flags & kSpellFlagLastAlt) ? 1u : 0u);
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
        out->charges = ch;
    }

    st.flags = static_cast<u8>((st.flags & ~(kSpellFlagPrimaryDown | kSpellFlagAltDown)) |
                               (p_down ? kSpellFlagPrimaryDown : 0) | (a_down ? kSpellFlagAltDown : 0));
    if (st.charge_start_tick) out->events |= kStepCharging;
    if (st.recharge_end_tick) out->events |= kStepRecharging;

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

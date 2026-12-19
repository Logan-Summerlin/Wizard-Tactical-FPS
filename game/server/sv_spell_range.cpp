// Spike D acceptance harness (docs/design/spike-d.md 2).
#include "game/server/sv_spell_range.h"

#include "engine/core/log.h"
#include "game/server/sv_main.h"
#include "game/server/sv_spell.h"
#include "game/shared/effect_events.h"

namespace game {

namespace {

constexpr u32 kTapGapTicks = 51;  // 0.8 s between taps: first-cast accuracy (0.2 s idle, drift settled)
constexpr u32 kMaxTapsPerTrial = 12;
constexpr u32 kMaxFireballsPerTrial = 4;
constexpr u32 kRespawnWaitTicks = 64 * 30;
constexpr u32 kDeployTicks = 40;
constexpr u32 kFireballWaitTicks = 64 * 3;

// Box indices of the blockout hit box table (blockout.gqc order).
constexpr u32 kBoxHead = 0;
constexpr u32 kBoxChest = 1;
constexpr u32 kBoxPelvis = 3;
constexpr u32 kBoxThighL = 10;

struct Hit {
    f32 health = 0.0f;
    f32 ward = 0.0f;
    u8 group = 0;
    bool killed = false;
    bool skip_burn = false;  // ignore damage whose inflictor is the attacker itself (burn ticks)
};

class Harness {
public:
    Harness(GameWorld& w, SpellWorld& sw, RangeReport& rep) : w_(w), sw_(sw), rep_(rep) {}

    bool begin() {
        slot_ = w_.add_player("spike_d", kTeamNone, false);
        if (slot_ < 0) {
            grim::log_warn("spike_d_range: no free player slot");
            return false;
        }
        h_ = w_.player_handle(static_cast<u32>(slot_));
        idle(4);
        return true;
    }

    void end() {
        if (slot_ >= 0) w_.remove_player(static_cast<u32>(slot_));
        slot_ = -1;
    }

    PlayerComponent& me() { return *w_.player(static_cast<u32>(slot_)); }
    Vec3 eye() { return spell_eye(me().pm); }

    UserCmd make(Angles view, u16 buttons, u8 item_select = 0) {
        UserCmd c{};
        c.command_number = ++cmd_number_;
        c.tick = w_.tick();
        c.interp_ticks = 0;
        usercmd_set_angles(c, view);
        c.buttons = buttons;
        c.item_select = item_select;
        return c;
    }

    // Runs one tick with `c` and collects the damage `target` took.
    void step(const UserCmd& c, EntityHandle target = kNullEntity, Hit* hit = nullptr, Vec3* impact = nullptr) {
        if (slot_ >= 0) w_.set_player_cmd(static_cast<u32>(slot_), c);
        w_.run_tick();
        ++rep_.ticks;
        last_view_ = usercmd_angles(c);
        for (const GameEvent& e : w_.events()) {
            if (e.type == GameEventType::DamageTaken && e.entity == h_) {
                if (e.other == h_) self_damage_ += e.fparam;
                if (!e.other) fall_damage_ += e.fparam;
            }
            if (e.type == GameEventType::DamageTaken && target && e.entity == target && hit &&
                !(hit->skip_burn && e.id2 == h_.index())) {
                hit->health += e.fparam;
                hit->ward += e.fparam2;
                if (hit->group == 0 && hit->health > 0.0f) hit->group = static_cast<u8>(e.iparam & 0xFF);
                if ((e.iparam >> 8) & kDmgEvKilled) hit->killed = true;
                hit_seen_ = true;
            }
            if (impact && e.type == GameEventType::Impact && e.entity == target && target) *impact = e.position;
            if (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kSpellEvExplosion && e.entity == h_) {
                explosion_seen_ = true;
                explosion_center_ = e.position;
            }
        }
    }

    void idle(u32 ticks) {
        for (u32 i = 0; i < ticks && slot_ >= 0; ++i) step(make(last_view_, 0));
    }

    bool select(std::string_view item) {
        PlayerComponent& p = me();
        for (u32 i = 0; i < p.inventory_count; ++i) {
            if (w_.items().at(p.inventory[i]).name.view() != item) continue;
            if (p.held_index != i) {
                step(make(last_view_, 0, static_cast<u8>(i + 1)));
                idle(kDeployTicks);
            }
            return true;
        }
        return false;
    }

    void refill() {
        PlayerComponent& p = me();
        const u32 idx = p.held_index;
        if (idx >= p.inventory_count) return;
        const ItemSpellDef* d = sw_.spells.item(p.inventory[idx]);
        if (!d) return;
        p.spell.charges[idx] = d->resource.charges;
        p.spell.reserve[idx] = d->resource.reserve;
        p.spell.recharge_end_tick = 0;
    }

    // Waits until the dummy is alive with full health and ward.
    bool fresh(u32 dummy) {
        for (u32 i = 0; i < kRespawnWaitTicks; ++i) {
            const DummyComponent* d = w_.dummies().get(dummy);
            if (!d) return false;
            if (!d->dead && d->health >= d->max_health && d->ward >= d->max_ward) return true;
            if (!d->dead && i == 0) {
                // Damaged but alive (a trial ended early): finish it off, it respawns.
                DamageInfo k;
                k.flags = kDamageInstantKill;
                w_.kill(w_.entities().handle_of(dummy), k);
            }
            idle(1);
        }
        return false;
    }

    Angles aim_at(Vec3 target) {
        const Angles a = grim::vec_to_angles(target - eye());
        return Angles(a.pitch, a.yaw, 0.0f);
    }

    bool box_center(u32 dummy, u32 box, Vec3* out) const {
        CharacterHitboxSet set;
        if (!ServerSpellTraceWorld::live_boxes(w_, *sw_.hitboxes, dummy, set) || box >= set.count) return false;
        *out = set.boxes[box].center;
        return true;
    }

    bool visible(u32 dummy) {
        Vec3 chest;
        if (!box_center(dummy, kBoxChest, &chest)) return false;
        const grim::TraceResult tr = w_.collision().trace(eye(), chest, Vec3(), Vec3(), grim::gbsp::kMaskShot);
        return !tr.hit();
    }

    RangeRow* new_row(const char* item, u32 dummy) {
        if (rep_.rows >= kMaxRangeRows) return nullptr;
        RangeRow& r = rep_.row[rep_.rows++];
        r = RangeRow{};
        r.item.assign(item);
        r.dummy = dummy;
        const DummyComponent* d = w_.dummies().get(dummy);
        r.ward = d && d->max_ward > 0.0f ? (d->hood ? 2 : 1) : 0;
        return &r;
    }

    // Hits to kill with the float model of ttk-tables.md.
    static u32 model_hits(f32 raw, u8 group, f32 head_mult, f32 ward_pen, u8 ward, f32 health0, f32* first_health) {
        f32 health = health0;
        f32 w = ward ? kMaxWard : 0.0f;
        const f32 dmg = raw * hit_group_multiplier(group, head_mult);
        for (u32 n = 1; n <= 64; ++n) {
            const DamageResult r = damage_apply_ward(dmg, group, ward_pen, ward == 2, &health, &w);
            if (n == 1 && first_health) *first_health = r.to_health;
            if (health <= 0.0f) return n;
        }
        return 0;
    }

    void storm_trial(u32 dummy, u32 box, u8 group) {
        const ItemSpellDef* d = held_def();
        if (!d || !fresh(dummy)) return;
        RangeRow* row = new_row("stormcaller_staff", dummy);
        if (!row) return;
        row->group = group;
        refill();
        const DummyComponent* dc = w_.dummies().get(dummy);
        const f32 health0 = dc ? dc->max_health : kDefaultHealth;
        const EntityHandle target = w_.entities().handle_of(dummy);
        for (u32 cast = 0; cast < kMaxTapsPerTrial; ++cast) {
            Vec3 point;
            if (!box_center(dummy, box, &point)) break;
            const Angles view = aim_at(point);
            Hit hit;
            Vec3 impact = point;
            step(make(view, kButtonCast), target, &hit, &impact);
            ++row->casts;
            last_view_ = view;
            for (u32 i = 0; i < kTapGapTicks; ++i) step(make(view, 0), target, &hit, &impact);
            if (hit.health > 0.0f || hit.killed) {
                if (row->hits == 0) {
                    row->first_health = hit.health;
                    row->first_ward = hit.ward;
                    row->hit_group = hit.group;
                    row->distance = grim::length(impact - eye());
                }
                ++row->hits;
            }
            if (hit.killed) {
                row->killed = true;
                break;
            }
        }
        const CastDef& c = d->cast[0];
        const f32 raw = spell_hit_damage(c, row->distance, 1.0f);
        row->expected_hits =
            model_hits(raw, group, c.headshot_mult, c.ward_pen, row->ward, health0, &row->expected_first_health);
        row->ttk = row->hits > 0 ? static_cast<f32>(row->hits - 1) * c.interval : 0.0f;
        row->ok = row->killed && row->hits == row->expected_hits && row->hit_group == group &&
                  grim::abs(row->first_health - row->expected_first_health) < 0.01f;
        rep_.mismatches += row->ok ? 0u : 1u;
    }

    // Taps as fast as the item refires (one press per cast: no item is automatic), pulling down
    // against the Arcane Drift: the time from the first to the killing bolt.
    void storm_rapid(u32 dummy) {
        const ItemSpellDef* d = held_def();
        if (!d || !fresh(dummy)) return;
        RangeRow* row = new_row("stormcaller_staff", dummy);
        if (!row) return;
        row->group = kHitChest;
        row->rapid = true;
        refill();
        idle(kTapGapTicks);
        const DummyComponent* dc = w_.dummies().get(dummy);
        const f32 health0 = dc ? dc->max_health : kDefaultHealth;
        const EntityHandle target = w_.entities().handle_of(dummy);
        const CastDef& c = d->cast[0];
        const u32 iv = spell_seconds_to_subticks(c.interval);
        u32 first_cast_time = 0, kill_cast_time = 0;
        bool first = true;
        for (u32 t = 0; t < 64 * 6; ++t) {
            Vec3 point;
            if (!box_center(dummy, kBoxChest, &point)) break;
            Angles view = aim_at(point);
            // Pull down against the Arcane Drift (perfect recoil control).
            const PlayerSpellState& s = me().spell;
            view.pitch += s.drift_pitch;
            view.yaw += s.drift_yaw;
            const u32 seq = s.cast_seq;
            // A fresh press in the tick the refire time falls in; released on every other tick.
            const bool press = s.next_cast_tick < (w_.tick() + 1) * kSubTicks;
            Hit hit;
            Vec3 impact = point;
            step(make(view, press ? kButtonCast : 0), target, &hit, &impact);
            const PlayerSpellState& after = me().spell;
            if (after.cast_seq != seq) {
                ++row->casts;
                const u32 cast_time = after.next_cast_tick > iv ? after.next_cast_tick - iv : 0;
                if (hit.health > 0.0f || hit.killed) {
                    if (first) {
                        first = false;
                        first_cast_time = cast_time;
                        row->first_health = hit.health;
                        row->first_ward = hit.ward;
                        row->hit_group = hit.group;
                        row->distance = grim::length(impact - eye());
                    }
                    ++row->hits;
                }
                if (hit.killed) {
                    row->killed = true;
                    kill_cast_time = cast_time;
                    break;
                }
            }
        }
        step(make(last_view_, 0));
        const f32 raw = spell_hit_damage(c, row->distance, 1.0f);
        row->expected_hits =
            model_hits(raw, kHitChest, c.headshot_mult, c.ward_pen, row->ward, health0, &row->expected_first_health);
        row->ttk = row->killed ? static_cast<f32>(kill_cast_time - first_cast_time) /
                                     static_cast<f32>(kSubTicks * grim::kTickRate)
                               : 0.0f;
        const f32 expected_ttk = static_cast<f32>(row->expected_hits - 1) * c.interval;
        row->ok = row->killed && row->hits == row->expected_hits && grim::abs(row->ttk - expected_ttk) < 0.002f;
        rep_.mismatches += row->ok ? 0u : 1u;
    }

    void fireball_trial(u32 dummy, bool splash_only) {
        const ItemSpellDef* d = held_def();
        if (!d || !fresh(dummy)) return;
        RangeRow* row = new_row("fireball_staff", dummy);
        if (!row) return;
        row->splash_only = splash_only;
        refill();
        const DummyComponent* dc = w_.dummies().get(dummy);
        const f32 health0 = dc ? dc->max_health : kDefaultHealth;
        const EntityHandle target = w_.entities().handle_of(dummy);
        const CastDef& c = d->cast[0];
        const u32 max_casts = splash_only ? 1u : kMaxFireballsPerTrial;
        for (u32 cast = 0; cast < max_casts; ++cast) {
            Vec3 point;
            if (!box_center(dummy, kBoxChest, &point)) break;
            if (splash_only) {
                // The floor 64 u in front of the dummy (towards the shooter).
                const EntityCore& e = w_.entities().at(dummy);
                Vec3 to_me = eye() - e.origin;
                to_me.z = 0.0f;
                to_me = grim::normalize_or(to_me, Vec3(-1.0f, 0.0f, 0.0f));
                point = Vec3(e.origin.x, e.origin.y, e.origin.z + e.mins.z) + to_me * 64.0f;
            }
            const Angles view = aim_at(point);
            Hit hit;
            hit.skip_burn = true;
            Vec3 impact = point;
            explosion_seen_ = false;
            step(make(view, kButtonCast), target, &hit, &impact);
            ++row->casts;
            u32 waited = 0;
            while (!explosion_seen_ && waited < kFireballWaitTicks) {
                step(make(view, 0), target, &hit, &impact);
                ++waited;
            }
            idle(4);
            // Wait out the refire interval before the next cast.
            for (u32 i = waited + 5; i < 70; ++i) step(make(view, 0), target, &hit, &impact);
            if (cast == 0) first_center_ = explosion_center_;
            if (hit.health > 0.0f || hit.killed) {
                if (row->hits == 0) {
                    row->first_health = hit.health;
                    row->first_ward = hit.ward;
                    row->hit_group = hit.group;
                    row->distance = grim::length(explosion_center_ - eye());
                }
                ++row->hits;
            }
            if (hit.killed) {
                row->killed = true;
                break;
            }
        }
        // Expected splash: linear falloff from the first explosion's centre to the dummy's bounds.
        const EntityCore& e = w_.entities().at(dummy);
        const grim::Bounds b = e.abs_bounds();
        const Vec3 q(grim::clamp(first_center_.x, b.mins.x, b.maxs.x), grim::clamp(first_center_.y, b.mins.y, b.maxs.y),
                     grim::clamp(first_center_.z, b.mins.z, b.maxs.z));
        const f32 splash = c.splash.damage * radius_damage_falloff(grim::length(first_center_ - q), c.splash.radius);
        f32 health = health0, ward = row->ward ? kMaxWard : 0.0f;
        if (splash_only) {
            row->expected_first_health =
                damage_apply_ward(splash, kHitGeneric, c.ward_pen, row->ward == 2, &health, &ward).to_health;
            row->expected_hits = 1;
            row->ok = row->hits == 1 && grim::abs(row->first_health - row->expected_first_health) < 0.01f;
        } else {
            // Direct hit: 65 (no hit groups), then the splash; later casts assume the same splash distance.
            u32 n = 0;
            while (health > 0.0f && n < 16) {
                ++n;
                const f32 before = health;
                damage_apply_ward(c.damage, kHitGeneric, c.ward_pen, row->ward == 2, &health, &ward);
                // A target killed by the direct hit ignores the splash (it is dead).
                if (health > 0.0f) damage_apply_ward(splash, kHitGeneric, c.ward_pen, row->ward == 2, &health, &ward);
                if (n == 1) row->expected_first_health = before - health;
            }
            row->expected_hits = n;
            row->ttk = static_cast<f32>(n - 1) * c.interval;
            row->ok =
                row->killed && row->hits == n && grim::abs(row->first_health - row->expected_first_health) < 0.01f;
        }
        rep_.mismatches += row->ok ? 0u : 1u;
    }

    // Fireball jump: look straight down; `jump` and cast in the same command.
    void fireball_jump(bool jump, bool cast, f32* height, f32* self_damage, f32* fall_damage) {
        if (!select("fireball_staff")) return;
        refill();
        idle(70);
        PlayerComponent& p = me();
        const f32 z0 = pmove_feet_z(p.pm);
        self_damage_ = 0.0f;
        fall_damage_ = 0.0f;
        const Angles down(89.0f, last_view_.yaw, 0.0f);
        u16 buttons = 0;
        if (jump) buttons |= kButtonJump;
        if (cast) buttons |= kButtonCast;
        step(make(down, buttons));
        f32 top = z0;
        for (u32 i = 0; i < 64 * 3; ++i) {
            step(make(down, 0));
            const PlayerComponent& q = me();
            if (!q.alive) break;
            top = grim::max(top, pmove_feet_z(q.pm));
            if (i > 8 && pmove_on_ground(q.pm)) break;
        }
        *height = top - z0;
        *self_damage = self_damage_;
        *fall_damage = fall_damage_;
        idle(64);
    }

    const ItemSpellDef* held_def() {
        PlayerComponent& p = me();
        return p.held_index < p.inventory_count ? sw_.spells.item(p.inventory[p.held_index]) : nullptr;
    }

private:
    GameWorld& w_;
    SpellWorld& sw_;
    RangeReport& rep_;
    i32 slot_ = -1;
    EntityHandle h_;
    u32 cmd_number_ = 0;
    Angles last_view_;
    bool hit_seen_ = false;
    bool explosion_seen_ = false;
    Vec3 explosion_center_;
    Vec3 first_center_;
    f32 self_damage_ = 0.0f;  // damage the shooter dealt to itself
    f32 fall_damage_ = 0.0f;  // world damage without an attacker (falls)
};

}  // namespace

u32 spike_d_range_run(GameWorld& world, std::string_view what, RangeReport* report) {
    RangeReport local;
    RangeReport& rep = report ? *report : local;
    rep = RangeReport{};
    SpellWorld* sw = sv_spell_world(world);
    if (!sw || !world.loaded()) {
        grim::log_warn("spike_d_range: no map with spells loaded");
        return 1;
    }
    const bool all = what == "all" || what.empty();
    Harness hs(world, *sw, rep);
    if (!hs.begin()) return 1;
    // Dummies the shooter can see, nearest first.
    u32 dummies[kMaxDummies];
    f32 dist[kMaxDummies];
    u32 n = 0;
    const u32 hw = world.entities().high_water();
    for (u32 i = 0; i < hw && n < kMaxDummies; ++i) {
        if (!world.dummies().get(i)) continue;
        ++rep.dummies;
        if (!hs.visible(i)) {
            ++rep.skipped_dummies;
            continue;
        }
        const f32 d = grim::length(world.entities().at(i).origin - hs.eye());
        u32 k = n++;
        while (k > 0 && dist[k - 1] > d) {
            dummies[k] = dummies[k - 1];
            dist[k] = dist[k - 1];
            --k;
        }
        dummies[k] = i;
        dist[k] = d;
    }
    if ((all || what == "storm") && hs.select("stormcaller_staff")) {
        for (u32 k = 0; k < n; ++k) {
            hs.storm_trial(dummies[k], kBoxHead, kHitHead);
            hs.storm_trial(dummies[k], kBoxChest, kHitChest);
            hs.storm_trial(dummies[k], kBoxPelvis, kHitStomach);
            hs.storm_trial(dummies[k], kBoxThighL, kHitLeg);
        }
        for (u32 k = 0; k < n; ++k) {
            const DummyComponent* d = world.dummies().get(dummies[k]);
            if (d && d->max_ward <= 0.0f) {
                hs.storm_rapid(dummies[k]);
                break;
            }
        }
    }
    if ((all || what == "fireball") && hs.select("fireball_staff")) {
        for (u32 k = 0; k < n; ++k) hs.fireball_trial(dummies[k], false);
        if (n > 0) hs.fireball_trial(dummies[0], true);
    }
    if (all || what == "jump") {
        f32 plain_damage = 0.0f, plain_fall = 0.0f, blast_fall = 0.0f;
        hs.fireball_jump(true, false, &rep.jump_plain_height, &plain_damage, &plain_fall);
        hs.fireball_jump(false, true, &rep.blast_height, &rep.blast_self_damage, &blast_fall);
        hs.fireball_jump(true, true, &rep.jump_height, &rep.jump_self_damage, &rep.jump_fall_damage);
        rep.jump_done = true;
    }
    hs.end();
    return rep.mismatches;
}

void spike_d_range_print(const RangeReport& rep) {
    static const char* const kWard[] = {"none", "ward", "ward+hood"};
    grim::log_info("spike_d_range: %u dummies (%u not visible), %u trials, %u ticks", rep.dummies, rep.skipped_dummies,
                   rep.rows, rep.ticks);
    grim::log_info("  %-18s %6s %-9s %-7s %8s %5s %5s %6s %9s %9s %8s  %s", "item", "dummy", "ward", "aim", "dist",
                   "casts", "hits", "model", "1st hp", "model hp", "ttk s", "result");
    for (u32 i = 0; i < rep.rows; ++i) {
        const RangeRow& r = rep.row[i];
        const char* aim = r.rapid ? "rapid" : (r.splash_only ? "splash" : hit_group_name(r.group));
        grim::log_info("  %-18s %6u %-9s %-7s %8.0f %5u %5u %6u %9.2f %9.2f %8.3f  %s%s", r.item.c_str(), r.dummy,
                       kWard[r.ward < 3 ? r.ward : 0], aim, static_cast<double>(r.distance), r.casts, r.hits,
                       r.expected_hits, static_cast<double>(r.first_health),
                       static_cast<double>(r.expected_first_health), static_cast<double>(r.ttk),
                       r.ok ? "OK" : "MISMATCH", r.killed ? "" : " (survived)");
    }
    if (rep.jump_done) {
        grim::log_info(
            "  fireball jump: plain jump %.1f u; fireball at the feet standing: +%.1f u, %.2f HP; jump + "
            "fireball: +%.1f u, %.2f HP self damage, %.2f HP fall damage landing back on the same floor",
            static_cast<double>(rep.jump_plain_height), static_cast<double>(rep.blast_height),
            static_cast<double>(rep.blast_self_damage), static_cast<double>(rep.jump_height),
            static_cast<double>(rep.jump_self_damage), static_cast<double>(rep.jump_fall_damage));
    }
    grim::log_info("spike_d_range: %s (%u mismatch%s)", rep.mismatches ? "MISMATCH" : "all rows match the damage model",
                   rep.mismatches, rep.mismatches == 1 ? "" : "es");
}

u32 sv_spike_d_range(std::string_view what) {
    GameWorld* w = sv_world();
    if (!w) {
        grim::log_warn("spike_d_range: no map running");
        return 1;
    }
    RangeReport* rep = grim::mem_new<RangeReport>(grim::MemTag::Temp);
    const u32 m = spike_d_range_run(*w, what, rep);
    spike_d_range_print(*rep);
    grim::mem_delete(rep);
    return m;
}

}  // namespace game

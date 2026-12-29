// The replay golden scenarios (replay_scenarios.h). Every input goes through the world's recorded input API. The demos
// under tests/golden/replay hold these very inputs and a hash of each map: a changed script needs a new recording.
#include "replay_scenarios.h"

#include <bit>

#include "engine/core/math.h"
#include "game/server/bot.h"
#include "game/server/bot_director.h"
#include "game/server/bot_utility.h"
#include "game/shared/projectile.h"
#include "game/shared/route.h"
#include "game/shared/sunder.h"
#include "replay_test_util.h"
#include "unit/bots/bot_test_util.h"

namespace rtest {

using namespace game;

void Driver::add(GameWorld& w, const char* name, u8 team, bool bot) { REQUIRE(w.add_player(name, team, bot) >= 0); }

void Driver::send(GameWorld& w, u32 slot, UserCmd c) {
    if (!w.player(slot)) return;
    c.command_number = ++number_[slot];
    c.tick = w.tick();
    c.interp_ticks = interp_ticks_[slot];
    w.set_player_cmd(slot, c);
}

namespace {

template <typename T>
std::unique_ptr<Driver> make() {
    return std::make_unique<T>();
}

Vec3 origin_of(const GameWorld& w, u32 slot) {
    const PlayerComponent* p = w.player(slot);
    return p ? p->pm.origin : Vec3();
}
Vec3 eye_of(const GameWorld& w, u32 slot) {
    const PlayerComponent* p = w.player(slot);
    return p ? p->pm.origin + Vec3(0, 0, pmove_hull_eye_offset(p->pm)) : Vec3();
}
f32 flat_distance(Vec3 a, Vec3 b) {
    const f32 dx = a.x - b.x, dy = a.y - b.y;
    return grim::det_sqrt(dx * dx + dy * dy);
}

// The deterministic grim::det_atan2, so that the scripted aim is identical on every compiler.
f32 yaw_to(Vec3 from, Vec3 to) { return grim::rad_to_deg(grim::det_atan2(to.y - from.y, to.x - from.x)); }
UserCmd aim_cmd(Vec3 eye, Vec3 at, u16 buttons = 0) {
    const f32 pitch = -grim::rad_to_deg(grim::det_atan2(at.z - eye.z, flat_distance(eye, at)));
    return cmd(yaw_to(eye, at), pitch, 0, 0, buttons);
}
UserCmd run_to(Vec3 from, Vec3 to, u16 buttons = 0, grim::i8 fwd = 127) {
    return cmd(yaw_to(from, to), 0.0f, fwd, 0, buttons);
}
// Runs to `to` and stands there within `reach`.
UserCmd go_and_stand(Vec3 from, Vec3 to, f32 reach) {
    return run_to(from, to, 0, flat_distance(from, to) > reach ? 127 : 0);
}

// The cast button for a script that casts as fast as its item allows: every item casts once per press and a press
// before the refire time is wasted, so it is a fresh press (even ticks only) once the held item can cast again.
u16 tap(const GameWorld& w, u32 slot) {
    const PlayerComponent* p = w.player(slot);
    const bool ready = p && p->spell.next_cast() < sub_ticks(w.tick() + 1);
    return ready && (w.tick() % 2u) == 0 ? kButtonCast : 0;
}

void give(GameWorld& w, u32 slot, u16 item) { w.player_action(slot, PlayerAction::Give, static_cast<u16>(item + 1u)); }
u16 item_id(const GameWorld& w, const char* name) {
    const i32 id = w.items().find_id(name);
    REQUIRE(id >= 0);
    return static_cast<u16>(id);
}
// The item_select that takes `item` in hand (0 when the player has none).
u8 select(const GameWorld& w, u32 slot, u16 item) { return static_cast<u8>(w.find_inventory_item(slot, item) + 1); }

// Origin of the n-th dummy (false when there is none).
bool dummy_origin(const GameWorld& w, u32 n, Vec3* out) {
    const u32 i = find_entity(w, "info_target_dummy", n);
    if (i) *out = w.entities().at(i).origin;
    return i != 0;
}
// Calls fn(index, component) for every live entity of `pool`.
template <typename Pool, typename Fn>
void each(const GameWorld& w, const Pool& pool, Fn fn) {
    for (u32 i = 0; i < w.entities().high_water(); ++i) {
        if (const auto* c = pool.get(i); c && w.entities().live(i)) fn(i, *c);
    }
}
u32 count_mode(const GameWorld& w, ModeEventKind kind) {
    u32 n = 0;
    for (const GameEvent& e : w.events()) n += e.type == GameEventType::Mode && e.flags == static_cast<u8>(kind);
    return n;
}
bool round_ended(const GameWorld& w, RoundEndReason reason, u8 winner) {
    for (const GameEvent& e : w.events()) {
        if (e.type == GameEventType::Mode && e.flags == static_cast<u8>(ModeEventKind::RoundEnd)) {
            return e.iparam == static_cast<i32>(reason) && e.id == winner;
        }
    }
    return false;
}

GameWorldConfig default_config() { return {}; }

// ---- bhop_corridor: a route bot bunny-hops a corridor with a step and a block; a wander bot roams ----

std::vector<u8> corridor_map() {
    MapBuilder b("replay: bunny-hop corridor");
    b.room(Vec3(-256, -512, 0), Vec3(3072, 512, 256));
    b.world_box(Vec3(1200, -512, 0), Vec3(1232, 512, 16));
    b.world_box(Vec3(1800, -512, 0), Vec3(1900, -100, 64));
    b.spawn(Vec3(0, 0, 40), 0.0f);
    b.spawn(Vec3(0, 380, 40), 0.0f);
    return b.build("replay_corridor");
}

class BhopDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        RouteSet routes;
        REQUIRE(routes
                    .parse("route out_and_back {\n item dagger\n point 300 0 0 64 run\n point 2800 0 0\n"
                           " point 2800 300 0 64 run\n point 200 300 0\n}\n",
                           "replay_corridor.route.gdf")
                    .ok());
        REQUIRE(runner_.set_route(*routes.find("out_and_back")));
        wanderer_.set_wander(0x5EED0001u);
        add(w, "runner", 0, true);
        add(w, "wanderer", 0, true);
    }
    void inputs(GameWorld& w) override {
        w.set_player_cmd(0, runner_.think(w, 0));
        w.set_player_cmd(1, wanderer_.think(w, 1));
    }
    void observe(const GameWorld& w) override {
        const PmoveState& pm = w.player(0)->pm;
        max_speed_ = grim::max(max_speed_, flat_distance(pm.velocity, Vec3()));
        crossed_step_ |= pm.origin.x > 1232.0f;
        landing_penalty_ |= pm.landing_timer > 0.0f;
        wandered_ = grim::max(wandered_, flat_distance(origin_of(w, 1), Vec3(0, 380, 0)));
    }
    void check_coverage() const override {
        CHECK(runner_.stats().jumps >= 5);
        CHECK(max_speed_ > 260.0f);  // air strafing gains speed beyond the dagger's 250 u/s
        CHECK(runner_.stats().waypoints_reached >= 2);
        CHECK(runner_.stats().skipped_waypoints == 0);
        CHECK(crossed_step_);
        CHECK(landing_penalty_);
        CHECK(wandered_ > 100.0f);
    }

private:
    BotBrain runner_, wanderer_;
    f32 max_speed_ = 0.0f, wandered_ = 0.0f;
    bool crossed_step_ = false, landing_penalty_ = false;
};

// ---- player_collisions: players run into each other, slide, push, stand on a head; join, leave, console kill ----

std::vector<u8> collisions_map() {
    MapBuilder b("replay: player collisions");
    b.room(Vec3(-600, -600, 0), Vec3(600, 600, 320));
    b.spawn(Vec3(-250, 0, 40), 0.0f);
    b.spawn(Vec3(250, 0, 40), 180.0f);
    b.spawn(Vec3(0, -250, 40), 90.0f);
    b.spawn(Vec3(0, 260, 40), 270.0f);
    return b.build("replay_collisions");
}

class CollisionsDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        for (const char* name : {"alpha", "bravo", "charlie"}) add(w, name);
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        // alpha: head-on into bravo, strafes around them, turns north and hops, is killed by the console.
        if (t < 150) {
            send(w, 0, cmd(0.0f, 0.0f, 127));
        } else if (t < 250) {
            send(w, 0, cmd(0.0f, 0.0f, 127, 127));
        } else if (t < 400) {
            send(w, 0, cmd(90.0f, 0.0f, 127, 0, (t % 48) < 2 ? kButtonJump : 0));
        } else {
            send(w, 0, cmd(200.0f, 0.0f, 60, 0, kButtonDuck));
        }
        if (t == 420) w.kill_player(0);
        // bravo: head-on into alpha, strafes the other way, then crouches still (a step for delta).
        send(w, 1, t < 250 ? cmd(180.0f, 0.0f, 127, t < 150 ? 0 : -127) : cmd(180.0f, 0.0f, 0, 0, kButtonDuck));
        // charlie: walks into bravo and keeps pushing.
        send(w, 2, t < 100 ? cmd(90.0f) : run_to(origin_of(w, 2), origin_of(w, 1), 0, t < 500 ? 127 : 0));
        // delta: joins, crouch-jumps onto bravo's head, stays there, leaves.
        if (t == 128) add(w, "delta");
        if (t == 520) w.remove_player(3);
        const PlayerComponent* delta = w.player(3);
        if (!delta || t <= 128) return;
        const Vec3 me = origin_of(w, 3), target = origin_of(w, 1);
        if (delta->pm.ground_model <= -2) {
            send(w, 3, cmd(270.0f, 0.0f, 0, 0, kButtonDuck));
        } else if (t > 300 && flat_distance(me, target) < 80.0f) {
            send(w, 3, run_to(me, target, kButtonJump | kButtonDuck, 40));
        } else {
            send(w, 3, run_to(me, target, 0, t > 300 ? 127 : 0));
        }
    }
    void observe(const GameWorld& w) override {
        for (u32 a = 0; a < 4; ++a) {
            const PlayerComponent* pa = w.player(a);
            if (!pa || !pa->alive) continue;
            stood_on_player_ |= pa->pm.ground_model <= -2;
            for (u32 b = a + 1; b < 4; ++b) {
                const PlayerComponent* pb = w.player(b);
                if (!pb || !pb->alive) continue;
                const Vec3 d = grim::abs(pa->pm.origin - pb->pm.origin);
                const Vec3 reach = (pmove_hull_maxs(pa->pm) + pmove_hull_maxs(pb->pm)) + Vec3(0.5f, 0.5f, 0.5f);
                contact_ticks_ += d.x < reach.x && d.y < reach.y && d.z < reach.z ? 1u : 0u;
            }
        }
        kills_ += w.events().count_of(GameEventType::Kill);
        spawns_ += w.events().count_of(GameEventType::Spawn);
        joined_ |= w.player(3) != nullptr;
        left_ |= joined_ && !w.player(3);
    }
    void check_coverage() const override {
        CHECK(contact_ticks_ > 30);  // hulls within 0.5 u
        CHECK(stood_on_player_);
        CHECK(left_);
        CHECK(kills_ >= 1);
        CHECK(spawns_ >= 1);
    }

private:
    u32 contact_ticks_ = 0, kills_ = 0, spawns_ = 0;
    bool stood_on_player_ = false, joined_ = false, left_ = false;
};

// ---- movers_triggers: a door (touch, crush, reverse), a plat with a rider, push, teleport, hurt, a light ----

std::vector<u8> movers_map() {
    constexpr u32 kTrigger = grim::gbsp::kContentsTrigger;
    MapBuilder b("replay: movers and triggers");
    b.room(Vec3(-512, -512, 0), Vec3(1536, 512, 512));
    b.world_box(Vec3(528, -512, 0), Vec3(1536, 512, 136));  // the upper floor east of the plat
    b.spawn(Vec3(-200, 0, 40), 0.0f);
    b.spawn(Vec3(-100, 300, 40), 0.0f);
    // The door has the default speed: a changed default changes this scenario.
    b.entity("func_door", b.model_box(Vec3(192, -512, 0), Vec3(208, 512, 256)), "angle -1; lip 8; wait 2; dmg 3");
    // Drawn raised, level with the ledge; lowered by 128 its top stands 8 u above the floor: a player on it stands on
    // the plat, not on the world.
    b.entity("func_plat", b.model_box(Vec3(400, -64, 120), Vec3(528, 64, 136)), "height 128; speed 128; wait 2");
    b.entity("trigger_push", b.model_box(Vec3(700, -160, 136), Vec3(764, 160, 208), kTrigger), "angle -1; speed 500");
    b.entity("trigger_teleport", b.model_box(Vec3(1100, -512, 136), Vec3(1164, 512, 400), kTrigger), "target dest");
    b.entity("info_teleport_destination", "origin -300 -300 40; angle 90; targetname dest");
    b.entity("trigger_hurt", b.model_box(Vec3(-420, -420, 0), Vec3(-180, -180, 96), kTrigger), "dmg 20");
    b.entity("light", "origin 0 0 300; targetname lamp");
    b.entity("func_breakable", b.model_box(Vec3(-512, 440, 0), Vec3(-440, 512, 64)), "health 50");
    return b.build("replay_movers");
}

class MoversDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "traveller");
        add(w, "blocker");
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t == 100 || t == 600) w.console_fire("lamp");
        if (t == 720) w.kill_player(1);
        // traveller: east through the door, up the plat, through the push into the teleporter; waits in the hurt zone
        // it arrives in, then walks out north.
        const u32 seq = w.player(0)->forced_angles_seq;
        if (t == 0) spawn_seq_ = seq;
        if (seq != spawn_seq_ && !teleport_tick_) teleport_tick_ = t;
        if (!teleport_tick_) {
            send(w, 0, cmd(0.0f, 0.0f, 127));
        } else if (t < teleport_tick_ + 96) {
            send(w, 0, cmd(90.0f));
        } else {
            send(w, 0, go_and_stand(origin_of(w, 0), Vec3(-300, 100, 0), 24.0f));
        }
        // blocker: stands in the doorway while the door closes (crushed, the door reverses), then walks back west.
        if (t < 300) {
            send(w, 1, cmd(0.0f));
        } else if (t < 600) {
            send(w, 1, go_and_stand(origin_of(w, 1), Vec3(200, 300, 0), 24.0f));
        } else {
            send(w, 1, go_and_stand(origin_of(w, 1), Vec3(-150, 300, 0), 16.0f));
        }
    }
    void observe(const GameWorld& w) override {
        mover_starts_ += w.events().count_of(GameEventType::MoverStart);
        teleports_ += w.events().count_of(GameEventType::Teleport);
        light_events_ += w.events().count_of(GameEventType::LightStyle);
        kills_ += w.events().count_of(GameEventType::Kill);
        for (const GameEvent& e : w.events()) {
            if (e.type != GameEventType::DamageTaken) continue;
            if (e.entity == w.player_handle(0)) hurt_damage_ += e.fparam;
            if (e.entity == w.player_handle(1) && w.tick() < 700) crush_damage_ += e.fparam;
        }
        const PmoveState& pm = w.player(0)->pm;
        rode_plat_ |= pm.ground_model > 0 && pm.origin.z > 100.0f;
        pushed_ |= pm.velocity.z > 400.0f;
        each(w, w.movers(),
             [&](u32, const MoverComponent& m) { door_blocked_ |= m.kind == MoverKind::Door && m.blocked_ticks > 0; });
    }
    void check_coverage() const override {
        CHECK(mover_starts_ >= 4);  // door, plat, the door's reversal
        CHECK(rode_plat_);
        CHECK(pushed_);
        CHECK(teleports_ >= 1);
        CHECK(hurt_damage_ >= 10.0f);
        CHECK(door_blocked_);
        CHECK(crush_damage_ > 0.0f);
        CHECK(light_events_ >= 2);
        CHECK(kills_ >= 1);
    }

private:
    u32 spawn_seq_ = 0, teleport_tick_ = 0;
    u32 mover_starts_ = 0, teleports_ = 0, light_events_ = 0, kills_ = 0;
    f32 hurt_damage_ = 0.0f, crush_damage_ = 0.0f;
    bool rode_plat_ = false, pushed_ = false, door_blocked_ = false;
};

// ---- spells: the fireball (direct, splash, knockback, self damage, burn) and the stormcaller (hitscan, falloff, ward,
//      hood, lag compensation) against dummies and a moving player ----

std::vector<u8> spells_map() {
    MapBuilder b("replay: spells");
    b.room(Vec3(-1024, -768, 0), Vec3(1024, 768, 512));
    b.world_box(Vec3(600, 120, 0), Vec3(632, 520, 200));  // a wall behind the splash dummy
    b.spawn(Vec3(-800, -200, 40), 0.0f);                  // storm
    b.spawn(Vec3(-800, 200, 40), 0.0f);                   // fire
    b.spawn(Vec3(100, -560, 40), 0.0f);                   // runner
    const auto dummy = [&](Vec3 at, const char* keys) { b.entity_at("info_target_dummy", at, 180.0f, keys); };
    dummy(Vec3(-300, -200, 40), "ward 0; spawnflags 0; respawn 2");  // 0: storm at 500 u
    dummy(Vec3(200, -200, 40), "ward 1; spawnflags 0; respawn 2");   // 1: storm at 1000 u
    dummy(Vec3(700, -200, 40), "ward 2; spawnflags 0; respawn 2");   // 2: storm at 1500 u, a hood
    dummy(Vec3(-200, 200, 40), "ward 1; spawnflags 0; respawn 2");   // 3: a direct fireball (survives, burns)
    dummy(Vec3(560, 300, 40), "ward 1; spawnflags 1; respawn 2");    // 4: strafes in front of the wall (splash)
    return b.build("replay_spells");
}

class SpellsDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "storm");
        add(w, "fire");
        add(w, "runner", 0, true);
        interp_ticks_[0] = 2;  // a client 2 ticks behind: its bolts rewind the targets
    }
    void inputs(GameWorld& w) override {
        send(w, 0, storm_cmd(w, w.tick()));
        send(w, 1, fire_cmd(w, w.tick()));
        // The runner goes back and forth along y = -560, hopping now and then.
        const f32 x = origin_of(w, 2).x;
        if (x > 500.0f) runner_east_ = false;
        if (x < -100.0f) runner_east_ = true;
        send(w, 2, cmd(runner_east_ ? 0.0f : 180.0f, 0.0f, 127, 0, (w.tick() % 90) < 2 ? kButtonJump : 0));
    }
    void observe(const GameWorld& w) override {
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::Spell) {
                const u32 kind = e.flags & kSpellEvKindMask;
                tracers_ += kind == kSpellEvTracer;
                projectiles_ += kind == kSpellEvProjectile;
                explosions_ += kind == kSpellEvExplosion;
                burns_ += kind == kSpellEvStatus && e.id == kStatusBurn;
            }
            if (e.type == GameEventType::DamageTaken) {
                const u32 flags = static_cast<u32>(e.iparam) >> 8;
                ward_hits_ += (flags & kDmgEvWardHit) != 0;
                self_hits_ += (flags & kDmgEvSelf) != 0;
                runner_bolted_ += e.entity == w.player_handle(2) && e.other == w.player_handle(0);
            }
        }
        fireball_jump_ |= w.player(1)->pm.velocity.z > 300.0f;
        rewinds_ = sv_spell_world(w)->stats.rewinds;
    }
    void check_coverage() const override {
        CHECK(tracers_ >= 10);
        CHECK(runner_bolted_ >= 1);
        CHECK(rewinds_ > 0);
        CHECK(ward_hits_ >= 3);
        CHECK(projectiles_ >= 5);  // more than one load: a manual recharge
        CHECK(explosions_ >= 4);
        CHECK(burns_ >= 1);
        CHECK(self_hits_ >= 1);
        CHECK(fireball_jump_);
    }

private:
    // Taps at the dummies at 500, 1000 and 1500 u and at the runner (8 of the staff's 10 bolts), recharges, then taps at
    // the strafer.
    UserCmd storm_cmd(const GameWorld& w, u32 t) const {
        Vec3 target;
        bool fire = false;
        f32 height = 14.0f;  // the chest above the hull centre
        if (t >= 64 && t < 120) fire = dummy_origin(w, 0, &target);
        if (t >= 200 && t < 290) fire = dummy_origin(w, 1, &target);
        if (t >= 340 && t < 400) {
            fire = dummy_origin(w, 2, &target);
            height = 30.0f;  // the head: the hood takes it
        }
        if (t >= 480 && t < 510 && w.player(2)->alive) {
            // Where this client sees the runner; the window lets one bolt out, so the runner lives.
            target = origin_of(w, 2) - w.player(2)->pm.velocity * (2.0f * grim::kTickSecondsF);
            fire = true;
        }
        if (t >= 680 && t < 800) fire = dummy_origin(w, 4, &target);
        UserCmd c = cmd(0.0f);
        if (fire) {
            c = aim_cmd(eye_of(w, 0), target + Vec3(0, 0, height), tap(w, 0));
            c.fire_fraction = static_cast<u8>((t * 37u) & 0xFF);
        } else if (t >= 512 && t < 514) {
            c.buttons = kButtonRecharge;
        }
        if (t == 0) c.item_select = 2;
        return c;
    }
    // Aims for 8 ticks and casts on the last: a direct hit, a floor splash, a fireball jump, the runner, the wall.
    UserCmd fire_cmd(const GameWorld& w, u32 t) const {
        const Vec3 eye = eye_of(w, 1);
        const auto shot = [&](u32 from, Vec3 at) { return aim_cmd(eye, at, t == from + 7 ? kButtonCast : 0); };
        const auto in = [&](u32 from) { return t >= from && t < from + 8; };
        Vec3 target;
        if (in(72) && dummy_origin(w, 3, &target)) return shot(72, target + Vec3(0, 0, 10));
        if (in(232) && dummy_origin(w, 4, &target)) return shot(232, Vec3(target.x - 60.0f, target.y, 0.0f));
        if (in(392)) return cmd(0.0f, 89.0f, 0, 0, t == 399 ? (kButtonCast | kButtonJump) : 0);
        if (in(632)) {
            const PlayerComponent& r = *w.player(2);
            return shot(632, r.alive ? r.pm.origin + r.pm.velocity * 0.35f : Vec3(300, -560, 36));
        }
        if (in(712)) return shot(712, Vec3(600, 260, 60));
        // Walks off after the jump and recharges the staff.
        if (t >= 400 && t < 480) return cmd(0.0f, 30.0f, 127, 0, t >= 410 && t < 412 ? kButtonRecharge : 0);
        return cmd(0.0f);
    }

    bool runner_east_ = true, fireball_jump_ = false;
    u32 tracers_ = 0, projectiles_ = 0, explosions_ = 0, burns_ = 0, ward_hits_ = 0, self_hits_ = 0;
    u32 runner_bolted_ = 0, rewinds_ = 0;
};

// ---- idle_mover_drift: 15 s of idling, two riders on cycling movers (numerical drift), dummies ----

std::vector<u8> drift_map() {
    MapBuilder b("replay: idle and mover drift");
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 512));
    // The lift: a toggle door that moves up 128, top at z = 16 when down.
    const u32 lift = b.model_box(Vec3(-300, -64, -128), Vec3(-172, 64, 16));
    // The plat, drawn raised, starts lowered by 96: its top stands 8 u above the floor.
    const u32 plat = b.model_box(Vec3(100, -64, 88), Vec3(228, 64, 104));
    b.spawn(Vec3(-236, 0, 56), 0.0f);
    b.spawn(Vec3(164, 0, 48), 90.0f);
    b.spawn(Vec3(0, 300, 40), 270.0f);
    b.entity("func_door", lift, "angle -1; speed 64; lip 16; wait -1; spawnflags 32; targetname lift");
    b.entity("func_plat", plat, "height 96; speed 100; wait 1");
    b.entity("info_target_dummy", "origin 300 -300 40; angle 90");
    b.entity("info_target_dummy", "origin -300 300 40; angle 0; spawnflags 1");
    return b.build("replay_drift");
}

class DriftDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        for (const char* name : {"lift_rider", "plat_rider", "idler"}) add(w, name);
        lift_start_ = origin_of(w, 0);
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t % 192 == 32) w.console_fire("lift");
        send(w, 0, cmd(0.0f));
        // The plat rider steps off and back on every 4 s, so the plat keeps cycling.
        const u32 phase = t % 256;
        const Vec3 me = origin_of(w, 1);
        if (t >= 128 && phase >= 128 && phase < 176) {
            send(w, 1, go_and_stand(me, Vec3(300, 0, 0), 8.0f));
        } else if (t >= 128 && phase >= 224) {
            send(w, 1, go_and_stand(me, Vec3(164, 0, 0), 8.0f));
        } else {
            send(w, 1, cmd(90.0f));
        }
        send(w, 2, cmd(270.0f));
    }
    void observe(const GameWorld& w) override {
        const Vec3 lift = origin_of(w, 0), idle = origin_of(w, 2);
        if (w.tick() == 1) lift_low_ = lift.z;
        if (w.tick() == 64) idle_start_ = idle;
        lift_low_ = grim::min(lift_low_, lift.z);
        lift_high_ = grim::max(lift_high_, lift.z);
        plat_high_ = grim::max(plat_high_, origin_of(w, 1).z);
        lift_moved_sideways_ |= lift.x != lift_start_.x || lift.y != lift_start_.y;
        idle_moved_ |= w.tick() >= 64 && (idle != idle_start_ || (w.tick() > 64 && w.player(2)->pm.velocity != Vec3()));
        mover_starts_ += w.events().count_of(GameEventType::MoverStart);
    }
    void check_coverage() const override {
        CHECK(lift_high_ - lift_low_ > 120.0f);
        CHECK(plat_high_ > 8.0f + 36.0f + 90.0f);
        CHECK(mover_starts_ >= 9);
        CHECK_FALSE(lift_moved_sideways_);  // exactly
        CHECK_FALSE(idle_moved_);
    }

private:
    Vec3 lift_start_, idle_start_;
    f32 lift_low_ = 0.0f, lift_high_ = 0.0f, plat_high_ = 0.0f;
    u32 mover_starts_ = 0;
    bool lift_moved_sideways_ = false, idle_moved_ = false;
};

// ---- Sunder: the seed dropped and picked up; the plant and the eruption; the Seal with its checkpoint; halftime and overtime ----

std::unique_ptr<ItemTable> parse_items(std::string_view gdf) {
    auto t = std::make_unique<ItemTable>();
    REQUIRE(t->load_gdf(gdf, "replay items").ok());
    return t;
}

// The built-in items plus the seed and a ward. The tables live as long as the process: the worlds borrow them.
const ItemTable& sunder_items() {
    static const std::unique_ptr<ItemTable> table = parse_items(R"GDF(
item dagger { display_name "Dagger" slot melee side both move_speed 250 droppable false }
item hex_wand { display_name "Hex Wand" slot secondary side covenant move_speed 240 }
item warden_wand { display_name "Warden Wand" slot secondary side wardens move_speed 240 }
item fireball_staff { display_name "Fireball Staff" slot primary side both move_speed 215 }
item stormcaller_staff { display_name "Stormcaller Staff" slot primary side covenant move_speed 221 }
item ward { display_name "Ward" slot equipment side both cost 650 ward_points 100 }
item rift_seed { display_name "Rift Seed" slot objective side covenant move_speed 250 droppable true }
)GDF");
    return *table;
}

// Covenant spawns and buy zone at -x, Wardens at +x, Nexus A (300 x 300) in the middle.
std::vector<u8> sunder_map() {
    constexpr u32 kBuyZone = grim::gbsp::kContentsBuyZone;
    MapBuilder b("replay: sunder");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    b.entity("func_buyzone", b.model_box(Vec3(-1024, -512, 0), Vec3(-200, 512, 128), kBuyZone), "team 1");
    b.entity("func_buyzone", b.model_box(Vec3(200, -512, 0), Vec3(1024, 512, 128), kBuyZone), "team 2");
    b.entity("func_nexus", b.model_box(Vec3(-150, -150, 0), Vec3(150, 150, 128), grim::gbsp::kContentsNexus), "site A");
    b.spawn(Vec3(-300, 0, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(-300, 160, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(600, 0, 40), 180.0f, "info_player_warden");
    b.spawn(Vec3(600, 160, 40), 180.0f, "info_player_warden");
    return b.build("replay_sunder");
}

GameWorldConfig sunder_config() {
    GameWorldConfig cfg;
    cfg.items = &sunder_items();
    cfg.rules.mode = static_cast<u32>(GameMode::Sunder);
    cfg.rules.respawn_time = -1.0f;
    cfg.rules.sunder.countdown_time = 0.25f;
    cfg.rules.sunder.freeze_time = 0.5f;
    cfg.rules.sunder.round_end_delay = 1.0f;
    return cfg;
}
GameWorldConfig plant_config() {
    GameWorldConfig cfg = sunder_config();
    cfg.rules.sunder.rift_timer = 5.0f;
    cfg.rules.sunder.rift_radius = 600.0f;
    return cfg;
}
GameWorldConfig seal_config() {
    GameWorldConfig cfg = sunder_config();
    cfg.rules.sunder.rift_timer = 12.0f;
    cfg.rules.sunder.seal_time = 6.0f;  // 384 units, the checkpoint at 192
    return cfg;
}
GameWorldConfig flow_config() {
    GameWorldConfig cfg = sunder_config();
    SunderRules& r = cfg.rules.sunder;
    r.freeze_time = r.round_end_delay = r.halftime_duration = r.overtime_intro = 0.25f;
    r.match_end_duration = 0.5f;
    r.max_rounds = r.overtime_max_rounds = 2;  // a side swap after every round, 2 wins
    return cfg;
}

class SunderDriver : public Driver {
protected:
    // Slot 0, the carrier: takes the seed in hand, runs onto the Nexus, holds use until it is planted, then runs off.
    void send_planter(GameWorld& w, Vec3 nexus = Vec3(), Vec3 afterwards = Vec3(-900, 0, 0)) {
        const PlayerComponent& p = *w.player(0);
        const MatchPhase phase = w.sunder().phase;
        UserCmd c = cmd(0.0f);
        if (p.alive && (phase == MatchPhase::RiftPlanted || phase == MatchPhase::RoundEnd)) {
            c = run_to(p.pm.origin, afterwards);
        } else if (p.alive && phase == MatchPhase::Live && !selected_) {
            c.item_select = item_select_for_slot(ItemSlot::Objective);
            selected_ = true;
        } else if (p.alive && phase == MatchPhase::Live) {
            if (flat_distance(p.pm.origin, nexus) > 24.0f) c = run_to(p.pm.origin, nexus);
            else c.buttons = kButtonUse;
        }
        send(w, 0, c);
    }

    bool selected_ = false;  // took the seed in hand
};

// A purchase sold back; the carrier drops the seed, a teammate runs over it and plants it.
class SunderDropDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "carrier", kTeamCovenant);
        add(w, "mate", kTeamCovenant);
        add(w, "keeper", kTeamWardens);
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        const u16 ward = static_cast<u16>(item_id(w, "ward") + 1);
        if (t == 20) w.player_action(2, PlayerAction::Buy, ward);
        if (t == 28) w.player_action(2, PlayerAction::Sell, ward);
        if (t == 64) w.player_action(0, PlayerAction::Drop, 0);
        UserCmd carrier = cmd(t < 72 ? 0.0f : 180.0f, 0.0f, t >= 72 && t < 100 ? 127 : 0);
        if (t == 56) carrier.item_select = item_select_for_slot(ItemSlot::Objective);
        send(w, 0, carrier);
        // The mate waits where the carrier stood, then walks toward the Nexus over the seed (a drop throws it forward).
        const Vec3 me = origin_of(w, 1);
        UserCmd mate = cmd(0.0f);
        if (t >= 80) mate = go_and_stand(me, Vec3(-300, 0, 0), 4.0f);
        if (t >= 208) {
            mate = go_and_stand(me, Vec3(), 24.0f);
            mate.buttons = kButtonUse;
        }
        if (t == 264) mate.item_select = item_select_for_slot(ItemSlot::Objective);
        send(w, 1, mate);
        send(w, 2, cmd(0.0f));
    }
    void observe(const GameWorld& w) override {
        bought_ += count_mode(w, ModeEventKind::Bought);
        sold_ += count_mode(w, ModeEventKind::Sold);
        dropped_ += count_mode(w, ModeEventKind::SeedDropped);
        taken_ += count_mode(w, ModeEventKind::SeedTaken);
        planted_ += count_mode(w, ModeEventKind::Planted);
        keeper_alive_ = w.player(2)->alive;
    }
    void check_coverage() const override {
        CHECK(bought_ == 1);
        CHECK(sold_ == 1);
        CHECK(dropped_ == 1);
        CHECK(taken_ >= 1);
        CHECK(planted_ == 1);
        CHECK(keeper_alive_);
    }

private:
    u32 bought_ = 0, sold_ = 0, dropped_ = 0, taken_ = 0, planted_ = 0;
    bool keeper_alive_ = false;
};

class SunderPlantDriver final : public SunderDriver {
public:
    void start(GameWorld& w) override {
        add(w, "planter", kTeamCovenant);
        add(w, "keeper", kTeamWardens);
        add(w, "bystander", kTeamWardens, true);
    }
    void inputs(GameWorld& w) override {
        const MatchPhase phase = w.sunder().phase;
        if (phase == MatchPhase::FreezeTime && !bought_) {
            bought_ = true;
            w.player_action(1, PlayerAction::Buy, static_cast<u16>(item_id(w, "ward") + 1));
        }
        if (phase == MatchPhase::FreezeTime) selected_ = false;  // a new round
        send_planter(w);
        // The keeper backs off to the far wall; the bystander waits next to the Nexus.
        const bool live = phase == MatchPhase::Live || phase == MatchPhase::RiftPlanted;
        const auto wait_at = [&](u32 slot, Vec3 at) {
            const Vec3 me = origin_of(w, slot);
            send(w, slot, live && flat_distance(me, at) > 32.0f ? run_to(me, at) : cmd(180.0f));
        };
        wait_at(1, Vec3(950, -300, 0));
        wait_at(2, Vec3(200, 200, 0));
    }
    void observe(const GameWorld& w) override {
        bought_ok_ += count_mode(w, ModeEventKind::Bought);
        planted_ += count_mode(w, ModeEventKind::Planted);
        erupted_ += count_mode(w, ModeEventKind::Erupted);
        rounds_ += count_mode(w, ModeEventKind::RoundStart);
        eruption_win_ |= round_ended(w, RoundEndReason::Eruption, kTeamCovenant);
        if (w.sunder().phase != MatchPhase::RoundEnd) return;
        keeper_alive_ = w.player(1)->alive;
        bystander_alive_ = w.player(2)->alive;
    }
    void check_coverage() const override {
        CHECK(bought_ok_ == 1);
        CHECK(planted_ == 1);
        CHECK(erupted_ == 1);
        CHECK(eruption_win_);
        CHECK_FALSE(bystander_alive_);  // near the Rift
        CHECK(keeper_alive_);           // beyond its radius
        CHECK(rounds_ >= 2);
    }

private:
    bool bought_ = false, eruption_win_ = false, keeper_alive_ = false, bystander_alive_ = true;
    u32 bought_ok_ = 0, planted_ = 0, erupted_ = 0, rounds_ = 0;
};

class SunderSealDriver final : public SunderDriver {
public:
    void start(GameWorld& w) override {
        add(w, "planter", kTeamCovenant);
        add(w, "sealer", kTeamWardens);
    }
    void inputs(GameWorld& w) override {
        send_planter(w);
        // The sealer waits beside the Nexus, then Seals: 250 ticks, a release (the checkpoint keeps 192 of the 384
        // units), then again to the end.
        const SunderState& s = w.sunder();
        const Vec3 wait(70, 0, 0), me = origin_of(w, 1);
        UserCmd c = cmd(180.0f, 40.0f);
        if (s.phase == MatchPhase::Live && flat_distance(me, wait) > 16.0f) c = run_to(me, wait);
        if (s.phase == MatchPhase::RiftPlanted) {
            if (!planted_tick_) planted_tick_ = w.tick();
            const bool hold = !release_tick_ || w.tick() >= release_tick_ + 4;
            if (hold && w.tick() >= planted_tick_ + 8) c.buttons = kButtonUse;
            if (s.sealer == 2) ++sealing_ticks_;  // slot 1 + 1
            if (!release_tick_ && sealing_ticks_ >= 250) {
                release_tick_ = w.tick();
                c.buttons = 0;
            }
        }
        send(w, 1, c);
    }
    void observe(const GameWorld& w) override {
        planted_ += count_mode(w, ModeEventKind::Planted);
        seal_starts_ += count_mode(w, ModeEventKind::SealStart);
        sealed_ += count_mode(w, ModeEventKind::Sealed);
        if (count_mode(w, ModeEventKind::SealCancel)) checkpoint_ = w.sunder().seal_progress;
        seal_win_ |= round_ended(w, RoundEndReason::Seal, kTeamWardens);
    }
    void check_coverage() const override {
        CHECK(planted_ == 1);
        CHECK(checkpoint_ == 192);
        CHECK(seal_starts_ == 2);
        CHECK(sealed_ == 1);
        CHECK(seal_win_);
    }

private:
    u32 planted_tick_ = 0, release_tick_ = 0, sealing_ticks_ = 0;
    u32 planted_ = 0, seal_starts_ = 0, checkpoint_ = 0, sealed_ = 0;
    bool seal_win_ = false;
};

class SunderFlowDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "ash", kTeamWardens);
        add(w, "birch", kTeamWardens);
    }
    void inputs(GameWorld& w) override {
        if (w.tick() == 0) REQUIRE(w.player_action(0, PlayerAction::JoinTeam, kTeamCovenant));
        // Round 1 to birch, every later one to ash: 1-1 after regulation, then ash wins both overtime rounds.
        const SunderState& s = w.sunder();
        if (s.phase == MatchPhase::Live && w.tick() >= s.buy_end_tick - sunder_ticks(20.0f) + 8u &&
            w.player(0)->alive && w.player(1)->alive) {
            w.kill_player(s.round_number == 1 ? 0u : 1u);
        }
        send(w, 0, cmd(0.0f));
        send(w, 1, cmd(180.0f));
    }
    void observe(const GameWorld& w) override {
        const PlayerComponent& ash = *w.player(0);
        halftimes_ += count_mode(w, ModeEventKind::Halftime);
        overtimes_ += count_mode(w, ModeEventKind::OvertimeStart);
        match_starts_ += count_mode(w, ModeEventKind::MatchStart);
        for (const GameEvent& e : w.events()) {
            if (e.type != GameEventType::Mode || e.flags != static_cast<u8>(ModeEventKind::MatchEnd)) continue;
            ++match_ends_;
            ash_won_ = e.id == ash.team;
        }
        swapped_ |= ash.team == kTeamWardens;
        if (w.sunder().phase == MatchPhase::FreezeTime && w.sunder().overtime_index == 1) overtime_money_ = ash.gold;
    }
    void check_coverage() const override {
        CHECK(halftimes_ >= 2);  // regulation and overtime
        CHECK(swapped_);
        CHECK(overtimes_ >= 1);
        CHECK(overtime_money_ == 10000);
        CHECK(match_ends_ == 1);
        CHECK(ash_won_);
        CHECK(match_starts_ == 2);
    }

private:
    u32 halftimes_ = 0, overtimes_ = 0, match_starts_ = 0, match_ends_ = 0, overtime_money_ = 0;
    bool swapped_ = false, ash_won_ = false;
};

// ---- arsenal: every held item of items.gdf, given with the cheat `give` and cast at dummies: hitscan, projectiles,
//      cones, zoom, melee, channels, chains, an aura, ricochets off the floor, the alternates and a field ----

std::string_view content_items_text() {
    static const std::string text = grim_test::read_source_text("content/defs/items.gdf");
    return text;
}
GameWorldConfig content_config() {
    static const std::unique_ptr<ItemTable> table = parse_items(content_items_text());
    GameWorldConfig cfg;
    cfg.items = table.get();
    cfg.rules.cheats = 1;
    return cfg;
}

std::vector<u8> arsenal_map() {
    MapBuilder b("replay: arsenal");
    b.room(Vec3(-768, -512, 0), Vec3(768, 512, 384));
    b.spawn(Vec3(-400, 0, 40), 0.0f);   // the caster (inside the Gale Staff's 450 u cone)
    b.spawn(Vec3(-36, 300, 40), 0.0f);  // the blade, at melee reach of dummy 1
    b.entity_at("info_target_dummy", Vec3(0, 0, 40), 180.0f, "ward 1; respawn 0.5");
    b.entity_at("info_target_dummy", Vec3(0, 300, 40), 180.0f, "ward 0; respawn 0.5");
    b.entity_at("info_target_dummy", Vec3(0, -150, 40), 180.0f, "ward 0; respawn 0.5");  // for a chain or an aura
    return b.build("replay_arsenal");
}

class ArsenalDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "caster");
        add(w, "blade");
        for (u32 i = 0; i < w.items().count(); ++i) {
            const ItemSlot s = w.items().at(i).slot;
            if (s == ItemSlot::Melee) melee_.push_back(static_cast<u16>(i));
            if (s == ItemSlot::Primary || s == ItemSlot::Secondary) ranged_.push_back(static_cast<u16>(i));
        }
    }
    void inputs(GameWorld& w) override {
        send(w, 0, item_cmd(w, 0, ranged_, Vec3(0, 0, 54), w.tick()));
        send(w, 1, item_cmd(w, 1, melee_, Vec3(0, 300, 54), w.tick()));
    }
    void observe(const GameWorld& w) override {
        for (const GameEvent& e : w.events()) {
            channels_ += e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kSpellEvChannelStart;
            if (e.type != GameEventType::DamageTaken || e.id == 0 || e.id > 64) continue;
            hit_items_ |= u64{1} << (e.id - 1u);
            if (w.entities().at(e.entity.index()).origin.y < -100.0f) second_target_ |= u64{1} << (e.id - 1u);
        }
        field_ |= sv_spell_world(w)->fields[0].entity.valid();
        each(w, w.projectiles(), [&](u32, const ProjectileComponent& p) {
            ricochet_ |= !(p.flags & kProjectileThrown) && p.user[kProjectileBounces] > 0;
        });
    }
    void check_coverage() const override {
        CHECK(ranged_.size() >= 14);
        CHECK(melee_.size() == 2);
        for (const std::vector<u16>* list : {&ranged_, &melee_}) {
            for (const u16 item : *list)
                CHECK_MESSAGE(((hit_items_ >> item) & 1u) != 0, "item " << item << " hit nothing");
        }
        CHECK(channels_ >= 2);  // the stream and the beam
        CHECK(std::popcount(second_target_) >= 3);
        CHECK(ricochet_);
        CHECK(field_);
    }

private:
    // Item k of `list` in the k-th 60 ticks: give it, wait for the deploy, then cast at `aim` (taps; a draw is held and
    // released; a channel is held), at the end the alternate.
    static UserCmd item_cmd(GameWorld& w, u32 slot, const std::vector<u16>& list, Vec3 aim, u32 t) {
        constexpr u32 kStart = 16, kSlot = 60;
        if (t < kStart) return cmd(0.0f);
        const u32 k = (t - kStart) / kSlot, phase = (t - kStart) % kSlot;
        if (k >= list.size()) return cmd(0.0f);
        if (phase == 0) give(w, slot, list[k]);
        const Vec3 eye = eye_of(w, slot);
        UserCmd c = aim_cmd(eye, aim);
        if (phase < 33) return c;
        const ItemSpellDef& def = *sv_spell_world(w)->spells.item(list[k]);
        const bool zoom = def.cast[1].zoom.count > 0;
        if (zoom && phase < 35) {
            if (phase == 33) c.buttons = kButtonAlt;  // zoom in first (the Void Lance is accurate zoomed)
            return c;
        }
        const bool alt = !zoom && def.cast[1].defined && phase >= kSlot - 14;
        const CastDef& cd = def.cast[alt ? 1 : 0];
        if (cd.bounces) {
            const Vec3 half_way = (eye + aim) * 0.5f;
            c = aim_cmd(eye, Vec3(half_way.x, half_way.y, 0.0f));  // off the floor
        }
        const bool draw = def.cast[0].draw.time > 0.0f;
        const bool channel = cd.channel && phase < kSlot - 16;
        if (draw ? phase < kSlot - 2 : (channel || (phase % 6) < 3)) c.buttons = alt ? kButtonAlt : kButtonCast;
        c.fire_fraction = static_cast<u8>((t * 53u) & 0xFF);
        return c;
    }

    std::vector<u16> ranged_, melee_;
    u64 hit_items_ = 0, second_target_ = 0;  // bit: item id
    u32 channels_ = 0;
    bool ricochet_ = false, field_ = false;
};

// ---- utility_throws: Dragonfire on a player, fog over the fire (it goes out), Thunder parting the fog, a Sunburst in
//      front of a watching player ----

// A throw aimed with the bots' solver, held and let go.
class SolvedThrow {
public:
    // The thrower's (slot 0) command at `phase` ticks after the aim.
    UserCmd at(GameWorld& w, i32 phase, u16 item, Vec3 target, f32 tolerance) {
        if (phase == 0) {
            SpellWorld& sw = *sv_spell_world(w);
            const CastDef& cast = sw.spells.item(item)->cast[0];
            sw.trace.use_live();
            solved_ = bot_aim_throw(sw.trace, cast, projectile_gravity(cast, w.move_vars().gravity), eye_of(w, 0),
                                    target, tolerance, 200.0f, w.tick(), w.player_handle(0).index(), &aim_);
        }
        UserCmd c = cmd(aim_.yaw, aim_.pitch);
        if (solved_ && phase > 0 && phase <= 4) {
            if (aim_.strength != ThrowStrength::Short) c.buttons |= kButtonCast;
            if (aim_.strength != ThrowStrength::Long) c.buttons |= kButtonAlt;
        }
        return c;
    }

private:
    ThrowAim aim_;
    bool solved_ = false;
};

std::vector<u8> utility_map() {
    MapBuilder b("replay: utilities");
    b.room(Vec3(-768, -512, 0), Vec3(768, 512, 512));
    b.spawn(Vec3(-500, 0, 40), 0.0f);      // the thrower
    b.spawn(Vec3(450, 300, 40), 180.0f);   // the watcher (the Sunburst)
    b.spawn(Vec3(250, -200, 40), 180.0f);  // the victim (fire, Thunder)
    return b.build("replay_utility");
}

class UtilityDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        for (const char* name : {"thrower", "watcher", "victim"}) add(w, name);
    }
    void inputs(GameWorld& w) override {
        send(w, 0, throw_cmd(w, w.tick()));
        send(w, 1, cmd(yaw_to(eye_of(w, 1), eye_of(w, 0))));
        send(w, 2, cmd(180.0f));
    }
    void observe(const GameWorld& w) override {
        for (const GameEvent& e : w.events()) {
            const u32 kind = e.type == GameEventType::Spell ? e.flags & kSpellEvKindMask : 0u;
            for (u32 k = 0; k < 4; ++k) {
                if (kind == kSpellEvProjectile && e.id2 == item_id(w, kThrows[k].item) + 1u) thrown_ |= 1u << k;
            }
            blinded_ |= kind == kSpellEvStatus && e.id == kStatusBlind && e.entity == w.player_handle(1);
            burned_ |= e.type == GameEventType::DamageTaken && e.entity == w.player_handle(2) &&
                       e.id == item_id(w, kThrows[0].item) + 1u;
        }
        const FieldState* fire = nullptr;
        for (const FieldState& f : sv_spell_world(w)->fields) {
            if (!f.entity.valid()) continue;
            if (f.tag & kFieldTagFire) fire = &f;
            parted_ |= f.blocks_vision && f.parted_until > w.tick();
        }
        extinguished_ |= !fire && w.tick() + 1 < fire_end_;
        fire_end_ = fire ? fire->end_tick : 0;
    }
    void check_coverage() const override {
        CHECK(thrown_ == 0xF);
        CHECK(burned_);
        CHECK(extinguished_);
        CHECK(parted_);
        CHECK(blinded_);
    }

private:
    struct Throw {
        const char* item;
        Vec3 target;
        f32 tolerance;
    };
    static constexpr Throw kThrows[4] = {
        {"dragonfire_flask", Vec3(250, -200, 0), 80.0f},  // on the victim
        {"fog_scroll", Vec3(250, -120, 0), 80.0f},        // over the fire
        {"thunder_rune", Vec3(250, 120, 0), 80.0f},       // next to the fog
        {"sunburst_rune", Vec3(-50, 150, 64), 150.0f},    // in front of the watcher
    };
    // Utility k in the k-th 104 ticks: give it, select it, aim at tick 40, hold, release.
    UserCmd throw_cmd(GameWorld& w, u32 t) {
        constexpr u32 kStart = 16, kSlot = 104, kAim = 40;
        if (t < kStart) return cmd(0.0f);
        const u32 k = (t - kStart) / kSlot, phase = (t - kStart) % kSlot;
        if (k >= 4) return cmd(0.0f);
        const u16 item = item_id(w, kThrows[k].item);
        if (phase == 0) give(w, 0, item);
        UserCmd c = throw_.at(w, static_cast<i32>(phase) - static_cast<i32>(kAim), item, kThrows[k].target,
                              kThrows[k].tolerance);
        if (phase == 1) c.item_select = select(w, 0, item);
        return c;
    }

    SolvedThrow throw_;
    u32 thrown_ = 0, fire_end_ = 0;
    bool burned_ = false, extinguished_ = false, parted_ = false, blinded_ = false;
};

// ---- signatures: a Wizard raises its Arcane Barrier in front of a running enemy: it blocks the runner and the shots
//      and breaks under them. A Warlock Marks the runner, kills it and gets the charge back. ----

GameWorldConfig signatures_config() {
    GameWorldConfig cfg = content_config();
    cfg.rules.archetypes = 1;
    cfg.rules.archetype_limit = 2;
    return cfg;
}

std::vector<u8> signatures_map() {
    MapBuilder b("replay: signatures");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    b.spawn(Vec3(-600, 0, 40), 0.0f);    // the Wizard
    b.spawn(Vec3(-600, 250, 40), 0.0f);  // the Warlock
    b.spawn(Vec3(400, 0, 40), 180.0f);   // the runner
    return b.build("replay_signatures");
}

class SignaturesDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "wizard", kTeamCovenant);
        add(w, "warlock", kTeamCovenant);
        add(w, "runner", kTeamWardens);
        staff_ = item_id(w, "stormcaller_staff");
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t == 1) {
            const char* const archetypes[] = {"wizard", "warlock"};
            for (u32 s = 0; s < 2; ++s) {
                w.player_action(s, PlayerAction::Archetype, static_cast<u16>(sv_archetype_find(archetypes[s]) + 1));
            }
            give(w, 0, staff_);
            give(w, 1, staff_);
        }
        send(w, 0, wizard_cmd(w, t));
        send(w, 1, warlock_cmd(w, t));
        // The runner runs at the Wizard (into the Barrier), then back to its spot.
        const Vec3 at = origin_of(w, 2), home(400, 0, 0);
        if (t >= kRunFrom && t < kRunBack) {
            send(w, 2, run_to(at, Vec3(-900, 0, 0)));
        } else {
            send(w, 2, t >= kRunBack && flat_distance(at, home) > 24.0f ? run_to(at, home) : cmd(180.0f));
        }
    }
    void observe(const GameWorld& w) override {
        const PlayerComponent& warlock = *w.player(1);
        const PlayerComponent& runner = *w.player(2);
        mark_spent_ |= warlock.signature_charges == 0 && warlock.archetype != 0;
        each(w, w.barriers(), [&](u32, const BarrierComponent& b) {
            raised_ = true;
            broken_ |= b.broken;
            damaged_ |= b.health < b.max_health;
            if (!b.broken && w.tick() < kRunBack) runner_got_past_ |= runner.pm.origin.x <= b.base.x;
        });
        if (runner.alive && status_active(runner.status_end_tick, kStatusMarked, w.tick())) {
            marked_ = true;
            mark_bit_ |=
                (mode_bit_marked_by(kTeamCovenant) & w.entities().at(w.player_handle(2).index()).mode_bits) != 0;
        }
        for (const GameEvent& e : w.events()) {
            if (e.entity != w.player_handle(2) || e.other != w.player_handle(1)) continue;
            marked_hits_ += e.type == GameEventType::DamageTaken && marked_ && e.fparam > 0.0f;
            killed_ |= e.type == GameEventType::Kill;
        }
        refunded_ |= killed_ && mark_spent_ && warlock.signature_charges == 1;
    }
    void check_coverage() const override {
        CHECK(raised_);
        CHECK_FALSE(runner_got_past_);
        CHECK(damaged_);
        CHECK(broken_);
        CHECK(marked_);
        CHECK(mark_bit_);
        CHECK(marked_hits_ > 0);
        CHECK(refunded_);
    }

private:
    static constexpr u32 kFireFrom = 220;  // both shoot at the Barrier: one staff's load does not break it
    static constexpr u32 kRunFrom = 60, kRunBack = 420;
    static constexpr Vec3 kBarrierAt{-250, 0, 0};  // the floor point the Barrier rises on

    UserCmd wizard_cmd(const GameWorld& w, u32 t) const {
        const Vec3 eye = eye_of(w, 0);
        if (t >= 24 && t < kFireFrom) return aim_cmd(eye, kBarrierAt, t < 30 ? kButtonSpell : 0);  // held, then let go
        UserCmd c = aim_cmd(eye, kBarrierAt + Vec3(0, 80, 48));
        if (t == 2) c.item_select = select(w, 0, staff_);
        if (t >= kFireFrom && t < kRunBack && !broken_) c.buttons = tap(w, 0);
        return c;
    }
    UserCmd warlock_cmd(const GameWorld& w, u32 t) const {
        const bool at_barrier = t < kRunBack;
        const Vec3 target = at_barrier ? kBarrierAt + Vec3(0, -80, 48) : eye_of(w, 2) - Vec3(0, 0, 16);
        UserCmd c = aim_cmd(eye_of(w, 1), target);
        if (t == 2) c.item_select = select(w, 1, staff_);
        if (t >= kFireFrom && at_barrier && !broken_) c.buttons = tap(w, 1);
        if (t == kRunBack) c.buttons = kButtonRecharge;
        if (t == 700) c.buttons = kButtonSpell;  // the Hex Mark at the standing runner
        if (t >= 730 && w.player(2)->alive && !killed_) c.buttons = tap(w, 1);
        return c;
    }

    u16 staff_ = 0;
    bool raised_ = false, damaged_ = false, broken_ = false, runner_got_past_ = false;
    bool marked_ = false, mark_bit_ = false, mark_spent_ = false, killed_ = false, refunded_ = false;
    u32 marked_hits_ = 0;
};

// ---- minions: a thrown Grave Bell raises two Skeletons; they rise, advance, engage a Warden and swing; the Warden
//      kills one with a headshot and the other with body hits ----

std::vector<u8> minions_map() {
    MapBuilder b("replay: minions");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    b.spawn(Vec3(-800, 0, 40), 0.0f);   // the thrower
    b.spawn(Vec3(450, 0, 40), 180.0f);  // the Warden
    return b.build("replay_minions");
}

class MinionsDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        add(w, "thrower", kTeamCovenant);
        add(w, "warden", kTeamWardens);
        bell_ = item_id(w, "grave_bell");
        staff_ = item_id(w, "stormcaller_staff");
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t == 1) {
            give(w, 0, bell_);
            give(w, 1, staff_);
        }
        UserCmd c = throw_.at(w, static_cast<i32>(t) - 30, bell_, kBellTarget, 120.0f);
        if (t == 2) c.item_select = select(w, 0, bell_);
        send(w, 0, c);
        send(w, 1, warden_cmd(w, t));
    }
    void observe(const GameWorld& w) override {
        u32 alive = 0;
        each(w, w.minions(), [&](u32, const MinionComponent& m) {
            alive += m.dead ? 0u : 1u;
            advanced_ |= m.state == MinionState::Advance;
            swung_ |= m.state == MinionState::Engage && m.swing_tick != 0;
            farthest_ = grim::max(farthest_, m.pm.origin.x - kBellTarget.x);
        });
        max_alive_ = grim::max(max_alive_, alive);
        gone_ |= max_alive_ == 2 && w.minions().size() == 0;
        for (const GameEvent& e : w.events()) {
            if (e.type != GameEventType::DamageTaken) continue;
            // A swing is credited to the Skeletons' owner.
            hit_warden_ |= e.entity == w.player_handle(1) && e.other == w.player_handle(0) && e.fparam > 0.0f;
            if (w.player_slot(e.other) != 1 || !((e.iparam >> 8) & kDmgEvKilled)) continue;
            ++(e.fparam >= 59.0f ? one_shot_ : worn_);  // a headshot takes all of the 60 health at once
        }
    }
    void check_coverage() const override {
        CHECK(max_alive_ == 2);
        CHECK(advanced_);
        CHECK(farthest_ > 300.0f);
        CHECK(swung_);
        CHECK(hit_warden_);
        CHECK(one_shot_ >= 1);
        CHECK(worn_ >= 1);
        CHECK(gone_);  // the corpses too
    }

private:
    static constexpr Vec3 kBellTarget{-350, 0, 0};

    // Lets them come and swing, then shoots the nearest one: the first in the head, the next in the chest.
    UserCmd warden_cmd(const GameWorld& w, u32 t) const {
        const Vec3 eye = eye_of(w, 1);
        UserCmd c = cmd(180.0f);
        if (t == 2) c.item_select = select(w, 1, staff_);
        if (t < 480) return c;
        f32 best = 1.0e9f;
        each(w, w.minions(), [&](u32, const MinionComponent& m) {
            const f32 d = flat_distance(m.pm.origin, eye);
            if (m.dead || m.state == MinionState::Rise || d >= best) return;
            best = d;
            c = aim_cmd(eye, m.pm.origin + Vec3(0, 0, one_shot_ == 0 ? pmove_hull_eye_offset(m.pm) : 14.0f), tap(w, 1));
        });
        return c;
    }

    SolvedThrow throw_;
    u16 bell_ = 0, staff_ = 0;
    u32 max_alive_ = 0, one_shot_ = 0, worn_ = 0;
    bool advanced_ = false, swung_ = false, hit_warden_ = false, gone_ = false;
    f32 farthest_ = 0.0f;
};

// ---- bots: the Sunder bots plant, Seal, retake and save, with the director thinking every tick like sv_frame ----

const Vec3 kBotsNexusA(0, 300, 0);

// Two sites with a crate between them (the bots need both) and a navmesh.
std::vector<u8> bots_map() {
    namespace gb = grim::gbsp;
    MapBuilder b("replay: bots");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    b.entity("func_buyzone", b.model_box(Vec3(-1024, -512, 0), Vec3(-300, 512, 128), gb::kContentsBuyZone), "team 1");
    b.entity("func_buyzone", b.model_box(Vec3(300, -512, 0), Vec3(1024, 512, 128), gb::kContentsBuyZone), "team 2");
    b.entity("func_nexus", b.model_box(Vec3(-128, 172, 0), Vec3(128, 428, 128), gb::kContentsNexus), "site A");
    b.entity("func_nexus", b.model_box(Vec3(-128, -428, 0), Vec3(128, -172, 128), gb::kContentsNexus), "site B");
    b.world_box(Vec3(-64, -64, 0), Vec3(64, 64, 96));
    b.spawn(Vec3(-450, 0, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(-450, 160, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(600, 0, 40), 180.0f, "info_player_warden");
    b.spawn(Vec3(600, 160, 40), 180.0f, "info_player_warden");
    return btest::with_navmesh(b.build("replay_bots"));
}

template <u32 RiftTimer, u32 SealTime, u32 RiftRadius>
GameWorldConfig bots_config() {
    GameWorldConfig cfg = sunder_config();
    cfg.rules.cheats = 1;  // god for the scripted humans until the plant
    SunderRules& r = cfg.rules.sunder;
    r.rift_timer = static_cast<f32>(RiftTimer);
    r.seal_time = r.seal_time_sigil = static_cast<f32>(SealTime);
    r.rift_radius = static_cast<f32>(RiftRadius);
    return cfg;
}

class BotDriver : public SunderDriver {
public:
    void observe(const GameWorld& w) override {
        planted_ += count_mode(w, ModeEventKind::Planted);
        seal_starts_ += count_mode(w, ModeEventKind::SealStart);
        sealed_ += count_mode(w, ModeEventKind::Sealed);
        seal_win_ |= round_ended(w, RoundEndReason::Seal, kTeamWardens);
        eruption_win_ |= round_ended(w, RoundEndReason::Eruption, kTeamCovenant);
        for (const GameEvent& e : w.events()) {
            bot_kills_ += e.type == GameEventType::Kill && is_bot(w.player_slot(e.other));
            bot_casts_ += e.type == GameEventType::Spell && is_bot(w.player_slot(e.entity));
        }
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (is_bot(static_cast<i32>(slot))) goals_ |= 1u << static_cast<u32>(director_.bot(slot).goal());
        }
    }

protected:
    void start_bots(GameWorld& w) {
        defs_.load_builtin(w.items());
        director_.on_map_loaded(w, defs_);
    }
    // Hard: a Normal bot needs more than the 15 s of a scenario for two kills and the Seal.
    void add_bot(GameWorld& w, const char* name, u8 team) {
        const i32 slot = w.add_player(name, team, true);
        REQUIRE(slot >= 0);
        director_.add_bot(static_cast<u32>(slot), BotDifficulty::Hard,
                          u64{0x9E3779B97F4A7C15} * static_cast<u64>(slot + 1));
    }
    void bot_inputs(GameWorld& w) {
        director_.update(w);
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (!director_.has_bot(slot)) continue;
            const BotOutput out = director_.think(w, slot);
            if (out.action != PlayerAction::None) w.player_action(slot, out.action, out.action_arg);
            w.set_player_cmd(slot, out.cmd);
        }
    }
    bool is_bot(i32 slot) const { return slot >= 0 && director_.has_bot(static_cast<u32>(slot)); }
    bool had_goal(BotGoal goal) const { return ((goals_ >> static_cast<u32>(goal)) & 1u) != 0; }

    BotDefs defs_;
    BotDirector director_;
    u32 planted_ = 0, seal_starts_ = 0, sealed_ = 0, bot_kills_ = 0, bot_casts_ = 0;
    u32 goals_ = 0;  // bit: BotGoal
    bool seal_win_ = false, eruption_win_ = false;
};

// A Covenant bot alone carries the seed onto Nexus A and plants; the Rift erupts.
class BotPlantDriver final : public BotDriver {
public:
    void start(GameWorld& w) override {
        start_bots(w);
        add_bot(w, "carrier", kTeamCovenant);
    }
    void inputs(GameWorld& w) override { bot_inputs(w); }
    void check_coverage() const override {
        CHECK(had_goal(BotGoal::Plant));
        CHECK(planted_ == 1);
        CHECK(eruption_win_);
    }
};

enum class AfterPlant { Seal, Retake, Save };

// A scripted Covenant human, god until the plant, plants in front of one Warden bot, and then dies: the bot Seals, or
// saves when that is too late. Retake: two Warden bots must kill the planter and a guard themselves.
template <AfterPlant Case>
class BotPostPlantDriver final : public BotDriver {
public:
    void start(GameWorld& w) override {
        start_bots(w);
        add(w, "planter", kTeamCovenant);
        if (kRetake) add(w, "guard", kTeamCovenant);
        add_bot(w, "warden", kTeamWardens);
        if (kRetake) add_bot(w, "warden2", kTeamWardens);
    }
    void inputs(GameWorld& w) override {
        const MatchPhase phase = w.sunder().phase;
        const bool after_plant = phase == MatchPhase::RiftPlanted && !after_plant_;
        after_plant_ |= after_plant;
        for (u32 slot = 0; slot < (kRetake ? 2u : 1u); ++slot) {
            if (w.tick() == 0) w.set_player_cheats(slot, kEntGod);
            if (!after_plant) continue;
            if (kRetake) w.set_player_cheats(slot, 0);
            else w.kill_player(slot);
        }
        send_planter(w, kBotsNexusA, Vec3(-320, 440, 0));  // stays near the site
        if (kRetake) {
            const bool live = phase == MatchPhase::Live || phase == MatchPhase::RiftPlanted;
            const Vec3 post(-200, 380, 0), me = origin_of(w, 1);
            send(w, 1, live && flat_distance(me, post) > 24.0f ? run_to(me, post) : cmd(0.0f));
        }
        bot_inputs(w);
    }
    void observe(const GameWorld& w) override {
        BotDriver::observe(w);
        if (w.sunder().phase != MatchPhase::RoundEnd || round_over_) return;
        round_over_ = true;
        warden_alive_ = w.player(1)->alive;
    }
    void check_coverage() const override {
        CHECK(planted_ == 1);
        CHECK(bot_casts_ > 0);  // at a god-mode human
        if (kRetake) CHECK(bot_kills_ >= 2);
        if (Case == AfterPlant::Save) {
            CHECK(had_goal(BotGoal::Save));
            CHECK(seal_starts_ == 0);
            CHECK(eruption_win_);
            CHECK(warden_alive_);  // outside the blast
            return;
        }
        CHECK(had_goal(BotGoal::Seal));
        CHECK(sealed_ == 1);
        CHECK(seal_win_);
    }

private:
    static constexpr bool kRetake = Case == AfterPlant::Retake;
    bool after_plant_ = false, round_over_ = false, warden_alive_ = false;
};

constexpr Scenario kScenarios[] = {
    {"bhop_corridor", "replay_corridor", 960, corridor_map, make<BhopDriver>, default_config, nullptr},
    {"player_collisions", "replay_collisions", 640, collisions_map, make<CollisionsDriver>, default_config, nullptr},
    {"movers_triggers", "replay_movers", 960, movers_map, make<MoversDriver>, default_config, nullptr},
    {"spells", "replay_spells", 960, spells_map, make<SpellsDriver>, default_config, nullptr},
    {"idle_mover_drift", "replay_drift", 960, drift_map, make<DriftDriver>, default_config, nullptr},
    {"sunder_drop_pickup", "replay_sunder", 560, sunder_map, make<SunderDropDriver>, sunder_config, nullptr},
    {"sunder_plant_eruption", "replay_sunder", 760, sunder_map, make<SunderPlantDriver>, plant_config, nullptr},
    {"sunder_seal", "replay_sunder", 832, sunder_map, make<SunderSealDriver>, seal_config, nullptr},
    {"sunder_halftime_overtime", "replay_sunder", 320, sunder_map, make<SunderFlowDriver>, flow_config, nullptr},
    {"arsenal", "replay_arsenal", 880, arsenal_map, make<ArsenalDriver>, content_config, content_items_text},
    {"utility_throws", "replay_utility", 496, utility_map, make<UtilityDriver>, content_config, content_items_text},
    {"signatures", "replay_signatures", 960, signatures_map, make<SignaturesDriver>, signatures_config,
     content_items_text},
    {"minions", "replay_minions", 900, minions_map, make<MinionsDriver>, content_config, content_items_text},
    {"bots_plant", "replay_bots", 760, bots_map, make<BotPlantDriver>, bots_config<5, 4, 600>, nullptr},
    {"bots_seal", "replay_bots", 960, bots_map, make<BotPostPlantDriver<AfterPlant::Seal>>, bots_config<12, 3, 600>,
     nullptr},
    {"bots_retake", "replay_bots", 960, bots_map, make<BotPostPlantDriver<AfterPlant::Retake>>, bots_config<12, 2, 600>,
     nullptr},
    {"bots_save", "replay_bots", 800, bots_map, make<BotPostPlantDriver<AfterPlant::Save>>, bots_config<3, 6, 450>,
     nullptr},
};

}  // namespace

std::span<const Scenario> scenarios() { return kScenarios; }

const Scenario& find_scenario(std::string_view name) {
    for (const Scenario& s : kScenarios) {
        if (name == s.name) return s;
    }
    FAIL("no such scenario");
    return kScenarios[0];
}

}  // namespace rtest

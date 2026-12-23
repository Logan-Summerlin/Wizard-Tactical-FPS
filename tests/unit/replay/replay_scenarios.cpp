// The replay golden scenarios (replay_scenarios.h). Each map is built in
// memory; every input goes through the world's recorded input API.
#include "replay_scenarios.h"

#include "replay_script.h"

#include <cstdarg>
#include <cstdio>

#include "engine/bsp/bsp_map.h"
#include "engine/core/string_util.h"
#include "game/server/bot.h"
#include "game/server/bot_director.h"
#include "game/server/bot_utility.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"
#include "game/shared/effect_events.h"
#include "game/shared/route.h"
#include "game/shared/status.h"
#include "game/shared/sunder.h"
#include "tools/grimc/navmesh_bake.h"

namespace rtest {

namespace {

using game::GameEvent;
using game::GameEventType;
using game::GameWorld;
using game::PlayerComponent;
using game::UserCmd;
using K = MapBuilder;

// A scripted player: numbered commands, like a client.
struct Pad {
    i32 slot = -1;
    u32 number = 0;
    u8 interp = 0;
    void send(GameWorld& w, UserCmd c) {
        if (slot < 0 || !w.player(static_cast<u32>(slot))) return;
        c.command_number = ++number;
        c.tick = w.tick();
        c.interp_ticks = interp;
        w.set_player_cmd(static_cast<u32>(slot), c);
    }
};

const PlayerComponent* player(const GameWorld& w, i32 slot) {
    return slot >= 0 ? w.player(static_cast<u32>(slot)) : nullptr;
}

Vec3 origin_of(const GameWorld& w, i32 slot) {
    const PlayerComponent* p = player(w, slot);
    return p ? p->pm.origin : Vec3();
}

Vec3 eye_of(const GameWorld& w, i32 slot) {
    const PlayerComponent* p = player(w, slot);
    return p ? p->pm.origin + Vec3(0.0f, 0.0f, game::pmove_hull_eye_offset(p->pm)) : Vec3();
}

// The cast button for a script that casts as fast as its item allows: every item casts once per
// press and a press before the refire time is wasted, so it is a fresh press (even ticks only: the
// button is up on the odd ones) once the held item can cast again.
u16 tap(const GameWorld& w, i32 slot) {
    const PlayerComponent* p = player(w, slot);
    const bool ready = p && p->spell.next_cast_tick < (w.tick() + 1) * game::kSubTicks;
    return ready && (w.tick() % 2u) == 0 ? game::kButtonCast : 0;
}

// Run toward `to` (horizontal), optional extra buttons.
UserCmd run_to(Vec3 from, Vec3 to, u16 buttons = 0, grim::i8 fwd = 127) {
    return cmd(aim_yaw(from, to), 0.0f, fwd, 0, buttons);
}

f32 flat_distance(Vec3 a, Vec3 b) {
    const f32 dx = a.x - b.x, dy = a.y - b.y;
    return grim::det_sqrt(dx * dx + dy * dy);
}

std::string fmt(const char* f, ...) GRIM_PRINTF_FMT(1, 2);
std::string fmt(const char* f, ...) {
    char buf[160];
    va_list args;
    va_start(args, f);
    grim::str_formatv(buf, sizeof(buf), f, args);
    va_end(args);
    return buf;
}

// Origin of the n-th dummy (entity index order).
bool dummy_origin(const GameWorld& w, u32 n, Vec3* out) {
    u32 k = 0;
    for (u32 i = 0; i < w.entities().high_water(); ++i) {
        if (!w.dummies().get(i) || !w.entities().live(i)) continue;
        if (k++ == n) {
            *out = w.entities().at(i).origin;
            return true;
        }
    }
    return false;
}

// =====================================================================================================
// (a) bhop_corridor: a route bot bunny-hops a corridor with a step and a block; a wander bot roams.
// =====================================================================================================

std::vector<u8> corridor_map() {
    MapBuilder b("replay: bunny-hop corridor");
    b.room(Vec3(-256, -512, 0), Vec3(3072, 512, 256));
    b.world_box(Vec3(1200, -512, 0), Vec3(1232, 512, 16));   // a step across the corridor
    b.world_box(Vec3(1800, -512, 0), Vec3(1900, -100, 64));  // a block on the right
    b.spawn(Vec3(0, 0, 40), 0.0f);
    b.spawn(Vec3(0, 380, 40), 0.0f);
    return b.build("replay_corridor");
}

constexpr const char* kCorridorRoutes =
    "route out_and_back {\n"
    "  item dagger\n"
    "  point 300 0 0 64 run\n"
    "  point 2800 0 0\n"
    "  point 2800 300 0 64 run\n"
    "  point 200 300 0\n"
    "}\n";

class BhopDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(routes_.parse(kCorridorRoutes, "replay_corridor.route.gdf").ok());
        REQUIRE(runner_.set_route(*routes_.find("out_and_back")));
        wanderer_.set_wander(0x5EED0001u);
        REQUIRE(w.add_player("runner", game::kTeamNone, true) == 0);
        REQUIRE(w.add_player("wanderer", game::kTeamNone, true) == 1);
    }
    void inputs(GameWorld& w) override {
        w.set_player_cmd(0, runner_.think(w, 0));
        w.set_player_cmd(1, wanderer_.think(w, 1));
    }
    void observe(const GameWorld& w) override {
        const PlayerComponent* p = w.player(0);
        if (!p) return;
        const f32 speed = grim::det_sqrt(p->pm.velocity.x * p->pm.velocity.x + p->pm.velocity.y * p->pm.velocity.y);
        if (speed > max_speed_) max_speed_ = speed;
        if (p->pm.origin.x > 1232.0f) crossed_step_ = true;
        if (p->pm.landing_timer > 0.0f) landing_penalty_ = true;
        const PlayerComponent* q = w.player(1);
        if (q) wander_travel_ = grim::max(wander_travel_, flat_distance(q->pm.origin, Vec3(0, 380, 0)));
    }
    void coverage(std::vector<Coverage>& out) const override {
        const game::BotStats& s = runner_.stats();
        out.push_back({"route bot bunny-hops (>= 5 jumps)", s.jumps >= 5, fmt("%u jumps", s.jumps)});
        out.push_back({"air strafing gains speed beyond the dagger's 250 u/s", max_speed_ > 260.0f,
                       fmt("max %.1f u/s", max_speed_)});
        out.push_back({"bot reaches waypoints without skipping", s.waypoints_reached >= 2 && s.skipped_waypoints == 0,
                       fmt("%u reached, %u skipped", s.waypoints_reached, s.skipped_waypoints)});
        out.push_back({"crosses the step", crossed_step_, ""});
        out.push_back({"landing penalty (D-12) engages", landing_penalty_, ""});
        out.push_back({"wander bot roams", wander_travel_ > 100.0f, fmt("%.0f u from its spawn", wander_travel_)});
    }

private:
    game::RouteSet routes_;
    game::BotBrain runner_;
    game::BotBrain wanderer_;
    f32 max_speed_ = 0.0f;
    f32 wander_travel_ = 0.0f;
    bool crossed_step_ = false;
    bool landing_penalty_ = false;
};

// =====================================================================================================
// (b) player_collisions: players run into each other, slide, push, stand on a head; join, leave, kill.
// =====================================================================================================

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
        REQUIRE(w.add_player("alpha", game::kTeamNone, false) == 0);
        REQUIRE(w.add_player("bravo", game::kTeamNone, false) == 1);
        REQUIRE(w.add_player("charlie", game::kTeamNone, false) == 2);
        pads_[0].slot = 0;
        pads_[1].slot = 1;
        pads_[2].slot = 2;
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        // alpha: head-on into bravo, then strafes around him, turns north, hops, gets killed (console).
        if (t < 150) {
            pads_[0].send(w, cmd(0.0f, 0.0f, 127));
        } else if (t < 250) {
            pads_[0].send(w, cmd(0.0f, 0.0f, 127, 127));
        } else if (t < 400) {
            pads_[0].send(w, cmd(90.0f, 0.0f, 127, 0, (t % 48) < 2 ? game::kButtonJump : 0));
        } else {
            pads_[0].send(w, cmd(200.0f, 0.0f, 60, 0, game::kButtonDuck));
        }
        if (t == 420) w.kill_player(0);
        // bravo: head-on into alpha, strafes the other way, then crouches still (a step for delta).
        if (t < 150) {
            pads_[1].send(w, cmd(180.0f, 0.0f, 127));
        } else if (t < 250) {
            pads_[1].send(w, cmd(180.0f, 0.0f, 127, -127));
        } else {
            pads_[1].send(w, cmd(180.0f, 0.0f, 0, 0, game::kButtonDuck));
        }
        // charlie: idles, then walks into bravo and keeps pushing.
        if (t < 100) {
            pads_[2].send(w, cmd(90.0f));
        } else {
            pads_[2].send(w, run_to(origin_of(w, 2), origin_of(w, 1), 0, t < 500 ? 127 : 0));
        }
        // delta joins at tick 128, crouch-jumps onto bravo's head, stays, leaves at tick 520.
        if (t == 128) {
            pads_[3].slot = w.add_player("delta", game::kTeamNone, false);
            REQUIRE(pads_[3].slot == 3);
        }
        if (t == 520 && pads_[3].slot >= 0) {
            w.remove_player(static_cast<u32>(pads_[3].slot));
            pads_[3].slot = -1;
        }
        if (pads_[3].slot >= 0 && t > 128) {
            const PlayerComponent* d = player(w, 3);
            const Vec3 me = origin_of(w, 3), target = origin_of(w, 1);
            const f32 dist = flat_distance(me, target);
            if (d && d->pm.ground_model <= -2) {
                pads_[3].send(w, cmd(270.0f, 0.0f, 0, 0, game::kButtonDuck));  // ride the head
            } else if (t > 300 && dist < 80.0f) {
                pads_[3].send(w, run_to(me, target, game::kButtonJump | game::kButtonDuck, 40));
            } else {
                pads_[3].send(w, run_to(me, target, 0, t > 300 ? 127 : 0));
            }
        }
    }
    void observe(const GameWorld& w) override {
        for (u32 a = 0; a < 4; ++a) {
            const PlayerComponent* pa = w.player(a);
            if (!pa || !pa->alive) continue;
            if (pa->pm.ground_model <= -2) stood_on_player_ = true;
            for (u32 b = a + 1; b < 4; ++b) {
                const PlayerComponent* pb = w.player(b);
                if (!pb || !pb->alive) continue;
                const grim::Bounds ba(pa->pm.origin + game::pmove_hull_mins(pa->pm),
                                      pa->pm.origin + game::pmove_hull_maxs(pa->pm));
                const grim::Bounds bb(pb->pm.origin + game::pmove_hull_mins(pb->pm),
                                      pb->pm.origin + game::pmove_hull_maxs(pb->pm));
                const f32 gx = grim::max(ba.mins.x - bb.maxs.x, bb.mins.x - ba.maxs.x);
                const f32 gy = grim::max(ba.mins.y - bb.maxs.y, bb.mins.y - ba.maxs.y);
                const f32 gz = grim::max(ba.mins.z - bb.maxs.z, bb.mins.z - ba.maxs.z);
                const f32 gap = grim::max(gx, grim::max(gy, gz));
                if (gap < 0.5f) ++contact_ticks_;
            }
        }
        kills_ += w.events().count_of(GameEventType::Kill);
        spawns_ += w.events().count_of(GameEventType::Spawn);
        if (w.player(3)) joined_ = true;
        if (joined_ && !w.player(3)) left_ = true;
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back(
            {"players touch (hulls within 0.5 u)", contact_ticks_ > 30, fmt("%u contact ticks", contact_ticks_)});
        out.push_back({"a player stands on another player's head", stood_on_player_, ""});
        out.push_back({"a player joins and leaves mid-demo", joined_ && left_, ""});
        out.push_back(
            {"console kill and respawn", kills_ >= 1 && spawns_ >= 1, fmt("%u kills, %u spawns", kills_, spawns_)});
    }

private:
    Pad pads_[4];
    u32 contact_ticks_ = 0;
    bool stood_on_player_ = false;
    bool joined_ = false;
    bool left_ = false;
    u32 kills_ = 0;
    u32 spawns_ = 0;
};

// =====================================================================================================
// (c) movers_triggers: door (touch, crush, reverse), plat with a rider, push, teleport, hurt, lights.
// =====================================================================================================

struct MoversLayout {
    static constexpr f32 kLedgeX = 528.0f;
};

std::vector<u8> movers_map() {
    MapBuilder b("replay: movers and triggers");
    b.room(Vec3(-512, -512, 0), Vec3(1536, 512, 512));
    b.world_box(Vec3(MoversLayout::kLedgeX, -512, 0), Vec3(1536, 512, 136));  // upper floor east of the plat
    const u32 door = b.model_box(Vec3(192, -512, 0), Vec3(208, 512, 256));
    // The plat is drawn raised (top z = 136, level with the ledge) and starts lowered by 128: its top
    // then stands 8 u above the floor, so a player on it stands on the plat, not on the world.
    const u32 plat = b.model_box(Vec3(400, -64, 120), Vec3(MoversLayout::kLedgeX, 64, 136));
    const u32 push = b.model_box(Vec3(700, -160, 136), Vec3(764, 160, 208), grim::gbsp::kContentsTrigger);
    const u32 tele = b.model_box(Vec3(1100, -512, 136), Vec3(1164, 512, 400), grim::gbsp::kContentsTrigger);
    const u32 hurt = b.model_box(Vec3(-420, -420, 0), Vec3(-180, -180, 96), grim::gbsp::kContentsTrigger);
    b.spawn(Vec3(-200, 0, 40), 0.0f);
    b.spawn(Vec3(-100, 300, 40), 0.0f);
    // The door relies on the FGD default speed (100): a changed default changes this scenario.
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(door)) + K::kv("angle", "-1") +
             K::kv("lip", "8") + K::kv("wait", "2") + K::kv("dmg", "3"));
    b.entity(K::kv("classname", "func_plat") + K::kv("model", K::model(plat)) + K::kv("height", "128") +
             K::kv("speed", "128") + K::kv("wait", "2"));
    b.entity(K::kv("classname", "trigger_push") + K::kv("model", K::model(push)) + K::kv("angle", "-1") +
             K::kv("speed", "500"));
    b.entity(K::kv("classname", "trigger_teleport") + K::kv("model", K::model(tele)) + K::kv("target", "dest"));
    b.entity(K::kv("classname", "info_teleport_destination") + K::kv("origin", "-300 -300 40") + K::kv("angle", "90") +
             K::kv("targetname", "dest"));
    b.entity(K::kv("classname", "trigger_hurt") + K::kv("model", K::model(hurt)) + K::kv("dmg", "20"));
    b.entity(K::kv("classname", "light") + K::kv("origin", "0 0 300") + K::kv("targetname", "lamp"));
    return b.build("replay_movers");
}

class MoversDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("traveller", game::kTeamNone, false) == 0);
        REQUIRE(w.add_player("blocker", game::kTeamNone, false) == 1);
        pads_[0].slot = 0;
        pads_[1].slot = 1;
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t == 100 || t == 600) w.console_fire("lamp");
        if (t == 720) w.kill_player(1);
        // traveller: east through the door, onto the plat, up to the ledge, through the push, into the
        // teleporter; after the teleport waits in the hurt zone, then walks out north.
        const PlayerComponent* p = player(w, 0);
        if (p && p->forced_angles_seq != spawn_seq_ && t > 0 && !teleported_) {
            teleported_ = true;
            teleport_tick_ = t;
        }
        if (t == 0 && p) spawn_seq_ = p->forced_angles_seq;
        if (!teleported_) {
            pads_[0].send(w, cmd(0.0f, 0.0f, 127));
        } else if (t < teleport_tick_ + 96) {
            pads_[0].send(w, cmd(90.0f));
        } else {
            const Vec3 me = origin_of(w, 0);
            pads_[0].send(w,
                          run_to(me, Vec3(-300, 100, 0), 0, flat_distance(me, Vec3(-300, 100, 0)) > 24.0f ? 127 : 0));
        }
        // blocker: waits, walks into the open doorway and stands there while the door closes
        // (crushed, the door reverses), then walks back west.
        const Vec3 b = origin_of(w, 1);
        if (t < 300) {
            pads_[1].send(w, cmd(0.0f));
        } else if (t < 600) {
            const Vec3 doorway(200, 300, 0);
            pads_[1].send(w, run_to(b, doorway, 0, flat_distance(b, doorway) > 24.0f ? 127 : 0));
        } else {
            pads_[1].send(w, run_to(b, Vec3(-150, 300, 0), 0, flat_distance(b, Vec3(-150, 300, 0)) > 16.0f ? 127 : 0));
        }
    }
    void observe(const GameWorld& w) override {
        for (const GameEvent& e : w.events()) {
            switch (e.type) {
                case GameEventType::MoverStart: ++mover_starts_; break;
                case GameEventType::Teleport: ++teleports_; break;
                case GameEventType::LightStyle: ++light_events_; break;
                case GameEventType::Kill: ++kills_; break;
                case GameEventType::DamageTaken:
                    if (e.entity == w.player_handle(0) && e.fparam > 0.0f) hurt_damage_ += e.fparam;
                    if (e.entity == w.player_handle(1) && e.fparam > 0.0f && w.tick() < 700) crush_damage_ += e.fparam;
                    break;
                default: break;
            }
        }
        if (const PlayerComponent* p = w.player(0)) {
            if (p->pm.ground_model > 0 && p->pm.origin.z > 100.0f) rode_plat_ = true;
            if (p->pm.velocity.z > 400.0f) pushed_ = true;
        }
        for (u32 i = 0; i < w.entities().high_water(); ++i) {
            const game::MoverComponent* m = w.movers().get(i);
            if (m && m->kind == game::MoverKind::Door && m->blocked_ticks > 0) door_blocked_ = true;
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back(
            {"movers start (door, plat; door reverses)", mover_starts_ >= 4, fmt("%u starts", mover_starts_)});
        out.push_back({"the plat carries its rider up to the ledge", rode_plat_, ""});
        out.push_back({"trigger_push launches the traveller", pushed_, ""});
        out.push_back({"trigger_teleport teleports", teleports_ >= 1, fmt("%u teleports", teleports_)});
        out.push_back({"trigger_hurt damages the traveller", hurt_damage_ >= 10.0f, fmt("%.1f damage", hurt_damage_)});
        out.push_back({"the closing door is blocked by the blocker (crush)", door_blocked_ && crush_damage_ > 0.0f,
                       fmt("%.1f crush damage", crush_damage_)});
        out.push_back({"console ent_fire toggles a light style", light_events_ >= 2, fmt("%u events", light_events_)});
        out.push_back({"console kill", kills_ >= 1, ""});
    }

private:
    Pad pads_[2];
    u32 spawn_seq_ = 0;
    bool teleported_ = false;
    u32 teleport_tick_ = 0;
    u32 mover_starts_ = 0;
    u32 teleports_ = 0;
    u32 light_events_ = 0;
    u32 kills_ = 0;
    f32 hurt_damage_ = 0.0f;
    f32 crush_damage_ = 0.0f;
    bool rode_plat_ = false;
    bool pushed_ = false;
    bool door_blocked_ = false;
};

// =====================================================================================================
// (d) spells: Fireball (projectile, direct, splash, knockback, self damage, burn) and the Stormcaller
//     bolt (hitscan, falloff, ward, hood, lag compensation) against dummies and a moving player.
// =====================================================================================================

std::vector<u8> spells_map() {
    MapBuilder b("replay: spells");
    b.room(Vec3(-1024, -768, 0), Vec3(1024, 768, 512));
    b.world_box(Vec3(600, 120, 0), Vec3(632, 520, 200));  // a wall behind the splash dummy
    b.spawn(Vec3(-800, -200, 40), 0.0f);                  // storm (human, lag compensated)
    b.spawn(Vec3(-800, 200, 40), 0.0f);                   // fire
    b.spawn(Vec3(100, -560, 40), 0.0f);                   // runner (moving target)
    auto dummy = [&](Vec3 o, int ward, int flags) {
        b.entity(K::kv("classname", "info_target_dummy") + K::kv("origin", K::vec(o)) + K::kv("angle", "180") +
                 K::kv("ward", std::to_string(ward)) + K::kv("spawnflags", std::to_string(flags)) +
                 K::kv("respawn", "2"));
    };
    dummy(Vec3(-300, -200, 40), 0, 0);  // 0: storm, 500 u, no ward
    dummy(Vec3(200, -200, 40), 1, 0);   // 1: storm, 1000 u, ward
    dummy(Vec3(700, -200, 40), 2, 0);   // 2: storm, 1500 u, ward + hood
    dummy(Vec3(-200, 200, 40), 1, 0);   // 3: fireball direct hit on a ward (survives, burns)
    dummy(Vec3(560, 300, 40), 1, 1);    // 4: strafing, in front of the wall (splash)
    return b.build("replay_spells");
}

class SpellsDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("storm", game::kTeamNone, false) == 0);
        REQUIRE(w.add_player("fire", game::kTeamNone, false) == 1);
        REQUIRE(w.add_player("runner", game::kTeamNone, true) == 2);
        storm_.slot = 0;
        storm_.interp = 2;  // a client 2 ticks behind: hitscan rewinds the targets (lag compensation)
        fire_.slot = 1;
        runner_.slot = 2;
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        // Storm: stormcaller (inventory index 1), taps at dummies at 500/1000/1500 u, the runner, the strafer.
        {
            UserCmd c = cmd(0.0f);
            if (t == 0) c.item_select = 2;
            Vec3 target;
            bool fire = false;
            f32 height = 14.0f;  // chest above the hull centre
            // The staff holds 10 bolts and casts one per 0.5 s: 8 in the first four windows, a recharge
            // (2.5 s), then the strafer.
            if (t >= 64 && t < 120) fire = dummy_origin(w, 0, &target);
            if (t >= 200 && t < 290) fire = dummy_origin(w, 1, &target);
            if (t >= 340 && t < 400) {
                fire = dummy_origin(w, 2, &target);
                height = 30.0f;  // head: the hood takes it
            }
            if (t >= 480 && t < 510 && player(w, 2) && player(w, 2)->alive) {
                // Where this client sees the runner: 2 ticks back (its interpolation delay). The window
                // lets one bolt out: a second one in the chest would kill, and the runner keeps running.
                target = origin_of(w, 2) - player(w, 2)->pm.velocity * (2.0f * grim::kTickSecondsF);
                fire = true;
            }
            if (t >= 680 && t < 800) fire = dummy_origin(w, 4, &target);
            if (fire) {
                const Vec3 eye = eye_of(w, 0);
                const Vec3 aim = target + Vec3(0, 0, height);
                c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim), 0, 0, tap(w, 0));
                c.fire_fraction = static_cast<u8>((t * 37u) & 0xFF);
            } else if (t >= 512 && t < 514) {
                c.buttons = game::kButtonRecharge;
            }
            storm_.send(w, c);
        }
        // Fire: fireball (held at spawn): direct hit (burn), floor splash, fireball jump, the runner, the wall.
        {
            UserCmd c = cmd(0.0f);
            Vec3 target;
            const Vec3 eye = eye_of(w, 1);
            if (t >= 72 && t < 80 && dummy_origin(w, 3, &target)) {
                const Vec3 aim = target + Vec3(0, 0, 10);
                c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim), 0, 0, t == 79 ? game::kButtonCast : 0);
            } else if (t >= 232 && t < 240 && dummy_origin(w, 4, &target)) {
                const Vec3 aim(target.x - 60.0f, target.y, 0.0f);  // the floor in front of it
                c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim), 0, 0, t == 239 ? game::kButtonCast : 0);
            } else if (t >= 392 && t < 400) {
                c = cmd(0.0f, 89.0f, 0, 0, t == 399 ? (game::kButtonCast | game::kButtonJump) : 0);  // fireball jump
            } else if (t >= 632 && t < 640) {
                const PlayerComponent* r = player(w, 2);
                const Vec3 aim = r && r->alive ? origin_of(w, 2) + r->pm.velocity * 0.35f : Vec3(300, -560, 36);
                c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim), 0, 0, t == 639 ? game::kButtonCast : 0);
            } else if (t >= 712 && t < 720) {
                const Vec3 aim(600, 260, 60);  // the wall next to the strafer
                c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim), 0, 0, t == 719 ? game::kButtonCast : 0);
            } else if (t >= 400 && t < 480) {
                // Walk off after the jump; reload the staff (4 charges were used: refill from the reserve).
                c = cmd(0.0f, 30.0f, 127, 0, t >= 410 && t < 412 ? game::kButtonRecharge : 0);
            }
            fire_.send(w, c);
        }
        // Runner: back and forth along y = -560, hopping now and then.
        {
            const Vec3 me = origin_of(w, 2);
            if (me.x > 500.0f) runner_east_ = false;
            if (me.x < -100.0f) runner_east_ = true;
            UserCmd c = cmd(runner_east_ ? 0.0f : 180.0f, 0.0f, 127, 0, (t % 90) < 2 ? game::kButtonJump : 0);
            runner_.send(w, c);
        }
    }
    void observe(const GameWorld& w) override {
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::Spell) {
                const u32 kind = e.flags & game::kSpellEvKindMask;
                if (kind == game::kSpellEvTracer) ++tracers_;
                if (kind == game::kSpellEvProjectile) ++projectiles_;
                if (kind == game::kSpellEvExplosion) ++explosions_;
                if (kind == game::kSpellEvStatus && e.id == game::kStatusBurn) ++burns_;
            }
            if (e.type == GameEventType::DamageTaken) {
                const u32 flags = static_cast<u32>(e.iparam) >> 8;
                if (flags & game::kDmgEvWardHit) ++ward_hits_;
                if (flags & game::kDmgEvSelf) ++self_hits_;
                if (e.entity == w.player_handle(2) && e.other == w.player_handle(0)) ++runner_bolted_;
            }
        }
        if (const PlayerComponent* f = w.player(1)) {
            if (f->pm.velocity.z > 300.0f) fireball_jump_ = true;
        }
        if (const game::SpellWorld* sw = game::sv_spell_world(w)) rewinds_ = sw->stats.rewinds;
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"stormcaller bolts (hitscan tracers)", tracers_ >= 10, fmt("%u tracers", tracers_)});
        out.push_back({"bolts hit the moving runner (lag compensated)", runner_bolted_ >= 1 && rewinds_ > 0,
                       fmt("%u hits, %u rewinds", runner_bolted_, rewinds_)});
        out.push_back({"wards absorb hits", ward_hits_ >= 3, fmt("%u ward hits", ward_hits_)});
        out.push_back({"fireballs fly and explode (after a manual recharge)", projectiles_ >= 5 && explosions_ >= 4,
                       fmt("%u projectiles, %u explosions", projectiles_, explosions_)});
        out.push_back({"a direct fireball hit burns", burns_ >= 1, fmt("%u burn statuses", burns_)});
        out.push_back({"fireball jump: self damage and knockback", self_hits_ >= 1 && fireball_jump_,
                       fmt("%u self hits", self_hits_)});
    }

private:
    Pad storm_, fire_, runner_;
    bool runner_east_ = true;
    u32 tracers_ = 0;
    u32 projectiles_ = 0;
    u32 explosions_ = 0;
    u32 burns_ = 0;
    u32 ward_hits_ = 0;
    u32 self_hits_ = 0;
    u32 runner_bolted_ = 0;
    u32 rewinds_ = 0;
    bool fireball_jump_ = false;
};

// =====================================================================================================
// (e) idle_mover_drift: 15 s of idling, two riders on cycling movers (numerical drift), dummies.
// =====================================================================================================

std::vector<u8> drift_map() {
    MapBuilder b("replay: idle and mover drift");
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 512));
    // Lift: a toggle door moving up 128 (size 144 - lip 16), top at z = 16 when down.
    const u32 lift = b.model_box(Vec3(-300, -64, -128), Vec3(-172, 64, 16));
    // Plat: drawn raised (top z = 104), starts lowered by 96: its top stands 8 u above the floor.
    const u32 plat = b.model_box(Vec3(100, -64, 88), Vec3(228, 64, 104));
    b.spawn(Vec3(-236, 0, 56), 0.0f);   // on the lift
    b.spawn(Vec3(164, 0, 48), 90.0f);   // on the plat
    b.spawn(Vec3(0, 300, 40), 270.0f);  // idle on the floor
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(lift)) + K::kv("angle", "-1") +
             K::kv("speed", "64") + K::kv("lip", "16") + K::kv("wait", "-1") + K::kv("spawnflags", "32") +
             K::kv("targetname", "lift"));
    b.entity(K::kv("classname", "func_plat") + K::kv("model", K::model(plat)) + K::kv("height", "96") +
             K::kv("speed", "100") + K::kv("wait", "1"));
    b.entity(K::kv("classname", "info_target_dummy") + K::kv("origin", "300 -300 40") + K::kv("angle", "90"));
    b.entity(K::kv("classname", "info_target_dummy") + K::kv("origin", "-300 300 40") + K::kv("angle", "0") +
             K::kv("spawnflags", "1"));
    return b.build("replay_drift");
}

class DriftDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("lift_rider", game::kTeamNone, false) == 0);
        REQUIRE(w.add_player("plat_rider", game::kTeamNone, false) == 1);
        REQUIRE(w.add_player("idler", game::kTeamNone, false) == 2);
        for (i32 s = 0; s < 3; ++s) pads_[s].slot = s;
        start_lift_ = origin_of(w, 0);
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t % 192 == 32) w.console_fire("lift");
        pads_[0].send(w, cmd(0.0f));
        // The plat rider steps off (east) and back on every 4 s, so the plat keeps cycling;
        // otherwise it stands still.
        const u32 phase = t % 256;
        const Vec3 me = origin_of(w, 1);
        if (t >= 128 && phase >= 128 && phase < 176) {
            pads_[1].send(w, run_to(me, Vec3(300, 0, 0), 0, flat_distance(me, Vec3(300, 0, 0)) > 8.0f ? 127 : 0));
        } else if (t >= 128 && phase >= 224) {
            pads_[1].send(w, run_to(me, Vec3(164, 0, 0), 0, flat_distance(me, Vec3(164, 0, 0)) > 8.0f ? 127 : 0));
        } else {
            pads_[1].send(w, cmd(90.0f));
        }
        pads_[2].send(w, cmd(270.0f));
    }
    void observe(const GameWorld& w) override {
        const u32 t = w.tick();
        const Vec3 lift = origin_of(w, 0), plat = origin_of(w, 1), idle = origin_of(w, 2);
        lift_min_z_ = t == 1 ? lift.z : grim::min(lift_min_z_, lift.z);
        lift_max_z_ = grim::max(lift_max_z_, lift.z);
        plat_max_z_ = grim::max(plat_max_z_, plat.z);
        if (lift.x != start_lift_.x || lift.y != start_lift_.y) lift_moved_sideways_ = true;
        if (t == 64) idle_at_64_ = idle;
        if (t > 64 && (idle.x != idle_at_64_.x || idle.y != idle_at_64_.y || idle.z != idle_at_64_.z))
            idle_drifted_ = true;
        if (const PlayerComponent* p = w.player(2)) {
            if (t > 64 && (p->pm.velocity.x != 0.0f || p->pm.velocity.y != 0.0f || p->pm.velocity.z != 0.0f)) {
                idle_moving_ = true;
            }
        }
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::MoverStart) ++mover_starts_;
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"the lift carries its rider up 128 u and back", lift_max_z_ - lift_min_z_ > 120.0f,
                       fmt("z range %.3f", lift_max_z_ - lift_min_z_)});
        out.push_back(
            {"the plat carries its rider", plat_max_z_ > 8.0f + 36.0f + 90.0f, fmt("max z %.3f", plat_max_z_)});
        out.push_back({"movers cycle repeatedly", mover_starts_ >= 9, fmt("%u starts", mover_starts_)});
        out.push_back({"vertical movers never move the rider sideways (exact)", !lift_moved_sideways_, ""});
        out.push_back(
            {"an idle player does not drift (exact position and zero velocity)", !idle_drifted_ && !idle_moving_, ""});
    }

private:
    Pad pads_[3];
    Vec3 start_lift_;
    Vec3 idle_at_64_;
    f32 lift_min_z_ = 0.0f;
    f32 lift_max_z_ = 0.0f;
    f32 plat_max_z_ = 0.0f;
    u32 mover_starts_ = 0;
    bool lift_moved_sideways_ = false;
    bool idle_drifted_ = false;
    bool idle_moving_ = false;
};

// =====================================================================================================
// (f) Sunder (MVP M3): plant and eruption, the Seal with its checkpoint, halftime and overtime.
//     GameMode::Sunder with short timers; an item table with the Rift Seed (the Phase 1 built-ins
//     plus the seed and a ward, as in content/defs/items.gdf).
// =====================================================================================================

constexpr const char kSunderItems[] = R"GDF(
item dagger { display_name "Dagger" slot melee side both move_speed 250 droppable false }
item hex_wand { display_name "Hex Wand" slot secondary side covenant move_speed 240 }
item warden_wand { display_name "Warden Wand" slot secondary side wardens move_speed 240 }
item fireball_staff { display_name "Fireball Staff" slot primary side both move_speed 215 }
item stormcaller_staff { display_name "Stormcaller Staff" slot primary side covenant move_speed 221 }
item ward { display_name "Ward" slot equipment side both cost 650 ward_points 100 }
item rift_seed { display_name "Rift Seed" slot objective side covenant move_speed 250 droppable true }
)GDF";

const game::ItemTable& sunder_items() {
    static const game::ItemTable* table = [] {
        auto* t = new game::ItemTable;  // process lifetime (the scenarios' worlds borrow it)
        REQUIRE(t->load_gdf(kSunderItems, "replay sunder items").ok());
        return t;
    }();
    return *table;
}

const Vec3 kSunderNexus(0, 0, 0);  // Nexus A: x, y in [-150, 150]

// A 2048 x 1024 room: Covenant spawns and buy zone at -x, Wardens at +x, Nexus A in the middle.
std::vector<u8> sunder_map() {
    MapBuilder b("replay: sunder");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    const u32 cov_zone = b.model_box(Vec3(-1024, -512, 0), Vec3(-200, 512, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(200, -512, 0), Vec3(1024, 512, 128), grim::gbsp::kContentsBuyZone);
    const u32 nexus = b.model_box(Vec3(-150, -150, 0), Vec3(150, 150, 128), grim::gbsp::kContentsNexus);
    b.entity(K::kv("classname", "func_buyzone") + K::kv("model", K::model(cov_zone)) + K::kv("team", "1"));
    b.entity(K::kv("classname", "func_buyzone") + K::kv("model", K::model(war_zone)) + K::kv("team", "2"));
    b.entity(K::kv("classname", "func_nexus") + K::kv("model", K::model(nexus)) + K::kv("site", "A"));
    b.spawn(Vec3(-300, 0, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(-300, 160, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(600, 0, 40), 180.0f, "info_player_warden");
    b.spawn(Vec3(600, 160, 40), 180.0f, "info_player_warden");
    return b.build("replay_sunder");
}

game::GameWorldConfig sunder_base_config() {
    game::GameWorldConfig cfg;
    cfg.items = &sunder_items();
    cfg.rules.mode = static_cast<u32>(game::GameMode::Sunder);
    cfg.rules.respawn_time = -1.0f;
    game::SunderRules& r = cfg.rules.sunder;
    r.countdown_time = 0.25f;
    r.freeze_time = 0.5f;
    r.round_end_delay = 1.0f;
    return cfg;
}

game::GameWorldConfig plant_config() {
    game::GameWorldConfig cfg = sunder_base_config();
    cfg.rules.sunder.rift_timer = 5.0f;
    cfg.rules.sunder.rift_radius = 600.0f;
    return cfg;
}

game::GameWorldConfig seal_config() {
    game::GameWorldConfig cfg = sunder_base_config();
    cfg.rules.sunder.rift_timer = 12.0f;
    cfg.rules.sunder.seal_time = 6.0f;  // 384 units, the checkpoint at 192
    return cfg;
}

game::GameWorldConfig flow_config() {
    game::GameWorldConfig cfg = sunder_base_config();
    game::SunderRules& r = cfg.rules.sunder;
    r.freeze_time = 0.25f;
    r.round_end_delay = 0.25f;
    r.halftime_duration = 0.25f;
    r.overtime_intro = 0.25f;
    r.match_end_duration = 0.5f;
    r.max_rounds = 2;           // MR1: halftime after round 1
    r.overtime_max_rounds = 2;  // overtime MR1: a side swap after each overtime round, 2 wins
    return cfg;
}

// Mode events of the last tick by kind.
u32 count_mode(const GameWorld& w, game::ModeEventKind kind) {
    u32 n = 0;
    for (const GameEvent& e : w.events()) {
        n += (e.type == GameEventType::Mode && e.flags == static_cast<u8>(kind)) ? 1u : 0u;
    }
    return n;
}

// The Covenant carrier: select the seed, run onto the Nexus at `nexus`, hold use until it is planted,
// then run `away`.
UserCmd plant_cmd(const GameWorld& w, i32 slot, Vec3 away, bool* selected, Vec3 nexus = kSunderNexus) {
    const PlayerComponent* p = player(w, slot);
    if (!p || !p->alive) return cmd(0.0f);
    const game::MatchPhase phase = w.sunder().phase;
    if (phase == game::MatchPhase::RiftPlanted || phase == game::MatchPhase::RoundEnd) {
        return run_to(origin_of(w, slot), away);
    }
    if (phase != game::MatchPhase::Live) return cmd(0.0f);
    UserCmd c = cmd(0.0f);
    if (!*selected) {
        c.item_select = game::item_select_for_slot(game::ItemSlot::Objective);
        *selected = true;
        return c;
    }
    const Vec3 me = origin_of(w, slot);
    if (flat_distance(me, nexus) > 24.0f) return run_to(me, nexus);
    return cmd(0.0f, 0.0f, 0, 0, game::kButtonUse);
}

class SunderPlantDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("planter", game::kTeamCovenant, false) == 0);
        REQUIRE(w.add_player("keeper", game::kTeamWardens, false) == 1);
        REQUIRE(w.add_player("bystander", game::kTeamWardens, true) == 2);
        planter_.slot = 0;
        keeper_.slot = 1;
        bystander_.slot = 2;
    }
    void inputs(GameWorld& w) override {
        const game::MatchPhase phase = w.sunder().phase;
        if (phase == game::MatchPhase::FreezeTime && !bought_) {
            bought_ = true;
            const i32 ward = w.items().find_id("ward");
            w.player_action(1, game::PlayerAction::Buy, static_cast<u16>(ward + 1));
        }
        if (phase == game::MatchPhase::FreezeTime) selected_ = false;  // a new round: select the seed again
        planter_.send(w, plant_cmd(w, 0, Vec3(-900, 0, 0), &selected_));
        // The keeper backs off to the far wall; the bystander waits next to the Nexus.
        const bool live = phase == game::MatchPhase::Live || phase == game::MatchPhase::RiftPlanted;
        const Vec3 keep(950, -300, 0);
        const Vec3 near(200, 200, 0);
        keeper_.send(
            w, live && flat_distance(origin_of(w, 1), keep) > 32.0f ? run_to(origin_of(w, 1), keep) : cmd(180.0f));
        bystander_.send(
            w, live && flat_distance(origin_of(w, 2), near) > 32.0f ? run_to(origin_of(w, 2), near) : cmd(180.0f));
    }
    void observe(const GameWorld& w) override {
        bought_ok_ += count_mode(w, game::ModeEventKind::Bought);
        planted_ += count_mode(w, game::ModeEventKind::Planted);
        erupted_ += count_mode(w, game::ModeEventKind::Erupted);
        rounds_ += count_mode(w, game::ModeEventKind::RoundStart);
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::Mode && e.flags == static_cast<u8>(game::ModeEventKind::RoundEnd) &&
                e.iparam == static_cast<i32>(game::RoundEndReason::Eruption) && e.id == game::kTeamCovenant) {
                ++eruption_wins_;
            }
            if (e.type == GameEventType::Kill && e.entity == w.player_handle(2)) bystander_died_ = true;
        }
        if (const PlayerComponent* k = w.player(1); k && w.sunder().phase == game::MatchPhase::RoundEnd) {
            keeper_alive_ = k->alive;
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"a ward bought in the freeze time (recorded player action)", bought_ok_ == 1,
                       fmt("%u purchases", bought_ok_)});
        out.push_back({"the Rift Seed planted at Nexus A", planted_ == 1, fmt("%u plants", planted_)});
        out.push_back({"the Rift erupts and the Covenant wins the round", erupted_ == 1 && eruption_wins_ == 1,
                       fmt("%u eruptions, %u eruption wins", erupted_, eruption_wins_)});
        out.push_back({"the blast kills near the Rift, not beyond its radius", bystander_died_ && keeper_alive_,
                       fmt("bystander died %d, keeper alive %d", bystander_died_ ? 1 : 0, keeper_alive_ ? 1 : 0)});
        out.push_back({"the next round starts", rounds_ >= 2, fmt("%u round starts", rounds_)});
    }

private:
    Pad planter_, keeper_, bystander_;
    bool bought_ = false;
    bool selected_ = false;
    u32 bought_ok_ = 0, planted_ = 0, erupted_ = 0, eruption_wins_ = 0, rounds_ = 0;
    bool bystander_died_ = false;
    bool keeper_alive_ = false;
};

class SunderSealDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("planter", game::kTeamCovenant, false) == 0);
        REQUIRE(w.add_player("sealer", game::kTeamWardens, false) == 1);
        planter_.slot = 0;
        sealer_.slot = 1;
    }
    void inputs(GameWorld& w) override {
        const game::SunderState& s = w.sunder();
        planter_.send(w, plant_cmd(w, 0, Vec3(-900, 0, 0), &selected_));
        // The sealer waits beside the Nexus, then seals: 250 ticks, a release (the checkpoint keeps
        // 192 of 384 units), then again to the end.
        const Vec3 wait(70, 0, 0);
        const Vec3 me = origin_of(w, 1);
        UserCmd c = cmd(180.0f, 40.0f);
        if (s.phase == game::MatchPhase::Live && flat_distance(me, wait) > 16.0f) c = run_to(me, wait);
        if (s.phase == game::MatchPhase::RiftPlanted) {
            if (sealing_ticks_ == 0 && s.sealer == 0) planted_tick_ = planted_tick_ ? planted_tick_ : w.tick();
            const bool hold = released_ ? w.tick() >= release_tick_ + 4 : true;
            if (hold && planted_tick_ && w.tick() >= planted_tick_ + 8) c.buttons = game::kButtonUse;
            if (s.sealer == 2) ++sealing_ticks_;  // slot 1 + 1
            if (!released_ && sealing_ticks_ >= 250) {
                released_ = true;
                release_tick_ = w.tick();
                c.buttons = 0;
            }
        }
        sealer_.send(w, c);
    }
    void observe(const GameWorld& w) override {
        planted_ += count_mode(w, game::ModeEventKind::Planted);
        seal_starts_ += count_mode(w, game::ModeEventKind::SealStart);
        if (count_mode(w, game::ModeEventKind::SealCancel)) checkpoint_ = w.sunder().seal_progress;
        sealed_ += count_mode(w, game::ModeEventKind::Sealed);
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::Mode && e.flags == static_cast<u8>(game::ModeEventKind::RoundEnd) &&
                e.iparam == static_cast<i32>(game::RoundEndReason::Seal) && e.id == game::kTeamWardens) {
                ++seal_wins_;
            }
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"the Rift Seed planted", planted_ == 1, fmt("%u plants", planted_)});
        out.push_back(
            {"a cancelled Seal keeps its 50% checkpoint", checkpoint_ == 192, fmt("progress %u", checkpoint_)});
        out.push_back({"the Seal restarts and completes: the Wardens win",
                       seal_starts_ == 2 && sealed_ == 1 && seal_wins_ == 1,
                       fmt("%u starts, %u seals, %u seal wins", seal_starts_, sealed_, seal_wins_)});
    }

private:
    Pad planter_, sealer_;
    bool selected_ = false;
    bool released_ = false;
    u32 planted_tick_ = 0, release_tick_ = 0, sealing_ticks_ = 0;
    u32 planted_ = 0, seal_starts_ = 0, checkpoint_ = 0, sealed_ = 0, seal_wins_ = 0;
};

class SunderFlowDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("ash", game::kTeamWardens, false) == 0);
        REQUIRE(w.add_player("birch", game::kTeamWardens, false) == 1);
        ash_.slot = 0;
        birch_.slot = 1;
    }
    void inputs(GameWorld& w) override {
        if (w.tick() == 0) {
            REQUIRE(w.player_action(0, game::PlayerAction::JoinTeam, game::kTeamCovenant));
            REQUIRE(w.player(0)->team == game::kTeamCovenant);
        }
        const game::SunderState& s = w.sunder();
        // Eliminations decide the rounds: round 1 to birch (ash dies), every later round to ash: 1-1 after
        // regulation, then ash wins both overtime rounds (MR1 halves, 2 wins).
        if (s.phase == game::MatchPhase::Live && w.tick() >= s.buy_end_tick - game::sunder_ticks(20.0f) + 8u) {
            const u32 victim = s.round_number == 1 ? 0u : 1u;
            const PlayerComponent* a = w.player(0);
            const PlayerComponent* b = w.player(1);
            if (a && b && a->alive && b->alive) w.kill_player(victim);
        }
        ash_.send(w, cmd(0.0f));
        birch_.send(w, cmd(180.0f));
    }
    void observe(const GameWorld& w) override {
        halftimes_ += count_mode(w, game::ModeEventKind::Halftime);
        overtimes_ += count_mode(w, game::ModeEventKind::OvertimeStart);
        match_starts_ += count_mode(w, game::ModeEventKind::MatchStart);
        for (const GameEvent& e : w.events()) {
            if (e.type != GameEventType::Mode || e.flags != static_cast<u8>(game::ModeEventKind::MatchEnd)) continue;
            ++match_ends_;
            if (const PlayerComponent* a = w.player(0)) ash_won_ = e.id == a->team;
        }
        if (const PlayerComponent* a = w.player(0); a && a->team == game::kTeamWardens) swapped_ = true;
        if (w.sunder().phase == game::MatchPhase::FreezeTime && w.sunder().overtime_index == 1 && w.player(0)) {
            overtime_money_ = w.player(0)->gold;
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"halftimes swap the sides (regulation and overtime)", halftimes_ >= 2 && swapped_,
                       fmt("%u halftimes", halftimes_)});
        out.push_back({"1-1 after regulation goes to overtime with overtime money",
                       overtimes_ >= 1 && overtime_money_ == 10000,
                       fmt("%u overtimes, gold %u", overtimes_, overtime_money_)});
        out.push_back(
            {"the match ends with the overtime winner, then a new match starts",
             match_ends_ == 1 && ash_won_ && match_starts_ == 2,
             fmt("%u match ends, ash won %d, %u match starts", match_ends_, ash_won_ ? 1 : 0, match_starts_)});
    }

private:
    Pad ash_, birch_;
    u32 halftimes_ = 0, overtimes_ = 0, match_starts_ = 0, match_ends_ = 0;
    u32 overtime_money_ = 0;
    bool swapped_ = false;
    bool ash_won_ = false;
};

// =====================================================================================================
// (g) arsenal (MVP M2; arsenal v2 stage A): every held item of content/defs/items.gdf, given with
//     the cheat `give` and cast at training dummies: hitscan, projectiles, cones, zoom, melee, the
//     channels (stream, beam), chains, Ball Lightning's aura, ricochets off the floor, the alternate
//     spells and the Flame Carpet's field.
// =====================================================================================================

// content/defs/items.gdf, read once (the scenario replays the real definitions).
const std::string& content_items_text() {
    static const std::string text = grim_test::read_source_text("content/defs/items.gdf");
    return text;
}

const game::ItemTable& content_items() {
    static const game::ItemTable* table = [] {
        auto* t = new game::ItemTable;  // process lifetime (the scenario's worlds borrow it)
        REQUIRE(t->load_gdf(content_items_text(), "items.gdf").ok());
        return t;
    }();
    return *table;
}

std::string_view arsenal_spell_defs() { return content_items_text(); }

game::GameWorldConfig arsenal_config() {
    game::GameWorldConfig cfg;
    cfg.items = &content_items();
    cfg.rules.cheats = 1;  // `give`
    return cfg;
}

std::vector<u8> arsenal_map() {
    MapBuilder b("replay: arsenal");
    b.room(Vec3(-768, -512, 0), Vec3(768, 512, 384));
    b.spawn(Vec3(-400, 0, 40), 0.0f);   // the caster (inside the Gale Staff's 450 u cone)
    b.spawn(Vec3(-36, 300, 40), 0.0f);  // the blade, at melee reach of dummy 1
    auto dummy = [&](Vec3 o, int ward) {
        b.entity(K::kv("classname", "info_target_dummy") + K::kv("origin", K::vec(o)) + K::kv("angle", "180") +
                 K::kv("ward", std::to_string(ward)) + K::kv("respawn", "0.5"));
    };
    dummy(Vec3(0, 0, 40), 1);     // 0: the caster's target (ward)
    dummy(Vec3(0, 300, 40), 0);   // 1: the blade's target
    dummy(Vec3(0, -150, 40), 0);  // 2: a chain's or an aura's second target
    return b.build("replay_arsenal");
}

constexpr u32 kArsenalStart = 16;
constexpr u32 kArsenalSlot = 60;  // ticks per item: give, deploy, cast

class ArsenalDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("caster", game::kTeamNone, false) == 0);
        REQUIRE(w.add_player("blade", game::kTeamNone, false) == 1);
        caster_.slot = 0;
        blade_.slot = 1;
        items_ = &w.items();
        const game::ItemTable& items = w.items();
        for (u32 i = 0; i < items.count(); ++i) {
            const game::ItemSlot s = items.at(i).slot;
            if (s == game::ItemSlot::Melee && melee_count_ < 4) melee_[melee_count_++] = static_cast<u16>(i);
            if ((s == game::ItemSlot::Primary || s == game::ItemSlot::Secondary) && ranged_count_ < 24) {
                ranged_[ranged_count_++] = static_cast<u16>(i);
            }
        }
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        caster_.send(w, item_cmd(w, 0, ranged_, ranged_count_, Vec3(0, 0, 54), t));
        blade_.send(w, item_cmd(w, 1, melee_, melee_count_, Vec3(0, 300, 54), t));
    }
    void observe(const GameWorld& w) override {
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::Spell && (e.flags & game::kSpellEvKindMask) == game::kSpellEvChannelStart) {
                ++channels_;
            }
            if (e.type != GameEventType::DamageTaken || e.id == 0 || e.id > 64) continue;
            hit_items_ |= u64{1} << (e.id - 1u);
            if (w.entities().at(e.entity.index()).origin.y < -100.0f) second_target_ |= u64{1} << (e.id - 1u);
        }
        for (u32 i = 0; i < w.entities().high_water(); ++i) {
            if (!w.entities().live(i)) continue;
            if (w.entities().at(i).type == game::EntityType::AreaField) field_ = true;
            const game::ProjectileComponent* pc = w.projectiles().get(i);
            if (pc && !(pc->flags & game::kProjectileThrown) && pc->user[game::kProjectileBounces] > 0)
                ricochet_ = true;
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        std::string missed;
        auto hits = [&](const u16* list, u32 count) {
            u32 n = 0;
            for (u32 i = 0; i < count; ++i) {
                const bool hit = ((hit_items_ >> list[i]) & 1u) != 0;
                n += hit ? 1u : 0u;
                if (!hit && items_) missed += " " + std::string(items_->at(list[i]).name.view());
            }
            return n;
        };
        const u32 ranged = hits(ranged_, ranged_count_);
        const u32 melee = hits(melee_, melee_count_);
        out.push_back({"every focus and wand hits a dummy", ranged == ranged_count_ && ranged_count_ >= 14,
                       fmt("%u of %u items hit; missed:%s", ranged, ranged_count_, missed.c_str())});
        // Arsenal v2 stage A: two channels, chains or an aura on the second dummy, a ricochet, a field.
        u32 second = 0;
        for (u32 i = 0; i < 64; ++i) second += static_cast<u32>((second_target_ >> i) & 1u);
        out.push_back({"the stream and the beam channel; chains and auras reach the second dummy",
                       channels_ >= 2 && second >= 3,
                       fmt("%u channels, %u items on the second dummy", channels_, second)});
        out.push_back({"a projectile ricochets; the Flame Carpet leaves a field", ricochet_ && field_,
                       fmt("ricochet %d, field %d", ricochet_ ? 1 : 0, field_ ? 1 : 0)});
        out.push_back({"both melee items hit", melee == melee_count_ && melee_count_ == 2,
                       fmt("%u of %u items hit", melee, melee_count_)});
    }

private:
    // Item k of `list` from tick start + k * slot: give it, wait for the deploy, then cast at `aim`
    // (taps; a draw is held and released; a channel is held). An item with an alternate spell casts
    // it in the last third of its slot; a cast that ricochets is aimed at the floor half way, so
    // that it bounces into the target.
    UserCmd item_cmd(GameWorld& w, i32 slot, const u16* list, u32 count, Vec3 aim, u32 t) {
        if (t < kArsenalStart) return cmd(0.0f);
        const u32 k = (t - kArsenalStart) / kArsenalSlot;
        const u32 phase = (t - kArsenalStart) % kArsenalSlot;
        if (k >= count) return cmd(0.0f);
        const u16 item = list[k];
        if (phase == 0) w.player_action(static_cast<u32>(slot), game::PlayerAction::Give, static_cast<u16>(item + 1u));
        const Vec3 eye = eye_of(w, slot);
        UserCmd c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim));
        if (phase < 33) return c;  // the deploy (0.5 s)
        const game::SpellWorld* sw = game::sv_spell_world(w);
        const game::ItemSpellDef* def = sw ? sw->spells.item(item) : nullptr;
        const bool draw = def && def->cast[0].draw.time > 0.0f;
        const bool zoom = def && def->cast[1].zoom.count > 0;
        if (zoom && phase < 35) {
            if (phase == 33) c.buttons = game::kButtonAlt;  // zoom in first (the Void Lance is accurate zoomed)
            return c;
        }
        const bool alt = def && !zoom && def->cast[1].defined && phase >= kArsenalSlot - 14;
        const game::CastDef* cd = def ? &def->cast[alt ? 1 : 0] : nullptr;
        if (cd && cd->bounces) {
            const Vec3 floor = (eye + aim) * 0.5f;
            c = cmd(aim_yaw(eye, Vec3(floor.x, floor.y, 0.0f)), aim_pitch(eye, Vec3(floor.x, floor.y, 0.0f)));
        }
        const bool channel = cd && cd->channel && phase < kArsenalSlot - 16;
        const bool press = draw ? phase < kArsenalSlot - 2 : (channel || (phase % 6) < 3);
        if (press) c.buttons = alt ? game::kButtonAlt : game::kButtonCast;
        c.fire_fraction = static_cast<u8>((t * 53u) & 0xFF);
        return c;
    }

    Pad caster_, blade_;
    u16 ranged_[24] = {};
    u16 melee_[4] = {};
    u32 ranged_count_ = 0;
    u32 melee_count_ = 0;
    u64 hit_items_ = 0;
    u64 second_target_ = 0;  // items that damaged dummy 2
    u32 channels_ = 0;
    bool ricochet_ = false;
    bool field_ = false;
    const game::ItemTable* items_ = nullptr;
};

// =====================================================================================================
// (g2) utility_throws (MVP M6, docs/design/utilities.md): the four utilities given with `give` and
//      thrown with the bots' throw solver (bot_utility.h): Dragonfire on a player, fog over the fire
//      (it goes out), Thunder parting the fog, a Sunburst in front of a watching player.
// =====================================================================================================

std::vector<u8> utility_map() {
    MapBuilder b("replay: utilities");
    b.room(Vec3(-768, -512, 0), Vec3(768, 512, 512));
    b.spawn(Vec3(-500, 0, 40), 0.0f);      // the thrower
    b.spawn(Vec3(450, 300, 40), 180.0f);   // the watcher (the Sunburst)
    b.spawn(Vec3(250, -200, 40), 180.0f);  // the victim (fire, Thunder)
    return b.build("replay_utility");
}

constexpr u32 kUtilityStart = 16;
constexpr u32 kUtilitySlot = 104;  // ticks per utility: give, deploy, aim, hold, release, effect
constexpr u32 kUtilityAim = 40;    // phase of the slot the throw is aimed in
constexpr u32 kUtilityHold = 4;    // ticks the buttons are held before the release

struct UtilityThrow {
    const char* item;
    Vec3 target;
    f32 tolerance;
};
constexpr UtilityThrow kUtilityThrows[] = {
    {"dragonfire_flask", Vec3(250, -200, 0), 80.0f},  // on the victim
    {"fog_scroll", Vec3(250, -120, 0), 80.0f},        // over the fire: it goes out
    {"thunder_rune", Vec3(250, 120, 0), 80.0f},       // next to the fog: parted for 3 s
    {"sunburst_rune", Vec3(-50, 150, 64), 150.0f},    // in front of the watcher
};

class UtilityDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("thrower", game::kTeamNone, false) == 0);
        REQUIRE(w.add_player("watcher", game::kTeamNone, false) == 1);
        REQUIRE(w.add_player("victim", game::kTeamNone, false) == 2);
        thrower_.slot = 0;
        watcher_.slot = 1;
        victim_.slot = 2;
        for (u32 k = 0; k < 4; ++k) {
            const i32 id = w.items().find_id(kUtilityThrows[k].item);
            REQUIRE(id >= 0);
            items_[k] = static_cast<u16>(id);
        }
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        thrower_.send(w, throw_cmd(w, t));
        watcher_.send(w, cmd(aim_yaw(eye_of(w, 1), eye_of(w, 0)), 0.0f));
        victim_.send(w, cmd(180.0f));
    }
    void observe(const GameWorld& w) override {
        const game::SpellWorld* sw = game::sv_spell_world(w);
        for (const GameEvent& e : w.events()) {
            if (e.type != GameEventType::Spell) continue;
            const u8 kind = e.flags & game::kSpellEvKindMask;
            for (u32 k = 0; k < 4; ++k) {
                if (kind == game::kSpellEvProjectile && e.id2 == items_[k] + 1u) thrown_ |= 1u << k;
            }
            if (kind == game::kSpellEvStatus && e.id == game::kStatusBlind && e.entity.index() == player_entity(w, 1)) {
                blinded_ = true;
            }
        }
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::DamageTaken && e.entity.index() == player_entity(w, 2) &&
                e.id == items_[0] + 1u) {
                burned_ = true;
            }
        }
        if (!sw) return;
        bool fire = false;
        u32 fire_end = 0;
        for (const game::FieldState& f : sw->fields) {
            if (!f.entity.valid()) continue;
            if (f.tag & game::kFieldTagFire) {
                fire = true;
                fire_end = f.end_tick;
            }
            if (f.blocks_vision && f.parted_until > w.tick()) parted_ = true;
        }
        if (fire_seen_ && !fire && w.tick() + 1 < fire_end_) extinguished_ = true;
        fire_seen_ = fire_seen_ || fire;
        if (fire) fire_end_ = fire_end;
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"all four utilities thrown", thrown_ == 0xF, fmt("thrown mask 0x%x", thrown_)});
        out.push_back({"the fire pool burns the victim", burned_, burned_ ? "yes" : "no"});
        out.push_back({"fog puts the fire out early", extinguished_, extinguished_ ? "yes" : "no"});
        out.push_back({"Thunder parts the fog", parted_, parted_ ? "yes" : "no"});
        out.push_back({"the Sunburst blinds the watcher", blinded_, blinded_ ? "yes" : "no"});
    }

private:
    static u32 player_entity(const GameWorld& w, u32 slot) { return w.player_handle(slot).index(); }

    // Utility k from tick start + k * slot: give it, select it, aim with the solver, hold, release.
    UserCmd throw_cmd(GameWorld& w, u32 t) {
        if (t < kUtilityStart) return cmd(0.0f);
        const u32 k = (t - kUtilityStart) / kUtilitySlot;
        const u32 phase = (t - kUtilityStart) % kUtilitySlot;
        if (k >= 4) return cmd(0.0f);
        if (phase == 0) w.player_action(0, game::PlayerAction::Give, static_cast<u16>(items_[k] + 1u));
        UserCmd c = cmd(aim_.yaw, aim_.pitch);
        if (phase == 1) {
            const i32 index = w.find_inventory_item(0, items_[k]);
            if (index >= 0) c.item_select = static_cast<u8>(index + 1);
        }
        if (phase == kUtilityAim) {
            const game::SpellWorld* sw = game::sv_spell_world(w);
            const game::ItemSpellDef* def = sw ? sw->spells.item(items_[k]) : nullptr;
            REQUIRE(def);
            game::SpellWorld& live = *game::sv_spell_world(w);
            live.trace.use_live();
            const f32 g = game::projectile_gravity(def->cast[0], w.move_vars().gravity);
            aimed_ = game::bot_aim_throw(live.trace, def->cast[0], g, eye_of(w, 0), kUtilityThrows[k].target,
                                         kUtilityThrows[k].tolerance, 200.0f, w.tick(), player_entity(w, 0), &aim_);
            c = cmd(aim_.yaw, aim_.pitch);
        }
        if (aimed_ && phase > kUtilityAim && phase <= kUtilityAim + kUtilityHold) {
            const bool primary = aim_.strength != game::ThrowStrength::Short;
            const bool alt = aim_.strength != game::ThrowStrength::Long;
            c.buttons = static_cast<u16>((primary ? game::kButtonCast : 0) | (alt ? game::kButtonAlt : 0));
        }
        return c;
    }

    Pad thrower_, watcher_, victim_;
    u16 items_[4] = {};
    game::ThrowAim aim_;
    bool aimed_ = false;
    u32 thrown_ = 0;
    bool burned_ = false;
    bool fire_seen_ = false;
    u32 fire_end_ = 0;
    bool extinguished_ = false;
    bool parted_ = false;
    bool blinded_ = false;
};

// =====================================================================================================
// (g3) signatures (MVP M8, docs/design/archetypes.md): a Wizard and a Warlock picked with the recorded
//      `archetype` action. The Wizard raises its Arcane Barrier in front of a running enemy: it rises,
//      blocks the runner, stops the Wizard's shots and breaks under them. The Warlock's Hex Mark Marks
//      the runner (+10% damage taken); the Warlock kills it and gets the charge back.
// =====================================================================================================

game::GameWorldConfig signatures_config() {
    game::GameWorldConfig cfg = arsenal_config();  // the game's items, `give`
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

const Vec3 kBarrierFloor(-250, 0, 0);  // the floor point the Wizard raises its Barrier on
constexpr u32 kBarrierPress = 24;      // the signature key held from here ...
constexpr u32 kBarrierRelease = 30;    // ... and let go: the Barrier rises
constexpr u32 kRunnerRunFrom = 60;     // the runner runs at the Wizard (into the Barrier) until kRunnerBack
// One Stormcaller needs more than a charge to break the Barrier (600 health, 10 bolts of 56): the Warlock
// shoots it too (until it breaks), recharges, and the scenario runs on for the Marked runner's kill. Both
// aim at a wing of the Barrier, 80 u to the side of the runner behind it: two bolts kill, and the bolt after
// the one that breaks the Barrier must not.
const Vec3 kBarrierWing(0, 80, 48);
constexpr u32 kWizardFireFrom = 220;   // the Wizard and the Warlock shoot at the Barrier
constexpr u32 kRunnerBack = 420;       // the runner walks back to its spot and stands
constexpr u32 kMarkPress = 700;        // the Warlock's Hex Mark at the standing runner (flies at the press)
constexpr u32 kWarlockFireFrom = 730;  // ... then the Warlock shoots the Marked runner

class SignaturesDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("wizard", game::kTeamCovenant, false) == 0);
        REQUIRE(w.add_player("warlock", game::kTeamCovenant, false) == 1);
        REQUIRE(w.add_player("runner", game::kTeamWardens, false) == 2);
        wizard_.slot = 0;
        warlock_.slot = 1;
        runner_.slot = 2;
        const i32 staff = w.items().find_id("stormcaller_staff");
        REQUIRE(staff >= 0);
        staff_ = static_cast<u16>(staff);
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t == 1) {
            w.player_action(0, game::PlayerAction::Archetype, static_cast<u16>(game::sv_archetype_find("wizard") + 1));
            w.player_action(1, game::PlayerAction::Archetype, static_cast<u16>(game::sv_archetype_find("warlock") + 1));
            w.player_action(0, game::PlayerAction::Give, static_cast<u16>(staff_ + 1u));
            w.player_action(1, game::PlayerAction::Give, static_cast<u16>(staff_ + 1u));
        }
        wizard_.send(w, wizard_cmd(w, t));
        warlock_.send(w, warlock_cmd(w, t));
        runner_.send(w, runner_cmd(w, t));
    }
    void observe(const GameWorld& w) override {
        const PlayerComponent* runner = player(w, 2);
        const PlayerComponent* warlock = player(w, 1);
        if (warlock && warlock->signature_charges == 0) mark_spent_ = mark_spent_ || warlock->archetype != 0;
        bool standing = false;
        for (u32 i = 0; i < w.entities().high_water(); ++i) {
            const game::BarrierComponent* b = w.barriers().get(i);
            if (!b || !w.entities().live(i)) continue;
            raised_ = true;
            standing = !b->broken && !(w.entities().at(i).effect_bits & game::kEfDead);
            if (b->broken) broken_ = true;
            if (b->health < b->max_health) damaged_ = true;
            if (standing && runner && runner->alive && w.tick() < kRunnerBack) {
                min_runner_x_ = grim::min(min_runner_x_, runner->pm.origin.x);
                barrier_x_ = b->base.x;
            }
        }
        if (runner && runner->alive && game::status_active(runner->status_end_tick, game::kStatusMarked, w.tick())) {
            marked_ = true;
            if (game::mode_bit_marked_by(game::kTeamCovenant) & w.entities().at(w.player_handle(2).index()).mode_bits)
                mark_bit_ = true;
        }
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::DamageTaken && e.entity == w.player_handle(2) &&
                e.other == w.player_handle(1) && marked_ && e.fparam > 0.0f) {
                ++marked_hits_;
            }
            if (e.type == GameEventType::Kill && e.entity == w.player_handle(2) && e.other == w.player_handle(1)) {
                killed_ = true;
            }
        }
        if (killed_ && mark_spent_ && warlock && warlock->signature_charges == 1) refunded_ = true;
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"the Wizard's Barrier rises", raised_, raised_ ? "yes" : "no"});
        const bool blocked = raised_ && min_runner_x_ > barrier_x_;
        out.push_back({"the Barrier blocks the runner", blocked,
                       fmt("runner x >= %.0f, barrier at %.0f", static_cast<double>(min_runner_x_),
                           static_cast<double>(barrier_x_))});
        out.push_back({"the Barrier stops the Wizard's shots", damaged_, damaged_ ? "yes" : "no"});
        out.push_back({"the Barrier breaks under fire", broken_, broken_ ? "yes" : "no"});
        out.push_back({"the Hex Mark Marks the runner (mode bit)", marked_ && mark_bit_, marked_ ? "yes" : "no"});
        out.push_back({"the Warlock hits the Marked runner", marked_hits_ > 0, fmt("%u hit(s)", marked_hits_)});
        out.push_back({"killing the Marked runner refunds the charge", refunded_, refunded_ ? "yes" : "no"});
    }

private:
    UserCmd wizard_cmd(GameWorld& w, u32 t) {
        const Vec3 eye = eye_of(w, 0);
        if (t >= kBarrierPress && t < kWizardFireFrom) {
            UserCmd c = cmd(aim_yaw(eye, kBarrierFloor), aim_pitch(eye, kBarrierFloor));
            if (t < kBarrierRelease) c.buttons = game::kButtonSpell;
            return c;
        }
        const Vec3 target = kBarrierFloor + kBarrierWing;
        UserCmd c = cmd(aim_yaw(eye, target), aim_pitch(eye, target));
        if (t == 2) c.item_select = select(w, 0);
        if (t >= kWizardFireFrom && t < kRunnerBack && !broken_) c.buttons = tap(w, 0);
        return c;
    }
    UserCmd warlock_cmd(GameWorld& w, u32 t) {
        const Vec3 eye = eye_of(w, 1);
        const bool at_barrier = t < kRunnerBack;
        const Vec3 target =
            at_barrier ? kBarrierFloor + Vec3(0, -kBarrierWing.y, kBarrierWing.z) : eye_of(w, 2) - Vec3(0, 0, 16);
        UserCmd c = cmd(aim_yaw(eye, target), aim_pitch(eye, target));
        if (t == 2) c.item_select = select(w, 1);
        if (t >= kWizardFireFrom && at_barrier && !broken_) c.buttons = tap(w, 1);
        if (t == kRunnerBack) c.buttons = game::kButtonRecharge;  // a full charge for the Marked runner
        if (t == kMarkPress) c.buttons = game::kButtonSpell;
        const PlayerComponent* r = player(w, 2);
        if (t >= kWarlockFireFrom && r && r->alive && !killed_) c.buttons = tap(w, 1);
        return c;
    }
    UserCmd runner_cmd(GameWorld& w, u32 t) {
        const Vec3 at = origin_of(w, 2);
        if (t >= kRunnerRunFrom && t < kRunnerBack) return run_to(at, Vec3(-900, 0, 0));
        if (t >= kRunnerBack && flat_distance(at, Vec3(400, 0, 0)) > 24.0f) return run_to(at, Vec3(400, 0, 0));
        return cmd(180.0f);
    }
    u8 select(const GameWorld& w, u32 slot) const {
        const i32 index = w.find_inventory_item(slot, staff_);
        return index >= 0 ? static_cast<u8>(index + 1) : 0;
    }

    Pad wizard_, warlock_, runner_;
    u16 staff_ = 0;
    bool raised_ = false, damaged_ = false, broken_ = false;
    f32 min_runner_x_ = 1.0e9f, barrier_x_ = 0.0f;
    bool marked_ = false, mark_bit_ = false, mark_spent_ = false, killed_ = false, refunded_ = false;
    u32 marked_hits_ = 0;
};

// =====================================================================================================
// (g4) minions (MVP M8, docs/design/minions.md): a Grave Bell thrown with the bots' solver raises two
//      Skeletons; they rise, advance along the throw, engage a Warden and swing after their wind-up;
//      the Warden kills one with a headshot and the other with body hits; the corpses go.
// =====================================================================================================

std::vector<u8> minions_map() {
    MapBuilder b("replay: minions");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    b.spawn(Vec3(-800, 0, 40), 0.0f);   // the thrower
    b.spawn(Vec3(450, 0, 40), 180.0f);  // the Warden
    return b.build("replay_minions");
}

const Vec3 kBellTarget(-350, 0, 0);
constexpr u32 kBellAim = 30;
constexpr u32 kBellHold = 4;
constexpr u32 kWardenFireFrom = 480;  // the Warden lets the Skeletons come and swing, then shoots

class MinionsDriver final : public Driver {
public:
    void start(GameWorld& w) override {
        REQUIRE(w.add_player("thrower", game::kTeamCovenant, false) == 0);
        REQUIRE(w.add_player("warden", game::kTeamWardens, false) == 1);
        thrower_.slot = 0;
        warden_.slot = 1;
        const i32 bell = w.items().find_id("grave_bell");
        const i32 staff = w.items().find_id("stormcaller_staff");
        REQUIRE(bell >= 0);
        REQUIRE(staff >= 0);
        bell_ = static_cast<u16>(bell);
        staff_ = static_cast<u16>(staff);
    }
    void inputs(GameWorld& w) override {
        const u32 t = w.tick();
        if (t == 1) {
            w.player_action(0, game::PlayerAction::Give, static_cast<u16>(bell_ + 1u));
            w.player_action(1, game::PlayerAction::Give, static_cast<u16>(staff_ + 1u));
        }
        thrower_.send(w, thrower_cmd(w, t));
        warden_.send(w, warden_cmd(w, t));
    }
    void observe(const GameWorld& w) override {
        u32 alive = 0;
        for (u32 i = 0; i < w.entities().high_water(); ++i) {
            const game::MinionComponent* m = w.minions().get(i);
            if (!m || !w.entities().live(i)) continue;
            seen_ |= 1u << (i % 32u);
            if (!m->dead) ++alive;
            if (m->state == game::MinionState::Advance) advanced_ = true;
            if (m->state == game::MinionState::Engage) engaged_ = true;
            if (m->swing_tick != 0) swung_ = true;
            far_ = grim::max(far_, m->pm.origin.x - kBellTarget.x);
        }
        max_alive_ = grim::max(max_alive_, alive);
        if (max_alive_ == 2 && alive == 0 && w.minions().size() == 0) gone_ = true;
        for (const GameEvent& e : w.events()) {
            if (e.type != GameEventType::DamageTaken) continue;
            // A Skeleton's swing is credited to its owner (the thrower) with the Grave Bell.
            if (e.entity == w.player_handle(1) && e.other == w.player_handle(0) && e.fparam > 0.0f) hit_warden_ = true;
            const bool killed = ((e.iparam >> 8) & game::kDmgEvKilled) != 0;
            if (w.player_slot(e.other) == 1 && killed) {
                if (e.fparam >= 59.0f) ++one_shot_;  // a headshot takes all of the 60 health at once
                else ++worn_;
            }
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"the Grave Bell raises two Skeletons", max_alive_ == 2, fmt("%u alive at most", max_alive_)});
        out.push_back({"they advance along the throw", advanced_ && far_ > 300.0f,
                       fmt("%.0f u past the bell", static_cast<double>(far_))});
        out.push_back({"they engage the Warden and swing", engaged_ && swung_, engaged_ ? "engaged" : "no"});
        out.push_back({"a swing hits the Warden", hit_warden_, hit_warden_ ? "yes" : "no"});
        out.push_back({"a headshot kills one at once", one_shot_ >= 1, fmt("%u", one_shot_)});
        out.push_back({"body hits wear one down", worn_ >= 1, fmt("%u", worn_)});
        out.push_back({"the corpses are removed", gone_, gone_ ? "yes" : "no"});
    }

private:
    UserCmd thrower_cmd(GameWorld& w, u32 t) {
        UserCmd c = cmd(aim_.yaw, aim_.pitch);
        if (t == 2) {
            const i32 index = w.find_inventory_item(0, bell_);
            if (index >= 0) c.item_select = static_cast<u8>(index + 1);
        }
        if (t == kBellAim) {
            game::SpellWorld& live = *game::sv_spell_world(w);
            const game::ItemSpellDef* def = live.spells.item(bell_);
            REQUIRE(def);
            live.trace.use_live();
            const f32 g = game::projectile_gravity(def->cast[0], w.move_vars().gravity);
            aimed_ = game::bot_aim_throw(live.trace, def->cast[0], g, eye_of(w, 0), kBellTarget, 120.0f, 200.0f,
                                         w.tick(), w.player_handle(0).index(), &aim_);
            c = cmd(aim_.yaw, aim_.pitch);
        }
        if (aimed_ && t > kBellAim && t <= kBellAim + kBellHold) {
            const bool primary = aim_.strength != game::ThrowStrength::Short;
            const bool alt = aim_.strength != game::ThrowStrength::Long;
            c.buttons = static_cast<u16>((primary ? game::kButtonCast : 0) | (alt ? game::kButtonAlt : 0));
        }
        return c;
    }
    // The Warden waits, then shoots the nearest Skeleton: the first in the head, the next in the body.
    UserCmd warden_cmd(GameWorld& w, u32 t) {
        const Vec3 eye = eye_of(w, 1);
        UserCmd c = cmd(180.0f);
        if (t == 2) {
            const i32 index = w.find_inventory_item(1, staff_);
            if (index >= 0) c.item_select = static_cast<u8>(index + 1);
        }
        if (t < kWardenFireFrom) return c;
        f32 best = 1.0e9f;
        Vec3 target;
        for (u32 i = 0; i < w.entities().high_water(); ++i) {
            const game::MinionComponent* m = w.minions().get(i);
            if (!m || m->dead || !w.entities().live(i) || m->state == game::MinionState::Rise) continue;
            const f32 d = flat_distance(m->pm.origin, eye);
            if (d >= best) continue;
            best = d;
            // The head first, then the chest: a stomach bolt kills a Skeleton at once too.
            const f32 height = one_shot_ == 0 ? game::pmove_hull_eye_offset(m->pm) : 14.0f;
            target = m->pm.origin + Vec3(0, 0, height);
        }
        if (best > 1.0e8f) return c;
        c = cmd(aim_yaw(eye, target), aim_pitch(eye, target));
        c.buttons = tap(w, 1);
        return c;
    }

    Pad thrower_, warden_;
    u16 bell_ = 0, staff_ = 0;
    game::ThrowAim aim_;
    bool aimed_ = false;
    u32 seen_ = 0, max_alive_ = 0, one_shot_ = 0, worn_ = 0;
    bool advanced_ = false, engaged_ = false, swung_ = false, hit_warden_ = false, gone_ = false;
    f32 far_ = 0.0f;
};

// =====================================================================================================
// (h) Sunder bots (MVP M5, docs/design/bots.md 8): the Sunder map with a navmesh baked by grimc, the
//     bot director thinking every tick like sv_frame, scripted humans for what bots must react to.
// =====================================================================================================

// The Sunder room with two sites (bots need both): Nexus A at +y, Nexus B at -y, a crate between
// them; the navmesh baked by grimc as content builds do.
const Vec3 kBotsNexusA(0, 300, 0);
std::vector<u8> bots_map() {
    MapBuilder b("replay: bots");
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 384));
    const u32 cov_zone = b.model_box(Vec3(-1024, -512, 0), Vec3(-300, 512, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(300, -512, 0), Vec3(1024, 512, 128), grim::gbsp::kContentsBuyZone);
    const u32 nexus_a = b.model_box(Vec3(-128, 172, 0), Vec3(128, 428, 128), grim::gbsp::kContentsNexus);
    const u32 nexus_b = b.model_box(Vec3(-128, -428, 0), Vec3(128, -172, 128), grim::gbsp::kContentsNexus);
    b.world_box(Vec3(-64, -64, 0), Vec3(64, 64, 96));  // a crate in the middle
    b.entity(K::kv("classname", "func_buyzone") + K::kv("model", K::model(cov_zone)) + K::kv("team", "1"));
    b.entity(K::kv("classname", "func_buyzone") + K::kv("model", K::model(war_zone)) + K::kv("team", "2"));
    b.entity(K::kv("classname", "func_nexus") + K::kv("model", K::model(nexus_a)) + K::kv("site", "A"));
    b.entity(K::kv("classname", "func_nexus") + K::kv("model", K::model(nexus_b)) + K::kv("site", "B"));
    b.spawn(Vec3(-450, 0, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(-450, 160, 40), 0.0f, "info_player_covenant");
    b.spawn(Vec3(600, 0, 40), 180.0f, "info_player_warden");
    b.spawn(Vec3(600, 160, 40), 180.0f, "info_player_warden");
    const std::vector<u8> bytes = b.build("replay_bots");
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Tools).ok());
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    o.agent.agent_radius = 24;  // content/game.gdf
    o.spawn_classes = {"info_player_covenant", "info_player_warden"};
    const grimc::NavBakeResult r = grimc::bake_navmesh(map, o);
    REQUIRE(!r.lump.empty());
    return grimc::gbsp_with_lump(bytes, grim::gbsp::kLumpNavMesh, r.lump);
}

game::GameWorldConfig bots_config(f32 rift_timer, f32 seal_time, f32 rift_radius) {
    game::GameWorldConfig cfg = sunder_base_config();
    cfg.rules.cheats = 1;  // god for the scripted humans until the plant
    cfg.rules.sunder.rift_timer = rift_timer;
    cfg.rules.sunder.seal_time = seal_time;
    cfg.rules.sunder.seal_time_sigil = seal_time;
    cfg.rules.sunder.rift_radius = rift_radius;
    return cfg;
}
game::GameWorldConfig bots_plant_config() { return bots_config(5.0f, 4.0f, 600.0f); }
game::GameWorldConfig bots_seal_config() { return bots_config(12.0f, 3.0f, 600.0f); }
game::GameWorldConfig bots_retake_config() { return bots_config(12.0f, 2.0f, 600.0f); }
game::GameWorldConfig bots_save_config() { return bots_config(3.0f, 6.0f, 450.0f); }

// Runs Sunder bots like sv_frame: the director's update, then each bot's action and command.
class BotDriver : public Driver {
public:
    void observe(const GameWorld& w) override {
        planted_ += count_mode(w, game::ModeEventKind::Planted);
        seal_starts_ += count_mode(w, game::ModeEventKind::SealStart);
        sealed_ += count_mode(w, game::ModeEventKind::Sealed);
        for (const GameEvent& e : w.events()) {
            if (e.type == GameEventType::Mode && e.flags == static_cast<u8>(game::ModeEventKind::RoundEnd) &&
                round_end_reason_ < 0) {
                round_end_reason_ = e.iparam;
                round_winner_ = e.id;
            }
            if (e.type == GameEventType::Kill && is_bot(w, w.player_slot(e.other))) ++bot_kills_;
            if (e.type == GameEventType::Spell && is_bot(w, w.player_slot(e.entity))) ++bot_casts_;
        }
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            if (!director_.has_bot(slot)) continue;
            const game::BotGoal g = director_.bot(slot).goal();
            if (g == game::BotGoal::Plant) planting_bot_ = true;
            if (g == game::BotGoal::Seal) sealing_bot_ = true;
            if (g == game::BotGoal::Save) saving_bot_ = true;
        }
    }

protected:
    void start_bots(GameWorld& w) {
        defs_.load_builtin(w.items());
        director_.on_map_loaded(w, defs_);
    }
    i32 add_bot(GameWorld& w, const char* name, u8 team) {
        const i32 slot = w.add_player(name, team, true);
        REQUIRE(slot >= 0);
        // Hard: since the human-like levels of the 2026-12-16 playtest a Normal bot's wand needs more than the
        // 15 s of a scenario for the retake's two kills and the Seal; the scenarios test plans, not aim.
        director_.add_bot(static_cast<u32>(slot), game::BotDifficulty::Hard,
                          u64{0x9E3779B97F4A7C15} * static_cast<u64>(slot + 1));
        return slot;
    }
    void bot_inputs(GameWorld& w) {
        director_.update(w);
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            if (!director_.has_bot(slot)) continue;
            const game::BotOutput out = director_.think(w, slot);
            if (out.action != game::PlayerAction::None) w.player_action(slot, out.action, out.action_arg);
            w.set_player_cmd(slot, out.cmd);
        }
    }
    bool is_bot(const GameWorld& w, i32 slot) const {
        GRIM_UNUSED(w);
        return slot >= 0 && director_.has_bot(static_cast<u32>(slot));
    }
    bool ended_with(game::RoundEndReason reason, u8 winner) const {
        return round_end_reason_ == static_cast<i32>(reason) && round_winner_ == winner;
    }

    game::BotDefs defs_;
    game::BotDirector director_;
    u32 planted_ = 0, seal_starts_ = 0, sealed_ = 0, bot_kills_ = 0, bot_casts_ = 0;
    i32 round_end_reason_ = -1;
    u32 round_winner_ = 0;
    bool planting_bot_ = false, sealing_bot_ = false, saving_bot_ = false;
};

// A Covenant bot alone: it carries the seed onto Nexus A and plants; the Rift erupts.
class BotPlantDriver final : public BotDriver {
public:
    void start(GameWorld& w) override {
        start_bots(w);
        REQUIRE(add_bot(w, "carrier", game::kTeamCovenant) == 0);
    }
    void inputs(GameWorld& w) override { bot_inputs(w); }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"a Sunder bot carries the seed to Nexus A and plants it", planting_bot_ && planted_ == 1,
                       fmt("plant goal %d, %u plants", planting_bot_ ? 1 : 0, planted_)});
        out.push_back({"the Rift erupts: the Covenant wins the round",
                       ended_with(game::RoundEndReason::Eruption, game::kTeamCovenant),
                       fmt("reason %d, winner %u", round_end_reason_, round_winner_)});
    }
};

// Scripted Covenant humans (god until the plant) and Warden bots: the humans plant, then the
// guards die (`guards_die`: console kills; else they lose god and the bots must kill them).
class BotPostPlantDriver final : public BotDriver {
public:
    BotPostPlantDriver(u32 wardens, bool guard, bool guards_die, bool save = false)
        : wardens_(wardens), guard_(guard), guards_die_(guards_die), save_(save) {}
    void start(GameWorld& w) override {
        start_bots(w);
        REQUIRE(w.add_player("planter", game::kTeamCovenant, false) == 0);
        planter_.slot = 0;
        if (guard_) {
            REQUIRE(w.add_player("guard", game::kTeamCovenant, false) == 1);
            guardian_.slot = 1;
        }
        for (u32 i = 0; i < wardens_; ++i) add_bot(w, i == 0 ? "warden" : "warden2", game::kTeamWardens);
    }
    void inputs(GameWorld& w) override {
        const game::SunderState& s = w.sunder();
        if (w.tick() == 0) {
            w.set_player_cheats(0, game::kEntGod);
            if (guard_) w.set_player_cheats(1, game::kEntGod);
        }
        if (s.phase == game::MatchPhase::RiftPlanted && !after_plant_) {
            after_plant_ = true;
            for (const i32 slot : {planter_.slot, guardian_.slot}) {
                if (slot < 0) continue;
                if (guards_die_) {
                    w.kill_player(static_cast<u32>(slot));
                } else {
                    w.set_player_cheats(static_cast<u32>(slot), 0);
                }
            }
        }
        // After the plant the planter stays near the site (the bots must find it there).
        planter_.send(w, plant_cmd(w, 0, Vec3(-320, 440, 0), &selected_, kBotsNexusA));
        if (guard_) {
            const Vec3 post(-200, 380, 0);
            const Vec3 me = origin_of(w, 1);
            const bool live = s.phase == game::MatchPhase::Live || s.phase == game::MatchPhase::RiftPlanted;
            guardian_.send(w, live && flat_distance(me, post) > 24.0f ? run_to(me, post) : cmd(0.0f));
        }
        bot_inputs(w);
    }
    void observe(const GameWorld& w) override {
        BotDriver::observe(w);
        if (w.sunder().phase == game::MatchPhase::RoundEnd && !round_over_) {
            round_over_ = true;
            for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
                const PlayerComponent* p = w.player(slot);
                if (p && director_.has_bot(slot) && p->alive) ++wardens_alive_;
            }
        }
    }
    void coverage(std::vector<Coverage>& out) const override {
        out.push_back({"the scripted Covenant plants (bots shoot at god-mode humans)", planted_ == 1 && bot_casts_ > 0,
                       fmt("%u plants, %u bot casts", planted_, bot_casts_)});
        if (!guards_die_) {
            out.push_back({"the Warden bots retake: they kill the Covenant guarding the Rift", bot_kills_ >= 2,
                           fmt("%u bot kills", bot_kills_)});
        }
        if (saving_expected()) {
            out.push_back({"too late to Seal: the Warden bot saves instead", saving_bot_ && seal_starts_ == 0,
                           fmt("save goal %d, %u Seal starts", saving_bot_ ? 1 : 0, seal_starts_)});
            out.push_back(
                {"the Rift erupts and the saving bot survives outside the blast",
                 ended_with(game::RoundEndReason::Eruption, game::kTeamCovenant) && wardens_alive_ == 1,
                 fmt("reason %d, winner %u, wardens alive %u", round_end_reason_, round_winner_, wardens_alive_)});
            return;
        }
        out.push_back({"a Warden bot Seals the Rift: the Wardens win by the Seal",
                       sealing_bot_ && sealed_ == 1 && ended_with(game::RoundEndReason::Seal, game::kTeamWardens),
                       fmt("seal goal %d, %u seals, reason %d, winner %u", sealing_bot_ ? 1 : 0, sealed_,
                           round_end_reason_, round_winner_)});
    }

private:
    bool saving_expected() const { return wardens_ == 1 && !guard_ && guards_die_ && save_; }

    u32 wardens_ = 1;
    bool guard_ = false;
    bool guards_die_ = true;
    bool save_ = false;
    Pad planter_, guardian_;
    bool selected_ = false;
    bool after_plant_ = false;
    bool round_over_ = false;
    u32 wardens_alive_ = 0;
};

std::unique_ptr<Driver> make_bot_seal() { return std::make_unique<BotPostPlantDriver>(1, false, true); }
std::unique_ptr<Driver> make_bot_retake() { return std::make_unique<BotPostPlantDriver>(2, true, false); }
std::unique_ptr<Driver> make_bot_save() { return std::make_unique<BotPostPlantDriver>(1, false, true, true); }

template <typename T>
std::unique_ptr<Driver> make() {
    return std::make_unique<T>();
}

constexpr NamedMap kMaps[] = {
    {"corridor", "replay_corridor", corridor_map},
    {"collisions", "replay_collisions", collisions_map},
    {"movers", "replay_movers", movers_map},
    {"spells", "replay_spells", spells_map},
    {"drift", "replay_drift", drift_map},
    {"sunder", "replay_sunder", sunder_map},
    {"arsenal", "replay_arsenal", arsenal_map},
    {"utility", "replay_utility", utility_map},
    {"signatures", "replay_signatures", signatures_map},
    {"minions", "replay_minions", minions_map},
};
constexpr NamedConfig kConfigs[] = {
    {"sunder", sunder_base_config}, {"plant", plant_config},     {"seal", seal_config},
    {"flow", flow_config},          {"arsenal", arsenal_config}, {"signatures", signatures_config},
};
constexpr NamedSpellDefs kSpellDefs[] = {{"content", arsenal_spell_defs}};

}  // namespace

std::span<const NamedMap> scenario_maps() { return kMaps; }
std::span<const NamedConfig> scenario_configs() { return kConfigs; }
std::span<const NamedSpellDefs> scenario_spell_defs() { return kSpellDefs; }

const std::vector<Scenario>& scenarios() {
    static const std::vector<Scenario> list = [] {
        std::vector<Scenario> all = {
            {"bhop_corridor", "replay_corridor",
             "route bot bunny-hopping a corridor (step, block, landing penalty, air strafing), wander bot", 960,
             corridor_map, make<BhopDriver>},
            {"player_collisions", "replay_collisions",
             "players colliding head-on, sliding, pushing, standing on a head; join, leave, console kill, respawn", 640,
             collisions_map, make<CollisionsDriver>},
            {"movers_triggers", "replay_movers",
             "door (touch, crush, reverse), plat with a rider, trigger_push/teleport/hurt, ent_fire light, kill", 960,
             movers_map, make<MoversDriver>},
            {"spells", "replay_spells",
             "fireball (projectile, direct, splash, knockback, self damage, burn), stormcaller (hitscan, falloff, "
             "ward, "
             "hood, lag compensation) on dummies and a moving player",
             960, spells_map, make<SpellsDriver>},
            {"idle_mover_drift", "replay_drift",
             "15 s idle, riders on a cycling lift and plat (numerical drift), idle and strafing dummies", 960,
             drift_map, make<DriftDriver>},
            {"sunder_plant_eruption", "replay_sunder",
             "Sunder: a purchase, the plant at Nexus A, the eruption (blast radius), round income, the next round", 760,
             sunder_map, make<SunderPlantDriver>, plant_config},
            {"sunder_seal", "replay_sunder",
             "Sunder: plant, a Seal cancelled at its 50% checkpoint, resumed and completed", 832, sunder_map,
             make<SunderSealDriver>, seal_config},
            {"sunder_halftime_overtime", "replay_sunder",
             "Sunder: eliminations, halftime side swap and economy reset, overtime (MR1), match end, a new match", 320,
             sunder_map, make<SunderFlowDriver>, flow_config},
            {"arsenal", "replay_arsenal",
             "every held item of items.gdf given and cast at dummies: hitscan, projectiles, bursts, cones, draws, "
             "melee",
             880, arsenal_map, make<ArsenalDriver>, arsenal_config, arsenal_spell_defs},
            {"utility_throws", "replay_utility",
             "the four utilities thrown with the bots' solver: fire on a player, fog puts it out, Thunder parts the "
             "fog, a Sunburst blinds a watcher",
             496, utility_map, make<UtilityDriver>, arsenal_config, arsenal_spell_defs},
            {"signatures", "replay_signatures",
             "M8 signatures: a Barrier rises, blocks a runner and the shots, breaks under fire; the Hex Mark Marks "
             "the runner, its kill refunds the charge",
             960, signatures_map, make<SignaturesDriver>, signatures_config, arsenal_spell_defs},
            {"minions", "replay_minions",
             "M8 Grave Bell: two Skeletons rise, advance, engage and swing; a headshot and body hits kill them", 900,
             minions_map, make<MinionsDriver>, arsenal_config, arsenal_spell_defs},
            {"bots_plant", "replay_bots",
             "Sunder bot (M5): a Covenant bot alone carries the seed onto Nexus A, plants, the Rift erupts", 760,
             bots_map, make<BotPlantDriver>, bots_plant_config},
            {"bots_seal", "replay_bots",
             "Sunder bot (M5): a Warden bot fights a god-mode planter, then walks to the planted Rift and Seals", 960,
             bots_map, make_bot_seal, bots_seal_config},
            {"bots_retake", "replay_bots",
             "Sunder bots (M5): two Warden bots retake a planted Nexus from two Covenant players, then Seal", 960,
             bots_map, make_bot_retake, bots_retake_config},
            {"bots_save", "replay_bots",
             "Sunder bot (M5): too late to Seal, a Warden bot saves (runs, no fight) and survives the eruption", 800,
             bots_map, make_bot_save, bots_save_config},
        };
        scripted_scenarios_append(all);
        return all;
    }();
    return list;
}

game::GameWorldConfig scenario_config(const Scenario& s) { return s.config ? s.config() : game::GameWorldConfig(); }

ScenarioDefinitions::ScenarioDefinitions(const Scenario& s) : active_(s.spell_defs != nullptr) {
    if (active_) game::sv_spells_set_definitions_override(s.spell_defs());
}

ScenarioDefinitions::~ScenarioDefinitions() {
    if (active_) game::sv_spells_set_definitions_override(game::SpellTable::builtin_gdf());
}

const Scenario* find_scenario(const std::string& name) {
    for (const Scenario& s : scenarios()) {
        if (name == s.name) return &s;
    }
    return nullptr;
}

}  // namespace rtest

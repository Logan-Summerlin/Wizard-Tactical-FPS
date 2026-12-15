// The replay golden scenarios (replay_scenarios.h). Each map is built in
// memory; every input goes through the world's recorded input API.
#include "replay_scenarios.h"

#include <cstdarg>
#include <cstdio>

#include "engine/core/string_util.h"
#include "game/server/bot.h"
#include "game/shared/effect_events.h"
#include "game/shared/route.h"
#include "game/shared/status.h"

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
        // Storm: stormcaller (inventory index 1), bursts at dummies at 500/1000/1500 u, the runner, the strafer.
        {
            UserCmd c = cmd(0.0f);
            if (t == 0) c.item_select = 2;
            Vec3 target;
            bool fire = false;
            f32 height = 14.0f;  // chest above the hull centre
            if (t >= 64 && t < 160) fire = dummy_origin(w, 0, &target);
            if (t >= 200 && t < 300) fire = dummy_origin(w, 1, &target);
            if (t >= 340 && t < 440) {
                fire = dummy_origin(w, 2, &target);
                height = 30.0f;  // head: the hood takes it
            }
            if (t >= 480 && t < 600 && player(w, 2) && player(w, 2)->alive) {
                target = origin_of(w, 2);
                height = -24.0f;  // legs: no instant headshot kill, the runner keeps running
                fire = true;
            }
            if (t >= 680 && t < 800) fire = dummy_origin(w, 4, &target);
            if (fire) {
                const Vec3 eye = eye_of(w, 0);
                const Vec3 aim = target + Vec3(0, 0, height);
                c = cmd(aim_yaw(eye, aim), aim_pitch(eye, aim), 0, 0, (t % 6) < 3 ? game::kButtonCast : 0);
                c.fire_fraction = static_cast<u8>((t * 37u) & 0xFF);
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
        out.push_back({"stormcaller bolts (hitscan tracers)", tracers_ >= 20, fmt("%u tracers", tracers_)});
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

template <typename T>
std::unique_ptr<Driver> make() {
    return std::make_unique<T>();
}

}  // namespace

const std::vector<Scenario>& scenarios() {
    static const std::vector<Scenario> list = {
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
         "fireball (projectile, direct, splash, knockback, self damage, burn), stormcaller (hitscan, falloff, ward, "
         "hood, lag compensation) on dummies and a moving player",
         960, spells_map, make<SpellsDriver>},
        {"idle_mover_drift", "replay_drift",
         "15 s idle, riders on a cycling lift and plat (numerical drift), idle and strafing dummies", 960, drift_map,
         make<DriftDriver>},
    };
    return list;
}

const Scenario* find_scenario(const std::string& name) {
    for (const Scenario& s : scenarios()) {
        if (name == s.name) return &s;
    }
    return nullptr;
}

}  // namespace rtest

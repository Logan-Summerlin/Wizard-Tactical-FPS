// Clients that cheat, against a real server (docs/fair-play.md): what a modified client can read, which past it can shoot
// into, how much it can send.
#include <doctest.h>

#include "game/client_net/cl_input.h"
#include "netsim_test_util.h"

using namespace game;
using namespace netsim_test;

namespace {

// One room with a wall across its middle that leaves a passage at each end. There is no visibility data: every place
// is in the PVS of every other.
std::vector<u8> build_wall_map() {
    grim::CollisionBuilder col;
    const f32 h = 256.0f;
    col.add_box(Vec3(-1056, -1056, -32), Vec3(1056, 1056, 0));
    col.add_box(Vec3(-1056, -1056, h), Vec3(1056, 1056, h + 32));
    col.add_box(Vec3(-1056, -1056, 0), Vec3(-1024, 1056, h));
    col.add_box(Vec3(1024, -1056, 0), Vec3(1056, 1056, h));
    col.add_box(Vec3(-1024, -1056, 0), Vec3(1024, -1024, h));
    col.add_box(Vec3(-1024, 1024, 0), Vec3(1024, 1056, h));
    col.add_box(Vec3(-16, -300, 0), Vec3(16, 300, h));
    std::string ents = "{\n\"classname\" \"worldspawn\"\n}\n";
    for (const char* origin : {"-400 0 40", "400 0 40"}) {
        ents += std::string("{\n\"classname\" \"info_player_start\"\n\"origin\" \"") + origin + "\"\n}\n";
    }
    grim::GbspWriter w;
    w.set_source("netsim_room", 0x5EEDC0DE);
    w.set_entities(ents);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    return write_map(w);
}

bool knows(const NetClient& c, u32 slot) {
    for (u32 i = 0; i < c.entity_count(); ++i) {
        if (c.entity(i).number == GameWorld::player_entity_index(slot)) return true;
    }
    return false;
}

// Whether a ray from `eye` reaches any point of a grid on the player's hull.
bool in_sight(const GameWorld& w, Vec3 eye, u32 slot) {
    const Vec3 body = w.player(slot)->pm.origin;
    for (int y = -16; y <= 16; y += 4) {
        for (int z = -32; z <= 36; z += 17) {
            const Vec3 to = body + Vec3(0.0f, static_cast<f32>(y), static_cast<f32>(z));
            if (w.collision().trace_model(0, eye, to, Vec3(), Vec3(), grim::gbsp::kContentsSolid).fraction >= 1.0f) {
                return true;
            }
        }
    }
    return false;
}

struct Peek {
    u32 in_view = 0, missing = 0;      // frames in which the enemy is in the player's view / and the client has none
    u32 behind = 0, behind_known = 0;  // ... in which the player is deep behind the wall / and the client knows
};

// A player runs out from behind the wall, looks at the enemy and runs back, for a while.
Peek peek(f32 lag_ms, f32 loss_pct, bool occlusion) {
    SimOptions o = perfect_network(2);
    o.lag_ms = lag_ms;
    o.loss_pct = loss_pct;
    o.build_map = build_wall_map;
    o.behavior = HeadlessBehavior::Scripted;
    o.occlusion = occlusion;
    Sim sim(o);
    sim.run(1.0);
    GameWorld& w = *sim.world;
    HeadlessClient* runner = nullptr;
    u32 enemy = 0;
    for (const auto& b : sim.bots) {
        const u32 slot = b->client().own_entity() - GameWorld::player_entity_index(0);
        if (w.player(slot)->pm.origin.x < 0.0f) {
            runner = b.get();
        } else {
            enemy = slot;
        }
    }
    REQUIRE(runner != nullptr);
    w.set_player_team(enemy, kTeamWardens);
    w.set_player_team(1 - enemy, kTeamCovenant);
    for (int i = 0; i < 6; ++i) {
        ScriptStep out, back;
        out.ticks = back.ticks = 250;
        out.side = -127;
        back.side = 127;
        REQUIRE((runner->script().add(out) && runner->script().add(back)));
    }
    Peek r;
    sim.run(20.0, [&] {
        const NetClient& c = runner->client();
        if (!c.active() || !c.local_view().valid) return;
        const LocalView& v = c.local_view();
        const bool known = knows(c, enemy);
        if (in_sight(w, v.origin + Vec3(0.0f, 0.0f, v.view_offset), enemy)) {
            ++r.in_view;
            r.missing += known ? 0u : 1u;
        } else if (grim::abs(v.origin.y) < 350.0f) {
            ++r.behind;
            r.behind_known += known ? 1u : 0u;
        }
    });
    return r;
}

}  // namespace

TEST_CASE("fair play: an enemy behind a wall is not sent, and is there before the player can see them") {
    struct Network {
        f32 lag, loss;
    };
    for (const Network& n : {Network{0, 0}, Network{25, 2}, Network{75, 5}}) {
        CAPTURE(n.lag);
        const Peek r = peek(n.lag, n.loss, true);
        CHECK(r.in_view > 200);
        CHECK(r.missing == 0);
        CHECK(r.behind > 200);
        CHECK(r.behind_known == 0);
    }
    const Peek open = peek(0.0f, 0.0f, false);  // sv_occlusion 0
    CHECK(open.missing == 0);
    CHECK(open.behind_known == open.behind);
}

namespace {

// Sends the commands `first`, `first + 1`, ... in one packet, all alike.
void send_cmds(RawClient& c, u32 first, u32 count, UserCmd cmd) {
    NetCmdPacket p;
    p.gamestate_id = c.gamestate_id;
    p.count = static_cast<u8>(count);
    for (u32 i = 0; i < count; ++i) {
        p.cmds[i] = cmd;
        p.cmds[i].command_number = first + i;
    }
    u8 buf[256];
    c.conn.send_unreliable(buf, net_write_cmd_packet(p, buf, sizeof(buf)));
}

const PlayerComponent& player_of(const RawClient& c, u32 index) {
    NetServerClientInfo info;
    REQUIRE(c.sim.server->client_info(index, &info));
    const PlayerComponent* p = c.sim.world->player(static_cast<u32>(info.slot));
    REQUIRE(p);
    return *p;
}

NetServerClientInfo info_of(const Sim& sim, u32 index) {
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(index, &info));
    return info;
}

}  // namespace

TEST_CASE("fair play: a client cannot choose how far into the past it shoots") {
    Sim sim(perfect_network(1));
    RawClient evil(sim);
    evil.begin(kMaxRate);
    u32 number = 1;
    u32 furthest = 0;
    // The view times of a "backtrack": the enemy as they were 0.19 s ago, though newer snapshots have arrived.
    for (u32 i = 0; i < 128; ++i) {
        UserCmd cmd;
        cmd.interp_ticks = 2;
        cmd.tick = sim.world->tick() - 12;
        send_cmds(evil, number++, 1, cmd);
        evil.run(1.0 / 64.0);
        if (i < 32) continue;
        const u32 age = sim.world->tick() - player_of(evil, 1).last_cmd.tick;
        furthest = grim::max(furthest, age);
    }
    CHECK(info_of(sim, 1).cmds_view_clamped > 90);
    CHECK(furthest <= 8);  // the clock's play, and the commands and snapshots on their way

    // The interpolation delay reaches as far back: it is limited, and does not change from shot to shot.
    u32 changes = 0, longest = 0;
    u8 last = player_of(evil, 1).last_cmd.interp_ticks;
    for (u32 i = 0; i < 128; ++i) {
        UserCmd cmd;
        cmd.interp_ticks = static_cast<u8>(i % 2 ? 8 : i % 4);
        cmd.tick = sim.world->tick();
        send_cmds(evil, number++, 1, cmd);
        evil.run(1.0 / 64.0);
        const u8 now = player_of(evil, 1).last_cmd.interp_ticks;
        changes += now != last ? 1u : 0u;
        longest = grim::max(longest, u32{now});
        last = now;
    }
    CHECK(changes <= 2);
    CHECK(longest <= kMaxInterpTicks);
}

TEST_CASE("fair play: more commands than ticks move nobody faster") {
    Sim sim(perfect_network(1));
    RawClient evil(sim);
    evil.begin(kMaxRate);
    UserCmd run;
    run.forward = 127;
    u32 number = 1;
    const Vec3 start = player_of(evil, 1).pm.origin;
    Vec3 last = start;
    f32 fastest = 0.0f;
    for (u32 i = 0; i < 96; ++i) {
        run.tick = sim.world->tick();
        send_cmds(evil, number, 3, run);
        send_cmds(evil, number, 3, run);  // a copy
        number += 3;                      // three times real time
        evil.run(1.0 / 64.0);
        const Vec3 now = player_of(evil, 1).pm.origin;
        fastest = grim::max(fastest, grim::length2d(now - last) * 64.0f);
        last = now;
    }
    const NetServerClientInfo info = info_of(sim, 1);
    CHECK(fastest <= sim.world->move_vars().maxspeed + 1.0f);
    CHECK(info.cmds_executed <= sim.world->tick());
    CHECK(info.cmds_overflow > 100);
    CHECK(info.cmds_redundant >= 96 * 3);
}

TEST_CASE("fair play: the client of a kicked player is told why, the others play on") {
    Sim sim(perfect_network(2));
    sim.run(1.0);
    const u32 slot = sim.bots[1]->client().own_entity() - GameWorld::player_entity_index(0);
    sim.server->kick_player(kMaxPlayers - 1, "nobody is there");
    CHECK(sim.server->active_count() == 2);
    sim.server->kick_player(slot, "suspected cheating");
    sim.run(0.5);
    CHECK(sim.world->player(slot) == nullptr);
    CHECK(sim.bots[1]->client().state() == NetClientState::Disconnected);
    CHECK(std::string(sim.bots[1]->client().disconnect_text()).find("suspected cheating") != std::string::npos);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
}

TEST_CASE("fair play: a client that floods the server is held back, then disconnected") {
    Sim sim(perfect_network(1));
    RawClient evil(sim);
    evil.begin(kMaxRate);
    UserCmd cmd;
    u32 number = 1;
    for (u32 i = 0; i < 64; ++i) {
        for (u32 k = 0; k < 8; ++k) {
            cmd.tick = sim.world->tick();
            send_cmds(evil, number++, 1, cmd);
        }
        evil.run(1.0 / 64.0);
    }
    CHECK(info_of(sim, 1).messages_flooded > 0);
    CHECK(info_of(sim, 1).cmd_packets <= 2 * 256 + 8);
    CHECK_FALSE(evil.closed);
    for (u32 i = 0; i < 640 && !evil.closed; ++i) {
        for (u32 k = 0; k < 8; ++k) send_cmds(evil, number++, 1, cmd);
        evil.run(1.0 / 64.0);
    }
    CHECK(evil.closed);
    CHECK(sim.server->active_count() == 1);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
}

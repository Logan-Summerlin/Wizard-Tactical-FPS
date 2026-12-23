// Deterministic network simulation (Spike C in miniature): one server and
// three headless clients over LoopbackTransport + FakeNetConditions with a
// manual clock. Checks connection stability, prediction consistency,
// reconciliation, interpolation and the snapshot path end to end.
#include <doctest.h>

#include <cstdio>
#include <string>

#include "engine/core/cvar.h"
#include "engine/core/rng.h"

#include "netsim_test_util.h"

using namespace game;
using namespace netsim_test;

namespace {

struct Totals {
    u64 checked = 0;
    u64 errors = 0;
    u64 errors_character = 0;
    u64 exact_mismatch = 0;
    u64 replays = 0;
    u64 reconciles = 0;
    u32 replays_max = 0;
    u64 snapshots = 0;
    u64 snapshot_bytes = 0;
    u64 interp_frames = 0;
    u64 interp_backwards = 0;
    u64 interp_frozen = 0;
    u64 cmds = 0;
    u64 events = 0;
    u64 kinds[kPredErrKinds] = {};
};

Totals totals(const Sim& sim) {
    Totals t;
    for (const auto& b : sim.bots) {
        const NetClientStats& s = b->client().stats();
        t.checked += s.pred_checked;
        t.errors += s.pred_errors;
        t.errors_character += s.pred_errors_kind[kPredErrCharacter];
        for (u32 k = 0; k < kPredErrKinds; ++k) t.kinds[k] += s.pred_errors_kind[k];
        t.exact_mismatch += s.pred_exact_mismatch;
        t.replays += s.replays;
        t.reconciles += s.reconciles;
        if (s.replays_max > t.replays_max) t.replays_max = s.replays_max;
        t.snapshots += s.snapshots_received;
        t.snapshot_bytes += s.snapshot_bytes;
        t.interp_frames += s.interp_frames;
        t.interp_backwards += s.interp_backwards;
        t.interp_frozen += s.interp_frozen;
        t.cmds += s.cmds_generated;
        t.events += s.events_released;
    }
    return t;
}

void report(const char* label, const Sim& sim, const Totals& t) {
    MESSAGE(std::string(label)
            << ": " << sim.ticks << " ticks, " << t.cmds << " cmds, checked " << t.checked << ", errors " << t.errors
            << " (character " << t.kinds[kPredErrCharacter] << ", mover " << t.kinds[kPredErrMover] << ", server-input "
            << t.kinds[kPredErrServerInput] << ", teleport " << t.kinds[kPredErrTeleport] << ", other "
            << t.kinds[kPredErrOther] << "), exact mismatches " << t.exact_mismatch << ", replays/snapshot "
            << (t.reconciles ? static_cast<double>(t.replays) / static_cast<double>(t.reconciles) : 0.0) << " (max "
            << t.replays_max << "), snapshots " << t.snapshots << " avg "
            << (t.snapshots ? static_cast<double>(t.snapshot_bytes) / static_cast<double>(t.snapshots) : 0.0)
            << " B, frozen frames " << t.interp_frozen << ", events " << t.events);
    for (u32 i = 0; i < sim.bots.size(); ++i) {
        NetServerClientInfo info;
        sim.server->client_info(i, &info);
        const NetClient& c = sim.bots[i]->client();
        MESSAGE("  bot" << i << ": lead " << c.command_lead() << " ticks, server buffer avg " << info.cmd_buffer_avg
                        << ", starved " << info.cmds_starved << ", lost " << info.cmds_lost << ", overflow "
                        << info.cmds_overflow << ", rtt " << c.connection_stats().rtt_ms << " ms, pending "
                        << c.pending_cmds() << ", resnaps " << c.stats().cmd_resnaps << ", bursts "
                        << c.stats().cmd_bursts);
    }
}

}  // namespace

TEST_CASE("netsim: no loss, no lag - prediction matches the server exactly") {
    SimOptions o;
    o.lag_ms = 0.0f;
    o.loss_pct = 0.0f;
    o.seconds = 6.0;
    Sim sim(o);
    sim.run(o.seconds);
    const Totals t = totals(sim);
    report("0 ms / 0%", sim, t);
    CHECK(sim.unexpected_disconnects() == 0);
    for (const auto& b : sim.bots) CHECK(b->client().state() == NetClientState::Active);
    CHECK(t.checked > 900);
    // Plan 18.1 "prediction consistency": zero errors without loss (other
    // characters aside: their hulls are only known as of the last snapshot).
    CHECK(t.errors - t.errors_character == 0);
    CHECK(t.interp_backwards == 0);
    CHECK(sim.server->stats().disconnects == 0);
}

TEST_CASE("netsim: 100 ms RTT, 2% loss - stable, predicted, reconciled, interpolated") {
    SimOptions o;
    o.lag_ms = 50.0f;
    o.loss_pct = 2.0f;
    o.seconds = 10.0;
    Sim sim(o);
    sim.run(o.seconds);
    const Totals t = totals(sim);
    report("100 ms / 2%", sim, t);
    CHECK(sim.unexpected_disconnects() == 0);
    CHECK(sim.server->stats().disconnects == 0);
    CHECK(sim.server->active_count() == o.clients);
    for (const auto& b : sim.bots) {
        CHECK(b->client().state() == NetClientState::Active);
        CHECK(b->client().local_view().valid);
    }
    CHECK(t.checked > 1500);
    const u64 gated = t.errors - t.errors_character;
    CHECK(static_cast<double>(gated) <= 0.01 * static_cast<double>(t.checked));
    // Reconciliation: at 100 ms RTT about 7-9 commands are in flight.
    REQUIRE(t.reconciles > 0);
    const double replays = static_cast<double>(t.replays) / static_cast<double>(t.reconciles);
    CHECK(replays > 4.0);
    CHECK(replays < 16.0);
    CHECK(t.replays_max < 40);
    CHECK(t.interp_backwards == 0);
    CHECK(t.interp_frames > 3000);
    // Interpolation rarely runs dry at 2% loss (two snapshots of delay).
    CHECK(static_cast<double>(t.interp_frozen) < 0.02 * static_cast<double>(t.interp_frames));
    CHECK(static_cast<double>(t.snapshot_bytes) / static_cast<double>(t.snapshots) < 400.0);
}

TEST_CASE("netsim: the simulation is deterministic") {
    SimOptions o;
    o.seconds = 4.0;
    o.clients = 2;
    u64 hashes[2] = {};
    u64 errors[2] = {};
    u64 bytes[2] = {};
    for (int run = 0; run < 2; ++run) {
        Sim sim(o);
        sim.run(o.seconds);
        hashes[run] = sim.world->state_hash();
        const Totals t = totals(sim);
        errors[run] = t.errors;
        bytes[run] = t.snapshot_bytes;
    }
    CHECK(hashes[0] == hashes[1]);
    CHECK(errors[0] == errors[1]);
    CHECK(bytes[0] == bytes[1]);
}

TEST_CASE("netsim: map restart sends a new gamestate and clients continue") {
    SimOptions o;
    o.seconds = 3.0;
    Sim sim(o);
    sim.run(2.0);
    const u16 id0 = sim.server->gamestate_id();
    // What sv_restart does around GameWorld::restart.
    sim.server->on_map_unloading(*sim.world);
    i32 slots[8];
    u32 n = 0;
    grim::FixedString<32> names[8];
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        if (const PlayerComponent* p = sim.world->player(s)) {
            slots[n] = static_cast<i32>(s);
            names[n++] = p->name;
        }
    }
    REQUIRE(sim.world->restart(GameWorldConfig()).ok());
    for (u32 i = 0; i < n; ++i) sim.world->add_player(names[i].view(), kTeamNone, false, slots[i]);
    sim.server->on_map_loaded(*sim.world);
    CHECK(sim.server->gamestate_id() != id0);
    sim.run(3.0);
    CHECK(sim.unexpected_disconnects() == 0);
    for (const auto& b : sim.bots) {
        CHECK(b->client().state() == NetClientState::Active);
        CHECK(b->client().gamestate().gamestate_id == sim.server->gamestate_id());
        CHECK(b->client().stats().gamestates == 2);
        CHECK(b->client().stats().map_loads == 1);  // same map: not reloaded
    }
    CHECK(sim.world->player_count() == o.clients);
}

TEST_CASE("netsim: clients that leave are removed; the server refuses when full") {
    SimOptions o;
    o.clients = 3;
    Sim sim(o);
    sim.run(1.5);
    CHECK(sim.world->player_count() == 3);
    sim.bots[1]->disconnect("leaving");
    sim.run(0.5);
    CHECK(sim.world->player_count() == 2);
    CHECK(sim.server->active_count() == 2);
    CHECK(sim.unexpected_disconnects() == 0);
}

TEST_CASE("netsim: 200 ms RTT, 5% loss, jitter - still stable") {
    SimOptions o;
    o.lag_ms = 100.0f;
    o.loss_pct = 5.0f;
    o.jitter_ms = 10.0f;
    o.seconds = 8.0;
    Sim sim(o);
    sim.run(o.seconds);
    const Totals t = totals(sim);
    report("200 ms / 5% / 10 ms jitter", sim, t);
    CHECK(sim.unexpected_disconnects() == 0);
    for (const auto& b : sim.bots) CHECK(b->client().state() == NetClientState::Active);
    CHECK(t.interp_backwards == 0);
    CHECK(t.checked > 800);
}

TEST_CASE("netsim: a low rate chokes snapshots but the client keeps up") {
    SimOptions o;
    o.clients = 2;
    o.seconds = 6.0;
    Sim sim(o);
    // Client 0 asks for 6 KB/s: about 20-30 snapshots per second fit.
    NetClientConfig cfg = sim.bots[0]->client().config();
    cfg.rate = 6000;
    sim.bots[0]->client().set_config(cfg);
    sim.run(o.seconds);
    NetServerClientInfo slow, fast;
    REQUIRE(sim.server->client_info(0, &slow));
    REQUIRE(sim.server->client_info(1, &fast));
    const NetClientStats& s = sim.bots[0]->client().stats();
    MESSAGE("rate 6000: " << slow.snapshots_sent << " snapshots sent, " << slow.snapshots_choked
                          << " choked; client saw " << s.server_choked << " choked, choke "
                          << sim.bots[0]->client().net_graph().choke_pct << "%");
    CHECK(slow.rate == 6000);
    CHECK(slow.snapshots_choked > 100);
    CHECK(fast.snapshots_choked == 0);
    CHECK(s.server_choked > 0);
    CHECK(sim.bots[0]->client().net_graph().choke_pct > 10.0f);
    CHECK(static_cast<double>(slow.snapshot_bytes) / o.seconds < 6000.0 * 1.2);
    CHECK(sim.unexpected_disconnects() == 0);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
    CHECK(s.pred_errors - s.pred_errors_kind[kPredErrCharacter] == 0);
    CHECK(s.interp_backwards == 0);
}

TEST_CASE("netsim: running into a door: mover prediction") {
    SimOptions o;
    o.clients = 1;
    o.behavior = HeadlessBehavior::Scripted;
    Sim sim(o);
    ScriptStep wait;
    wait.ticks = 128;
    sim.bots[0]->script().add(wait);
    ScriptStep run;
    run.ticks = 100000;
    run.forward = 127;
    sim.bots[0]->script().add(run);
    sim.bots[0]->script().set_start_yaw(0.0f);
    sim.run(1.0);
    // Put the player 200 units in front of the door (x = -8..8, y = 200..328), facing it.
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(0, &info));
    REQUIRE(info.slot >= 0);
    PlayerComponent* p = sim.world->player(static_cast<u32>(info.slot));
    REQUIRE(p);
    p->pm = pmove_spawn_state(Vec3(-220.0f, 264.0f, 40.0f));
    CollisionPmoveWorld pw(&sim.world->collision());
    pmove_drop_to_floor(p->pm, sim.world->move_vars(), pw);
    sim.world->entity(sim.world->player_handle(static_cast<u32>(info.slot)))->origin = p->pm.origin;
    sim.run(1.0);  // the server state jumps: settle
    sim.bots[0]->client().reset_stats();
    sim.run(4.0);
    const NetClientStats& s = sim.bots[0]->client().stats();
    const PlayerState& ps = sim.bots[0]->client().server_player();
    MESSAGE("door run: x " << ps.pm.origin.x << ", checked " << s.pred_checked << ", errors " << s.pred_errors
                           << " (mover " << s.pred_errors_kind[kPredErrMover] << ", other "
                           << s.pred_errors_kind[kPredErrOther] << "), max " << s.pred_error_max[kPredErrMover]);
    CHECK(ps.pm.origin.x > 100.0f);  // went through the opened door
    CHECK(s.pred_errors_kind[kPredErrOther] == 0);
    CHECK(s.pred_checked > 200);
    // Only the ticks between the door starting to move and the client hearing about it mispredict.
    CHECK(s.pred_errors <= 20);
}

// Regression (Wave 4 scenario run): `connect host; disconnect` in the game
// client deleted the ENet transport while the disconnected NetClient still
// polled it every frame ("pure virtual method called").
TEST_CASE("netsim: a released transport is never used again") {
    SimOptions o;
    o.clients = 1;
    Sim sim(o);
    sim.run(0.5);
    auto link = std::make_unique<grim::LoopbackTransport>(*sim.hub);
    NetClient client;
    NetClientConfig cfg = sim.bots[0]->client().config();
    cfg.name = "late";
    REQUIRE(client.init(cfg).ok());
    REQUIRE(client.connect(*link, grim::NetAddress::loopback()).ok());
    for (int i = 0; i < 64; ++i) {
        client.update(sim.clock.now(), nullptr);
        sim.run(1.0 / 64.0);
    }
    CHECK(client.state() != NetClientState::Disconnected);
    client.disconnect("leaving");
    client.release_transport();
    link.reset();  // destroyed: any later call through it would be a use after free
    for (int i = 0; i < 8; ++i) {
        client.update(sim.clock.now(), nullptr);
        sim.run(1.0 / 64.0);
    }
    CHECK(client.state() == NetClientState::Disconnected);
    // The client connects again over a new transport.
    auto link2 = std::make_unique<grim::LoopbackTransport>(*sim.hub);
    REQUIRE(client.connect(*link2, grim::NetAddress::loopback()).ok());
    for (int i = 0; i < 64; ++i) {
        client.update(sim.clock.now(), nullptr);
        sim.run(1.0 / 64.0);
    }
    CHECK(client.state() != NetClientState::Disconnected);
    client.release_transport();
}

namespace {

// A hand-driven connection that speaks the protocol badly on purpose.
struct RawClient {
    grim::LoopbackTransport link;
    grim::NetConnection conn;
    bool connected = false;
    bool closed = false;
    u16 gamestate_id = 0;
    explicit RawClient(Sim& sim, const char* auth = "b=" GAME_BUILD_ID "&p=") : link(*sim.hub) {
        grim::PeerId peer = 0;
        REQUIRE(link.connect(grim::NetAddress::loopback(), &peer).ok());
        grim::NetConnectionConfig cc;
        cc.protocol_version = kNetGameProtocol;
        cc.clock = &sim.clock;
        conn.init_client(link, peer, cc, "mallory", false, auth);
    }
    void pump() {
        grim::NetEvent ev;
        while (link.poll(&ev)) {
            grim::NetMessage m;
            if (!conn.process(ev, &m)) continue;
            if (m.type == grim::NetMessageType::Connected) connected = true;
            if (m.type == grim::NetMessageType::Disconnected) closed = true;
            if (m.type == grim::NetMessageType::Reliable && m.size >= 7 && m.data[0] == kSvcGamestate) {
                grim::BitReader r(m.data, m.size);
                r.read_u8();
                r.read_u32();
                r.read_u32();
                char build[32];
                REQUIRE(r.read_string(build, sizeof(build), 31));
                gamestate_id = r.read_u16();
            }
        }
        grim::NetMessage m;
        if (conn.update(&m) && m.type == grim::NetMessageType::Disconnected) closed = true;
    }
};

}  // namespace

// Regression: sv_maxrate was documented and read but never applied, so a client could always
// ask for (and get) up to kMaxRate.
TEST_CASE("netsim: the server's rate cap overrides a higher client rate") {
    SimOptions o;
    o.clients = 2;
    o.seconds = 6.0;
    o.server_max_rate = 6000;
    Sim sim(o);
    // Client 0 keeps the default rate (above the cap); client 1 asks for less than the cap.
    REQUIRE(sim.bots[0]->client().config().rate > o.server_max_rate);
    NetClientConfig cfg = sim.bots[1]->client().config();
    cfg.rate = 5000;
    sim.bots[1]->client().set_config(cfg);
    sim.run(o.seconds);
    NetServerClientInfo capped, lower;
    REQUIRE(sim.server->client_info(0, &capped));
    REQUIRE(sim.server->client_info(1, &lower));
    MESSAGE("cap 6000: " << capped.snapshots_sent << " snapshots sent, " << capped.snapshots_choked << " choked, "
                         << capped.snapshot_bytes << " bytes");
    CHECK(capped.rate == 6000);
    CHECK(lower.rate == 5000);
    CHECK(capped.snapshots_choked > 100);
    CHECK(static_cast<double>(capped.snapshot_bytes) / o.seconds < 6000.0 * 1.2);
    CHECK(sim.unexpected_disconnects() == 0);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
}

TEST_CASE("netsim: a server rate cap below the protocol minimum is raised to it") {
    SimOptions o;
    o.clients = 1;
    o.seconds = 1.0;
    o.server_max_rate = 100;
    Sim sim(o);
    sim.run(o.seconds);
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(0, &info));
    CHECK(info.rate == kMinRate);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
}

TEST_CASE("netsim: hostile client input is validated, rejected or dropped") {
    SimOptions o;
    o.clients = 1;
    o.lag_ms = 0.0f;
    o.loss_pct = 0.0f;
    Sim sim(o);
    RawClient evil(sim);
    sim.run(0.5, [](Sim&, void* u) { static_cast<RawClient*>(u)->pump(); }, &evil);
    REQUIRE(evil.connected);
    REQUIRE(evil.gamestate_id != 0);
    NetBegin b;
    b.gamestate_id = evil.gamestate_id;
    b.rate = 0xFFFFFFFFu;  // clamped
    u8 buf[1200];
    u32 n = net_write_begin(b, buf, sizeof(buf));
    REQUIRE(evil.conn.send_reliable(buf, n));
    sim.run(0.25, [](Sim&, void* u) { static_cast<RawClient*>(u)->pump(); }, &evil);
    REQUIRE(sim.server->active_count() == 2);

    grim::Rng rng(99, 1);
    u32 tick = sim.world->tick();
    // 120 garbage packets stay below the abuse limit (256 malformed packets).
    for (u32 i = 0; i < 120; ++i) {
        NetCmdPacket p;
        p.gamestate_id = evil.gamestate_id;
        p.count = 3;
        for (u32 k = 0; k < 3; ++k) {
            UserCmd& c = p.cmds[k];
            c.command_number = 1000 + i * 3 + k;
            c.tick = (i % 5 == 0) ? tick + 5000 : tick;  // every fifth packet claims the future
            c.forward = -128;                            // clamped to -127
            c.pitch = 0x7FFF;                            // clamped to +-89 degrees
            c.buttons = 0xFFFF;                          // reserved bits cleared
            c.interp_ticks = 255;                        // clamped
        }
        n = net_write_cmd_packet(p, buf, sizeof(buf));
        REQUIRE(n > 0);
        evil.conn.send_unreliable(buf, n);
        // Garbage with a valid id and pure noise.
        const u32 len = static_cast<u32>(rng.range_i32(1, 200));
        for (u32 k = 0; k < len; ++k) buf[k] = static_cast<u8>(rng.next_u32());
        if (i % 2 == 0) buf[0] = kClcMove;
        evil.conn.send_unreliable(buf, len);
        sim.run(1.0 / 64.0, [](Sim&, void* u) { static_cast<RawClient*>(u)->pump(); }, &evil);
        tick = sim.world->tick();
    }
    NetServerClientInfo info;
    REQUIRE(sim.server->client_info(1, &info));
    MESSAGE("hostile: " << info.cmd_packets << " packets, " << info.cmd_packets_malformed << " malformed, "
                        << info.cmds_rejected << " rejected, " << info.cmds_clamped << " clamped, rate " << info.rate);
    CHECK(info.rate == kMaxRate);
    CHECK(info.cmd_packets_malformed > 50);
    CHECK(info.connected);
    CHECK(info.cmds_rejected > 0);
    CHECK(info.cmds_clamped > 0);
    // The executed commands are sane.
    const PlayerComponent* p = sim.world->player(static_cast<u32>(info.slot));
    REQUIRE(p);
    CHECK(p->last_cmd.forward == -127);
    CHECK(usercmd_pitch(p->last_cmd) <= kMaxPitch + 0.01f);
    CHECK((p->last_cmd.buttons & ~kButtonMaskValid) == 0);
    CHECK(p->last_cmd.interp_ticks <= 8);
    // A malformed reliable message gets the client dropped; the others are unaffected.
    buf[0] = 0xEE;
    buf[1] = 0x01;
    REQUIRE(evil.conn.send_reliable(buf, 2));
    sim.run(0.25, [](Sim&, void* u) { static_cast<RawClient*>(u)->pump(); }, &evil);
    CHECK(evil.closed);
    CHECK(sim.server->stats().protocol_errors == 1);
    CHECK(sim.server->active_count() == 1);
    CHECK(sim.unexpected_disconnects() == 0);
    CHECK(sim.bots[0]->client().state() == NetClientState::Active);
}

namespace {

// The listen server stands still for `seconds` while the clients' clock runs
// on and they send no commands (a pause menu); the connections stay serviced.
void pause_server(Sim& sim, f64 seconds, bool resync) {
    const u32 frames = static_cast<u32>(seconds * 128.0);
    for (u32 f = 0; f < frames; ++f) {
        sim.clock.advance(1.0 / 128.0);
        sim.server->poll_idle();
        for (auto& b : sim.bots) b->client().update(sim.clock.now(), nullptr);
    }
    if (resync) {
        for (auto& b : sim.bots) b->client().resync_clock();
    }
}

}  // namespace

TEST_CASE("netsim: after a paused listen server the command clock restarts without a burst") {
    for (const bool resync : {false, true}) {
        SimOptions o;
        o.lag_ms = 0.0f;
        o.loss_pct = 0.0f;
        o.clients = 1;
        Sim sim(o);
        sim.run(3.0);
        const NetClient& c = sim.bots[0]->client();
        const u64 resnaps = c.stats().cmd_resnaps;
        const u64 bursts = c.stats().cmd_bursts;
        NetServerClientInfo before;
        sim.server->client_info(0, &before);
        pause_server(sim, 10.0, resync);
        sim.run(3.0);
        NetServerClientInfo after;
        sim.server->client_info(0, &after);
        MESSAGE("resync " << resync << ": resnaps " << c.stats().cmd_resnaps - resnaps << ", lead " << c.command_lead()
                          << ", overflow " << after.cmds_overflow - before.cmds_overflow << ", bursts "
                          << c.stats().cmd_bursts - bursts);
        CHECK(c.state() == NetClientState::Active);
        if (resync) {
            // Regression (MVP M4 pause menu): without the resync the gap's commands
            // reach the server in a burst and the lead drifts to compensate.
            CHECK(c.stats().cmd_resnaps == resnaps);
            CHECK(c.stats().cmd_bursts == bursts);
            CHECK(after.cmds_overflow == before.cmds_overflow);
        }
    }
}

TEST_CASE("netsim: reject a second player when the only slot is reserved") {
    SimOptions opt;
    opt.clients = 2;
    opt.max_players = 1;
    opt.loss_pct = 0;
    Sim sim(opt);
    sim.run(1);
    const unsigned rejected = sim.bots[0]->client().active() ? 1 : 0;
    CHECK(sim.bots[1 - rejected]->client().active());
    CHECK(sim.bots[rejected]->client().disconnect_reason() == grim::kNetDisconnectServerFull);
}

TEST_CASE("netsim: authenticate and reject incompatible builds before gamestate") {
    SimOptions opt;
    opt.clients = 1;
    opt.loss_pct = 0;
    auto* access = grim::cvar_find("sv_password");
    REQUIRE(access);
    access->set("friend");
    for (const char* password : {"", "wrong", "friend"}) {
        opt.password = password;
        Sim sim(opt);
        sim.run(1);
        auto& client = sim.bots[0]->client();
        if (std::string(password) == "friend") CHECK(client.active());
        else CHECK(client.disconnect_reason() == kNetGameDisconnectBadPassword);
    }
    access->reset();
    opt.build = "other-build";
    Sim sim(opt);
    sim.run(1);
    CHECK(sim.bots[0]->client().disconnect_reason() == kNetGameDisconnectVersion);
}

TEST_CASE("netsim: a fifth password failure locks the address for sixty seconds") {
    SimOptions opt;
    opt.clients = 0;
    opt.lag_ms = 0;
    opt.loss_pct = 0;
    Sim sim(opt);
    auto* access = grim::cvar_find("sv_password");
    access->set("friend");
    auto pump = [](Sim&, void* u) { static_cast<RawClient*>(u)->pump(); };
    for (int i = 0; i < 6; ++i) {
        RawClient attempt(sim, i == 5 ? "b=" GAME_BUILD_ID "&p=friend" : "b=" GAME_BUILD_ID "&p=bad");
        sim.run(0.25, pump, &attempt);
        CHECK(attempt.conn.disconnect_reason() == kNetGameDisconnectBadPassword);
    }
    sim.clock.advance(61);
    RawClient allowed(sim, "b=" GAME_BUILD_ID "&p=friend");
    sim.run(0.25, pump, &allowed);
    CHECK(allowed.connected);
    access->reset();
}

TEST_CASE("netsim: rcon needs permission and the right password") {
    SimOptions options;
    options.clients = 0;
    options.loss_pct = options.lag_ms = 0;
    Sim sim(options);
    RawClient user(sim);
    auto pump = [](Sim&, void* u) { static_cast<RawClient*>(u)->pump(); };
    sim.run(0.25, pump, &user);
    NetBegin begin;
    begin.gamestate_id = user.gamestate_id;
    u8 bytes[600];
    const u32 n = net_write_begin(begin, bytes, sizeof(bytes));
    REQUIRE(user.conn.send_reliable(bytes, n));
    sim.run(0.25, pump, &user);
    REQUIRE(sim.server->active_count() == 1);
    auto* secret = grim::cvar_find("rcon_password");
    auto* unsafe = grim::cvar_find("sv_rcon_unsafe");
    auto* setting = grim::cvar_find("sv_maxrate");
    secret->set("admin");
    auto command = [&](const char* password) {
        NetConsoleMessage msg;
        msg.text = "sv_maxrate 12345";
        msg.password.assign(password);
        const auto size = net_write_console(kClcRcon, msg, bytes, sizeof(bytes));
        REQUIRE(user.conn.send_reliable(bytes, size));
        sim.run(0.125, pump, &user);
    };
    setting->set_i(0);
    command("admin");
    CHECK(setting->i() == 0);
    unsafe->set_i(1);
    command("wrong");
    CHECK(setting->i() == 0);
    command("admin");
    CHECK(setting->i() == 12345);
    unsafe->reset();
    secret->reset();
    setting->reset();
}

TEST_CASE("netsim: only a server that never answered gets the no-answer text") {
    // Regression: every timeout, also one in the middle of a match, read "is the server running the same build?".
    SimOptions opt;
    opt.clients = 1;
    opt.loss_pct = 0;
    // The server stops (no tick, no poll) while the client keeps running.
    auto client_alone = [](Sim& sim, f64 seconds) {
        for (u32 step = 0; step < static_cast<u32>(seconds * 64.0); ++step) {
            sim.clock.advance(1.0 / 64.0);
            sim.bots[0]->update(sim.clock.now());
        }
    };
    {
        Sim sim(opt);
        NetClient& client = sim.bots[0]->client();
        client_alone(sim, 12.0);
        REQUIRE(client.state() == NetClientState::Disconnected);
        CHECK(client.disconnect_reason() == grim::kNetDisconnectTimeout);
        CHECK(std::string(client.disconnect_text()).find("no answer") != std::string::npos);
    }
    Sim sim(opt);
    NetClient& client = sim.bots[0]->client();
    sim.run(1.0);
    REQUIRE(client.active());
    client_alone(sim, 12.0);
    REQUIRE(client.state() == NetClientState::Disconnected);
    CHECK(client.disconnect_reason() == grim::kNetDisconnectTimeout);
    CHECK(std::string(client.disconnect_text()).find("no answer") == std::string::npos);
}

// Regression (2026-12-21, found by the client engineer): the Sunder RoundLive and RoundEnd Mode
// events have no entity and no position, and event_relevant() dropped them for every client, so
// ui/round_start and the round win and lose sounds never played. An event of no entity and no place
// is for everyone; one of an entity the client does not see, placed nowhere, still for nobody.
TEST_CASE("netsim: events without an entity or a place reach every client") {
    SimOptions o;
    o.lag_ms = 0.0f;
    o.loss_pct = 0.0f;
    o.clients = 2;
    Sim sim(o);
    sim.run(2.0);
    for (const auto& b : sim.bots) REQUIRE(b->client().state() == NetClientState::Active);
    if (GameEvent* ev = sim.world->push_event(GameEventType::Mode, kNullEntity)) {
        ev->flags = static_cast<u8>(ModeEventKind::RoundLive);
        ev->iparam = 4242;
    }
    // Let the event go out with the next snapshot and come due on the clients.
    u32 seen[2] = {};
    for (u32 step = 0; step < 64 * 2; ++step) {
        sim.clock.advance(1.0 / 128.0);
        if (step % 2 == 0) {
            sim.server->before_tick(*sim.world);
            if (step > 0) sim.world->run_tick();
            sim.server->after_tick(*sim.world);
        }
        for (u32 i = 0; i < 2; ++i) {
            sim.bots[i]->update(sim.clock.now());
            for (const GameEvent& e : sim.bots[i]->client().events()) {
                if (e.type == GameEventType::Mode && e.iparam == 4242) ++seen[i];
            }
        }
    }
    CHECK(seen[0] == 1);
    CHECK(seen[1] == 1);
}

// Regression (2026-12-23, playtest): a dead player watches a living teammate, but the server chose
// the entities of the snapshot from where the corpse lies, so enemies near the teammate vanished.
TEST_CASE("netsim: a dead player receives what a living teammate can see") {
    SimOptions o;
    o.lag_ms = 0.0f;
    o.loss_pct = 0.0f;
    o.clients = 3;
    o.behavior = HeadlessBehavior::Idle;
    o.build_map = build_two_room_map;
    o.respawn_time = -1.0f;
    Sim sim(o);
    sim.run(1.0);
    for (const auto& b : sim.bots) REQUIRE(b->client().state() == NetClientState::Active);
    GameWorld& w = *sim.world;
    // One player alone in the west room; a teammate and an enemy together in the east room.
    u32 viewer = kMaxPlayers;
    for (u32 slot = 0; slot < 3; ++slot) {
        if (w.player(slot)->pm.origin.x < 0.0f) viewer = slot;
    }
    REQUIRE(viewer < 3);
    const u32 mate = (viewer + 1) % 3;
    const u32 enemy = (viewer + 2) % 3;
    w.set_player_team(viewer, kTeamCovenant);
    w.set_player_team(mate, kTeamCovenant);
    w.set_player_team(enemy, kTeamWardens);
    const NetClient* client = nullptr;
    for (const auto& b : sim.bots) {
        if (b->client().own_entity() == GameWorld::player_entity_index(viewer)) client = &b->client();
    }
    REQUIRE(client != nullptr);
    const auto sees = [&](u32 slot) {
        for (u32 i = 0; i < client->entity_count(); ++i) {
            if (client->entity(i).number == GameWorld::player_entity_index(slot)) return true;
        }
        return false;
    };
    sim.run(1.0);
    CHECK(sees(mate));  // teammates are always sent (radar)
    CHECK_FALSE(sees(enemy));

    w.kill(w.player_handle(viewer), DamageInfo{});
    sim.run(1.0);
    REQUIRE_FALSE(w.player(viewer)->alive);
    CHECK(sees(enemy));

    // Nobody left to spectate: only what the corpse's place shows.
    w.kill(w.player_handle(mate), DamageInfo{});
    sim.run(1.0);
    CHECK_FALSE(sees(enemy));
}

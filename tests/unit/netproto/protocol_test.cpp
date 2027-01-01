// The game protocol messages (game/shared/net_protocol.h, net_snapshot.h): sizes, limits and what happens when a snapshot
// is full. The exact round trip of every message and hostile input are checked by the netproto and snapshot fuzz targets.
#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "game/shared/sunder.h"
#include "netproto_test_util.h"

using namespace game;
using namespace netproto_test;

namespace {

// A snapshot buffer with the encoder's frame record and the decoder's output.
struct SnapshotIo {
    std::vector<u8> bytes = std::vector<u8>(kNetGamePayloadBytes);
    std::vector<SnapshotEntity> frame = std::vector<SnapshotEntity>(kMaxSnapshotEntities);
    std::vector<SnapshotEntity> decoded = std::vector<SnapshotEntity>(kMaxSnapshotEntities);
    std::unique_ptr<SnapshotDecodeOutput> out = std::make_unique<SnapshotDecodeOutput>();
    SnapshotEncodeResult sent;

    void write(const SnapshotEncodeInput& in) {
        sent = net_write_snapshot(in, bytes.data(), static_cast<u32>(bytes.size()), frame.data(), kMaxSnapshotEntities);
        REQUIRE(sent.bytes > 0);
    }
    void read(const SnapshotDecodeInput& in = SnapshotDecodeInput{}) {
        REQUIRE(net_read_snapshot(bytes.data(), sent.bytes, in, out.get(), decoded.data(), kMaxSnapshotEntities));
    }
};

void check_same_set(const std::vector<SnapshotEntity>& a, const std::vector<SnapshotEntity>& b) {
    REQUIRE(a.size() == b.size());
    for (usize i = 0; i < a.size(); ++i) {
        CHECK(a[i].number == b[i].number);
        CHECK(net_first_difference(entity_state_fields(), &a[i].state, &b[i].state) == nullptr);
    }
}

}  // namespace

TEST_CASE("protocol: a command packet carries 1-3 consecutive commands in at most 40 bytes") {
    NetCmdPacket p, q;
    p.gamestate_id = 3;
    p.newest_snapshot_tick = 123456;
    p.need_full_snapshot = true;
    p.count = 3;
    for (u32 k = 0; k < 3; ++k) {
        UserCmd& c = p.cmds[k];
        c.command_number = 500000 + k;
        c.tick = 123450 + k;
        usercmd_set_angles(c, grim::Angles(5.0f, 90.0f + static_cast<f32>(k) * 0.7f, 0.0f));
        c.forward = 127;
        c.side = k == 2 ? -127 : 0;
        c.buttons = kButtonJump;
        c.view_fraction = static_cast<u8>(70 + k);
    }
    u8 buf[128];
    u32 n = net_write_cmd_packet(p, buf, sizeof(buf));
    CHECK(n <= 40);
    REQUIRE(net_read_cmd_packet(buf, n, &q));
    CHECK(q.gamestate_id == 3);
    CHECK(q.newest_snapshot_tick == 123456);
    CHECK(q.need_full_snapshot);
    REQUIRE(q.count == 3);
    for (u32 k = 0; k < 3; ++k) CHECK(q.cmds[k] == p.cmds[k]);
    p.cmds[2].command_number += 1;  // a gap
    n = net_write_cmd_packet(p, buf, sizeof(buf));
    CHECK_FALSE(net_read_cmd_packet(buf, n, &q));
    p.count = 0;
    CHECK(net_write_cmd_packet(p, buf, sizeof(buf)) == 0);
}

TEST_CASE("protocol: rcon and print are distinct, bounded console messages") {
    for (const auto id : {kClcRcon, kSvcPrint}) {
        NetConsoleMessage msg, out;
        msg.password = "admin";
        msg.text = "map_restart";
        u8 bytes[600];
        const u32 n = net_write_console(id, msg, bytes, sizeof(bytes));
        REQUIRE(n > 0);
        CHECK_FALSE(net_read_console(id, bytes, n - 1, &out));
        REQUIRE(net_read_console(id, bytes, n, &out));
        CHECK(out.text == msg.text);
        CHECK(out.password.view() == (id == kClcRcon ? "admin" : ""));
    }
}

TEST_CASE("protocol: entities that do not fit a snapshot follow in the next ones") {
    grim::Rng rng(43, 1);
    SnapshotIo io;
    const std::vector<SnapshotEntity> next = random_entities(rng, 200, 7);
    std::vector<SnapshotEntity> server_base, client;
    u32 rounds = 0;
    do {
        SnapshotEncodeInput in;
        in.header.gamestate_id = 1;
        in.header.tick = 100 + rounds;
        in.header.delta_tick = rounds ? in.header.tick - 1 : 0;
        in.base_entities = {server_base.data(), server_base.size()};
        in.entities = {next.data(), next.size()};
        in.events_from_tick = in.events_through_tick = in.header.tick - 1;
        io.write(in);
        SnapshotDecodeInput din;
        din.base_entities = {client.data(), client.size()};
        io.read(din);
        client.assign(io.decoded.begin(), io.decoded.begin() + io.out->entity_count);
        server_base.assign(io.frame.begin(), io.frame.begin() + io.sent.frame_count);
        check_same_set(client, server_base);
    } while (io.sent.entities_deferred > 0 && ++rounds < 40);
    CHECK(rounds > 0);
    check_same_set(client, next);
}

TEST_CASE("protocol: the header of a snapshot is short and arrives whole") {
    SnapshotHeader base;
    base.cmd_starved = 7;
    base.choked = 65535;
    base.server_frame_us10 = 42;
    const auto sent = [&](const SnapshotHeader& h, u32 near_tick) {
        SnapshotEncodeInput in;
        in.header = h;
        in.base_header = &base;
        in.events_from_tick = in.events_through_tick = h.tick - 1;
        SnapshotIo io;
        io.write(in);
        SnapshotDecodeInput din;
        din.near_tick = near_tick;
        din.base_header = &base;
        io.read(din);
        const SnapshotHeader& got = io.out->header;
        CHECK(got.gamestate_id == (h.gamestate_id & 0xFF));
        CHECK(got.tick == h.tick);
        CHECK(got.delta_tick == h.delta_tick);
        CHECK(got.flags == (h.flags | kSnapNoPlayer));
        CHECK(got.cmd_buffer == h.cmd_buffer);
        CHECK(got.cmd_starved == h.cmd_starved);
        CHECK(got.cmd_lost == h.cmd_lost);
        CHECK(got.choked == h.choked);
        CHECK(got.server_frame_us10 == h.server_frame_us10);
        CHECK(got.events_complete_tick == h.tick - 1);
        SnapshotHeader start;
        REQUIRE(net_read_snapshot_header(io.bytes.data(), io.sent.bytes, near_tick, &start));
        CHECK(start.tick == h.tick);
        CHECK(start.delta_tick == h.delta_tick);
        return io.sent.bytes;
    };
    SnapshotHeader h = base;
    h.gamestate_id = 0x1234;
    h.tick = 200010;
    h.delta_tick = 200005;
    h.cmd_buffer = 2;
    const u32 usual = sent(h, 200009);
    CHECK(usual <= 8);  // with an empty player, no events and no entities
    // The full tick follows from any the client knows nearby, in both directions and over every boundary.
    for (const u32 tick : {1u, 65535u, 65536u, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
        for (const i32 distance : {0, 1, 31, 30000, -30000}) {
            CAPTURE(tick);
            CAPTURE(distance);
            h.tick = tick;
            h.delta_tick = 0;
            sent(h, tick - static_cast<u32>(distance));
        }
    }
    // The frame time comes with the first snapshots of each half second, whatever it is; the others take the base's.
    h.tick = 200010;
    h.delta_tick = 200005;
    CHECK(sent(h, 200009) == usual);
    h.delta_tick = 199999;
    CHECK(sent(h, 200009) == usual + 2);
    h.tick = 200000;
    h.cmd_buffer = 15;  // and more than four bits hold
    sent(h, 200000);
    h.cmd_buffer = 255;
    h.cmd_starved = 8;
    h.cmd_lost = 1;
    h.choked = 0;
    h.server_frame_us10 = 65535;
    h.flags = kSnapCmdStarved;
    h.delta_tick = h.tick - (kSnapshotBackup - 1);
    CHECK(sent(h, 200000) > usual);
}

TEST_CASE("protocol: of too many events the kills and hits go first, then the newest") {
    std::vector<GameEvent> events;
    for (u32 i = 0; i < 200; ++i) {
        GameEvent ev{};
        ev.type = i == 3 ? GameEventType::Kill : (i % 50 == 7 ? GameEventType::DamageTaken : GameEventType::Sound);
        ev.tick = 50 + i / 20;
        ev.id = i;
        events.push_back(ev);
    }
    SnapshotEncodeInput in;
    in.header.gamestate_id = 1;
    in.header.tick = 60;
    in.events = {events.data(), events.size()};
    in.events_from_tick = 49;
    in.events_through_tick = 59;
    SnapshotIo io;
    io.write(in);
    io.read();
    CHECK(io.sent.events_written == kMaxSnapshotEvents);
    CHECK(io.sent.events_dropped == 200 - kMaxSnapshotEvents);
    CHECK(io.sent.events_complete_tick == 59);
    REQUIRE(io.out->event_count == kMaxSnapshotEvents);
    CHECK(io.out->events[0].id == 3);
    u32 hits = 0;
    for (u32 i = 1; i < io.out->event_count; ++i) {
        const GameEvent& e = io.out->events[i];
        CHECK(e.tick >= io.out->events[i - 1].tick);
        if (e.type == GameEventType::DamageTaken) ++hits;
        if (e.type == GameEventType::Sound) CHECK(e.tick >= 56);
    }
    CHECK(hits == 4);
    CHECK(io.out->events[kMaxSnapshotEvents - 1].id == 199);
}

TEST_CASE("protocol: what one side may know goes to that side only, also after a change of sides") {
    ConfigStrings cs;
    cs.set(kCsMapTitle, "title");
    cs.set(team_gold_string(kTeamCovenant), "00320");
    cs.set(team_gold_string(kTeamWardens), "104b0");
    cs.set(kCsArchetypes, "1221");  // slot 0: archetype 1, 2 charges; slot 1: archetype 2, 1 charge
    u8 slot_team[kMaxPlayers] = {kTeamCovenant, kTeamWardens};
    TeamStrings strings[kTeamCount];
    for (u8 team = 0; team < kTeamCount; ++team) {
        strings[team].reset(team);
        strings[team].refresh(cs, slot_team);
    }
    PlayerState warden, covenant;
    warden.team = kTeamWardens;
    covenant.team = kTeamCovenant;
    const auto sent = [&](const PlayerState* base, const PlayerState* player, u32 from) {
        SnapshotEncodeInput in;
        in.header.gamestate_id = 1;
        in.header.tick = 60;
        in.events_from_tick = in.events_through_tick = 59;
        in.config_strings = &strings[player ? player->team : static_cast<u8>(kTeamNone)];
        in.cs_from_serial = from;
        in.base_player = base;
        in.player = player;
        SnapshotIo io;
        io.write(in);
        SnapshotDecodeInput din;
        din.base_player = base;
        io.read(din);
        std::string text;
        for (u32 i = 0; i < io.out->cs_count; ++i) {
            CHECK(io.out->cs[i].tick == 60);
            if (!io.out->cs[i].text.empty()) text += std::string(io.out->cs[i].text) + ";";
        }
        return text;
    };
    CHECK(sent(&warden, &warden, 0) == "title;0021;104b0;");
    CHECK(sent(&warden, &warden, cs.serial()) == "");
    CHECK(sent(nullptr, &warden, cs.serial()) == "0021;104b0;");  // after the gamestate, which has no secrets
    CHECK(sent(&warden, &covenant, cs.serial()) == "1200;00320;");
    CHECK(sent(nullptr, nullptr, 0) == "title;0000;");

    // A purchase of the Wardens: the Covenant is not even told that something changed.
    const u32 before = cs.serial();
    cs.set(team_gold_string(kTeamWardens), "10000");
    for (TeamStrings& s : strings) s.refresh(cs, slot_team);
    CHECK(sent(&warden, &warden, before) == "10000;");
    CHECK(sent(&covenant, &covenant, before) == "");
    CHECK(sunder_gold_of("00320104b0", 1) == 1200);
    CHECK(sunder_gold_of("00320104b0", 0) == 800);
    CHECK(sunder_gold_of("00320104b0", 2) == -1);
    CHECK(sunder_gold_of("0032", 0) == -1);

    u8 buf[256];
    const u32 n = net_write_config_strings(3, 77, strings[kTeamCovenant], 0, buf, sizeof(buf));
    std::string text;
    u32 tick = 0;
    REQUIRE(net_read_config_strings(
        buf, n, nullptr, &tick,
        [](void* user, const NetConfigString& e) {
            if (!e.text.empty()) *static_cast<std::string*>(user) += std::string(e.text) + ";";
        },
        &text));
    CHECK(text == "title;1200;00320;");
    CHECK(tick == 77);
}

TEST_CASE("protocol: the other side learns that someone plants or seals, not who, since when or how far") {
    SunderState s;
    s.phase = MatchPhase::RiftPlanted;
    s.planter = 3;
    s.plant_start_tick = 1000;
    s.sealer = 7;
    s.seal_start_tick = 2000;
    s.seal_progress_base = 320;
    s.seal_rate = 2;
    char hud[kConfigStringLength];
    REQUIRE(sunder_hud_encode(s, SunderRules{}, kTeamNone, hud, sizeof(hud)));
    ConfigStrings cs;
    cs.set(kCsModeState, hud);
    const u8 slot_team[kMaxPlayers] = {};
    const auto read_as = [&](u8 team) {
        TeamStrings strings;
        strings.reset(team);
        strings.refresh(cs, slot_team);
        SunderHud h;
        REQUIRE(sunder_hud_decode(strings.get(kCsModeState), &h));
        CHECK(h.phase == MatchPhase::RiftPlanted);
        CHECK(h.seal_total > 0);
        return h;
    };
    const SunderHud covenant = read_as(kTeamCovenant);
    CHECK(covenant.planter == 3);
    CHECK(covenant.plant_start_tick == 1000);
    CHECK(covenant.sealer == kHudSomeone);
    CHECK(covenant.seal_start_tick == 0);
    CHECK(sunder_hud_seal_progress(covenant, 2100) == 0);
    const SunderHud wardens = read_as(kTeamWardens);
    CHECK(wardens.planter == kHudSomeone);
    CHECK(wardens.plant_start_tick == 0);
    CHECK(wardens.sealer == 7);
    CHECK(sunder_hud_seal_progress(wardens, 2100) == 520);
    const SunderHud nobody = read_as(kTeamNone);
    CHECK(nobody.planter == kHudSomeone);
    CHECK(nobody.sealer == kHudSomeone);
}

TEST_CASE("protocol: a snapshot carries changed config strings and MoveVars, or reports too many strings") {
    ConfigStrings cs;
    cs.set(kCsMapName, "gb_box");
    const u8 slot_team[kMaxPlayers] = {};
    TeamStrings strings;
    strings.reset(kTeamNone);
    strings.refresh(cs, slot_team);
    MoveVars mv;
    mv.maxspeed = 400.0f;
    SnapshotEncodeInput in;
    in.header.gamestate_id = 2;
    in.header.tick = 10;
    in.config_strings = &strings;
    in.cs_from_serial = cs.serial();
    const PlayerState nobody;  // an acknowledged snapshot: the secret strings are not due
    in.base_player = &nobody;
    in.move_vars = &mv;
    in.events_from_tick = 8;
    in.events_through_tick = 9;
    cs.set(kCsPlayers + 1, "carol\\wardens\\0");
    strings.refresh(cs, slot_team);
    SnapshotIo io;
    io.write(in);
    io.read();
    REQUIRE(io.out->cs_count == 1);
    CHECK(io.out->cs[0].index == kCsPlayers + 1);
    CHECK(io.out->cs[0].text == "carol\\wardens\\0");
    CHECK(io.out->cs[0].tick == 10);
    REQUIRE(io.out->has_move_vars);
    CHECK(io.out->move_vars.maxspeed == 400.0f);
    CHECK((io.out->header.flags & kSnapNoPlayer) != 0);
    for (u32 i = 1; i < 60; ++i) cs.sound_index("sounds/s" + std::to_string(i));
    strings.refresh(cs, slot_team);
    io.write(in);
    CHECK(io.sent.cs_overflow);
    CHECK(io.sent.cs_written == 0);
}

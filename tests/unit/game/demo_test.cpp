// GDEM demos: writer/reader round trip, corruption robustness, version
// checks, re-simulation determinism and zero allocation per tick.
#include <doctest.h>

#include <cstring>

#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "game/server/sv_demo.h"
#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

std::vector<grim::u8> demo_map() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.world_box(Vec3(200, -300, 0), Vec3(260, 300, 40));   // a ledge to jump on
    b.world_box(Vec3(-600, 400, 0), Vec3(-400, 600, 96));  // a block
    const u32 door = b.model_box(Vec3(500, -64, 0), Vec3(516, 64, 128));
    const u32 gate = b.model_box(Vec3(-516, -64, 0), Vec3(-500, 64, 128));
    const u32 hurt = b.model_box(Vec3(-900, -900, 0), Vec3(-700, -700, 64), grim::gbsp::kContentsTrigger);
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "0 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "-200 0 40"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "0 -200 40"));
    b.entity(MapBuilder::kv("classname", "func_door") + MapBuilder::kv("model", MapBuilder::model(door)) +
             MapBuilder::kv("angle", "90") + MapBuilder::kv("wait", "1"));
    b.entity(MapBuilder::kv("classname", "func_door") + MapBuilder::kv("model", MapBuilder::model(gate)) +
             MapBuilder::kv("angle", "-1") + MapBuilder::kv("targetname", "gate") + MapBuilder::kv("wait", "-1"));
    b.entity(MapBuilder::kv("classname", "trigger_hurt") + MapBuilder::kv("model", MapBuilder::model(hurt)) +
             MapBuilder::kv("dmg", "25"));
    b.entity(MapBuilder::kv("classname", "info_target_dummy") + MapBuilder::kv("origin", "300 300 40") +
             MapBuilder::kv("spawnflags", "3"));
    return b.build("demo_map", 0x77);
}

// A deterministic pseudo-random input stream for slot `slot` at `tick`.
UserCmd random_cmd(u64 seed, u32 slot, u32 tick) {
    grim::Rng r = grim::rng_stream(seed, slot, tick / 16);
    UserCmd c =
        gtest::cmd(r.range_f32(-180.0f, 180.0f), r.range_f32(-30.0f, 30.0f),
                   static_cast<grim::i8>(r.range_i32(-127, 127)), static_cast<grim::i8>(r.range_i32(-127, 127)));
    grim::Rng j = grim::rng_stream(seed ^ 0x55, slot, tick);
    if (j.next_f32() < 0.1f) c.buttons |= kButtonJump;
    if (j.next_f32() < 0.05f) c.buttons |= kButtonDuck;
    if (j.next_f32() < 0.02f) c.buttons |= kButtonUse;
    if (j.next_f32() < 0.01f) c.item_select = static_cast<u8>(j.range_i32(1, 4));
    c.command_number = tick + 1;
    c.tick = tick;
    return c;
}

// Records `ticks` of a scripted session (players join/leave, settings and
// cheats change, commands) and returns the demo bytes and final hash.
std::vector<grim::u8> record_session(const std::vector<grim::u8>& map, u32 ticks, u64* final_hash,
                                     bool drop_a_command = false) {
    GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    cfg.rng_seed = 42;
    auto w = gtest::make_world(map, cfg, "demo_map");
    REQUIRE(w->add_player("alpha", kTeamCovenant, false) == 0);
    REQUIRE(w->add_player("bravo", kTeamWardens, true) == 1);
    grim::Array<grim::u8> bytes(grim::MemTag::Demo);
    DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    for (u32 t = 0; t < ticks; ++t) {
        if (t == 50) REQUIRE(w->add_player("charlie", kTeamNone, true) == 2);
        if (t == 200) w->remove_player(1);
        if (t == 120) {
            MoveVars mv = w->move_vars();
            mv.gravity = 600.0f;
            w->set_move_vars(mv);
        }
        if (t == 100) CHECK(w->set_player_pose(0, kPoseOrigin, Vec3(64.0f, -32.0f, 60.0f), grim::Angles()));
        if (t == 110) CHECK(w->set_player_pose(1, kPoseAll, Vec3(-64.0f, 32.0f, 40.0f), grim::Angles(10, 90, 0)));
        if (t == 150) w->set_player_cheats(0, kEntNoclip);
        if (t == 180) w->set_player_cheats(0, 0);
        if (t == 250) {
            GameRules r = w->rules();
            r.respawn_time = 0.5f;
            w->set_rules(r);
        }
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (!w->player(slot)) continue;
            if (drop_a_command && slot == 0 && t == 77) continue;  // a lost packet: idle command
            w->set_player_cmd(slot, random_cmd(99, slot, t));
            if (slot == 2 && t % 50 == 7) w->set_player_cmd(slot, random_cmd(98, slot, t));  // burst: 2 queued
        }
        if (t == 260) CHECK(w->console_fire("gate") == 1);
        if (t == 300) CHECK(w->kill_player(0));
        w->run_tick();
    }
    w->set_recorder(nullptr);
    *final_hash = w->state_hash();
    REQUIRE(rec.finish(*final_hash));
    return std::vector<grim::u8>(bytes.data(), bytes.data() + bytes.size());
}

DemoPlaybackReport play(const std::vector<grim::u8>& map, const std::vector<grim::u8>& demo, grim::Status* status) {
    auto w = gtest::make_world(map, GameWorldConfig(), "demo_map");
    DemoPlayback p;
    *status = p.begin(*w, grim::Span<const grim::u8>(demo.data(), demo.size()), GameWorldConfig());
    if (*status) {
        for (;;) {
            const DemoPlayback::Step s = p.step();
            if (s == DemoPlayback::Step::Tick) continue;
            if (s == DemoPlayback::Step::Error) *status = p.error();
            break;
        }
    }
    const DemoPlaybackReport r = p.report();
    p.end();
    return r;
}

}  // namespace

TEST_CASE("demo: UserCmd wire format round trip") {
    UserCmd c = gtest::cmd(123.0f, -45.0f, -127, 64, kButtonJump | kButtonSpell);
    c.command_number = 0xDEADBEEF;
    c.tick = 77;
    c.fire_fraction = 200;
    c.item_select = 3;
    c.interp_ticks = 2;
    u8 wire[kUserCmdWireBytes];
    usercmd_serialize(c, wire);
    CHECK(usercmd_deserialize(wire) == c);
}

TEST_CASE("demo: header and ops round trip through the writer and reader") {
    DemoHeader h;
    h.map_name.assign("lab_movement");
    h.rng_seed = 7;
    h.map_checksum = 0x1122334455667788ull;
    h.move_vars.gravity = 700.0f;
    h.move_vars_hash = move_vars_hash(h.move_vars);
    h.items_hash = 99;
    h.rules.respawn_time = 2.0f;
    h.player_count = 2;
    h.players[0].slot = 3;
    h.players[0].team = kTeamWardens;
    h.players[0].flags = kDemoPlayerBot;
    h.players[0].name.assign("runner");
    h.players[1].slot = 0;
    h.players[1].name.assign("a very long name that will be cut at 31 chars");
    std::vector<grim::u8> out;
    DemoWriter w;
    auto sink = [](const void* data, grim::usize size, void* user) {
        auto* v = static_cast<std::vector<grim::u8>*>(user);
        v->insert(v->end(), static_cast<const grim::u8*>(data), static_cast<const grim::u8*>(data) + size);
        return true;
    };
    REQUIRE(w.begin(h, sink, &out));
    w.tick(0);
    const UserCmd c = gtest::cmd(90.0f, 10.0f, 127);
    w.cmd(3, c);
    w.add_player(5, kTeamCovenant, 0, "late");
    w.tick_end(0x1234);
    w.tick(1);
    w.remove_player(5);
    w.move_vars(move_vars_default());
    w.rules(GameRules());
    w.cheats(3, kEntGod);
    w.kill_player(3);
    w.fire_targets("gate_north");
    w.tick_end(0x5678);
    REQUIRE(w.finish(0x5678));

    DemoReader r;
    REQUIRE(r.open(grim::Span<const grim::u8>(out.data(), out.size())).ok());
    CHECK(r.header().map_name == "lab_movement");
    CHECK(r.header().rng_seed == 7);
    CHECK(r.header().map_checksum == 0x1122334455667788ull);
    CHECK(r.header().move_vars.gravity == 700.0f);
    CHECK(r.header().rules.respawn_time == 2.0f);
    CHECK(r.header().player_count == 2);
    CHECK(r.header().players[0].slot == 3);
    CHECK(r.header().players[0].flags == kDemoPlayerBot);
    CHECK(r.header().players[0].name == "runner");
    CHECK(r.header().players[1].name.size() == kDemoMaxNameLength);
    DemoOp op;
    const DemoOpType expect[] = {DemoOpType::Tick,       DemoOpType::Cmd,         DemoOpType::AddPlayer,
                                 DemoOpType::TickEnd,    DemoOpType::Tick,        DemoOpType::RemovePlayer,
                                 DemoOpType::MoveVars,   DemoOpType::Rules,       DemoOpType::Cheats,
                                 DemoOpType::KillPlayer, DemoOpType::FireTargets, DemoOpType::TickEnd,
                                 DemoOpType::End};
    for (DemoOpType t : expect) {
        REQUIRE(r.next(&op));
        CHECK(op.type == t);
        if (t == DemoOpType::Cmd) CHECK(op.cmd == c);
        if (t == DemoOpType::AddPlayer) CHECK(op.name == "late");
        if (t == DemoOpType::Cheats) CHECK(op.cheats == kEntGod);
        if (t == DemoOpType::KillPlayer) CHECK(op.slot == 3);
        if (t == DemoOpType::FireTargets) CHECK(op.name == "gate_north");
    }
    CHECK_FALSE(r.next(&op));
    CHECK(r.complete());
    CHECK(r.error().ok());
    CHECK(r.trailer_tick_count() == 2);
    CHECK(r.trailer_final_hash() == 0x5678);
}

TEST_CASE("demo: hostile input never crashes the reader") {
    const std::vector<grim::u8> map = demo_map();
    u64 hash = 0;
    const std::vector<grim::u8> demo = record_session(map, 120, &hash);
    DemoReader r;
    REQUIRE(r.open(grim::Span<const grim::u8>(demo.data(), demo.size())).ok());

    // Truncation at every length: either open fails or reading stops cleanly.
    for (grim::usize len = 0; len < demo.size(); len += (len < 400 ? 1 : 37)) {
        std::vector<grim::u8> cut(demo.begin(), demo.begin() + static_cast<long>(len));
        DemoReader t;
        if (!t.open(grim::Span<const grim::u8>(cut.data(), cut.size())).ok()) continue;
        DemoOp op;
        u32 guard = 0;
        while (t.next(&op) && guard < 100000) ++guard;
        CHECK_FALSE(t.complete());
    }
    // Random byte corruption: no crash; corruption is detected by validation
    // or by the body checksum.
    grim::Rng rng(1234);
    u32 detected = 0;
    for (int k = 0; k < 400; ++k) {
        std::vector<grim::u8> bad = demo;
        const u32 flips = 1 + rng.next_below(4);
        for (u32 f = 0; f < flips; ++f)
            bad[rng.next_below(static_cast<u32>(bad.size()))] ^= static_cast<grim::u8>(1 + rng.next_below(255));
        DemoReader t;
        if (!t.open(grim::Span<const grim::u8>(bad.data(), bad.size())).ok()) {
            ++detected;
            continue;
        }
        DemoOp op;
        u32 guard = 0;
        while (t.next(&op) && guard < 100000) ++guard;
        if (!t.complete() || !t.error().ok()) ++detected;
    }
    CHECK(detected == 400);
    // Random garbage.
    for (int k = 0; k < 200; ++k) {
        std::vector<grim::u8> junk(16 + rng.next_below(300));
        for (auto& b : junk) b = static_cast<grim::u8>(rng.next_u32());
        if (k % 2) std::memcpy(junk.data(), "GDEM\x01\0\0\0", 8);
        DemoReader t;
        if (t.open(grim::Span<const grim::u8>(junk.data(), junk.size())).ok()) {
            DemoOp op;
            u32 guard = 0;
            while (t.next(&op) && guard < 100000) ++guard;
        }
    }
    // Version mismatch is a clear Unsupported error.
    std::vector<grim::u8> v2 = demo;
    v2[4] = 2;
    DemoReader t;
    const grim::Status st = t.open(grim::Span<const grim::u8>(v2.data(), v2.size()));
    CHECK(st.code() == grim::ErrorCode::Unsupported);
    CHECK(std::strstr(st.error().message, "version 2") != nullptr);
    CHECK_FALSE(t.open(grim::Span<const grim::u8>()).ok());
}

TEST_CASE("demo: a recorded session re-simulates bit-identically") {
    const std::vector<grim::u8> map = demo_map();
    u64 hash_a = 0, hash_b = 0;
    const std::vector<grim::u8> demo_a = record_session(map, 400, &hash_a, true);
    const std::vector<grim::u8> demo_b = record_session(map, 400, &hash_b, true);
    // Same inputs, same simulation (run twice).
    CHECK(hash_a == hash_b);
    CHECK(demo_a == demo_b);
    grim::Status st;
    const DemoPlaybackReport r = play(map, demo_a, &st);
    REQUIRE(st.ok());
    CHECK(r.complete);
    CHECK(r.ticks == 400);
    CHECK(r.mismatches == 0);
    CHECK(r.final_hash == hash_a);
    CHECK(r.recorded_final_hash == hash_a);
    // A different map (checksum) is refused with a clear error.
    MapBuilder other;
    other.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    const std::vector<grim::u8> other_map = other.build("demo_map", 0x99);
    auto w = gtest::make_world(other_map, GameWorldConfig(), "demo_map");
    DemoPlayback p;
    const grim::Status bad = p.begin(*w, grim::Span<const grim::u8>(demo_a.data(), demo_a.size()), GameWorldConfig());
    CHECK(bad.code() == grim::ErrorCode::Unsupported);
    // Without its trailer the demo is "incomplete" but plays.
    std::vector<grim::u8> no_trailer(demo_a.begin(), demo_a.end() - 25);
    const DemoPlaybackReport partial = play(map, no_trailer, &st);
    CHECK(st.ok());
    CHECK_FALSE(partial.complete);
    CHECK(partial.ticks == 400);
}

// Regression (review of the game client): the client reuses one DemoPlayback
// for every demo, and an accepted relit checksum used to outlive end(), so a
// later demo on another build of the same map name played without its check.
TEST_CASE("demo: an accepted relit checksum applies to one playback only") {
    const std::vector<grim::u8> map = demo_map();
    u64 hash = 0;
    const std::vector<grim::u8> demo = record_session(map, 64, &hash, true);
    const grim::Span<const grim::u8> span(demo.data(), demo.size());
    MapBuilder other;
    other.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    const std::vector<grim::u8> other_map = other.build("demo_map", 0x99);
    auto w = gtest::make_world(other_map, GameWorldConfig(), "demo_map");
    DemoPlayback p;
    p.accept_map_checksum(w->map_checksum());
    REQUIRE(p.begin(*w, span, GameWorldConfig()).ok());
    CHECK_FALSE(p.report().hashes_comparable);
    p.end();
    // Next playback, no acceptance: refused again.
    CHECK(p.begin(*w, span, GameWorldConfig()).code() == grim::ErrorCode::Unsupported);
}

TEST_CASE("demo: zero heap allocations per tick with players, movers and triggers") {
    const std::vector<grim::u8> map = demo_map();
    auto w = gtest::make_world(map, GameWorldConfig(), "demo_map");
    for (u32 i = 0; i < 3; ++i) REQUIRE(w->add_player("p", kTeamNone, true) >= 0);
    grim::Array<grim::u8> bytes(grim::MemTag::Demo);
    bytes.reserve(1 << 20);  // the memory sink appends: reserve so recording does not grow it
    DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    u32 total = 0;
    for (u32 t = 0; t < 600; ++t) {
        for (u32 slot = 0; slot < 3; ++slot) w->set_player_cmd(slot, random_cmd(5, slot, t));
        grim::mem_begin_frame();
        w->run_tick();
        EntityState es;
        PlayerState ps;
        for (u32 i = 0; i < w->entities().high_water(); ++i) w->fill_entity_state(i, es);
        w->fill_player_state(0, ps);
        total += grim::mem_frame_alloc_count();
    }
    CHECK(total == 0);
    w->set_recorder(nullptr);
    rec.abort();
}

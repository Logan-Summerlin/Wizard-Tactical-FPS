// Demos: a recorded session re-simulates bit-identically, the checks on opening, the recorder's failure modes, and no
// heap allocation per tick. The file format itself (round trips, cuts, corruption) is covered by the demo fuzz target.
#include <doctest.h>

#include <cstring>

#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "game/server/sv_demo.h"
#include "game_test_util.h"

using namespace game;
using gtest::as_span;
using gtest::MapBuilder;

namespace {

std::vector<u8> demo_map(bool changed = false) {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.world_box(Vec3(200, -300, 0), Vec3(260, 300, 40));   // a ledge to jump on
    b.world_box(Vec3(-600, 400, 0), Vec3(-400, 600, 96));  // a block
    if (changed) b.world_box(Vec3(0, 900, 0), Vec3(1, 901, 1));
    const u32 door = b.model_box(Vec3(500, -64, 0), Vec3(516, 64, 128));
    const u32 gate = b.model_box(Vec3(-516, -64, 0), Vec3(-500, 64, 128));
    const u32 hurt = b.model_box(Vec3(-900, -900, 0), Vec3(-700, -700, 64), grim::gbsp::kContentsTrigger);
    for (const Vec3 at : {Vec3(0, 0, 40), Vec3(-200, 0, 40), Vec3(0, -200, 40)}) b.spawn(at);
    b.entity("func_door", door, "angle 90; wait 1");
    b.entity("func_door", gate, "angle -1; targetname gate; wait -1");
    b.entity("trigger_hurt", hurt, "dmg 25");
    b.entity("info_target_dummy", "origin 300 300 40; spawnflags 3");
    return b.build("demo_map");
}

UserCmd random_cmd(u32 slot, u32 tick) {
    grim::Rng r = grim::rng_stream(99, slot, tick / 16);
    const f32 yaw = r.range_f32(-180.0f, 180.0f), pitch = r.range_f32(-30.0f, 30.0f);
    const i32 fwd = r.range_i32(-127, 127), side = r.range_i32(-127, 127);
    UserCmd c = gtest::cmd(yaw, pitch, static_cast<gtest::i8>(fwd), static_cast<gtest::i8>(side));
    grim::Rng j = grim::rng_stream(99 ^ 0x55, slot, tick);
    if (j.next_f32() < 0.1f) c.buttons |= kButtonJump;
    if (j.next_f32() < 0.05f) c.buttons |= kButtonDuck;
    if (j.next_f32() < 0.02f) c.buttons |= kButtonUse;
    if (j.next_f32() < 0.01f) c.item_select = static_cast<u8>(j.range_i32(1, 4));
    c.command_number = tick + 1;
    c.tick = tick;
    return c;
}

// Records 400 ticks with every kind of input: players join and leave, settings and cheats change, poses, fired targets,
// a kill, a lost command and queued ones. Returns the demo.
std::vector<u8> record_session(const std::vector<u8>& map, u64* final_hash, DemoHashes hashes = DemoHashes::EveryTick) {
    GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    cfg.rng_seed = 42;
    auto w = gtest::make_world(map, cfg, "demo_map");
    REQUIRE(w->add_player("alpha", kTeamCovenant, false) == 0);
    REQUIRE(w->add_player("bravo", kTeamWardens, true) == 1);
    grim::Array<u8> bytes(grim::MemTag::Demo);
    DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*w), hashes).ok());
    w->set_recorder(&rec);
    for (u32 t = 0; t < 400; ++t) {
        if (t == 50) REQUIRE(w->add_player("charlie", kTeamNone, true) == 2);
        if (t == 100) CHECK(w->set_player_pose(0, kPoseOrigin, Vec3(64.0f, -32.0f, 60.0f), grim::Angles()));
        if (t == 110) CHECK(w->set_player_pose(1, kPoseAll, Vec3(-64.0f, 32.0f, 40.0f), grim::Angles(10, 90, 0)));
        if (t == 120) {
            MoveVars mv = w->move_vars();
            mv.gravity = 600.0f;
            w->set_move_vars(mv);
        }
        if (t == 150) w->set_player_cheats(0, kEntNoclip);
        if (t == 180) w->set_player_cheats(0, 0);
        if (t == 200) w->remove_player(1);
        if (t == 250) {
            GameRules r = w->rules();
            r.respawn_time = 0.5f;
            w->set_rules(r);
        }
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (!w->player(slot) || (slot == 0 && t == 77)) continue;
            w->set_player_cmd(slot, random_cmd(slot, t));
            if (slot == 2 && t % 50 == 7) w->set_player_cmd(slot, random_cmd(slot + 8, t));
        }
        if (t == 260) CHECK(w->console_fire("gate") == 1);
        if (t == 300) CHECK(w->kill_player(0));
        w->run_tick();
    }
    w->set_recorder(nullptr);
    *final_hash = w->state_hash();
    REQUIRE(rec.finish(*final_hash));
    return std::vector<u8>(bytes.data(), bytes.data() + bytes.size());
}

DemoPlaybackReport play(const std::vector<u8>& map, const std::vector<u8>& demo) {
    auto w = gtest::make_world(map, GameWorldConfig(), "demo_map");
    DemoPlayback p;
    REQUIRE(p.begin(*w, as_span(demo), GameWorldConfig()).ok());
    DemoPlayback::Step step = DemoPlayback::Step::Tick;
    while (step == DemoPlayback::Step::Tick) step = p.step();
    CHECK(step == DemoPlayback::Step::End);
    const DemoPlaybackReport r = p.report();
    p.end();
    return r;
}

}  // namespace

TEST_CASE("demo: a recorded session re-simulates bit-identically, on its own map only") {
    const std::vector<u8> map = demo_map();
    u64 hash = 0, hash_again = 0;
    const std::vector<u8> demo = record_session(map, &hash);
    CHECK(record_session(map, &hash_again) == demo);
    CHECK(hash_again == hash);
    DemoPlaybackReport r = play(map, demo);
    CHECK(r.complete);
    CHECK(r.ticks == 400);
    CHECK(r.mismatches == 0);
    CHECK(r.final_hash == hash);
    CHECK(r.recorded_final_hash == hash);
    // Started again half-way in the same world, as demo_jump does.
    {
        auto w = gtest::make_world(map, GameWorldConfig(), "demo_map");
        DemoPlayback again;
        for (const u32 ticks : {250u, 400u}) {
            REQUIRE(again.begin(*w, as_span(demo), GameWorldConfig()).ok());
            for (u32 t = 0; t < ticks; ++t) REQUIRE(again.step() == DemoPlayback::Step::Tick);
            CHECK(again.report().mismatches == 0);
        }
        CHECK(w->state_hash() == hash);
        again.end();
    }
    // Without its trailer the demo is incomplete but plays.
    r = play(map, std::vector<u8>(demo.begin(), demo.end() - 25));
    CHECK_FALSE(r.complete);
    CHECK(r.ticks == 400);

    // A changed map is refused.
    auto w = gtest::make_world(demo_map(true), GameWorldConfig(), "demo_map");
    DemoPlayback p;
    CHECK(p.begin(*w, as_span(demo), GameWorldConfig()).code() == grim::ErrorCode::Unsupported);

    // Another format version, a corrupt byte, nothing.
    std::vector<u8> bad = demo;
    bad[4] = 3;
    DemoReader reader;
    const grim::Status st = reader.open(as_span(bad));
    CHECK(st.code() == grim::ErrorCode::Unsupported);
    CHECK(std::strstr(st.error().message, "version 3") != nullptr);
    bad = demo;
    bad[bad.size() / 2] ^= 0x10;
    if (reader.open(as_span(bad)).ok()) {
        DemoOp op;
        while (reader.next(&op)) {
        }
        CHECK_FALSE(reader.complete());
    }
    CHECK_FALSE(reader.open(as_span({})).ok());
}

TEST_CASE("demo: a recording with one hash a second plays the same and still shows a difference") {
    const std::vector<u8> map = demo_map();
    u64 hash = 0;
    const std::vector<u8> every_tick = record_session(map, &hash);
    const std::vector<u8> demo = record_session(map, &hash, DemoHashes::EverySecond);
    DemoReader reader;
    REQUIRE(reader.open(as_span(demo)).ok());
    u32 hashed = 0, unhashed = 0, tick = 0;
    for (DemoOp op; reader.next(&op);) {
        if (op.type == DemoOpType::Tick) tick = op.tick;
        if (op.type == DemoOpType::TickEnd) CHECK(tick % 64 == 0);
        hashed += op.type == DemoOpType::TickEnd ? 1u : 0u;
        unhashed += op.type == DemoOpType::TickEndUnhashed ? 1u : 0u;
    }
    CHECK(reader.complete());
    CHECK(hashed == 7);  // ticks 0, 64, ... 384 of 400
    CHECK(unhashed == 393);
    CHECK(demo.size() + 393 * sizeof(u64) == every_tick.size());

    DemoPlaybackReport r = play(map, demo);
    CHECK(r.complete);
    CHECK(r.ticks == 400);
    CHECK(r.final_hash == hash);
    CHECK(r.matches());

    // A player who stands elsewhere than in the recording: the next hash tells, or after the last one the end.
    const auto play_differently = [&](u32 from) {
        auto w = gtest::make_world(map, GameWorldConfig(), "demo_map");
        DemoPlayback p;
        REQUIRE(p.begin(*w, as_span(demo), GameWorldConfig()).ok());
        while (p.step() == DemoPlayback::Step::Tick) {
            if (w->tick() == from) REQUIRE(w->set_player_pose(2, kPoseOrigin, Vec3(300, 0, 200), grim::Angles()));
        }
        return p.report();
    };
    r = play_differently(130);
    CHECK(r.first_mismatch_tick == 192);
    CHECK_FALSE(r.matches());
    r = play_differently(390);
    CHECK(r.complete);
    CHECK(r.mismatches == 0);
    CHECK_FALSE(r.matches());
}

TEST_CASE("demo: a target name the reader would reject is not recorded") {
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.spawn(Vec3(0, 0, 40));
    const std::vector<u8> map = b.build("demo_map");
    auto w = gtest::make_world(map, GameWorldConfig(), "demo_map");
    grim::Array<u8> bytes(grim::MemTag::Demo);
    DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    for (const char* name : {"caf\xC3\xA9", "tab\tname", "bell\x07", "del\x7F", "ok_name"}) {
        w->console_fire(name);
        w->run_tick();
    }
    w->set_recorder(nullptr);
    REQUIRE(rec.finish(w->state_hash()));
    const std::vector<u8> demo(bytes.data(), bytes.data() + bytes.size());
    const DemoPlaybackReport r = play(map, demo);
    CHECK(r.complete);
    CHECK(r.mismatches == 0);
    DemoReader reader;
    REQUIRE(reader.open(as_span(demo)).ok());
    u32 fires = 0;
    for (DemoOp op; reader.next(&op);) fires += op.type == DemoOpType::FireTargets ? 1u : 0u;
    CHECK(fires == 1);
}

TEST_CASE("demo: a failing sink stops the writer") {
    grim::usize budget = 100 * 1024;
    auto limited = [](const void*, grim::usize size, void* user) {
        grim::usize& left = *static_cast<grim::usize*>(user);
        if (size > left) return false;
        left -= size;
        return true;
    };
    DemoWriter w;
    REQUIRE(w.begin(DemoHeader{}, limited, &budget));
    for (u32 t = 0; t < 20000 && !w.failed(); ++t) {
        w.cmd(0, random_cmd(0, t));
        w.tick_end(t);
    }
    CHECK(w.failed());
    CHECK_FALSE(w.finish(1));
    CHECK(w.bytes_written() <= 100u * 1024u);
}

TEST_CASE("demo: no heap allocation per tick with players, movers, triggers and a recorder") {
    auto w = gtest::make_world(demo_map(), GameWorldConfig(), "demo_map");
    for (u32 i = 0; i < 3; ++i) REQUIRE(w->add_player("p", kTeamNone, true) >= 0);
    grim::Array<u8> bytes(grim::MemTag::Demo);
    bytes.reserve(1 << 20);  // the memory sink appends
    DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    u32 total = 0;
    for (u32 t = 0; t < 600; ++t) {
        for (u32 slot = 0; slot < 3; ++slot) w->set_player_cmd(slot, random_cmd(slot, t));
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

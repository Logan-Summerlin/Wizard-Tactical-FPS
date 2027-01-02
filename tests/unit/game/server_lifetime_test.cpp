// What the server host does around its matches: map changes and recordings that go wrong, the map rotation, automatic
// recordings, sleeping, and a server too small for its teams.
#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/fs/fs.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_conduct.h"
#include "game/server/sv_lifetime.h"
#include "server_host.h"
#include "unit/core/core_test_util.h"

using namespace game;
using gtest::CvarsOf;
using gtest::ServerHost;

namespace {

void run_ticks(u32 n) {
    for (u32 i = 0; i < n; ++i) sv_frame();
}

std::vector<std::string> demo_files(const ServerHost& host) {
    std::vector<std::string> names;
    const std::filesystem::path dir = host.base / "user" / "demos";
    if (!std::filesystem::exists(dir)) return names;
    for (const auto& e : std::filesystem::directory_iterator(dir)) names.push_back(e.path().filename().string());
    std::sort(names.begin(), names.end());
    return names;
}

// The ticks of a finished recording that hold the hash of the world.
u32 hashed_ticks(const ServerHost& host, const std::string& file) {
    std::ifstream in(host.base / "user" / "demos" / file, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    DemoReader reader;
    REQUIRE(reader.open(grim::Span<const u8>(reinterpret_cast<const u8*>(bytes.data()), bytes.size())).ok());
    u32 n = 0;
    for (DemoOp op; reader.next(&op);) n += op.type == DemoOpType::TickEnd ? 1u : 0u;
    CHECK(reader.complete());
    return n;
}

// Lets the running match end now: the next tick starts the warmup of the one after it.
void end_match() {
    SunderState& s = sv_world()->sunder();
    s.phase = MatchPhase::MatchEnd;
    s.phase_end_tick = sv_world()->tick() + 1;
    run_ticks(3);
}

}  // namespace

TEST_CASE("server: a map that does not exist leaves the running match alone") {
    const ServerHost host;
    REQUIRE(sv_add_bot("bot", "loop", kTeamNone) >= 0);
    run_ticks(100);
    const grim::Status st = sv_map("cyc_typo");
    REQUIRE_FALSE(st.ok());
    CHECK(std::string(st.error().message).find("no map 'cyc_typo'") != std::string::npos);
    REQUIRE(sv_running());
    CHECK(sv_world()->map_name() == "cyc_a");
    CHECK(sv_world()->tick() == 100);
    CHECK(sv_world()->player_count() == 1);
}

TEST_CASE("server: a dedicated server draws the seed of every world, unless sv_seed names one") {
    const ServerHost host;  // dedicated
    const u64 first = sv_world()->rng_seed();
    REQUIRE(sv_restart().ok());
    const u64 second = sv_world()->rng_seed();
    CHECK(first != GameWorldConfig{}.rng_seed);
    CHECK(second != GameWorldConfig{}.rng_seed);
    CHECK(first != second);  // the spread of one match says nothing about the next
    const CvarsOf fixed({{"sv_seed", "77"}});
    REQUIRE(sv_restart().ok());
    CHECK(sv_world()->rng_seed() == 77);
}

TEST_CASE("server: the aim of humans is watched, also after a restart, and never that of bots") {
    const ServerHost host;
    const i32 bot = sv_add_bot("bot", "loop", kTeamNone);
    REQUIRE(bot >= 0);
    const i32 human = sv_world()->add_player("human", kTeamNone, false);
    REQUIRE(human >= 0);
    run_ticks(4);
    CHECK(sv_conduct().of(static_cast<u32>(human)) != nullptr);
    CHECK(sv_conduct().of(static_cast<u32>(bot)) == nullptr);
    REQUIRE(sv_restart().ok());
    run_ticks(1);
    CHECK(sv_conduct().of(static_cast<u32>(human)) != nullptr);
}

namespace {

// Two humans: one turns to the other's head for the tick of each cast and back again, the other stands still.
struct SilentAim final : ServerNetHook {
    u32 cheat = 0, honest = 0;
    u32 number = 0;
    std::vector<std::string> kicked;

    explicit SilentAim(GameWorld& w) {
        const i32 wand = w.items().find_id("hex_wand");
        REQUIRE(wand >= 0);
        for (u32* slot : {&cheat, &honest}) {
            *slot = static_cast<u32>(w.add_player(slot == &cheat ? "cheat" : "honest", kTeamNone, false));
            w.clear_inventory(*slot);
            REQUIRE(w.add_inventory_item(*slot, static_cast<u16>(wand)) >= 0);
        }
        gtest::place(w, cheat, Vec3(-600, 400, 40));
        gtest::place(w, honest, Vec3(600, 400, 40));
        sv_set_net_hook(this);
    }
    ~SilentAim() override { sv_set_net_hook(nullptr); }
    SilentAim(const SilentAim&) = delete;
    SilentAim& operator=(const SilentAim&) = delete;

    void before_tick(GameWorld& w) override {
        ++number;
        for (const u32 slot : {cheat, honest}) {
            PlayerComponent* p = w.player(slot);
            if (!p) continue;
            p->health = 100000.0f;
            p->spell.charges[p->held_index] = 5;
            const bool cast = slot == cheat && number % 40 == 0;
            const Vec3 to = cast ? head_of(w, honest) : Vec3(0, 900, 60);
            const grim::Angles aim = grim::vec_to_angles(to - pmove_eye_position(p->pm));
            UserCmd c = gtest::cmd(aim.yaw, aim.pitch, 0, 0, cast ? u16{kButtonCast} : u16{0});
            c.command_number = number;
            c.tick = w.tick();
            w.set_player_cmd(slot, c);
        }
    }
    void kick_player(u32 slot, const char* reason) override {
        kicked.push_back(std::string(sv_world()->player(slot)->name.view()) + ": " + reason);
        sv_world()->remove_player(slot);
    }

private:
    static Vec3 head_of(const GameWorld& w, u32 slot) {
        const PmoveState& pm = w.player(slot)->pm;
        CharacterHitboxSet set;
        const Vec3 feet(pm.origin.x, pm.origin.y, pmove_feet_z(pm));
        sv_spell_world(w)->hitboxes->place(hitbox_pose_for_pmove(pm), feet, usercmd_yaw(w.player(slot)->last_cmd), set);
        for (u32 i = 0; i < set.count; ++i) {
            if (set.groups[i] == kHitHead) return set.boxes[i].center;
        }
        return feet;
    }
};

}  // namespace

TEST_CASE("server: a player who aims like a program is kicked, unless sv_conduct_kick is off") {
    const ServerHost host(true);
    {
        SilentAim match(*sv_world());
        run_ticks(1200);
        CHECK(match.kicked == std::vector<std::string>{"cheat: suspected cheating"});
        CHECK(sv_world()->player(match.honest) != nullptr);
    }
    REQUIRE(sv_restart().ok());
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) sv_world()->remove_player(slot);
    const CvarsOf off({{"sv_conduct_kick", "0"}});
    SilentAim match(*sv_world());
    run_ticks(1200);
    CHECK(match.kicked.empty());
    const Conduct* conduct = sv_conduct().of(match.cheat);
    REQUIRE(conduct);
    CHECK(conduct_signs(*conduct) >= kConductKick);
}

TEST_CASE("server: a restart ends a recording, which then plays") {
    const ServerHost host;
    REQUIRE(sv_add_bot("bot", "loop", kTeamNone) >= 0);
    REQUIRE(sv_record("match").ok());
    run_ticks(200);
    REQUIRE(sv_restart().ok());
    CHECK_FALSE(sv_recording());
    run_ticks(50);
    DemoPlaybackReport report;
    CHECK(sv_playdemo("match", &report).ok());
    CHECK(report.ticks == 200);
    CHECK(report.mismatches == 0);
}

TEST_CASE("server: a recording is on the disk up to the last second") {
    const ServerHost host;
    REQUIRE(sv_add_bot("bot", "loop", kTeamNone) >= 0);
    REQUIRE(sv_record("live").ok());
    run_ticks(200);
    // As after a crash: the file of a recording that never ended.
    std::filesystem::copy_file(host.base / "user/demos/live.gdem", host.base / "user/demos/crashed.gdem");
    DemoPlaybackReport report;
    CHECK_FALSE(sv_playdemo("crashed", &report).ok());  // it has no end
    CHECK(report.ticks >= 192);
    CHECK(report.mismatches == 0);
}

TEST_CASE("server: automatic recordings start with every map, and only the last ones are kept") {
    const CvarsOf cvars{{"sv_autorecord", "2"}};
    const ServerHost host;
    CHECK(sv_recording());
    CHECK(demo_files(host).size() == 1);
    for (const char* old : {"auto_20200101-000000_cyc_a", "auto_20200102-000000_cyc_a", "mine"}) {
        std::ofstream(host.base / "user/demos" / (std::string(old) + ".gdem")) << "old";
    }
    run_ticks(64);
    REQUIRE(sv_map("cyc_b").ok());
    CHECK(sv_recording());
    const std::vector<std::string> files = demo_files(host);
    REQUIRE(files.size() == 3);
    CHECK(files[0].find("_cyc_a.gdem") != std::string::npos);
    CHECK(files[0].rfind("auto_2020", 0) != 0);
    CHECK(files[1].find("_cyc_b.gdem") != std::string::npos);
    CHECK(files[2] == "mine.gdem");
    // They hold the hash of one tick in a second, `record` that of every tick.
    CHECK(hashed_ticks(host, files[0]) == 1);
    // `record` takes over from the automatic one; `reload_defs` ends it.
    REQUIRE(sv_record("manual").ok());
    CHECK(demo_files(host).size() == 4);
    run_ticks(64);
    REQUIRE(sv_stop_record());
    CHECK(hashed_ticks(host, "manual.gdem") == 64);
}

TEST_CASE("server: after a match the next map of the rotation starts") {
    const CvarsOf cvars{{"mp_mode", "sunder"}, {"sv_mapcycle", " cyc_a  nowhere cyc_b "}};
    const ServerHost host;
    grim::cbuf_clear();
    run_ticks(10);
    CHECK(grim::cbuf_empty());
    for (const char* next : {"cyc_b", "cyc_a", "cyc_b"}) {
        end_match();
        grim::cbuf_execute();
        REQUIRE(sv_running());
        CHECK(sv_world()->map_name() == next);
        CHECK(sv_world()->tick() == 0);
    }
    // Without a rotation the match starts again in the same world, or in a fresh one when each has its recording.
    grim::cvar_find("sv_mapcycle")->reset();
    end_match();
    CHECK(grim::cbuf_empty());
    CHECK(sv_world()->tick() > 0);
    const CvarsOf record{{"sv_autorecord", "3"}};
    REQUIRE(sv_restart().ok());
    end_match();
    grim::cbuf_execute();
    CHECK(sv_world()->tick() == 0);
    CHECK(sv_recording());
}

TEST_CASE("server: sleeps when nobody is connected for the set time and wakes for a client") {
    grim::cbuf_clear();
    ServerSleep never;
    CHECK_FALSE(never.asleep(0, 0.0));
    CHECK_FALSE(never.asleep(0, 1e6));
    const CvarsOf cvars{{"sv_hibernate", "30"}};
    ServerSleep s;
    CHECK_FALSE(s.asleep(0, 100.0));
    CHECK_FALSE(s.asleep(1, 125.0));
    CHECK_FALSE(s.asleep(0, 150.0));
    CHECK(grim::cbuf_empty());
    CHECK(s.asleep(0, 156.0));
    CHECK_FALSE(grim::cbuf_empty());  // the match starts again
    grim::cbuf_clear();
    CHECK(s.asleep(0, 1000.0));
    CHECK(grim::cbuf_empty());
    CHECK_FALSE(s.asleep(1, 1001.0));
}

TEST_CASE("server: a server with too few places for two teams says so once") {
    const CvarsOf cvars{{"mp_mode", "sunder"}, {"mp_bots", "1"}, {"sv_maxplayers", "8"}};
    const ServerHost host;
    const grim_test::LogCapture log;
    run_ticks(64);
    CHECK(sv_world()->player_count() == 8);
    CHECK(log.count_level(grim::LogLevel::Warn) <= 1);
}

TEST_CASE("server: a wandering bot keeps turning after a restart") {
    const ServerHost host;
    const i32 slot = sv_add_bot("bot", "wander", kTeamNone);
    REQUIRE(slot >= 0);
    const auto turns = [&] {
        u32 n = 0;
        u16 last = 0;
        for (u32 i = 0; i < 640; ++i) {
            sv_frame();
            const u16 yaw = sv_world()->player(static_cast<u32>(slot))->last_cmd.yaw;
            n += i > 0 && yaw != last ? 1u : 0u;
            last = yaw;
        }
        return n;
    };
    run_ticks(6400);
    REQUIRE(sv_restart().ok());
    CHECK(turns() >= 4);
}

// Replay regression goldens (QA principle 7; tests/golden/replay/README.md).
//
// For every scenario in replay_scenarios.cpp the committed demo
// tests/golden/replay/<name>.gdem is re-simulated and checked against the
// committed canonical state dumps <name>.checkpoints:
//
//   gate      every checkpoint (every 64 ticks and the last tick) within the
//             dump tolerances (1/64 u positions, 1/16 u/s velocities,
//             1/256 deg angles, exact integers/enums/counts; ADR-0012)
//   gate      two replays in this process give identical per-tick hash streams
//             (determinism within a build)
//   gate      a live run of the scenario (bots and scripted players thinking
//             now, recorded through DemoRecorder) matches the checkpoints too,
//             so changes in bot brains are caught, not only in the simulation
//   gate      the scenario still covers what it is meant to (coverage list)
//   gate      the demo was recorded with today's default MoveVars/GameRules
//             (a changed default would otherwise leave the goldens silently
//             describing an older game)
//   info      per-tick world hashes against the recorded ones (bit equality
//             across compilers is not required), live demo bytes identical
//
// Update (explicit, with a reason, never as a reaction to a failure):
//   tools/ci/replay.py --update --reason "..." --build <dir>
//   = GRIM_REPLAY_UPDATE_REASON="..." grim_tests_replay --update-goldens
#include <doctest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "game/server/sv_demo.h"
#include "replay_scenarios.h"
#include "replay_script.h"

using namespace rtest;

namespace {

constexpr u32 kInterval = game::kDefaultCheckpointInterval;

struct LiveRun {
    std::vector<u8> demo;
    std::string dumps;
    u64 final_hash = 0;
    u32 ticks = 0;
    std::vector<Coverage> coverage;
};

LiveRun run_live(const Scenario& s, const std::vector<u8>& map) {
    const ScenarioDefinitions defs(s);
    auto w = make_world(map, s.map_name, scenario_config(s));
    std::unique_ptr<Driver> driver = s.make_driver();
    driver->start(*w);
    grim::Array<u8> bytes(grim::MemTag::Demo);
    game::DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, game::demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    LiveRun r;
    r.dumps += dump_text(*w);
    for (u32 t = 0; t < s.ticks; ++t) {
        driver->inputs(*w);
        w->run_tick();
        driver->observe(*w);
        if (w->tick() % kInterval == 0) r.dumps += dump_text(*w);
    }
    if (w->tick() % kInterval != 0) r.dumps += dump_text(*w);
    w->set_recorder(nullptr);
    r.final_hash = w->state_hash();
    REQUIRE(rec.finish(r.final_hash));
    r.demo.assign(bytes.data(), bytes.data() + bytes.size());
    r.ticks = w->tick();
    driver->coverage(r.coverage);
    return r;
}

struct Replayed {
    grim::Status status;
    game::ReplayResult result;
};

void replay(const Scenario& s, const std::vector<u8>& map, const std::vector<u8>& demo, Replayed* out) {
    const ScenarioDefinitions defs(s);
    const game::GameWorldConfig cfg = scenario_config(s);
    auto w = make_world(map, s.map_name, cfg);
    game::ReplayOptions opt;
    opt.interval = kInterval;
    out->status = game::replay_demo(*w, grim::Span<const u8>(demo.data(), demo.size()), cfg, opt, &out->result);
}

// A value for the space-separated "key=value" REPLAY line (tools/ci/replay.py).
std::string token(std::string_view s) {
    std::string out(s.empty() ? std::string_view("-") : s);
    for (char& c : out) c = c == ' ' || c == '\t' || c == '\n' ? '_' : c;
    return out;
}

std::string checkpoints_text(const game::CheckpointHeader& h, std::string_view dumps) {
    grim::TextBuilder t(grim::MemTag::Temp);
    game::checkpoints_write_header(h, t);
    game::checkpoints_write_dumps(dumps, t);
    return std::string(t.view());
}

// The checkpoint text without the header lines that say who recorded it and why: an update
// that changes only those keeps the committed file.
std::string without_provenance(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        const size_t nl = text.find('\n');
        const std::string_view line = text.substr(0, nl == std::string_view::npos ? text.size() : nl + 1);
        text.remove_prefix(line.size());
        if (line.starts_with("statedump")) {
            out.append(line).append(text);
            break;
        }
        if (!line.starts_with("reason ") && !line.starts_with("recorded_by ")) out.append(line);
    }
    return out;
}

game::CheckpointHeader header_for(const Scenario& s, const game::ReplayResult& r, const std::string& reason) {
    game::CheckpointHeader h;
    h.demo.assign(std::string(s.name) + ".gdem");
    h.map.assign(s.map_name);
    h.ticks = r.ticks;
    h.interval = kInterval;
    h.final_hash = r.final_hash;
    h.recorded_by.assign(game::replay_build_compiler());
    h.spells_hash = r.spells_hash;
    h.map_sim_hash = r.map_sim_hash;
    h.reason.assign(reason.substr(0, 255));
    return h;
}

// Writes new goldens for `s` from a live run (explicit update only).
void update_golden(const Scenario& s, const std::vector<u8>& map, const std::string& reason) {
    const LiveRun live = run_live(s, map);
    Replayed rp;
    replay(s, map, live.demo, &rp);
    REQUIRE(rp.status.ok());
    REQUIRE(rp.result.complete);
    REQUIRE(rp.result.hash_mismatches == 0);
    // The re-simulation must reproduce the live run exactly within one build.
    REQUIRE(std::string(rp.result.dumps.view()) == live.dumps);
    const std::string text = checkpoints_text(header_for(s, rp.result, reason), rp.result.dumps.view());
    // Unchanged goldens keep their files (and their recorded reason): only the scenarios a change
    // affects are rewritten.
    std::string old_demo, old_text;
    if (read_file(golden_path(s.name, ".gdem"), &old_demo) &&
        read_file(golden_path(s.name, ".checkpoints"), &old_text) && old_demo.size() == live.demo.size() &&
        std::memcmp(old_demo.data(), live.demo.data(), live.demo.size()) == 0 &&
        without_provenance(old_text) == without_provenance(text)) {
        MESSAGE("REPLAY-UNCHANGED scenario=" << std::string(s.name) << " final_hash=" << hex64(rp.result.final_hash));
        return;
    }
    REQUIRE(write_file(golden_path(s.name, ".gdem"), live.demo.data(), live.demo.size()));
    REQUIRE(write_file(golden_path(s.name, ".checkpoints"), text.data(), text.size()));
    MESSAGE("REPLAY-UPDATED scenario=" << std::string(s.name) << " ticks=" << rp.result.ticks
                                       << " final_hash=" << hex64(rp.result.final_hash)
                                       << " demo_bytes=" << live.demo.size() << " checkpoint_bytes=" << text.size()
                                       << " recorded_by=" << std::string(game::replay_build_compiler()));
}

void verify_scenario(const char* name) {
    ReplayEnvironment env;
    const Scenario* s = find_scenario(name);
    REQUIRE(s);
    const std::vector<u8> map = s->build_map();
    const std::string reason = update_reason();
    if (!reason.empty()) update_golden(*s, map, reason);
    if (grim_test::g_update_goldens && reason.empty()) {
        MESSAGE(
            "replay goldens are only updated with a reason: GRIM_REPLAY_UPDATE_REASON (tools/ci/replay.py "
            "--update --reason); verifying instead");
    }

    std::string demo_text, expected_text;
    if (!read_file(golden_path(s->name, ".gdem"), &demo_text) ||
        !read_file(golden_path(s->name, ".checkpoints"), &expected_text)) {
        FAIL("golden missing: " << golden_path(s->name, ".gdem") << " / .checkpoints; record it with "
                                << "tools/ci/replay.py --update --reason \"...\"");
    }
    const std::vector<u8> demo(demo_text.begin(), demo_text.end());
    game::CheckpointFile expected;
    {
        const grim::Status st = game::checkpoints_parse(expected_text, &expected);
        REQUIRE_MESSAGE(st.ok(), std::string(st ? "" : st.error().message));
    }
    REQUIRE(expected.checkpoints.size() > 0);
    INFO("scenario " << std::string(s->name) << ": " << std::string(s->covers));

    // Settings drift: the golden must describe today's default game.
    u32 drift = 0;
    {
        game::DemoReader reader;
        REQUIRE(reader.open(grim::Span<const u8>(demo.data(), demo.size())).ok());
        grim::TextBuilder text(grim::MemTag::Temp);
        drift =
            game::replay_settings_drift(reader.header(), game::move_vars_default(), scenario_config(*s).rules, &text);
        CHECK_MESSAGE(drift == 0, "the golden was recorded with settings that are no longer the defaults: "
                                      << std::string(text.c_str())
                                      << ". Replays use the recorded settings, so this change is not covered "
                                         "until the goldens are re-recorded (tools/ci/replay.py --update --reason).");
    }

    // Gate 1: the committed demo re-simulates within tolerance of the committed checkpoints.
    Replayed first;
    replay(*s, map, demo, &first);
    REQUIRE_MESSAGE(first.status.ok(), std::string(first.status ? "" : first.status.error().message));
    CHECK(first.result.complete);
    const std::string actual_text =
        checkpoints_text(header_for(*s, first.result, "actual (not a golden)"), first.result.dumps.view());
    game::CheckpointFile actual;
    REQUIRE(game::checkpoints_parse(actual_text, &actual).ok());
    game::CheckpointCompareResult cmp;
    game::checkpoints_compare(expected, actual, game::DumpTolerances(), &cmp);
    if (const char* dir = std::getenv("GRIM_REPLAY_ACTUAL_DIR"); dir && dir[0]) {
        write_file(std::string(dir) + "/" + s->name + ".actual.checkpoints", actual_text.data(), actual_text.size());
    }
    CHECK_MESSAGE(cmp.ok(),
                  "replay of " << std::string(s->name) << ".gdem: " << summary(cmp)
                               << "\n  first difference: " << (cmp.has_first ? describe(cmp.first) : std::string("-")));
    // Informational (ADR-0012): bit equality of the per-tick hashes with the recording build.
    if (first.result.hash_mismatches) {
        MESSAGE("REPLAY-HASH scenario=" << std::string(s->name) << ": " << first.result.hash_mismatches << " of "
                                        << first.result.ticks
                                        << " tick hashes differ from the recording (first at tick "
                                        << first.result.first_hash_mismatch_tick << "; recorded by "
                                        << std::string(expected.header.recorded_by.c_str()) << ", replayed by "
                                        << std::string(game::replay_build_compiler())
                                        << "): informational, the gate is the " << "tolerance comparison");
    }
    if (expected.header.spells_hash && first.result.spells_hash != expected.header.spells_hash) {
        MESSAGE("REPLAY-NOTE scenario=" << std::string(s->name)
                                        << ": spell definitions changed since the recording (hash "
                                        << hex64(first.result.spells_hash) << ", recorded "
                                        << hex64(expected.header.spells_hash) << ")");
    }

    // Gate 2: determinism within this build.
    Replayed second;
    replay(*s, map, demo, &second);
    REQUIRE(second.status.ok());
    const bool deterministic =
        first.result.hashes.size() == second.result.hashes.size() &&
        std::equal(first.result.hashes.begin(), first.result.hashes.end(), second.result.hashes.begin()) &&
        first.result.dumps.view() == second.result.dumps.view();
    CHECK_MESSAGE(deterministic, "two replays of " << std::string(s->name) << ".gdem in one process differ");

    // Gate 3: a live run (bots and scripts thinking now) matches the goldens; coverage.
    const LiveRun live = run_live(*s, map);
    const std::string live_text = checkpoints_text(header_for(*s, first.result, "live (not a golden)"), live.dumps);
    game::CheckpointFile live_file;
    REQUIRE(game::checkpoints_parse(live_text, &live_file).ok());
    game::CheckpointCompareResult live_cmp;
    game::checkpoints_compare(expected, live_file, game::DumpTolerances(), &live_cmp);
    CHECK_MESSAGE(live_cmp.ok(), "live run of " << std::string(s->name) << ": " << summary(live_cmp)
                                                << "\n  first difference: "
                                                << (live_cmp.has_first ? describe(live_cmp.first) : std::string("-")));
    const bool live_identical = live.demo == demo;
    for (const Coverage& c : live.coverage) {
        CHECK_MESSAGE(c.ok, "scenario " << std::string(s->name) << " no longer covers: " << c.what
                                        << std::string(c.detail.empty() ? "" : " (") << c.detail
                                        << std::string(c.detail.empty() ? "" : ")"));
    }

    const bool pass = cmp.ok() && deterministic && live_cmp.ok() && drift == 0 && first.result.complete;
    MESSAGE("REPLAY scenario=" << std::string(s->name) << " status=" << std::string(pass ? "pass" : "fail")
                               << " ticks=" << first.result.ticks << " checkpoints=" << cmp.expected
                               << " compared=" << cmp.compared << " failed=" << cmp.failed
                               << " identical=" << cmp.identical << " hash_mismatches=" << first.result.hash_mismatches
                               << " deterministic=" << (deterministic ? 1 : 0) << " live_failed=" << live_cmp.failed
                               << " live_identical_demo=" << (live_identical ? 1 : 0) << " drift=" << drift
                               << " final_hash=" << hex64(first.result.final_hash)
                               << " recorded_final_hash=" << hex64(first.result.recorded_final_hash)
                               << " max_position_diff=" << cmp.max_diff[static_cast<u32>(game::DumpClass::Position)]
                               << " recorded_by=" << token(expected.header.recorded_by.view())
                               << " built_by=" << token(game::replay_build_compiler()));
}

}  // namespace

TEST_CASE("replay: bhop_corridor (route bot bunny-hops a corridor)") { verify_scenario("bhop_corridor"); }
TEST_CASE("replay: player_collisions (players collide, push, stand on heads)") { verify_scenario("player_collisions"); }
TEST_CASE("replay: movers_triggers (door, plat, push, teleport, hurt)") { verify_scenario("movers_triggers"); }
TEST_CASE("replay: spells (fireball, lightning bolt, burn, ward)") { verify_scenario("spells"); }
TEST_CASE("replay: idle_mover_drift (long idle, riders on movers)") { verify_scenario("idle_mover_drift"); }
TEST_CASE("replay: sunder_plant_eruption (buy, plant, eruption, next round)") {
    verify_scenario("sunder_plant_eruption");
}
TEST_CASE("replay: sunder_seal (Seal, 50% checkpoint, resumed Seal)") { verify_scenario("sunder_seal"); }
TEST_CASE("replay: arsenal (every held item given and cast)") { verify_scenario("arsenal"); }
TEST_CASE("replay: utility_throws (fire, fog, Thunder, Sunburst and their interactions)") {
    verify_scenario("utility_throws");
}
TEST_CASE("replay: signatures (Barrier rises, blocks, breaks; Hex Mark, its refund)") { verify_scenario("signatures"); }
TEST_CASE("replay: minions (Grave Bell Skeletons rise, advance, swing, die)") { verify_scenario("minions"); }
TEST_CASE("replay: sunder_halftime_overtime (halftime, overtime, match end)") {
    verify_scenario("sunder_halftime_overtime");
}

TEST_CASE("replay: bots_plant (a Sunder bot plants, the Rift erupts)") { verify_scenario("bots_plant"); }
TEST_CASE("replay: bots_seal (a Warden bot Seals a planted Rift)") { verify_scenario("bots_seal"); }
TEST_CASE("replay: bots_retake (Warden bots retake a site and Seal)") { verify_scenario("bots_retake"); }
TEST_CASE("replay: bots_save (a Warden bot saves on a lost round)") { verify_scenario("bots_save"); }

TEST_CASE("replay: scripted scenarios load (tests/data/replay)") {
    (void)scenarios();
    for (const std::string& e : scripted_scenario_errors()) FAIL_CHECK(e);
}

TEST_CASE("replay: scripted scenarios (tests/data/replay/*.replay.gdf)") {
    u32 n = 0;
    for (const Scenario& s : scenarios()) {
        if (!s.script) continue;
        ++n;
        SUBCASE(s.name) { verify_scenario(s.name); }
    }
    MESSAGE(n << " scripted scenario(s)");
}

TEST_CASE("replay: the golden set stays small (< 2 MB) and every scenario has one") {
    for (const Scenario& s : scenarios()) {
        CHECK(s.ticks <= 15u * 64u);
        for (const char* ext : {".gdem", ".checkpoints"}) {
            std::string bytes;
            if (!read_file(golden_path(s.name, ext), &bytes) && update_reason().empty()) {
                FAIL_CHECK("missing golden " << golden_path(s.name, ext));
            }
        }
    }
    // Everything under tests/golden/replay (the ctest goldens and the content demos).
    std::uintmax_t total = 0;
    std::error_code ec;
    for (const auto& e : std::filesystem::recursive_directory_iterator(golden_dir(), ec)) {
        if (e.is_regular_file(ec)) total += e.file_size(ec);
    }
    CHECK_FALSE(ec);
    MESSAGE("replay golden set: " << total << " bytes");
    // 1.5 MB since MVP M2/M3 (the arsenal and the three Sunder scenarios brought the set to 1.41 MB);
    // compact checkpoints (version 2) halved the checkpoint files, which leaves room for new
    // scenarios (tests/golden/replay/README.md). An update rewrites the content demos after this
    // test: replay.py's verification run checks the budget.
    // 2 MB since MVP M8: the set had reached 1.50 MB with the M5-M7 bot, utility and content demos, and
    // the signature and minion scenarios add about 0.16 MB.
    if (update_reason().empty()) CHECK(total < 2048u * 1024u);
}

// Diagnostics for scenario authors (skipped by default): prints the players'
// positions, movers and events of one scenario's live run every N ticks.
//   GRIM_REPLAY_TRACE=movers_triggers GRIM_REPLAY_TRACE_EVERY=8 grim_tests_replay -tc="replay: trace*" --no-skip
// reason: a manual diagnostic that only prints; it asserts nothing, so it is skipped in normal runs.
TEST_CASE("replay: trace a scenario's live run" * doctest::skip()) {
    const char* name = std::getenv("GRIM_REPLAY_TRACE");
    const char* every_text = std::getenv("GRIM_REPLAY_TRACE_EVERY");
    if (!name) {
        MESSAGE("set GRIM_REPLAY_TRACE=<scenario>");
        return;
    }
    const u32 every = every_text ? static_cast<u32>(std::atoi(every_text)) : 16u;
    ReplayEnvironment env;
    const Scenario* s = find_scenario(name);
    REQUIRE(s);
    const std::vector<u8> map = s->build_map();
    const ScenarioDefinitions defs(*s);
    auto w = make_world(map, s->map_name, scenario_config(*s));
    std::unique_ptr<Driver> driver = s->make_driver();
    driver->start(*w);
    for (u32 t = 0; t < s->ticks; ++t) {
        driver->inputs(*w);
        w->run_tick();
        driver->observe(*w);
        std::string events;
        for (const game::GameEvent& e : w->events()) {
            events += std::string(" ") + game::game_event_name(e.type);
            if (e.type == game::GameEventType::DamageTaken) {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "(%u<-%u %.2f)", e.entity.index(), e.other.index(),
                              static_cast<double>(e.fparam));
                events += buf;
            }
        }
        if (t % every != 0 && events.empty()) continue;
        std::string line = "t=" + std::to_string(w->tick());
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            const game::PlayerComponent* p = w->player(slot);
            if (!p) continue;
            char buf[240];
            const u32 held = p->held_index < game::kMaxInventory ? p->held_index : 0u;
            std::snprintf(buf, sizeof(buf), " | %u %s(%.1f %.1f %.1f) v(%.0f %.0f %.0f) g%d hp%.1f w%.1f c%u/%u%s",
                          slot, p->name.c_str(), static_cast<double>(p->pm.origin.x),
                          static_cast<double>(p->pm.origin.y), static_cast<double>(p->pm.origin.z),
                          static_cast<double>(p->pm.velocity.x), static_cast<double>(p->pm.velocity.y),
                          static_cast<double>(p->pm.velocity.z), p->pm.ground_model, static_cast<double>(p->health),
                          static_cast<double>(p->ward), p->spell.charges[held], p->spell.reserve[held],
                          p->alive ? "" : " DEAD");
            line += buf;
        }
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const game::MoverComponent* m = w->movers().get(i);
            if (!m) continue;
            char buf[96];
            std::snprintf(buf, sizeof(buf), " | mover%u st%d z%.1f", i, static_cast<int>(m->state),
                          static_cast<double>(m->offset.z));
            line += buf;
        }
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const game::MinionComponent* m = w->minions().get(i);
            const game::BarrierComponent* b = w->barriers().get(i);
            if (!m && !b) continue;
            char buf[96];
            if (m) {
                std::snprintf(buf, sizeof(buf), " | minion%u st%d (%.0f %.0f %.0f) hp%.0f", i,
                              static_cast<int>(m->state), static_cast<double>(m->pm.origin.x),
                              static_cast<double>(m->pm.origin.y), static_cast<double>(m->pm.origin.z),
                              static_cast<double>(m->health));
            } else {
                std::snprintf(buf, sizeof(buf), " | barrier%u (%.0f %.0f) hp%.0f%s", i, static_cast<double>(b->base.x),
                              static_cast<double>(b->base.y), static_cast<double>(b->health),
                              b->broken ? " broken" : "");
            }
            line += buf;
        }
        MESSAGE(line << " |" << events);
    }
    std::vector<Coverage> cov;
    driver->coverage(cov);
    for (const Coverage& c : cov) MESSAGE((c.ok ? "ok   " : "FAIL ") << c.what << " " << c.detail);
}

// Replay regression goldens: every scenario's committed demo re-simulates within tolerance of its committed checkpoints,
// twice the same in one process, and a live run of the scenario records the same match. Goldens change on purpose only:
// --update-goldens with the reason in GRIM_REPLAY_UPDATE_REASON (tools/ci/replay.py --update --reason).
#include <doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>

#include "game/server/sv_demo.h"
#include "replay_scenarios.h"
#include "replay_test_util.h"

using namespace rtest;

namespace {

struct LiveRun {
    std::string demo;
    std::string dumps;
};

LiveRun run_live(const Scenario& s, const std::vector<u8>& map, u32 interval) {
    const auto w = make_world(map, s.config(), s.map_name);
    const std::unique_ptr<Driver> driver = s.make_driver();
    driver->start(*w);
    grim::Array<u8> bytes(grim::MemTag::Demo);
    game::DemoRecorder rec;
    REQUIRE(rec.open_memory(&bytes, game::demo_header_for_world(*w)).ok());
    w->set_recorder(&rec);
    LiveRun r;
    r.dumps = dump_text(*w);
    while (w->tick() < s.ticks) {
        driver->inputs(*w);
        w->run_tick();
        driver->observe(*w);
        if (w->tick() % interval == 0 || w->tick() == s.ticks) r.dumps += dump_text(*w);
    }
    w->set_recorder(nullptr);
    REQUIRE(rec.finish(w->state_hash()));
    r.demo.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    driver->check_coverage();
    return r;
}

void replay(const Scenario& s, const std::vector<u8>& map, const std::string& demo, u32 interval,
            game::ReplayResult* out) {
    const game::GameWorldConfig cfg = s.config();
    const auto w = make_world(map, cfg, s.map_name);
    game::ReplayOptions opt;
    opt.interval = interval;
    const grim::Status st = game::replay_demo(*w, as_span(demo), cfg, opt, out);
    REQUIRE_MESSAGE(st.ok(), std::string(st ? "" : st.error().message));
    CHECK(out->complete);
}

std::string golden_text(const Scenario& s, const game::ReplayResult& r, u32 interval, std::string_view reason) {
    game::CheckpointHeader h;
    h.demo.assign(std::string(s.name) + ".gdem");
    h.map.assign(s.map_name);
    h.ticks = r.ticks;
    h.interval = interval;
    h.final_hash = r.final_hash;
    h.recorded_by.assign(game::replay_build_compiler());
    h.spells_hash = r.spells_hash;
    h.map_sim_hash = r.map_sim_hash;
    h.reason.assign(reason.substr(0, 255));
    return checkpoints_text(h, r.dumps.view());
}

// A checkpoint file without the header lines that say who recorded it and why.
std::string without_provenance(std::string text) {
    for (const char* key : {"\nreason ", "\nrecorded_by "}) {
        const size_t at = text.find(key);
        if (at != std::string::npos) text.erase(at, text.find('\n', at + 1) - at);
    }
    return text;
}

// Records `s` again. A golden that would change only in its provenance keeps its files.
void update_golden(const Scenario& s, const std::vector<u8>& map, const std::string& reason) {
    const std::string old_demo = grim_test::read_source_text(golden_path(s.name, ".gdem").c_str());
    const std::string old_text = grim_test::read_source_text(golden_path(s.name, ".checkpoints").c_str());
    game::CheckpointFile old;
    const u32 interval =
        game::checkpoints_parse(old_text, &old) ? old.header.interval : game::kDefaultCheckpointInterval;
    const LiveRun live = run_live(s, map, interval);
    game::ReplayResult r;
    replay(s, map, live.demo, interval, &r);
    REQUIRE(r.hash_mismatches == 0);
    REQUIRE(r.dumps.view() == live.dumps);
    const std::string text = golden_text(s, r, interval, reason);
    if (old_demo == live.demo && without_provenance(old_text) == without_provenance(text)) return;
    std::ofstream(grim_test::source_path(golden_path(s.name, ".gdem").c_str()), std::ios::binary) << live.demo;
    std::ofstream(grim_test::source_path(golden_path(s.name, ".checkpoints").c_str()), std::ios::binary) << text;
    MESSAGE("recorded " << std::string(s.name) << ".gdem");
}

// The dumps of a run against the golden's checkpoints.
void check_dumps(const char* what, const game::CheckpointFile& expected, std::string_view dumps) {
    INFO(std::string(what));
    const std::string text = checkpoints_text(expected.header, dumps);
    game::CheckpointFile actual;
    REQUIRE(game::checkpoints_parse(text, &actual).ok());
    game::CheckpointCompareResult r;
    game::checkpoints_compare(expected, actual, game::DumpTolerances(), &r);
    CHECK_MESSAGE(r.ok(), text_of([&](grim::TextBuilder& t) { game::checkpoints_format_summary(r, t); })
                              << "\n  first difference: " << (r.has_first ? describe(r.first) : std::string("-")));
}

void verify(const Scenario& s) {
    const ReplayEnvironment env(s.spell_defs ? s.spell_defs() : std::string_view());
    const std::vector<u8> map = s.build_map();
    const char* reason = std::getenv("GRIM_REPLAY_UPDATE_REASON");
    if (grim_test::g_update_goldens && reason && reason[0]) update_golden(s, map, reason);

    const std::string demo = read_golden(s.name, ".gdem"), expected_text = read_golden(s.name, ".checkpoints");
    game::CheckpointFile expected;
    REQUIRE(game::checkpoints_parse(expected_text, &expected).ok());
    const u32 interval = expected.header.interval;
    REQUIRE(interval > 0);

    // Replays use the recorded settings: a changed default is not covered until the goldens are recorded again.
    game::DemoReader reader;
    REQUIRE(reader.open(as_span(demo)).ok());
    CHECK(text_of([&](grim::TextBuilder& t) {
              game::replay_settings_drift(reader.header(), game::move_vars_default(), s.config().rules, &t);
          }) == "");

    game::ReplayResult first, second;
    replay(s, map, demo, interval, &first);
    if (const char* dir = std::getenv("GRIM_REPLAY_ACTUAL_DIR"); dir && dir[0]) {
        std::ofstream(std::string(dir) + "/" + s.name + ".actual.checkpoints", std::ios::binary)
            << golden_text(s, first, interval, "actual (not a golden)");
    }
    check_dumps("replay of the committed demo", expected, first.dumps.view());
    if (first.hash_mismatches) {  // informational: another compiler than the recording's
        MESSAGE(std::string(s.name) << ": " << first.hash_mismatches << " of " << first.ticks
                                    << " tick hashes differ from the recording by "
                                    << std::string(expected.header.recorded_by.view()));
    }
    replay(s, map, demo, interval, &second);
    CHECK(first.dumps.view() == second.dumps.view());
    REQUIRE(first.hashes.size() == second.hashes.size());
    CHECK(std::equal(first.hashes.begin(), first.hashes.end(), second.hashes.begin()));

    check_dumps("live run", expected, run_live(s, map, interval).dumps);
}

}  // namespace

TEST_CASE("replay: every scenario matches its golden") {
    for (const Scenario& s : scenarios()) {
        SUBCASE(s.name) { verify(s); }
    }
}

TEST_CASE("replay: the golden set has two files a scenario, no others, and stays small (< 2 MB)") {
    std::set<std::string> expected, found;
    for (const Scenario& s : scenarios()) {
        expected.insert(std::string(s.name) + ".gdem");
        expected.insert(std::string(s.name) + ".checkpoints");
    }
    std::uintmax_t bytes = 0;
    for (const auto& e : std::filesystem::directory_iterator(grim_test::source_path("tests/golden/replay"))) {
        if (!e.is_regular_file() || e.path().extension() == ".md") continue;
        found.insert(e.path().filename().string());
        bytes += e.file_size();
    }
    CHECK(found == expected);
    CHECK(bytes < 2048u * 1024u);
}

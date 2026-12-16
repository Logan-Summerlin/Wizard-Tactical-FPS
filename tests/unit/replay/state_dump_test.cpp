// Canonical state dumps and replay checkpoints (game/server/sv_state_dump.h,
// sv_replay.h): schema, parser, per-class tolerances, difference reports,
// checkpoint files, settings drift and map identity.
#include <doctest.h>

#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "game/server/sv_demo.h"
#include "replay_scenarios.h"
#include "tests/unit/bsp/test_map_builder.h"

using namespace rtest;

namespace {

// Runs a scenario live for `ticks` ticks and calls fn(world) after each tick.
template <typename Fn>
void run_scenario(const char* name, u32 ticks, Fn&& fn) {
    const Scenario* s = find_scenario(name);
    REQUIRE(s);
    const std::vector<u8> map = s->build_map();
    const ScenarioDefinitions defs(*s);
    auto w = make_world(map, s->map_name, scenario_config(*s));
    std::unique_ptr<Driver> d = s->make_driver();
    d->start(*w);
    fn(*w);
    for (u32 t = 0; t < ticks && t < s->ticks; ++t) {
        d->inputs(*w);
        w->run_tick();
        d->observe(*w);
        fn(*w);
    }
}

// Replaces the value of `field` in the record line starting with "<kind> <key> " (the first one).
std::string set_field(const std::string& text, const std::string& kind_key, const std::string& field,
                      const std::string& value) {
    const size_t line = text.find("\n" + kind_key + " ");
    REQUIRE(line != std::string::npos);
    const size_t eol = text.find('\n', line + 1);
    const size_t at = text.find(" " + field + "=", line);
    REQUIRE(at != std::string::npos);
    REQUIRE(at < eol);
    const size_t start = at + field.size() + 2;
    const size_t end = text.find_first_of(" \n", start);
    return text.substr(0, start) + value + text.substr(end);
}

std::string get_field(const std::string& text, const std::string& kind_key, const std::string& field) {
    const size_t line = text.find("\n" + kind_key + " ");
    REQUIRE(line != std::string::npos);
    const size_t at = text.find(" " + field + "=", line);
    REQUIRE(at != std::string::npos);
    const size_t start = at + field.size() + 2;
    return text.substr(start, text.find_first_of(" \n", start) - start);
}

std::string remove_line(const std::string& text, const std::string& kind_key) {
    const size_t line = text.find("\n" + kind_key + " ");
    REQUIRE(line != std::string::npos);
    const size_t eol = text.find('\n', line + 1);
    return text.substr(0, line) + text.substr(eol);
}

game::DumpCompareResult compare(const std::string& a, const std::string& b) {
    game::DumpCompareResult r;
    game::state_dump_compare_text(a, b, game::DumpTolerances(), &r);
    return r;
}

std::string first_component(const std::string& v) { return v.substr(0, v.find(',')); }

std::string shifted(const std::string& vec, double delta) {
    const size_t comma = vec.find(',');
    const double x = std::stod(vec.substr(0, comma)) + delta;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.9g", x);
    return std::string(buf) + (comma == std::string::npos ? "" : vec.substr(comma));
}

}  // namespace

TEST_CASE("state dump: every record follows the schema; the dumps cover every record kind") {
    ReplayEnvironment env;
    std::set<std::string> kinds;
    u32 dumps = 0, violations = 0;
    std::string first_violation;
    auto check = [&](const game::GameWorld& w) {
        const std::string text = dump_text(w);
        game::StateDump d;
        const grim::Status st = d.parse(text);
        REQUIRE_MESSAGE(st.ok(), std::string(st ? "" : st.error().message));
        CHECK(d.tick() == w.tick());
        grim::TextBuilder why(grim::MemTag::Temp);
        const u32 v = game::state_dump_schema_violations(d, &why);
        if (v && first_violation.empty()) first_violation = std::string(why.view());
        violations += v;
        for (u32 i = 0; i < d.record_count(); ++i) kinds.insert(std::string(d.record(i).kind));
        ++dumps;
    };
    run_scenario("spells", 960, check);
    run_scenario("movers_triggers", 160, check);
    CHECK_MESSAGE(violations == 0, first_violation);
    for (const char* k : {"world", "movevars", "rules", "cs", "lightstyle", "spells", "ent", "player", "pmove", "spell",
                          "mover", "trigger", "dummy", "light", "projectile", "burn"}) {
        CHECK_MESSAGE(kinds.count(k) == 1, "no '" << std::string(k) << "' record in " << dumps << " dumps");
    }
}

TEST_CASE("state dump: identical worlds give byte-identical dumps") {
    ReplayEnvironment env;
    std::vector<std::string> a, b;
    run_scenario("player_collisions", 200, [&](const game::GameWorld& w) { a.push_back(dump_text(w)); });
    run_scenario("player_collisions", 200, [&](const game::GameWorld& w) { b.push_back(dump_text(w)); });
    REQUIRE(a.size() == b.size());
    u32 different = 0;
    for (size_t i = 0; i < a.size(); ++i) different += a[i] == b[i] ? 0u : 1u;
    CHECK(different == 0);
    const game::DumpCompareResult r = compare(a.back(), b.back());
    CHECK(r.identical);
    CHECK(r.within_tolerance);
    CHECK(r.differences == 0);
    CHECK(r.inexact == 0);
    CHECK(r.compared_values > 100);
}

TEST_CASE("state dump: per-class tolerances and the first difference names the entity and field") {
    ReplayEnvironment env;
    std::string base;
    run_scenario("bhop_corridor", 100, [&](const game::GameWorld& w) { base = dump_text(w); });
    const std::string origin = get_field(base, "pmove 0", "origin");
    const std::string velocity = get_field(base, "pmove 0", "velocity");

    SUBCASE("position: 1/64 u") {
        const game::DumpCompareResult ok = compare(base, set_field(base, "pmove 0", "origin", shifted(origin, 0.015)));
        CHECK(ok.within_tolerance);
        CHECK_FALSE(ok.identical);
        CHECK(ok.inexact == 1);
        const game::DumpCompareResult bad = compare(base, set_field(base, "pmove 0", "origin", shifted(origin, 0.02)));
        CHECK_FALSE(bad.within_tolerance);
        CHECK(bad.differences == 1);
        CHECK(bad.first.kind == game::DumpDiffKind::Value);
        CHECK(std::string(bad.first.record.c_str()) == "pmove");
        CHECK(std::string(bad.first.key.c_str()) == "0");
        CHECK(std::string(bad.first.field.c_str()) == "origin");
        CHECK(bad.first.component == 0);
        CHECK(bad.first.cls == game::DumpClass::Position);
        CHECK(bad.first.tolerance == doctest::Approx(1.0 / 64.0));
        CHECK(bad.first.abs_diff == doctest::Approx(0.02).epsilon(0.01));
        const std::string text = describe(bad.first);
        MESSAGE("example difference: " << text);
        CHECK(text.find("tick 100: pmove 0 (player 'runner') origin[0] [position]: expected " +
                        first_component(origin)) == 0);
    }
    SUBCASE("velocity: 1/16 u/s") {
        CHECK(compare(base, set_field(base, "pmove 0", "velocity", shifted(velocity, 0.06))).within_tolerance);
        const game::DumpCompareResult bad =
            compare(base, set_field(base, "pmove 0", "velocity", shifted(velocity, 0.07)));
        CHECK_FALSE(bad.within_tolerance);
        CHECK(bad.first.cls == game::DumpClass::Velocity);
    }
    SUBCASE("angles: 1/256 degree") {
        const std::string angles = get_field(base, "ent 1", "angles");
        CHECK(compare(base, set_field(base, "ent 1", "angles", shifted(angles, 0.0039))).within_tolerance);
        const game::DumpCompareResult bad = compare(base, set_field(base, "ent 1", "angles", shifted(angles, 0.004)));
        CHECK_FALSE(bad.within_tolerance);
        CHECK(bad.first.cls == game::DumpClass::Angle);
        CHECK(std::string(bad.first.context.c_str()) == "player");
    }
    SUBCASE("amounts, fractions and timers") {
        CHECK(compare(base, set_field(base, "player 0", "health", "100.015")).within_tolerance);
        CHECK_FALSE(compare(base, set_field(base, "player 0", "health", "100.02")).within_tolerance);
        CHECK(compare(base, set_field(base, "player 0", "speed_scale", "1.0009")).within_tolerance);
        CHECK_FALSE(compare(base, set_field(base, "player 0", "speed_scale", "1.001")).within_tolerance);
        CHECK(compare(base, set_field(base, "pmove 0", "tag", "0.0009")).within_tolerance);
        CHECK_FALSE(compare(base, set_field(base, "pmove 0", "tag", "0.0011")).within_tolerance);
    }
    SUBCASE("integers, enums, flags and names are exact") {
        const game::DumpCompareResult flags =
            compare(base, set_field(base, "pmove 0", "air_ticks", get_field(base, "pmove 0", "air_ticks") + "1"));
        CHECK_FALSE(flags.within_tolerance);
        CHECK(flags.first.cls == game::DumpClass::Exact);
        CHECK_FALSE(compare(base, set_field(base, "player 0", "name", "runnerX")).within_tolerance);
        CHECK_FALSE(compare(base, set_field(base, "ent 1", "flags", "0x0000")).within_tolerance);
        // The same number spelled differently is equal.
        CHECK(compare(base, set_field(base, "player 0", "kills", "0.0")).within_tolerance);
    }
    SUBCASE("movevars: the hash is exact, the nondefault list (relative to the build's defaults) is not compared") {
        // A faithful replay of a demo recorded before a default changed lists the recorded
        // value as non-default: that alone is no difference. The hash covers every value.
        CHECK(game::state_dump_field_class("movevars", "nondefault") == game::DumpClass::Info);
        const game::DumpCompareResult info = compare(base, set_field(base, "movevars", "nondefault", "friction:5"));
        CHECK(info.within_tolerance);
        CHECK(info.differences == 0);
        const game::DumpCompareResult hash = compare(base, set_field(base, "movevars", "hash", "0x0123456789abcdef"));
        CHECK_FALSE(hash.within_tolerance);
        CHECK(hash.first.cls == game::DumpClass::Exact);
        CHECK(std::string(hash.first.field.c_str()) == "hash");
        // The spell table identity is an input: reported separately, gated by its effects.
        CHECK(game::state_dump_field_class("spells", "defs_hash") == game::DumpClass::Info);
        CHECK(compare(base, set_field(base, "spells", "defs_hash", "0x0123456789abcdef")).differences == 0);
        CHECK_FALSE(compare(base, set_field(base, "spells", "casts", "7")).within_tolerance);
    }
    SUBCASE("missing, extra and reordered records") {
        const game::DumpCompareResult missing = compare(base, remove_line(base, "ent 33"));
        CHECK_FALSE(missing.within_tolerance);
        CHECK(missing.first.kind == game::DumpDiffKind::MissingRecord);
        CHECK(std::string(missing.first.context.c_str()) == "info_player_start");
        const game::DumpCompareResult extra = compare(remove_line(base, "ent 33"), base);
        CHECK(extra.first.kind == game::DumpDiffKind::ExtraRecord);
        CHECK(describe(extra.first).find("unexpected record") != std::string::npos);
        // A changed field list is a layout (format) difference.
        std::string renamed = base;
        renamed.replace(renamed.find(" air_ticks="), 11, " airticks=");
        CHECK(compare(base, renamed).first.kind == game::DumpDiffKind::Layout);
    }
    SUBCASE("a different tick or version is a layout difference") {
        std::string later = base;
        later.replace(later.find("tick 100"), 8, "tick 101");
        CHECK(compare(base, later).first.kind == game::DumpDiffKind::Layout);
    }
}

TEST_CASE("state dump: parser rejects malformed text with line numbers") {
    game::StateDump d;
    CHECK_FALSE(d.parse("").ok());
    CHECK_FALSE(d.parse("statedump 2\ntick 0\nend\n").ok());
    CHECK_FALSE(d.parse("statedump 1\nend\n").ok());
    CHECK_FALSE(d.parse("statedump 1\ntick 5\nworld map=x\n").ok());  // no end
    const grim::Status bad = d.parse("statedump 1\ntick 5\nworld map=x stray\nend\n");
    REQUIRE_FALSE(bad.ok());
    CHECK(std::string(bad.error().message).find("line 3") != std::string::npos);
    REQUIRE(d.parse("# comment\nstatedump 1\ntick 7\n\nent 3 cls=a\\x20b tn=\nend\ntrailing garbage").ok());
    CHECK(d.tick() == 7);
    REQUIRE(d.record_count() == 1);
    std::string_view v;
    CHECK(d.value(d.record(0), "cls", &v));
    CHECK(v == "a\\x20b");
    CHECK(d.value(d.record(0), "tn", &v));
    CHECK(v.empty());
    CHECK(d.find("ent", "3") == &d.record(0));
}

TEST_CASE("state dump: names with spaces and separators are escaped") {
    ReplayEnvironment env;
    MapBuilder b;
    b.room(Vec3(-256, -256, 0), Vec3(256, 256, 256));
    b.spawn(Vec3(0, 0, 40), 0.0f);
    const auto map = b.build("escape_test");
    auto w = make_world(map, "escape_test");
    REQUIRE(w->add_player("a b=c,d", game::kTeamNone, false) == 0);
    const std::string text = dump_text(*w);
    CHECK(get_field(text, "player 0", "name") == "a\\x20b\\x3dc\\x2cd");
    game::StateDump d;
    REQUIRE(d.parse(text).ok());
    CHECK(game::state_dump_schema_violations(d, nullptr) == 0);
}

TEST_CASE("checkpoints: file round trip, lookup and comparison") {
    ReplayEnvironment env;
    std::string dumps;
    u32 n = 0;
    run_scenario("idle_mover_drift", 128, [&](const game::GameWorld& w) {
        if (w.tick() % 64 == 0) {
            dumps += dump_text(w);
            ++n;
        }
    });
    REQUIRE(n == 3);
    game::CheckpointHeader h;
    h.demo.assign("x.gdem");
    h.map.assign("replay_drift");
    h.ticks = 128;
    h.final_hash = 0x1234;
    h.recorded_by.assign("test");
    h.reason.assign("unit test");
    grim::TextBuilder t(grim::MemTag::Temp);
    game::checkpoints_write_header(h, t);
    t.append(dumps);
    const std::string text(t.view());
    game::CheckpointFile f;
    REQUIRE(game::checkpoints_parse(text, &f).ok());
    CHECK(f.header.ticks == 128);
    CHECK(f.header.final_hash == 0x1234);
    CHECK(std::string(f.header.reason.c_str()) == "unit test");
    REQUIRE(f.checkpoints.size() == 3);
    CHECK(f.find(64) != nullptr);
    CHECK(f.find(65) == nullptr);
    game::CheckpointCompareResult r;
    game::checkpoints_compare(f, f, game::DumpTolerances(), &r);
    CHECK(r.ok());
    CHECK(r.identical == 3);
    // A changed value in the second checkpoint is reported at its tick with its file line.
    const size_t second = text.find("tick 64\n");
    std::string changed = text.substr(0, second) + set_field(text.substr(second), "pmove 2", "origin", "1,2,3");
    game::CheckpointFile g;
    REQUIRE(game::checkpoints_parse(changed, &g).ok());
    game::checkpoints_compare(f, g, game::DumpTolerances(), &r);
    CHECK_FALSE(r.ok());
    CHECK(r.failed == 1);
    CHECK(r.first.tick == 64);
    CHECK(std::string(r.first.field.c_str()) == "origin");
    CHECK(r.first.expected_line > f.checkpoints[1].line);
    // Missing checkpoint.
    game::CheckpointFile partial;
    // (cut before the second dump: only the tick-0 dump remains). The parsed file views
    // the text, so the text must outlive it (found by ASan: a temporary here).
    const std::string cut = text.substr(0, text.find("statedump 1\ntick 64\n"));
    REQUIRE(game::checkpoints_parse(cut, &partial).ok());
    game::checkpoints_compare(f, partial, game::DumpTolerances(), &r);
    CHECK(r.missing == 2);
    CHECK_FALSE(r.ok());
    // Malformed files.
    CHECK_FALSE(game::checkpoints_parse("", &g).ok());
    CHECK_FALSE(game::checkpoints_parse("replay-checkpoints 9\n", &g).ok());
    CHECK_FALSE(game::checkpoints_parse("replay-checkpoints 1\nstatedump 1\ntick 3\n", &g).ok());
    CHECK_FALSE(game::checkpoints_parse("replay-checkpoints 1\nticks x\n", &g).ok());
    CHECK_FALSE(game::checkpoints_parse(text + dumps.substr(0, dumps.find("end\n") + 4), &g).ok());  // tick 0 twice
}

TEST_CASE("replay: compact checkpoints carry unchanged records and expand to the same dumps") {
    std::string dumps;
    std::vector<std::string> each;
    run_scenario("idle_mover_drift", 192, [&](const game::GameWorld& w) {
        if (w.tick() % 64 == 0) {
            each.push_back(dump_text(w));
            dumps += each.back();
        }
    });
    REQUIRE(each.size() == 4);
    game::CheckpointHeader h;
    h.demo.assign("x.gdem");
    h.ticks = 192;
    grim::TextBuilder full(grim::MemTag::Temp);
    game::checkpoints_write_header(h, full);
    const size_t header_size = full.size();
    full.append(dumps);
    grim::TextBuilder compact(grim::MemTag::Temp);
    game::checkpoints_write_header(h, compact);
    game::checkpoints_write_dumps(dumps, compact);
    const std::string compact_text(compact.view());
    CHECK(compact_text.starts_with("replay-checkpoints 2\n"));
    // The idle player, the spawn points and the settings repeat: well under the full size.
    CHECK(compact.size() - header_size < (full.size() - header_size) * 3 / 4);
    CHECK(compact_text.find("\nrules =\n") != std::string::npos);
    // The first dump is always whole.
    const size_t second = compact_text.find("statedump 1\ntick 64\n");
    REQUIRE(second != std::string::npos);
    CHECK(compact_text.substr(0, second).find(" =\n") == std::string::npos);

    game::CheckpointFile c, f;
    REQUIRE(game::checkpoints_parse(compact_text, &c).ok());
    REQUIRE(game::checkpoints_parse(std::string(full.view()), &f).ok());
    REQUIRE(c.checkpoints.size() == 4);
    for (size_t i = 0; i < each.size(); ++i) {
        CHECK(std::string(c.checkpoints[i].text) == each[i]);
        CHECK(c.checkpoints[i].line == f.checkpoints[i].line);  // one line per record: file lines stay
    }
    game::CheckpointCompareResult r;
    game::checkpoints_compare(f, c, game::DumpTolerances(), &r);
    CHECK(r.ok());
    CHECK(r.identical == 4);

    game::CheckpointFile g;
    // A carried record needs a previous checkpoint that has it.
    const std::string first_dump = each[0];
    std::string orphan = "replay-checkpoints 2\n" + first_dump;
    orphan.replace(orphan.find("rules "), orphan.find('\n', orphan.find("rules ")) - orphan.find("rules "), "rules =");
    CHECK_FALSE(game::checkpoints_parse(orphan, &g).ok());
    std::string unknown = compact_text;
    unknown.replace(unknown.find("\nrules =\n") + 1, 7, "nosuch 5 =");
    CHECK_FALSE(game::checkpoints_parse(unknown, &g).ok());
    // Version 1 files (whole dumps) still read.
    std::string v1 = std::string(full.view());
    v1.replace(0, 20, "replay-checkpoints 1");
    REQUIRE(game::checkpoints_parse(v1, &g).ok());
    CHECK(g.checkpoints.size() == 4);
}

TEST_CASE("replay: settings drift names the changed default") {
    game::DemoHeader h;
    h.move_vars = game::move_vars_default();
    h.rules = game::GameRules();
    grim::TextBuilder t(grim::MemTag::Temp);
    CHECK(game::replay_settings_drift(h, game::move_vars_default(), game::GameRules(), &t) == 0);
    // Explicit values: the test must not depend on today's defaults.
    h.move_vars.friction = 5.0f;
    h.rules.respawn_time = 3.0f;
    game::MoveVars now = h.move_vars;
    now.friction = 5.1f;
    game::GameRules rules = h.rules;
    rules.respawn_time = 2.0f;
    CHECK(game::replay_settings_drift(h, now, rules, &t) == 2);
    const std::string text(t.view());
    MESSAGE(text);
    CHECK(text.find("movevars friction (sv_friction): recorded 5, now 5.1") != std::string::npos);
    CHECK(text.find("rules respawn_time") != std::string::npos);
}

TEST_CASE("replay: a demo refuses to play on a changed map (checksum of the scenario's inputs)") {
    ReplayEnvironment env;
    const Scenario* s = find_scenario("bhop_corridor");
    REQUIRE(s);
    std::string demo_text;
    REQUIRE(read_file(golden_path(s->name, ".gdem"), &demo_text));
    const std::vector<u8> demo(demo_text.begin(), demo_text.end());
    // Same map: plays.
    {
        const std::vector<u8> map = s->build_map();
        auto w = make_world(map, s->map_name);
        game::ReplayOptions opt;
        opt.interval = 0;
        opt.dump_final = false;
        game::ReplayResult r;
        CHECK(game::replay_demo(*w, grim::Span<const u8>(demo.data(), demo.size()), game::GameWorldConfig(), opt, &r)
                  .ok());
        CHECK(r.complete);
        CHECK(r.dump_count == 0);
    }
    // One more box in the same-named map: refused with a clear message.
    MapBuilder b("replay: bunny-hop corridor");
    b.room(Vec3(-256, -512, 0), Vec3(3072, 512, 256));
    b.world_box(Vec3(1200, -512, 0), Vec3(1232, 512, 16));
    b.world_box(Vec3(1800, -512, 0), Vec3(1900, -100, 64));
    b.world_box(Vec3(2000, -512, 0), Vec3(2001, -500, 1));  // the edit
    b.spawn(Vec3(0, 0, 40), 0.0f);
    b.spawn(Vec3(0, 380, 40), 0.0f);
    const auto changed = b.build("replay_corridor");
    auto w = make_world(changed, s->map_name);
    game::ReplayResult r;
    const grim::Status st = game::replay_demo(*w, grim::Span<const u8>(demo.data(), demo.size()),
                                              game::GameWorldConfig(), game::ReplayOptions(), &r);
    REQUIRE_FALSE(st.ok());
    MESSAGE(std::string(st.error().message));
    CHECK(std::string(st.error().message).find("differs from the recording") != std::string::npos);
    CHECK(r.ticks == 0);
}

TEST_CASE("replay: a relit build of the recorded map plays; changed geometry does not") {
    ReplayEnvironment env;
    const Scenario* s = find_scenario("player_collisions");
    REQUIRE(s);
    std::string demo_text, expected_text;
    REQUIRE(read_file(golden_path(s->name, ".gdem"), &demo_text));
    REQUIRE(read_file(golden_path(s->name, ".checkpoints"), &expected_text));
    const std::vector<u8> demo(demo_text.begin(), demo_text.end());
    game::CheckpointFile expected;
    REQUIRE(game::checkpoints_parse(expected_text, &expected).ok());
    REQUIRE(expected.header.map_sim_hash != 0);
    const grim::Span<const u8> demo_span(demo.data(), demo.size());
    // Reference: the same demo on the map as built.
    game::ReplayResult reference;
    {
        auto w = make_world(s->build_map(), s->map_name);
        REQUIRE(game::replay_demo(*w, demo_span, game::GameWorldConfig(), game::ReplayOptions(), &reference).ok());
        CHECK_FALSE(reference.map_relit);
    }
    // A "recompiled" map: same lumps, another source checksum (what a new ericw light run gives).
    std::vector<u8> relit = s->build_map();
    constexpr size_t kChecksumOffset = 16 + 8 * grim::gbsp::kLumpCount;  // gbsp::Header::source_checksum
    relit[kChecksumOffset] ^= 0x5A;
    {
        auto w = make_world(relit, s->map_name);
        CHECK(game::map_simulation_hash(w->bsp()) == expected.header.map_sim_hash);
        game::ReplayResult r;
        CHECK_FALSE(game::replay_demo(*w, demo_span, game::GameWorldConfig(), game::ReplayOptions(), &r).ok());
        game::ReplayOptions opt;
        opt.expected_map_sim_hash = expected.header.map_sim_hash;
        REQUIRE(game::replay_demo(*w, demo_span, game::GameWorldConfig(), opt, &r).ok());
        CHECK(r.map_relit);
        CHECK(r.complete);
        // The world hash covers the map checksum config string, so every tick hash differs
        // (informational); the state dumps print the simulation identity instead and match.
        CHECK(r.hash_mismatches == r.ticks);
        // Compared with the replay on the map as built (not with the golden, which the
        // golden test gates): byte-identical checkpoints.
        // (A parsed checkpoint file views its text: the strings outlive the files.)
        auto as_text = [&](const game::ReplayResult& rr) {
            grim::TextBuilder t(grim::MemTag::Temp);
            game::checkpoints_write_header(expected.header, t);
            t.append(rr.dumps.view());
            return std::string(t.view());
        };
        const std::string ref_text = as_text(reference), actual_text = as_text(r);
        game::CheckpointFile ref_cp, actual;
        REQUIRE(game::checkpoints_parse(ref_text, &ref_cp).ok());
        REQUIRE(game::checkpoints_parse(actual_text, &actual).ok());
        game::CheckpointCompareResult cmp;
        game::checkpoints_compare(ref_cp, actual, game::DumpTolerances(), &cmp);
        CHECK_MESSAGE(cmp.ok(), summary(cmp) << " " << (cmp.has_first ? describe(cmp.first) : std::string()));
        CHECK(cmp.expected == expected.checkpoints.size());
        CHECK(cmp.identical == cmp.expected);
        CHECK(std::string(r.dumps.view()) == std::string(reference.dumps.view()));
    }
    // Changed entities: refused even with the expected simulation hash.
    MapBuilder b("replay: player collisions");
    b.room(Vec3(-600, -600, 0), Vec3(600, 600, 320));
    b.spawn(Vec3(-250, 0, 40), 0.0f);
    b.spawn(Vec3(250, 0, 40), 180.0f);
    b.spawn(Vec3(0, -250, 40), 90.0f);
    b.spawn(Vec3(0, 261, 40), 270.0f);  // moved by 1 u
    const auto moved = b.build("replay_collisions");
    auto w = make_world(moved, s->map_name);
    game::ReplayOptions opt;
    opt.expected_map_sim_hash = expected.header.map_sim_hash;
    game::ReplayResult r;
    const grim::Status st = game::replay_demo(*w, demo_span, game::GameWorldConfig(), opt, &r);
    REQUIRE_FALSE(st.ok());
    CHECK(std::string(st.error().message).find("geometry or entities changed") != std::string::npos);
}

namespace {

u64 sim_hash_of(const bsp_test::TestMapData& d) {
    grim::Array<u8> bytes(grim::MemTag::Temp);
    bsp_test::write_test_map(d, bytes);
    grim::BspMap map;
    const grim::Status st = map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Temp, "t");
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    return game::map_simulation_hash(map);
}

}  // namespace

// Regression (Wave 4 gate run): two compiles of ashford_gb differed in one PVS
// byte (ericw vis is not deterministic) and the client refused the relit map.
// The simulation identity covers only what the simulation reads.
TEST_CASE("map_simulation_hash ignores render and network data, not simulation data") {
    const bsp_test::TestMapData base = bsp_test::make_test_map_data();
    const u64 h0 = sim_hash_of(base);

    // Render and network data: the PVS, render vertices, lightmap placement and
    // styles, texture projections, the BSP tree's leaf face lists, lighting.
    {
        bsp_test::TestMapData d = base;
        d.pvs_rows[2] ^= 0x01;  // cluster 2 now also sees cluster 0
        CHECK(sim_hash_of(d) == h0);
    }
    {
        bsp_test::TestMapData d = base;
        for (grim::gbsp::Vertex& v : d.vertices) {
            v.lm_uv[0] = 1.0f - v.lm_uv[0];
            v.uv[1] += 0.25f;
        }
        for (grim::gbsp::Face& f : d.faces) {
            f.lm_vecs[0][3] += 0.5f;
            f.tex_vecs[1][3] += 0.5f;
        }
        for (u8& b : d.lightmaps) b = static_cast<u8>(b ^ 0x10);
        CHECK(sim_hash_of(d) == h0);
    }
    // Simulation data: a face's bounds or material (brush surface matching),
    // a brush side, the entities.
    {
        bsp_test::TestMapData d = base;
        d.faces[0].maxs[2] += 1.0f;
        CHECK(sim_hash_of(d) != h0);
    }
    {
        bsp_test::TestMapData d = base;
        d.materials.push_back(d.materials[0]);
        std::memcpy(d.materials.back().name, "other", 6);
        d.faces[0].material = static_cast<u32>(d.materials.size() - 1);
        CHECK(sim_hash_of(d) != h0);
    }
    {
        bsp_test::TestMapData d = base;
        d.brush_sides[0].flags ^= 1u;
        CHECK(sim_hash_of(d) != h0);
    }
    {
        bsp_test::TestMapData d = base;
        d.entities += "{\n\"classname\" \"info_null\"\n}\n";
        CHECK(sim_hash_of(d) != h0);
    }
}

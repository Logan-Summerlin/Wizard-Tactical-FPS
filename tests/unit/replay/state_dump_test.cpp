// Canonical state dumps and replay checkpoints (game/server/sv_state_dump.h, sv_replay.h): schema, parser, per-class
// tolerances, difference reports, checkpoint files, settings drift and map identity.
#include <doctest.h>

#include <set>

#include "game/server/sv_demo.h"
#include "replay_scenarios.h"
#include "replay_test_util.h"
#include "tests/unit/bsp/test_map_builder.h"

using namespace rtest;
using game::DumpClass;
using game::DumpDiffKind;
using grim::f64;

namespace {

// Runs a scenario live and calls fn(world) at tick 0 and after each of `ticks` ticks.
template <typename Fn>
void run_scenario(const char* name, u32 ticks, Fn fn) {
    const Scenario& s = find_scenario(name);
    const auto w = make_world(s.build_map(), s.config(), s.map_name);
    const std::unique_ptr<Driver> d = s.make_driver();
    d->start(*w);
    fn(*w);
    while (w->tick() < ticks) {
        d->inputs(*w);
        w->run_tick();
        d->observe(*w);
        fn(*w);
    }
}

// The dumps of movers_triggers at ticks 0, 64, 128, 192.
std::vector<std::string> four_dumps() {
    std::vector<std::string> dumps;
    run_scenario("movers_triggers", 192, [&](const game::GameWorld& w) {
        if (w.tick() % 64 == 0) dumps.push_back(dump_text(w));
    });
    return dumps;
}

std::string replaced(std::string text, std::string_view from, std::string_view to) {
    const size_t at = text.find(from);
    REQUIRE_MESSAGE(at != std::string::npos, std::string(from));
    return text.replace(at, from.size(), to);
}
// The first record that starts with `key` ("pmove 0"), with its line break.
std::string record(const std::string& text, const std::string& key) {
    const size_t at = text.find("\n" + key + " ");
    REQUIRE(at != std::string::npos);
    return text.substr(at + 1, text.find('\n', at + 1) - at);
}
std::string get(const std::string& text, const std::string& key, const std::string& field) {
    const std::string line = record(text, key);
    const size_t at = line.find(" " + field + "=");
    REQUIRE(at != std::string::npos);
    const size_t start = at + field.size() + 2;
    return line.substr(start, line.find_first_of(" \n", start) - start);
}
std::string set(const std::string& text, const std::string& key, const std::string& field, const std::string& value) {
    const std::string line = record(text, key), old = " " + field + "=" + get(text, key, field);
    return replaced(text, line, replaced(line, old, " " + field + "=" + value));
}
// The first number of a value plus `delta`.
std::string shifted(const std::string& value, f64 delta) {
    const size_t comma = grim::min(value.find(','), value.size());
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.9g", std::stod(value.substr(0, comma)) + delta);
    return buf + value.substr(comma);
}

game::DumpCompareResult compare(const std::string& a, const std::string& b) {
    game::DumpCompareResult r;
    game::state_dump_compare_text(a, b, game::DumpTolerances(), &r);
    return r;
}
game::CheckpointCompareResult compare(const game::CheckpointFile& a, const game::CheckpointFile& b) {
    game::CheckpointCompareResult r;
    game::checkpoints_compare(a, b, game::DumpTolerances(), &r);
    return r;
}
bool parses(std::string_view checkpoints) {
    game::CheckpointFile f;
    return game::checkpoints_parse(checkpoints, &f).ok();
}

grim::Status play(game::GameWorld& w, const std::string& demo, u64 expected_map_sim_hash, game::ReplayResult* r) {
    game::ReplayOptions opt;
    opt.expected_map_sim_hash = expected_map_sim_hash;
    return game::replay_demo(w, as_span(demo), game::GameWorldConfig(), opt, r);
}

}  // namespace

TEST_CASE("state dump: every record follows the schema, for every record kind; equal worlds dump equal bytes") {
    const ReplayEnvironment env;
    std::set<std::string> kinds;
    const auto check = [&](const game::GameWorld& w) {
        const std::string text = dump_text(w);
        game::StateDump d;
        REQUIRE(d.parse(text).ok());
        CHECK(d.tick() == w.tick());
        CHECK(text_of([&](grim::TextBuilder& t) { game::state_dump_schema_violations(d, &t); }) == "");
        for (u32 i = 0; i < d.record_count(); ++i) kinds.insert(std::string(d.record(i).kind));
    };
    run_scenario("spells", 960, check);
    run_scenario("movers_triggers", 160, check);
    run_scenario("minions", 160, check);
    run_scenario("signatures", 160, check);
    run_scenario("utility_throws", 160, check);
    run_scenario("sunder_drop_pickup", 160, check);
    for (const char* kind :
         {"world", "movevars", "rules",   "cs",      "lightstyle", "spells",    "ent",    "player",
          "pmove", "spell",    "mover",   "trigger", "dummy",      "breakable", "light",  "projectile",
          "burn",  "minion",   "barrier", "field",   "archetype",  "dropped",   "sunder", "economy"}) {
        CHECK_MESSAGE(kinds.count(kind) == 1, "no '" << std::string(kind) << "' record");
    }
    const std::vector<std::string> a = four_dumps(), b = four_dumps();
    CHECK(a == b);
    const game::DumpCompareResult r = compare(a[3], b[3]);
    CHECK(r.identical);
    CHECK(r.within_tolerance);
    CHECK(r.inexact == 0);
    CHECK(r.compared_values > 100);
}

TEST_CASE("state dump: values may differ up to the tolerance of their class") {
    const ReplayEnvironment env;
    std::string base;
    run_scenario("player_collisions", 100, [&](const game::GameWorld& w) { base = dump_text(w); });

    struct Row {
        const char *key, *field;
        DumpClass cls;
        f64 within, beyond;
    };
    for (const Row& row : {Row{"pmove 0", "origin", DumpClass::Position, 0.015, 0.02},   // 1/64
                           Row{"pmove 0", "velocity", DumpClass::Velocity, 0.06, 0.07},  // 1/16
                           Row{"ent 1", "angles", DumpClass::Angle, 0.0039, 0.004},      // 1/256
                           Row{"player 0", "health", DumpClass::Amount, 0.015, 0.02},
                           Row{"pmove 0", "duck", DumpClass::Fraction, 0.0009, 0.0011},
                           Row{"pmove 0", "tag", DumpClass::Time, 0.0009, 0.0011}}) {
        CAPTURE(std::string(row.field));
        const std::string value = get(base, row.key, row.field);
        const game::DumpCompareResult ok = compare(base, set(base, row.key, row.field, shifted(value, row.within)));
        CHECK(ok.within_tolerance);
        CHECK_FALSE(ok.identical);
        CHECK(ok.inexact == 1);
        const game::DumpCompareResult bad = compare(base, set(base, row.key, row.field, shifted(value, row.beyond)));
        CHECK_FALSE(bad.within_tolerance);
        CHECK(bad.differences == 1);
        CHECK(bad.first.kind == DumpDiffKind::Value);
        CHECK(bad.first.cls == row.cls);
        CHECK(bad.first.field == row.field);
        CHECK(bad.first.abs_diff == doctest::Approx(row.beyond).epsilon(0.01));
    }
    // The report names the entity, the field and the component.
    const std::string origin = get(base, "pmove 0", "origin");
    const game::DumpDifference d = compare(base, set(base, "pmove 0", "origin", shifted(origin, 1.0))).first;
    CHECK(d.component == 0);
    CHECK(d.tolerance == doctest::Approx(1.0 / 64.0));
    CHECK(describe(d).starts_with("tick 100: pmove 0 (player 'alpha') origin[0] [position]: expected " +
                                  origin.substr(0, origin.find(','))));

    // Integers, enums, flags, names and hashes are exact; the same number spelled differently is equal.
    for (const auto& [key, field, value] : {std::tuple{"pmove 0", "air_ticks", "12345"},
                                            {"player 0", "name", "alphaX"},
                                            {"ent 1", "flags", "0x0000"},
                                            {"spells", "casts", "7"},
                                            {"movevars", "hash", "0x0123456789abcdef"}}) {
        CAPTURE(std::string(field));
        const game::DumpCompareResult r = compare(base, set(base, key, field, value));
        CHECK_FALSE(r.within_tolerance);
        CHECK(r.first.cls == DumpClass::Exact);
    }
    CHECK(compare(base, set(base, "player 0", "kills", "0.0")).within_tolerance);
    // Not compared: the movevars that differ from today's defaults, and the spell table's identity.
    CHECK(compare(base, set(base, "movevars", "nondefault", "friction:5")).differences == 0);
    CHECK(compare(base, set(base, "spells", "defs_hash", "0x0123456789abcdef")).differences == 0);
}

TEST_CASE("state dump: missing and extra records, changed layouts") {
    const ReplayEnvironment env;
    std::string base;
    run_scenario("player_collisions", 1, [&](const game::GameWorld& w) { base = dump_text(w); });
    const std::string spawn = "ent 33";
    const std::string without = replaced(base, record(base, spawn), "");
    const game::DumpCompareResult missing = compare(base, without), extra = compare(without, base);
    CHECK_FALSE(missing.within_tolerance);
    CHECK(missing.first.kind == DumpDiffKind::MissingRecord);
    CHECK(missing.first.context == "info_player_start");
    CHECK_FALSE(extra.within_tolerance);
    CHECK(extra.first.kind == DumpDiffKind::ExtraRecord);
    CHECK(describe(extra.first).find("unexpected record") != std::string::npos);
    CHECK(compare(base, replaced(base, " air_ticks=", " airticks=")).first.kind == DumpDiffKind::Layout);
    CHECK(compare(base, replaced(base, "tick 1\n", "tick 2\n")).first.kind == DumpDiffKind::Layout);
}

TEST_CASE("state dump: the parser reports malformed lines; names are escaped") {
    game::StateDump d;
    for (const char* bad :
         {"", "statedump 3\ntick 0\nend\n", "statedump 2\nend\n", "statedump 2\ntick 5\nworld map=x\n" /* no end */}) {
        CHECK_FALSE(d.parse(bad).ok());
    }
    const grim::Status bad = d.parse("statedump 2\ntick 5\nworld map=x stray\nend\n");
    REQUIRE_FALSE(bad.ok());
    CHECK(std::string(bad.error().message).find("line 3") != std::string::npos);
    REQUIRE(d.parse("# comment\nstatedump 2\ntick 7\n\nent 3 cls=a\\x20b tn=\nend\ntrailing garbage").ok());
    CHECK(d.tick() == 7);
    REQUIRE(d.record_count() == 1);
    CHECK(d.find("ent", "3") == &d.record(0));
    std::string_view v;
    CHECK(d.value(d.record(0), "cls", &v));
    CHECK(v == "a\\x20b");
    CHECK(d.value(d.record(0), "tn", &v));
    CHECK(v.empty());

    const ReplayEnvironment env;
    MapBuilder b("escape");
    b.room(Vec3(-256, -256, 0), Vec3(256, 256, 256));
    b.spawn(Vec3(0, 0, 40));
    const auto w = make_world(b.build("escape"), {}, "escape");
    REQUIRE(w->add_player("a b=c,d", game::kTeamNone, false) == 0);
    const std::string text = dump_text(*w);
    CHECK(get(text, "player 0", "name") == "a\\x20b\\x3dc\\x2cd");
    REQUIRE(d.parse(text).ok());
    CHECK(game::state_dump_schema_violations(d, nullptr) == 0);
}

TEST_CASE("checkpoints: compact files carry unchanged records and expand to the same dumps") {
    const ReplayEnvironment env;
    const std::vector<std::string> dumps = four_dumps();
    const std::string all = dumps[0] + dumps[1] + dumps[2] + dumps[3];
    game::CheckpointHeader h;
    h.demo.assign("x.gdem");
    h.ticks = 192;
    h.final_hash = 0x1234;
    h.reason.assign("unit test");
    const std::string header = text_of([&](grim::TextBuilder& t) { game::checkpoints_write_header(h, t); });
    const std::string whole = header + all, compact = checkpoints_text(h, all);
    CHECK(compact.starts_with("replay-checkpoints 2\n"));
    CHECK(compact.size() - header.size() < all.size() * 3 / 4);
    CHECK(compact.starts_with(header + dumps[0]));  // the first dump is whole
    CHECK(compact.find("\nrules =\n") != std::string::npos);

    game::CheckpointFile f, c;
    REQUIRE(game::checkpoints_parse(whole, &f).ok());
    REQUIRE(game::checkpoints_parse(compact, &c).ok());
    CHECK(c.header.ticks == 192);
    CHECK(c.header.final_hash == 0x1234);
    CHECK(c.header.reason == "unit test");
    REQUIRE(c.checkpoints.size() == 4);
    for (size_t i = 0; i < 4; ++i) {
        CHECK(c.checkpoints[i].text == dumps[i]);
        CHECK(c.checkpoints[i].line == f.checkpoints[i].line);  // one line a record
    }
    CHECK(c.find(64) == &c.checkpoints[1]);
    CHECK(c.find(65) == nullptr);
    CHECK(compare(f, c).ok());
    CHECK(compare(f, c).identical == 4);

    // A difference is reported at its tick with its line in the file; so is a missing checkpoint. (A parsed file views
    // its text, which must outlive it.)
    const std::string changed = header + dumps[0] + set(dumps[1], "pmove 1", "origin", "1,2,3") + dumps[2] + dumps[3];
    game::CheckpointFile g;
    REQUIRE(game::checkpoints_parse(changed, &g).ok());
    const game::CheckpointCompareResult r = compare(f, g);
    CHECK_FALSE(r.ok());
    CHECK(r.failed == 1);
    CHECK(r.first.tick == 64);
    CHECK(r.first.field == "origin");
    CHECK(r.first.expected_line > f.checkpoints[1].line);
    const std::string cut = header + dumps[0];
    REQUIRE(game::checkpoints_parse(cut, &g).ok());
    CHECK_FALSE(compare(f, g).ok());
    CHECK(compare(f, g).missing == 3);

    CHECK(parses(replaced(whole, "replay-checkpoints 2", "replay-checkpoints 1")));  // whole dumps, the old version
    CHECK_FALSE(parses(""));
    CHECK_FALSE(parses("replay-checkpoints 9\n"));
    CHECK_FALSE(parses("replay-checkpoints 1\nticks x\n"));
    CHECK_FALSE(parses("replay-checkpoints 1\nstatedump 2\ntick 3\n"));
    CHECK_FALSE(parses(whole + dumps[0]));  // tick 0 twice
    // A carried record needs a previous checkpoint that has it.
    CHECK_FALSE(parses(header + replaced(dumps[0], record(dumps[0], "rules"), "rules =\n")));
    CHECK_FALSE(parses(replaced(compact, "\nrules =\n", "\nnosuch 5 =\n")));
}

TEST_CASE("replay: settings drift names the changed default") {
    game::DemoHeader h;
    h.move_vars = game::move_vars_default();
    grim::TextBuilder t(grim::MemTag::Temp);
    CHECK(game::replay_settings_drift(h, game::move_vars_default(), game::GameRules(), &t) == 0);
    h.move_vars.friction = 5.0f;
    h.rules.respawn_time = 3.0f;
    game::MoveVars now = h.move_vars;
    now.friction = 5.1f;
    game::GameRules rules = h.rules;
    rules.respawn_time = 2.0f;
    CHECK(game::replay_settings_drift(h, now, rules, &t) == 2);
    CHECK(t.view().find("movevars friction (sv_friction): recorded 5, now 5.1") != std::string_view::npos);
    CHECK(t.view().find("rules respawn_time") != std::string_view::npos);
}

TEST_CASE("replay: a relit build of the recorded map plays; a changed map is refused") {
    const ReplayEnvironment env;
    const Scenario& s = find_scenario("player_collisions");
    const std::string demo = read_golden(s.name, ".gdem"), golden = read_golden(s.name, ".checkpoints");
    game::CheckpointFile expected;
    REQUIRE(game::checkpoints_parse(golden, &expected).ok());
    const u64 sim_hash = expected.header.map_sim_hash;
    std::vector<u8> map = s.build_map();
    game::ReplayResult reference, r;
    REQUIRE(play(*make_world(map, {}, s.map_name), demo, 0, &reference).ok());
    CHECK_FALSE(reference.map_relit);

    // The same lumps with another source checksum, as after a new light run.
    constexpr size_t kChecksumOffset = 16 + 8 * grim::gbsp::kLumpCount;  // gbsp::Header::source_checksum
    map[kChecksumOffset] ^= 0x5A;
    const auto relit = make_world(map, {}, s.map_name);
    CHECK(game::map_simulation_hash(relit->bsp()) == sim_hash);
    const grim::Status unknown = play(*relit, demo, 0, &r);
    REQUIRE_FALSE(unknown.ok());
    CHECK(std::string(unknown.error().message).find("differs from the recording") != std::string::npos);
    CHECK(r.ticks == 0);
    REQUIRE(play(*relit, demo, sim_hash, &r).ok());
    CHECK(r.map_relit);
    CHECK(r.complete);
    CHECK(r.hash_mismatches == r.ticks);  // the world hash covers the checksum; the dumps do not
    CHECK(r.dumps.view() == reference.dumps.view());

    // One spawn point moved by 1 u: refused even with the expected simulation hash.
    MapBuilder b("replay: player collisions");
    b.room(Vec3(-600, -600, 0), Vec3(600, 600, 320));
    b.spawn(Vec3(-250, 0, 40), 0.0f);
    b.spawn(Vec3(250, 0, 40), 180.0f);
    b.spawn(Vec3(0, -250, 40), 90.0f);
    b.spawn(Vec3(0, 261, 40), 270.0f);
    const grim::Status moved = play(*make_world(b.build(s.map_name), {}, s.map_name), demo, sim_hash, &r);
    REQUIRE_FALSE(moved.ok());
    CHECK(std::string(moved.error().message).find("geometry or entities changed") != std::string::npos);
}

TEST_CASE("map_simulation_hash ignores render and network data, not simulation data") {
    using Data = bsp_test::TestMapData;
    const auto hash_with = [](void (*edit)(Data&)) {
        Data d = bsp_test::make_test_map_data();
        edit(d);
        grim::Array<u8> bytes(grim::MemTag::Temp);
        bsp_test::write_test_map(d, bytes);
        grim::BspMap map;
        REQUIRE(map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Temp, "t").ok());
        return game::map_simulation_hash(map);
    };
    const u64 base = hash_with([](Data&) {});
    // Two compiles of one map can differ in the PVS (the vis tool is not deterministic) and in the light.
    CHECK(hash_with([](Data& d) { d.pvs_rows[2] ^= 0x01; }) == base);
    CHECK(hash_with([](Data& d) {
              for (grim::gbsp::Vertex& v : d.vertices) {
                  v.lm_uv[0] = 1.0f - v.lm_uv[0];
                  v.uv[1] += 0.25f;
              }
              for (grim::gbsp::Face& f : d.faces) {
                  f.lm_vecs[0][3] += 0.5f;
                  f.tex_vecs[1][3] += 0.5f;
              }
              for (u8& b : d.lightmaps) b = static_cast<u8>(b ^ 0x10);
          }) == base);
    CHECK(hash_with([](Data& d) { d.faces[0].maxs[2] += 1.0f; }) != base);
    CHECK(hash_with([](Data& d) {
              d.materials.push_back(d.materials[0]);
              std::snprintf(d.materials.back().name, sizeof(d.materials.back().name), "other");
              d.faces[0].material = static_cast<u32>(d.materials.size() - 1);
          }) != base);
    CHECK(hash_with([](Data& d) { d.brush_sides[0].flags ^= 1u; }) != base);
    CHECK(hash_with([](Data& d) { d.entities += "{\n\"classname\" \"info_null\"\n}\n"; }) != base);
}

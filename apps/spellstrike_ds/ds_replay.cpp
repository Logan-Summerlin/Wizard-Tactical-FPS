// Dedicated server console commands for canonical state dumps and replay
// verification (game/server/sv_state_dump.h, game/server/sv_replay.h;
// tests/golden/replay/README.md, tools/ci/replay.py).
//
//   state_dump [file]
//       Writes the canonical state dump of the running world to `file` (a
//       real path), or prints it to the log without an argument.
//   replay_check <demo.gdem> <expected.checkpoints> [actual.checkpoints]
//       Re-simulates the demo in a separate world, dumps the state at the
//       expected checkpoint ticks and compares within the dump tolerances
//       (the gate). Per-tick world hashes are compared with the recorded ones
//       (informational across compilers, ADR-0012). Optionally writes the
//       actual checkpoints for inspection. Ends with one machine-readable line:
//         replay_check: RESULT status=pass|fail|error check=<what> key=value ...
//   replay_checkpoints <demo.gdem> <out.checkpoints> [interval] [reason...]
//       Writes the checkpoint file of a demo (explicit golden updates only:
//       tools/ci/replay.py --update --reason).
//
// Paths are real file system paths (not the VFS); the maps come from the VFS
// (-basedir). These are diagnostics: they allocate and run between ticks.
#include <cstdio>

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "game/server/sv_main.h"
#include "game/server/sv_movevars.h"
#include "game/server/sv_replay.h"
#include "game/server/sv_state_dump.h"

namespace {

using grim::u32;
using grim::u64;
using grim::u8;

bool read_file(const char* path, grim::Array<u8>* out) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    bool ok = std::fseek(f, 0, SEEK_END) == 0;
    const long size = ok ? std::ftell(f) : -1;
    ok = ok && size >= 0 && std::fseek(f, 0, SEEK_SET) == 0;
    if (ok) {
        out->resize(static_cast<grim::usize>(size));
        ok = size == 0 || std::fread(out->data(), 1, out->size(), f) == out->size();
    }
    std::fclose(f);
    return ok;
}

bool write_file(const char* path, std::string_view text) {
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    bool ok = text.empty() || std::fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = std::fclose(f) == 0 && ok;
    return ok;
}

// Values in RESULT lines never contain spaces.
void append_token(grim::TextBuilder& out, std::string_view s) {
    if (s.empty()) {
        out.append("-");
        return;
    }
    for (char c : s) out.append_char(c == ' ' || c == '\t' || c == '\n' ? '_' : c);
}

const char* base_name(const char* path) {
    const char* b = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') b = p + 1;
    }
    return b;
}

void log_lines(const char* prefix, std::string_view text) {
    while (!text.empty()) {
        const grim::usize nl = text.find('\n');
        const std::string_view line = nl == std::string_view::npos ? text : text.substr(0, nl);
        grim::log_info("%s%.*s", prefix, static_cast<int>(line.size()), line.data());
        text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    }
}

void cmd_state_dump(const grim::CmdArgs& args) {
    game::GameWorld* w = game::sv_world();
    if (!w || !w->loaded()) {
        grim::log_error("state_dump: no map running");
        return;
    }
    grim::TextBuilder text(grim::MemTag::Temp);
    game::state_dump_write(*w, text);
    if (args.argc() < 2) {
        log_lines("", text.view());
        return;
    }
    if (!write_file(args.argv(1), text.view())) {
        grim::log_error("state_dump: cannot write '%s'", args.argv(1));
        return;
    }
    grim::log_info("state_dump: tick %u of %.*s written to %s (%llu bytes)", w->tick(),
                   static_cast<int>(w->map_name().size()), w->map_name().data(), args.argv(1),
                   static_cast<unsigned long long>(text.size()));
}

struct CheckOutcome {
    const char* status = "error";
    const char* check = "demo";
    grim::FixedString<64> map;
    u32 ticks = 0;
    u32 checkpoints = 0;
    u32 compared = 0;
    u32 failed = 0;
    u32 identical = 0;
    u32 missing = 0;
    u32 hash_mismatches = 0;
    grim::i64 first_hash_mismatch = -1;
    u64 final_hash = 0;
    u64 recorded_final_hash = 0;
    u32 drift = 0;
    bool spells_changed = false;
    bool map_relit = false;
    grim::FixedString<128> recorded_by;
};

void print_result(const char* demo, const CheckOutcome& o) {
    grim::TextBuilder line(grim::MemTag::Temp);
    line.appendf("replay_check: RESULT status=%s check=%s demo=", o.status, o.check);
    append_token(line, demo);
    line.append(" map=");
    append_token(line, o.map.view());
    line.appendf(
        " ticks=%u checkpoints=%u compared=%u failed=%u identical=%u missing=%u hash_mismatches=%u "
        "first_hash_mismatch=%lld final_hash=0x%016llx recorded_final_hash=0x%016llx drift=%u "
        "spells_changed=%u map_relit=%u recorded_by=",
        o.ticks, o.checkpoints, o.compared, o.failed, o.identical, o.missing, o.hash_mismatches,
        static_cast<long long>(o.first_hash_mismatch), static_cast<unsigned long long>(o.final_hash),
        static_cast<unsigned long long>(o.recorded_final_hash), o.drift, o.spells_changed ? 1u : 0u,
        o.map_relit ? 1u : 0u);
    append_token(line, o.recorded_by.view());
    line.append(" built_by=");
    append_token(line, game::replay_build_compiler());
    grim::log_info("%s", line.c_str());
}

// Reads the demo header's map name and checksum (to tell "map missing" and
// "map changed" from other errors).
bool demo_map(grim::Span<const u8> bytes, grim::FixedString<64>* map, u64* checksum) {
    game::DemoReader reader;
    if (!reader.open(bytes)) return false;
    map->assign(reader.header().map_name.view());
    *checksum = reader.header().map_checksum;
    return true;
}

void cmd_replay_check(const grim::CmdArgs& args) {
    if (args.argc() < 3) {
        grim::log_info("usage: replay_check <demo.gdem> <expected.checkpoints> [actual.checkpoints]");
        return;
    }
    const char* demo_path = args.argv(1);
    const char* expected_path = args.argv(2);
    CheckOutcome o;
    grim::Array<u8> demo(grim::MemTag::Demo);
    grim::Array<u8> expected_bytes(grim::MemTag::Temp);
    if (!read_file(demo_path, &demo)) {
        grim::log_error("replay_check: ERROR cannot read demo '%s'", demo_path);
        print_result(demo_path, o);
        return;
    }
    if (!read_file(expected_path, &expected_bytes)) {
        o.check = "checkpoints";
        grim::log_error("replay_check: ERROR cannot read checkpoints '%s'", expected_path);
        print_result(demo_path, o);
        return;
    }
    const std::string_view expected_text(reinterpret_cast<const char*>(expected_bytes.data()), expected_bytes.size());
    game::CheckpointFile expected;
    if (grim::Status st = game::checkpoints_parse(expected_text, &expected); !st) {
        o.check = "checkpoints";
        grim::log_error("replay_check: ERROR %s: %s", expected_path, st.error().message);
        print_result(demo_path, o);
        return;
    }
    o.recorded_by = expected.header.recorded_by;
    o.checkpoints = static_cast<u32>(expected.checkpoints.size());
    u64 demo_checksum = 0;
    if (!demo_map(demo.span(), &o.map, &demo_checksum)) {
        grim::log_error("replay_check: ERROR '%s' is not a readable GDEM demo", demo_path);
        print_result(demo_path, o);
        return;
    }
    char map_path[128];
    grim::str_format(map_path, sizeof(map_path), "maps/%s.gbsp", o.map.c_str());
    if (!grim::fs_exists(map_path)) {
        o.status = "skipped";
        o.check = "map-missing";
        grim::log_warn("replay_check: SKIPPED %s: %s is not in the base directory (compile the content first)",
                       demo_path, map_path);
        print_result(demo_path, o);
        return;
    }
    game::GameWorld* world = grim::mem_new<game::GameWorld>(grim::MemTag::Game);
    game::ReplayOptions opt;
    opt.interval = expected.header.interval;
    opt.expected_map_sim_hash = expected.header.map_sim_hash;
    game::ReplayResult r;
    const grim::Status st = game::replay_demo(*world, demo.span(), game::sv_world_config(), opt, &r);
    const bool map_changed = !st && world->loaded() && world->map_checksum() != demo_checksum;
    grim::mem_delete(world);
    o.ticks = r.ticks;
    o.hash_mismatches = r.hash_mismatches;
    o.first_hash_mismatch = r.first_hash_mismatch_tick;
    o.final_hash = r.final_hash;
    o.recorded_final_hash = r.recorded_final_hash;
    o.map_relit = r.map_relit;
    o.spells_changed =
        expected.header.spells_hash != 0 && r.spells_hash != 0 && r.spells_hash != expected.header.spells_hash;
    if (!st) {
        o.check = map_changed ? "map-changed" : "replay";
        grim::log_error("replay_check: ERROR %s: %s", demo_path, st.error().message);
        if (map_changed) {
            grim::log_info(
                "replay_check: HINT %s: the compiled map is not the one the demo was recorded on; if the "
                "change is intended, re-record the golden (tools/ci/replay.py --update --reason)",
                demo_path);
        }
        print_result(demo_path, o);
        return;
    }
    // Settings drift against the server's current cvars (defaults unless a cfg changed them).
    {
        game::DemoReader reader;
        if (reader.open(demo.span())) {
            grim::TextBuilder text(grim::MemTag::Temp);
            o.drift =
                game::replay_settings_drift(reader.header(), game::sv_move_vars(), game::sv_rules_from_cvars(), &text);
            if (o.drift) grim::log_warn("replay_check: DRIFT %s: %s", demo_path, text.c_str());
        }
    }
    if (o.map_relit) {
        grim::log_warn(
            "replay_check: NOTE %s: maps/%s.gbsp is another build of the recorded map (checksum differs, "
            "simulation data identical: relit); replayed",
            demo_path, o.map.c_str());
    }
    if (o.spells_changed) {
        grim::log_warn(
            "replay_check: NOTE %s: spell definitions differ from the recording (hash 0x%016llx, "
            "recorded 0x%016llx)",
            demo_path, static_cast<unsigned long long>(r.spells_hash),
            static_cast<unsigned long long>(expected.header.spells_hash));
    }
    // Actual checkpoints as a file (same header, the dumps of this run).
    grim::TextBuilder actual_text(grim::MemTag::Temp);
    game::CheckpointHeader h = expected.header;
    h.final_hash = r.final_hash;
    h.ticks = r.ticks;
    h.recorded_by.assign(game::replay_build_compiler());
    h.spells_hash = r.spells_hash;
    h.map_sim_hash = r.map_sim_hash;
    h.reason.assign("replay_check output (not a golden)");
    game::checkpoints_write_header(h, actual_text);
    game::checkpoints_write_dumps(r.dumps.view(), actual_text);
    if (args.argc() >= 4) {
        if (!write_file(args.argv(3), actual_text.view())) {
            grim::log_warn("replay_check: cannot write '%s'", args.argv(3));
        }
    }
    game::CheckpointFile actual;
    if (grim::Status pst = game::checkpoints_parse(actual_text.view(), &actual); !pst) {
        grim::log_error("replay_check: ERROR internal: %s", pst.error().message);
        print_result(demo_path, o);
        return;
    }
    game::CheckpointCompareResult cmp;
    game::checkpoints_compare(expected, actual, game::DumpTolerances(), &cmp);
    o.compared = cmp.compared;
    o.failed = cmp.failed;
    o.identical = cmp.identical;
    o.missing = cmp.missing;
    grim::TextBuilder summary(grim::MemTag::Temp);
    game::checkpoints_format_summary(cmp, summary);
    grim::log_info("replay_check: %s: %u ticks, %s", demo_path, r.ticks, summary.c_str());
    grim::log_info(
        "replay_check: %s: hashes: %u of %u ticks differ from the recording (informational across "
        "compilers; recorded by %s, replayed by %s), final 0x%016llx, recorded 0x%016llx",
        demo_path, r.hash_mismatches, r.ticks, o.recorded_by.c_str(), game::replay_build_compiler(),
        static_cast<unsigned long long>(r.final_hash), static_cast<unsigned long long>(r.recorded_final_hash));
    if (cmp.has_first) {
        grim::TextBuilder diff(grim::MemTag::Temp);
        game::state_dump_format_difference(cmp.first, diff);
        grim::log_error("replay_check: FIRST %s: %s", demo_path, diff.c_str());
    }
    const bool pass = cmp.ok() && r.complete && o.drift == 0;
    o.status = pass ? "pass" : "fail";
    o.check = !cmp.ok() ? "checkpoints" : (!r.complete ? "incomplete" : (o.drift ? "settings-drift" : "checkpoints"));
    print_result(demo_path, o);
}

void cmd_replay_checkpoints(const grim::CmdArgs& args) {
    if (args.argc() < 3) {
        grim::log_info("usage: replay_checkpoints <demo.gdem> <out.checkpoints> [interval] [reason...]");
        return;
    }
    const char* demo_path = args.argv(1);
    const char* out_path = args.argv(2);
    u32 interval = game::kDefaultCheckpointInterval;
    if (args.argc() >= 4 && (!grim::parse_u32(args.argv(3), &interval) || interval == 0)) {
        grim::log_error("replay_checkpoints: interval must be a positive number of ticks");
        return;
    }
    grim::TextBuilder reason(grim::MemTag::Temp);  // the remaining arguments, unquoted
    for (u32 i = 4; i < args.argc(); ++i) {
        if (i > 4) reason.append_char(' ');
        reason.append(args.argv(i));
    }
    grim::Array<u8> demo(grim::MemTag::Demo);
    if (!read_file(demo_path, &demo)) {
        grim::log_error("replay_checkpoints: cannot read '%s'", demo_path);
        return;
    }
    game::GameWorld* world = grim::mem_new<game::GameWorld>(grim::MemTag::Game);
    game::ReplayOptions opt;
    opt.interval = interval;
    game::ReplayResult r;
    const grim::Status st = game::replay_demo(*world, demo.span(), game::sv_world_config(), opt, &r);
    game::CheckpointHeader h;
    h.demo.assign(base_name(demo_path));
    h.map.assign(world->map_name());
    grim::mem_delete(world);
    if (!st || !r.complete || r.hash_mismatches) {
        grim::log_error("replay_checkpoints: %s does not replay cleanly (%s; %u hash mismatches): not written",
                        demo_path, st ? (r.complete ? "complete" : "incomplete") : st.error().message,
                        r.hash_mismatches);
        return;
    }
    h.ticks = r.ticks;
    h.interval = interval;
    h.final_hash = r.final_hash;
    h.recorded_by.assign(game::replay_build_compiler());
    h.spells_hash = r.spells_hash;
    h.map_sim_hash = r.map_sim_hash;
    h.reason.assign(reason.view().substr(0, 255));
    grim::TextBuilder text(grim::MemTag::Temp);
    game::checkpoints_write_header(h, text);
    game::checkpoints_write_dumps(r.dumps.view(), text);
    if (!write_file(out_path, text.view())) {
        grim::log_error("replay_checkpoints: cannot write '%s'", out_path);
        return;
    }
    grim::log_info("replay_checkpoints: %s: %u ticks, %u checkpoints, final hash 0x%016llx -> %s", demo_path, r.ticks,
                   r.dump_count, static_cast<unsigned long long>(r.final_hash), out_path);
}

grim::ConCommand g_state_dump("state_dump", cmd_state_dump,
                              "Canonical simulation state dump: state_dump [file] (no file: print)");
grim::ConCommand g_replay_check("replay_check", cmd_replay_check,
                                "Replays a demo and checks its state-dump checkpoints: replay_check <demo.gdem> "
                                "<expected.checkpoints> [actual.checkpoints]");
grim::ConCommand g_replay_checkpoints("replay_checkpoints", cmd_replay_checkpoints,
                                      "Writes the checkpoint file of a demo: replay_checkpoints <demo.gdem> "
                                      "<out.checkpoints> [interval] [reason...]");

}  // namespace

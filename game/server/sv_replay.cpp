// Replay verification with state-dump checkpoints (sv_replay.h).
#include "game/server/sv_replay.h"

#include <cstring>

#include "engine/core/log.h"
#include "game/server/sv_spell.h"

namespace game {

namespace {

#define GRIM_REPLAY_STR2(x) #x
#define GRIM_REPLAY_STR(x) GRIM_REPLAY_STR2(x)

#if defined(__clang__)
constexpr const char* kCompiler = "clang " GRIM_REPLAY_STR(__clang_major__) "." GRIM_REPLAY_STR(
    __clang_minor__) "." GRIM_REPLAY_STR(__clang_patchlevel__);
#elif defined(__GNUC__)
constexpr const char* kCompiler =
    "gcc " GRIM_REPLAY_STR(__GNUC__) "." GRIM_REPLAY_STR(__GNUC_MINOR__) "." GRIM_REPLAY_STR(__GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
constexpr const char* kCompiler = "msvc " GRIM_REPLAY_STR(_MSC_FULL_VER);
#else
constexpr const char* kCompiler = "unknown compiler";
#endif

std::string_view next_line(std::string_view& text, usize* consumed) {
    const usize nl = text.find('\n');
    std::string_view line = nl == std::string_view::npos ? text : text.substr(0, nl);
    *consumed = nl == std::string_view::npos ? text.size() : nl + 1;
    text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    return line;
}

bool split_key(std::string_view line, std::string_view* key, std::string_view* value) {
    line = grim::trim(line);
    const usize sp = line.find(' ');
    if (sp == std::string_view::npos) {
        *key = line;
        *value = std::string_view();
    } else {
        *key = line.substr(0, sp);
        *value = grim::trim(line.substr(sp + 1));
    }
    return !key->empty();
}

bool parse_hex64(std::string_view s, u64* out) {
    // Accepts "0x..." (parse_u64 handles the prefix) or bare hex digits.
    if (grim::parse_u64(s, out)) return true;
    if (s.empty() || s.size() > 16) return false;
    u64 v = 0;
    for (char c : s) {
        u64 d = 0;
        if (c >= '0' && c <= '9') {
            d = static_cast<u64>(static_cast<unsigned char>(c)) - u64{'0'};
        } else if (c >= 'a' && c <= 'f') {
            d = static_cast<u64>(static_cast<unsigned char>(c)) - u64{'a'} + 10u;
        } else if (c >= 'A' && c <= 'F') {
            d = static_cast<u64>(static_cast<unsigned char>(c)) - u64{'A'} + 10u;
        } else {
            return false;
        }
        v = (v << 4) | d;
    }
    *out = v;
    return true;
}

void dump_now(const GameWorld& world, ReplayResult* out) {
    state_dump_write(world, out->dumps);
    ++out->dump_count;
}

}  // namespace

const char* replay_build_compiler() { return kCompiler; }

// ---- Checkpoint files ----------------------------------------------------------------------------------

const Checkpoint* CheckpointFile::find(u32 tick) const {
    for (const Checkpoint& c : checkpoints) {
        if (c.tick == tick) return &c;
    }
    return nullptr;
}

grim::Status checkpoints_parse(std::string_view text, CheckpointFile* out) {
    out->header = CheckpointHeader{};
    out->checkpoints.clear();
    u32 line_no = 0;
    bool have_magic = false;
    std::string_view rest = text;
    // Header.
    while (rest.data() && !rest.empty()) {
        const std::string_view before = rest;
        usize consumed = 0;
        const std::string_view line = next_line(rest, &consumed);
        ++line_no;
        std::string_view key, value;
        if (!split_key(line, &key, &value) || key[0] == '#') continue;
        if (!have_magic) {
            u32 version = 0;
            if (key != "replay-checkpoints" || !grim::parse_u32(value, &version)) {
                return grim::make_error(grim::ErrorCode::Corrupt,
                                        "checkpoints line %u: expected 'replay-checkpoints <version>'", line_no);
            }
            if (version != kCheckpointsVersion) {
                return grim::make_error(grim::ErrorCode::Unsupported,
                                        "checkpoints: version %u, this build reads version %u", version,
                                        kCheckpointsVersion);
            }
            have_magic = true;
            continue;
        }
        if (key == "statedump") {
            rest = before;  // the first dump starts here
            --line_no;
            break;
        }
        CheckpointHeader& h = out->header;
        bool ok = true;
        if (key == "demo") {
            h.demo.assign(value);
        } else if (key == "map") {
            h.map.assign(value);
        } else if (key == "ticks") {
            ok = grim::parse_u32(value, &h.ticks);
        } else if (key == "interval") {
            ok = grim::parse_u32(value, &h.interval);
        } else if (key == "final_hash") {
            ok = parse_hex64(value, &h.final_hash);
        } else if (key == "recorded_by") {
            h.recorded_by.assign(value);
        } else if (key == "spells_hash") {
            ok = parse_hex64(value, &h.spells_hash);
        } else if (key == "map_sim_hash") {
            ok = parse_hex64(value, &h.map_sim_hash);
        } else if (key == "reason") {
            h.reason.assign(value);
        }  // unknown keys: ignored (forward compatible)
        if (!ok) {
            return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: bad value for '%.*s'", line_no,
                                    static_cast<int>(key.size()), key.data());
        }
    }
    if (!have_magic) return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints: empty file");
    // Dumps.
    while (rest.data() && !rest.empty()) {
        const char* start = rest.data();
        usize consumed = 0;
        std::string_view line = next_line(rest, &consumed);
        ++line_no;
        std::string_view key, value;
        if (!split_key(line, &key, &value) || key[0] == '#') continue;
        if (key != "statedump") {
            return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: expected 'statedump'", line_no);
        }
        Checkpoint cp;
        cp.line = line_no;
        bool have_tick = false;
        bool ended = false;
        usize length = consumed;
        while (rest.data() && !rest.empty()) {
            line = next_line(rest, &consumed);
            ++line_no;
            length += consumed;
            if (!split_key(line, &key, &value)) continue;
            if (!have_tick && key == "tick") {
                if (!grim::parse_u32(value, &cp.tick)) {
                    return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: bad tick", line_no);
                }
                have_tick = true;
            }
            if (key == "end") {
                ended = true;
                break;
            }
        }
        if (!have_tick || !ended) {
            return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: dump without %s", cp.line,
                                    have_tick ? "'end'" : "'tick'");
        }
        if (out->find(cp.tick)) {
            return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: tick %u appears twice", cp.line,
                                    cp.tick);
        }
        cp.text = std::string_view(start, length);
        out->checkpoints.push_back(cp);
    }
    return {};
}

void checkpoints_write_header(const CheckpointHeader& h, grim::TextBuilder& out) {
    out.appendf("replay-checkpoints %u\n", kCheckpointsVersion);
    out.append("# Canonical state dumps of a demo's re-simulation (game/server/sv_state_dump.h).\n");
    out.append("# Generated by an explicit golden update only: tests/golden/replay/README.md.\n");
    out.appendf("demo %s\n", h.demo.c_str());
    out.appendf("map %s\n", h.map.c_str());
    out.appendf("ticks %u\n", h.ticks);
    out.appendf("interval %u\n", h.interval);
    out.appendf("final_hash 0x%016llx\n", static_cast<unsigned long long>(h.final_hash));
    out.appendf("recorded_by %s\n", h.recorded_by.c_str());
    out.appendf("spells_hash 0x%016llx\n", static_cast<unsigned long long>(h.spells_hash));
    out.appendf("map_sim_hash 0x%016llx\n", static_cast<unsigned long long>(h.map_sim_hash));
    out.appendf("reason %s\n", h.reason.empty() ? "(none given)" : h.reason.c_str());
}

// ---- Replay ------------------------------------------------------------------------------------------------

grim::Status replay_demo(GameWorld& world, grim::Span<const u8> demo, const GameWorldConfig& config,
                         const ReplayOptions& options, ReplayResult* out) {
    out->report = DemoPlaybackReport{};
    out->ticks = 0;
    out->hash_mismatches = 0;
    out->first_hash_mismatch_tick = -1;
    out->final_hash = 0;
    out->recorded_final_hash = 0;
    out->complete = false;
    out->hashes.clear();
    out->recorded_hashes.clear();
    out->dumps.clear();
    out->dump_count = 0;
    out->spells_hash = 0;
    out->map_sim_hash = 0;
    out->map_relit = false;

    // Pre-pass: the recorded hash of every tick.
    grim::FixedString<64> map_name;
    u64 map_checksum = 0;
    {
        DemoReader reader;
        GRIM_TRY(reader.open(demo));
        map_name = reader.header().map_name;
        map_checksum = reader.header().map_checksum;
        DemoOp op;
        while (reader.next(&op)) {
            if (op.type == DemoOpType::TickEnd) out->recorded_hashes.push_back(op.hash);
        }
        out->recorded_final_hash = reader.complete() ? reader.trailer_final_hash() : 0;
    }
    out->hashes.reserve(out->recorded_hashes.size());

    DemoPlayback play;
    if (options.expected_map_sim_hash) {
        // Identify the map by its simulation data: accept a relit build, refuse changed geometry.
        if (!world.loaded() || world.map_name() != map_name.view()) GRIM_TRY(world.load_map(map_name.view(), config));
        if (world.map_checksum() != map_checksum) {
            const u64 sim = map_simulation_hash(world.bsp());
            if (sim != options.expected_map_sim_hash) {
                return grim::make_error(grim::ErrorCode::Unsupported,
                                        "demo: map '%s' differs from the recording: geometry or entities changed "
                                        "(simulation hash %016llx, recorded %016llx)",
                                        map_name.c_str(), static_cast<unsigned long long>(sim),
                                        static_cast<unsigned long long>(options.expected_map_sim_hash));
            }
            play.accept_map_checksum(world.map_checksum());
            out->map_relit = true;
        }
    }
    GRIM_TRY(play.begin(world, demo, config));
    out->map_sim_hash = map_simulation_hash(world.bsp());
    if (const SpellWorld* sw = sv_spell_world(world)) out->spells_hash = sw->spells.sim_hash();
    if (options.interval) dump_now(world, out);
    grim::Status status;
    u32 last_dumped = options.interval ? 0u : 0xFFFFFFFFu;
    for (;;) {
        const DemoPlayback::Step step = play.step();
        if (step == DemoPlayback::Step::Error) {
            status = play.error();
            break;
        }
        if (step == DemoPlayback::Step::End) break;
        const u64 hash = world.state_hash();
        const u32 index = out->ticks++;
        if (options.keep_hashes) out->hashes.push_back(hash);
        if (index >= out->recorded_hashes.size() || out->recorded_hashes[index] != hash) {
            if (out->hash_mismatches++ == 0) out->first_hash_mismatch_tick = static_cast<i64>(world.tick()) - 1;
        }
        out->final_hash = hash;
        if (options.interval && world.tick() % options.interval == 0) {
            dump_now(world, out);
            last_dumped = world.tick();
        }
    }
    out->report = play.report();
    out->complete = status.ok() && out->report.complete && out->ticks == out->recorded_hashes.size();
    if (options.dump_final && last_dumped != world.tick()) dump_now(world, out);
    play.end();
    if (!options.keep_hashes) out->recorded_hashes.clear();
    return status;
}

// ---- Comparison ----------------------------------------------------------------------------------------------

void checkpoints_compare(const CheckpointFile& expected, const CheckpointFile& actual, const DumpTolerances& tol,
                         CheckpointCompareResult* out) {
    *out = CheckpointCompareResult{};
    out->expected = static_cast<u32>(expected.checkpoints.size());
    for (const Checkpoint& e : expected.checkpoints) {
        const Checkpoint* a = actual.find(e.tick);
        if (!a) {
            ++out->missing;
            if (!out->has_first) {
                out->first = DumpDifference{};
                out->first.kind = DumpDiffKind::MissingRecord;
                out->first.tick = e.tick;
                out->first.record.assign("checkpoint");
                out->first.expected_line = e.line;
                out->has_first = true;
            }
            continue;
        }
        ++out->compared;
        StateDump ed, ad;
        DumpCompareResult r;
        const grim::Status se = ed.parse(e.text, e.line - 1);
        const grim::Status sa = se ? ad.parse(a->text, a->line - 1) : grim::Status();
        if (!se || !sa) {
            r.differences = 1;
            r.first.kind = DumpDiffKind::Layout;
            r.first.tick = e.tick;
            r.first.record.assign(!se ? "expected" : "actual");
            r.first.expected.assign(std::string_view(!se ? se.error().message : "").substr(0, 127));
            r.first.actual.assign(std::string_view(!se ? "" : sa.error().message).substr(0, 127));
        } else {
            state_dump_compare(ed, ad, tol, &r);
            r.identical = e.text == a->text;
        }
        out->identical += r.identical ? 1u : 0u;
        out->differences += r.differences;
        for (u32 c = 0; c < kDumpClassCount; ++c) {
            if (r.max_diff[c] > out->max_diff[c]) out->max_diff[c] = r.max_diff[c];
        }
        if (r.differences) {
            ++out->failed;
            if (!out->has_first) {
                out->first = r.first;
                out->has_first = true;
            }
        }
    }
}

void checkpoints_format_summary(const CheckpointCompareResult& r, grim::TextBuilder& out) {
    out.appendf("%u/%u checkpoints within tolerance (%u byte-identical", r.compared - r.failed, r.expected,
                r.identical);
    if (r.missing) out.appendf(", %u missing", r.missing);
    out.appendf(", %u difference(s)); max |diff|", r.differences);
    for (u32 c = 1; c < static_cast<u32>(DumpClass::Info); ++c) {
        out.appendf(" %s %.3g", dump_class_name(static_cast<DumpClass>(c)), r.max_diff[c]);
    }
}

// ---- Settings drift ------------------------------------------------------------------------------------------

u32 replay_settings_drift(const DemoHeader& recorded, const MoveVars& current_move_vars, const GameRules& current_rules,
                          grim::TextBuilder* description) {
    u32 n = 0;
    const MoveVarInfo* infos = move_var_infos();
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        u32 a = 0, b = 0;
        std::memcpy(&a, reinterpret_cast<const u8*>(&recorded.move_vars) + infos[i].offset, 4);
        std::memcpy(&b, reinterpret_cast<const u8*>(&current_move_vars) + infos[i].offset, 4);
        if (a == b) continue;
        if (description) {
            char ra[32], rb[32];
            grim::str_format_float(ra, sizeof(ra), move_var_get(recorded.move_vars, i));
            grim::str_format_float(rb, sizeof(rb), move_var_get(current_move_vars, i));
            description->appendf("%smovevars %s (%s): recorded %s, now %s", n ? "; " : "", infos[i].field,
                                 infos[i].cvar, ra, rb);
        }
        ++n;
    }
    static const char* const kRuleNames[kGameRulesFieldCount] = {
        "mode",        "respawn_time", "friendly_fire",       "friendly_fire_direct", "friendly_fire_area",
        "fall_damage", "cheats",       "dummy_respawn_scale",
    };
    for (u32 i = 0; i < kGameRulesFieldCount; ++i) {
        u32 a = 0, b = 0;
        std::memcpy(&a, reinterpret_cast<const u8*>(&recorded.rules) + 4 * i, 4);
        std::memcpy(&b, reinterpret_cast<const u8*>(&current_rules) + 4 * i, 4);
        if (a == b) continue;
        if (description) {
            description->appendf("%srules %s: recorded 0x%08x, now 0x%08x", n ? "; " : "", kRuleNames[i], a, b);
        }
        ++n;
    }
    return n;
}

}  // namespace game

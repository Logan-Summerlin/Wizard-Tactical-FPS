// Replay verification with state-dump checkpoints (sv_replay.h).
#include "game/server/sv_replay.h"

#include <cstring>
#include <utility>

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

// ---- Compact checkpoints (version 2) ----
// A record that is byte-identical to the record with the same key in the
// previous checkpoint is written as "<key> =" (sv_replay.h).

// One line of an (expanded) dump: offsets into its text.
struct RecordLine {
    u32 offset = 0;
    u32 length = 0;
    u32 key_length = 0;
};

// The key of a record line: its kind, plus its id when the second token is not a field ("ent 12",
// "player 0", "world"). The key is a prefix of the line.
std::string_view record_key(std::string_view line) {
    const usize sp = line.find(' ');
    if (sp == std::string_view::npos) return line;
    const usize sp2 = line.find(' ', sp + 1);
    const std::string_view second = line.substr(sp + 1, sp2 == std::string_view::npos ? sp2 : sp2 - sp - 1);
    if (second.empty() || second.find('=') != std::string_view::npos) return line.substr(0, sp);
    return line.substr(0, sp2 == std::string_view::npos ? line.size() : sp2);
}

// Lines that are never carried over: the dump frame and comments.
bool is_frame_line(std::string_view key) {
    return key.empty() || key[0] == '#' || key == "end" || key.starts_with("statedump") || key.starts_with("tick ");
}

// "<key> =": the record is the same as in the previous checkpoint.
bool is_carry_marker(std::string_view line) {
    if (line.size() < 3 || !line.ends_with(" =")) return false;
    return record_key(line).size() == line.size() - 2;
}

std::string_view line_at(std::string_view base, const RecordLine& r) { return base.substr(r.offset, r.length); }

// The record of `prev` (offsets into `base`) whose key is `key`, else nullptr. The first match wins, so
// the writer and the reader always resolve a key to the same line.
const RecordLine* find_record(std::string_view base, const grim::Array<RecordLine>& prev, std::string_view key) {
    for (const RecordLine& r : prev) {
        if (r.key_length == key.size() && base.substr(r.offset, r.key_length) == key) return &r;
    }
    return nullptr;
}

void add_record_line(grim::Array<RecordLine>& lines, usize offset, std::string_view line) {
    RecordLine r;
    r.offset = static_cast<u32>(offset);
    r.length = static_cast<u32>(line.size());
    r.key_length = static_cast<u32>(record_key(line).size());
    lines.push_back(r);
}

}  // namespace

const char* replay_build_compiler() { return kCompiler; }

// ---- Checkpoint files ----

const Checkpoint* CheckpointFile::find(u32 tick) const {
    for (const Checkpoint& c : checkpoints) {
        if (c.tick == tick) return &c;
    }
    return nullptr;
}

namespace {

// One dump of a checkpoint file, from "statedump" to "end": its lines are appended to `out->storage` with carried
// records ("<key> =") replaced by the record of the previous dump (`prev`, offsets into the storage).
grim::Status parse_one_dump(std::string_view& rest, u32& line_no, CheckpointFile* out, grim::Array<RecordLine>& prev,
                            Checkpoint* cp) {
    grim::TextBuilder& storage = out->storage;
    grim::Array<RecordLine> lines(grim::MemTag::Temp);
    bool have_tick = false;
    bool ended = false;
    while (rest.data() && !rest.empty() && !ended) {
        usize consumed = 0;
        std::string_view line = next_line(rest, &consumed);
        ++line_no;
        std::string_view key, value;
        const bool has_key = split_key(line, &key, &value);
        const RecordLine* carried = nullptr;
        if (is_carry_marker(line)) {
            const std::string_view rkey = record_key(line);
            carried = find_record(storage.view(), prev, rkey);
            if (!carried) {
                return grim::make_error(grim::ErrorCode::Corrupt,
                                        "checkpoints line %u: '%.*s =' but the previous checkpoint has no such record",
                                        line_no, static_cast<int>(rkey.size()), rkey.data());
            }
        } else if (has_key && !have_tick && key == "tick") {
            if (!grim::parse_u32(value, &cp->tick)) {
                return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: bad tick", line_no);
            }
            have_tick = true;
        }
        ended = has_key && key == "end";
        // A carried record is in the storage itself: make room first, then view it.
        storage.reserve(storage.size() + (carried ? carried->length : line.size()) + 1);
        if (carried) line = line_at(storage.view(), *carried);
        const usize offset = storage.size();
        storage.append(line);
        storage.append_char('\n');
        add_record_line(lines, offset, storage.view().substr(offset, line.size()));
    }
    if (!have_tick || !ended) {
        return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: dump without %s", cp->line,
                                have_tick ? "'end'" : "'tick'");
    }
    prev = std::move(lines);
    return {};
}

grim::Status parse_dumps(std::string_view rest, u32 line_no, CheckpointFile* out) {
    grim::Array<RecordLine> prev(grim::MemTag::Temp);
    grim::Array<usize> starts(grim::MemTag::Temp);  // storage offsets of the dumps (views are set at the end)
    while (rest.data() && !rest.empty()) {
        const std::string_view before = rest;
        usize consumed = 0;
        const std::string_view line = next_line(rest, &consumed);
        ++line_no;
        std::string_view key, value;
        if (!split_key(line, &key, &value) || key[0] == '#') continue;
        if (key != "statedump") {
            return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: expected 'statedump'", line_no);
        }
        rest = before;
        --line_no;
        Checkpoint cp;
        cp.line = line_no + 1;
        starts.push_back(out->storage.size());
        GRIM_TRY(parse_one_dump(rest, line_no, out, prev, &cp));
        if (out->find(cp.tick)) {
            return grim::make_error(grim::ErrorCode::Corrupt, "checkpoints line %u: tick %u appears twice", cp.line,
                                    cp.tick);
        }
        out->checkpoints.push_back(cp);
    }
    const std::string_view all = out->storage.view();
    for (usize i = 0; i < out->checkpoints.size(); ++i) {
        const usize end = i + 1 < starts.size() ? starts[i + 1] : all.size();
        out->checkpoints[i].text = all.substr(starts[i], end - starts[i]);
    }
    return {};
}

}  // namespace

grim::Status checkpoints_parse(std::string_view text, CheckpointFile* out) {
    out->header = CheckpointHeader{};
    out->checkpoints.clear();
    out->storage.clear();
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
            if (version == 0 || version > kCheckpointsVersion) {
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
    return parse_dumps(rest, line_no, out);
}

void checkpoints_write_header(const CheckpointHeader& h, grim::TextBuilder& out) {
    out.appendf("replay-checkpoints %u\n", kCheckpointsVersion);
    out.append("# Canonical state dumps of a demo's re-simulation (game/server/sv_state_dump.h).\n");
    out.append("# Generated by an explicit golden update only: docs/testing.md.\n");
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

void checkpoints_write_dumps(std::string_view dumps, grim::TextBuilder& out) {
    grim::Array<RecordLine> prev(grim::MemTag::Temp);
    grim::Array<RecordLine> cur(grim::MemTag::Temp);
    std::string_view rest = dumps;
    while (rest.data() && !rest.empty()) {
        const usize offset = static_cast<usize>(rest.data() - dumps.data());
        usize consumed = 0;
        const std::string_view line = next_line(rest, &consumed);
        const std::string_view key = record_key(line);
        if (key.starts_with("statedump")) {
            prev = std::move(cur);
            cur = grim::Array<RecordLine>(grim::MemTag::Temp);
        }
        add_record_line(cur, offset, line);
        const RecordLine* before = is_frame_line(key) ? nullptr : find_record(dumps, prev, key);
        if (before && line_at(dumps, *before) == line) {
            out.append(key);
            out.append(" =\n");
        } else {
            out.append(line);
            out.append_char('\n');
        }
    }
}

// ---- Replay ----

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

// ---- Comparison ----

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

// ---- Settings drift ----

namespace {

// The name of the GameRules field at byte `offset`.
const char* rule_name(u32 offset) {
    struct Name {
        usize offset;
        const char* name;
    };
    static constexpr Name kNames[] = {
        {offsetof(GameRules, mode), "mode"},
        {offsetof(GameRules, respawn_time), "respawn_time"},
        {offsetof(GameRules, friendly_fire), "friendly_fire"},
        {offsetof(GameRules, friendly_fire_direct), "friendly_fire_direct"},
        {offsetof(GameRules, friendly_fire_area), "friendly_fire_area"},
        {offsetof(GameRules, fall_damage), "fall_damage"},
        {offsetof(GameRules, cheats), "cheats"},
        {offsetof(GameRules, dummy_respawn_scale), "dummy_respawn_scale"},
        {offsetof(GameRules, archetypes), "archetypes"},
        {offsetof(GameRules, archetype_limit), "archetype_limit"},
    };
    for (const Name& n : kNames) {
        if (n.offset == offset) return n.name;
    }
    for (u32 i = 0; i < kSunderRuleCount; ++i) {
        const SunderRuleInfo& r = sunder_rule_info(static_cast<SunderRuleIndex>(i));
        const usize first = offsetof(GameRules, sunder) + r.offset;
        if (offset >= first && offset < first + 4 * static_cast<usize>(r.count)) return r.key;
    }
    return "?";
}

}  // namespace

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
    for (u32 i = 0; i < kGameRulesFieldCount; ++i) {
        u32 a = 0, b = 0;
        std::memcpy(&a, reinterpret_cast<const u8*>(&recorded.rules) + 4 * i, 4);
        std::memcpy(&b, reinterpret_cast<const u8*>(&current_rules) + 4 * i, 4);
        if (a == b) continue;
        if (description) {
            description->appendf("%srules %s: recorded 0x%08x, now 0x%08x", n ? "; " : "", rule_name(4 * i), a, b);
        }
        ++n;
    }
    return n;
}

}  // namespace game

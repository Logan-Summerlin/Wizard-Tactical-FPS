// Replay verification with state-dump checkpoints (QA principles 7 and 16;
// tests/golden/replay/README.md).
//
// A checkpoint file stores canonical state dumps (sv_state_dump.h) of a GDEM
// demo's re-simulation at fixed tick intervals and at its last tick, plus a
// header describing the recording:
//
//   replay-checkpoints 2
//   demo corridor_bhop.gdem
//   map corridor
//   ticks 960
//   interval 64
//   final_hash 0x37f9e752632ab939
//   recorded_by gcc 13.3.0
//   spells_hash 0x...        (SpellTable::sim_hash of the recording, 0 = none)
//   map_sim_hash 0x...       (map_simulation_hash of the recording's map, 0 = unknown)
//   reason initial recording
//   statedump 1
//   tick 0
//   ...
//   end
//   statedump 1
//   tick 64
//   world =                  (version 2: the same record as in the previous checkpoint)
//   ent 0 =
//   ent 1 gen=1 type=player ...
//   ...
//
// Compact checkpoints (version 2, checkpoints_write_dumps): a record line that
// is byte-identical to the line with the same key in the previous checkpoint is
// written as "<key> =". The key is the record's kind plus its id when it has
// one ("ent 12", "player 0", "world"; the first match wins). Spawn points,
// idle dummies, untouched triggers and the settings records repeat in every
// checkpoint, so this halves the files. The parser expands the markers, so
// comparisons always see whole dumps; version 1 files (no markers) still read.
//
// replay_demo() re-simulates a demo through DemoPlayback, collects the world
// hash of every tick next to the recorded one and writes dumps at the
// checkpoint ticks; checkpoints_compare() compares two checkpoint sets within
// the dump tolerances. Used by the replay regression tests
// (tests/unit/replay) and by the dedicated server's replay_check command
// (tools/ci/replay.py). Diagnostics code: allocates, never runs per tick in a
// game.
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/string_util.h"
#include "game/server/sv_demo.h"
#include "game/server/sv_state_dump.h"

namespace game {

inline constexpr u32 kCheckpointsVersion = 2;  // reads 1 and 2
inline constexpr u32 kDefaultCheckpointInterval = 64;

// Compiler and build of this binary ("gcc 13.3.0", "clang 18.1.3", "msvc 19.40.33811").
const char* replay_build_compiler();

// map_simulation_hash() (the identity of a map for replays) is in sv_state_dump.h.

// ---- Checkpoint files -------------------------------------------------------------------------
struct CheckpointHeader {
    grim::FixedString<128> demo;  // file name of the demo
    grim::FixedString<64> map;
    u32 ticks = 0;  // ticks in the demo
    u32 interval = kDefaultCheckpointInterval;
    u64 final_hash = 0;                  // world hash after the last tick, as recorded
    grim::FixedString<128> recorded_by;  // replay_build_compiler() of the recording build
    u64 spells_hash = 0;                 // SpellTable::sim_hash() at recording (0: no spell system)
    u64 map_sim_hash = 0;                // map_simulation_hash() of the recording's map (0: unknown)
    grim::FixedString<256> reason;       // why the golden was (re)recorded
};

struct Checkpoint {
    u32 tick = 0;
    std::string_view text;  // "statedump" .. "end\n"
    u32 line = 0;           // first line of the dump in the file (1-based)
};

// A parsed checkpoint file. The checkpoints view `storage`: the dumps with every
// carried record expanded (line breaks normalised to '\n').
struct CheckpointFile {
    CheckpointHeader header;
    grim::Array<Checkpoint> checkpoints{grim::MemTag::Temp};
    grim::TextBuilder storage{grim::MemTag::Temp};
    const Checkpoint* find(u32 tick) const;
};

grim::Status checkpoints_parse(std::string_view text, CheckpointFile* out);
// Header lines (up to and excluding the first dump).
void checkpoints_write_header(const CheckpointHeader& header, grim::TextBuilder& out);
// Appends `dumps` (concatenated state dumps, ReplayResult::dumps) in the
// compact form of version 2: records unchanged since the previous dump become
// "<key> =".
void checkpoints_write_dumps(std::string_view dumps, grim::TextBuilder& out);

// ---- Replay -------------------------------------------------------------------------------------
struct ReplayOptions {
    u32 interval = kDefaultCheckpointInterval;  // dump every N ticks (and tick 0); 0 = no periodic dumps
    bool dump_final = true;                     // dump the last tick
    bool keep_hashes = true;                    // fill ReplayResult::hashes / recorded_hashes
    // map_simulation_hash() the demo's map had when it was recorded (0 =
    // unknown: the map must match the demo's checksum exactly). With it, a
    // relit build of the same map (other checksum, same simulation data) plays.
    u64 expected_map_sim_hash = 0;
};

struct ReplayResult {
    DemoPlaybackReport report;  // DemoPlayback's own report
    u32 ticks = 0;
    u32 hash_mismatches = 0;  // ticks whose hash differs from the recorded TickEnd hash
    i64 first_hash_mismatch_tick = -1;
    u64 final_hash = 0;
    u64 recorded_final_hash = 0;                           // trailer (0 when the demo has none)
    bool complete = false;                                 // the demo has a trailer and every tick replayed
    grim::Array<u64> hashes{grim::MemTag::Temp};           // world hash after each replayed tick
    grim::Array<u64> recorded_hashes{grim::MemTag::Temp};  // TickEnd hashes in the demo
    grim::TextBuilder dumps{grim::MemTag::Temp};           // concatenated checkpoint dumps
    u32 dump_count = 0;
    u64 spells_hash = 0;     // SpellTable::sim_hash() of the replaying world
    u64 map_sim_hash = 0;    // map_simulation_hash() of the replaying world's map
    bool map_relit = false;  // the map's checksum differs from the demo's, its simulation data does not
};

// Re-simulates `demo` on `world` (DemoPlayback: the map must be loaded or
// loadable through the VFS) and fills `out`. Errors: the demo cannot start
// (bad file, map checksum, item data) or a corrupt op mid-way (`out` then
// holds the ticks replayed so far).
grim::Status replay_demo(GameWorld& world, grim::Span<const u8> demo, const GameWorldConfig& config,
                         const ReplayOptions& options, ReplayResult* out);

// ---- Comparison -------------------------------------------------------------------------------------
struct CheckpointCompareResult {
    u32 expected = 0;     // checkpoints in the expected file
    u32 compared = 0;     // found in the actual set and compared
    u32 missing = 0;      // expected checkpoints the actual set lacks
    u32 failed = 0;       // compared checkpoints with differences beyond tolerance
    u32 identical = 0;    // byte-identical checkpoints
    u32 differences = 0;  // total differences over every checkpoint
    f64 max_diff[kDumpClassCount] = {};
    DumpDifference first;  // first difference of the first failing checkpoint
    bool has_first = false;
    bool ok() const { return expected > 0 && compared == expected && failed == 0 && missing == 0; }
};

void checkpoints_compare(const CheckpointFile& expected, const CheckpointFile& actual, const DumpTolerances& tolerances,
                         CheckpointCompareResult* out);
// One-line summary: "16/16 checkpoints within tolerance (16 identical); max |diff| position 0 ...".
void checkpoints_format_summary(const CheckpointCompareResult& r, grim::TextBuilder& out);

// ---- Settings drift -----------------------------------------------------------------------------------
// Compares the settings a demo was recorded with (its header) to `current`
// (the defaults the game runs with now). A demo replays with its recorded
// settings, so a changed default would otherwise leave the goldens silently
// describing an old game. Returns the number of differing fields and
// describes them ("movevars friction (sv_friction): recorded 5, now 5.1").
u32 replay_settings_drift(const DemoHeader& recorded, const MoveVars& current_move_vars, const GameRules& current_rules,
                          grim::TextBuilder* description);

}  // namespace game

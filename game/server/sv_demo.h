// Demo recording and re-simulation through GameWorld (docs/design/game.md 10).
//
// Recording: a DemoRecorder is a WorldInputRecorder that streams the GDEM
// format (game/shared/demo.h) to a file or to memory. Recordings start on a
// fresh world (tick 0, right after load_map/restart): the header carries the
// map, settings and the players present at that moment.
//
//   world.restart(cfg);                                  // tick 0
//   ... add the players that the header should list ...
//   DemoRecorder rec;  GRIM_TRY(rec.open_file(path, demo_header_for_world(world)));
//   world.set_recorder(&rec);
//   ... run ticks ...
//   world.set_recorder(nullptr);  rec.finish(world.state_hash());
//
// Playback (headless verification, the client's timedemo): no networking is
// involved, the demo drives a GameWorld directly:
//
//   GameWorld* w = grim::mem_new<GameWorld>(grim::MemTag::Game);
//   DemoPlayback play;
//   GRIM_TRY(play.begin(*w, bytes, cfg));    // loads maps/<header map>.gbsp if needed, checks the
//                                            // checksum and item data, restarts with the recorded
//                                            // settings and seed, adds the header players, sets
//                                            // playback mode (exact recorded commands)
//   while (play.step() == DemoPlayback::Step::Tick) {
//       // the world advanced one tick: render it, read w->events(), ...
//   }
//   play.end();                              // leaves playback mode
//   play.report(): ticks, final hash, hash mismatches (first tick), complete
//
// Each step() applies the recorded inputs of one tick (players joining or
// leaving, settings, cheats, commands) and runs GameWorld::run_tick(), then
// compares the world hash with the recorded one.
#pragma once

#include <cstdio>

#include "engine/core/array.h"
#include "game/server/game_world.h"
#include "game/shared/demo.h"

namespace game {

// Header describing `world` as it is now (call at tick 0, before attaching
// the recorder): map, checksum, seed, settings, item hash, current players.
DemoHeader demo_header_for_world(const GameWorld& world);

class DemoRecorder final : public WorldInputRecorder {
public:
    DemoRecorder() = default;
    ~DemoRecorder() override;
    DemoRecorder(const DemoRecorder&) = delete;
    DemoRecorder& operator=(const DemoRecorder&) = delete;

    // Streams to `real_path` (written as "<real_path>.tmp", renamed by finish()).
    grim::Status open_file(const char* real_path, const DemoHeader& header);
    // Appends to `out` (tests, in-memory demos). `out` must outlive the recording.
    grim::Status open_memory(grim::Array<u8>* out, const DemoHeader& header);
    // Writes the trailer, closes and (file) renames into place. False on any
    // write error (the partial .tmp file is left for inspection).
    bool finish(u64 final_hash);
    // Stops without a trailer and deletes the temporary file.
    void abort();
    bool active() const { return writer_.active(); }
    bool failed() const { return writer_.failed(); }
    u32 ticks() const { return writer_.ticks_written(); }
    u64 bytes() const { return writer_.bytes_written(); }
    const char* path() const { return path_; }

    void on_tick_begin(u32 tick) override { writer_.tick(tick); }
    void on_cmd(u32 slot, const UserCmd& cmd) override { writer_.cmd(static_cast<u8>(slot), cmd); }
    void on_add_player(u32 slot, u8 team, bool bot, std::string_view name) override {
        writer_.add_player(static_cast<u8>(slot), team, bot ? kDemoPlayerBot : 0, name);
    }
    void on_remove_player(u32 slot) override { writer_.remove_player(static_cast<u8>(slot)); }
    void on_move_vars(const MoveVars& vars) override { writer_.move_vars(vars); }
    void on_rules(const GameRules& rules) override { writer_.rules(rules); }
    void on_cheats(u32 slot, u16 cheats) override { writer_.cheats(static_cast<u8>(slot), cheats); }
    void on_kill_player(u32 slot) override { writer_.kill_player(static_cast<u8>(slot)); }
    void on_fire_targets(std::string_view targetname) override { writer_.fire_targets(targetname); }
    void on_set_pose(u32 slot, u8 parts, Vec3 origin, Angles angles) override {
        writer_.set_pose(static_cast<u8>(slot), parts, origin, angles);
    }
    void on_player_action(u32 slot, PlayerAction action, u16 arg) override {
        writer_.player_action(static_cast<u8>(slot), static_cast<u8>(action), arg);
    }
    void on_tick_end(u32 tick, u64 state_hash) override {
        GRIM_UNUSED(tick);
        writer_.tick_end(state_hash);
    }

private:
    static bool file_sink(const void* data, usize size, void* user);
    static bool memory_sink(const void* data, usize size, void* user);

    DemoWriter writer_;
    std::FILE* file_ = nullptr;
    grim::Array<u8>* memory_ = nullptr;
    char path_[1024] = {};
    char tmp_path_[1040] = {};
};

struct DemoPlaybackReport {
    u32 ticks = 0;       // ticks re-simulated
    u32 mismatches = 0;  // ticks whose world hash differs from the recording
    u32 first_mismatch_tick = 0;
    u64 final_hash = 0;           // world hash after the last tick
    u64 recorded_final_hash = 0;  // from the trailer (0 when the demo is incomplete)
    bool complete = false;        // the trailer was read
    // False when the map is a relit build of the recorded one (accept_map_checksum):
    // the world hash covers the map checksum, so the recorded hashes cannot match and
    // mismatches are not counted. Verify such playback with state-dump checkpoints.
    bool hashes_comparable = true;
    f64 seconds = 0.0;  // wall time spent in step()
};

class DemoPlayback {
public:
    enum class Step { Tick, End, Error };

    // Validates the demo and prepares `world` (see the top of the file).
    // `config` supplies items/surfaces/materials; settings and the seed come
    // from the demo. The bytes must stay alive until end().
    grim::Status begin(GameWorld& world, grim::Span<const u8> bytes, const GameWorldConfig& config);
    // Accepts, at the next begin(), a loaded map whose checksum is `checksum`
    // although the demo names another build of the map: the caller verified
    // that its simulation data is identical (a relit map; the light
    // and vis compilers are not deterministic, see map_simulation_hash() in
    // sv_state_dump.h). 0 = off. Consumed by the next begin() (and cleared by end()).
    void accept_map_checksum(u64 checksum) { accept_checksum_ = checksum; }
    // Re-simulates the next recorded tick.
    Step step();
    void end();
    bool active() const { return world_ != nullptr; }
    const DemoHeader& header() const { return reader_.header(); }
    const DemoPlaybackReport& report() const { return report_; }
    const grim::Status& error() const { return error_; }

private:
    GameWorld* world_ = nullptr;
    DemoReader reader_;
    DemoPlaybackReport report_;
    grim::Status error_;
    u64 accept_checksum_ = 0;
};

}  // namespace game

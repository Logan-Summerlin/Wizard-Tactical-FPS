// Demo recording and re-simulation through GameWorld. Recording: a DemoRecorder is a WorldInputRecorder that streams
// the GDEM format (game/shared/demo.h) to a file or to memory. Recordings start on a fresh world (tick 0, right after
// load_map/restart): the header carries the map, settings and the players present at that moment.
#pragma once

#include <cstdio>

#include "engine/core/array.h"
#include "game/server/game_world.h"
#include "game/shared/demo.h"

namespace game {

// Header describing `world` as it is now (call at tick 0, before attaching
// the recorder): map, its hash, seed, settings, item hash, current players.
DemoHeader demo_header_for_world(const GameWorld& world);

// How often a recording holds the hash of the world. It costs as much as a good part of the tick, and a replay that
// checks it once a second finds a difference all the same, only not its tick.
enum class DemoHashes : u8 { EveryTick, EverySecond };

class DemoRecorder final : public WorldInputRecorder {
public:
    DemoRecorder() = default;
    ~DemoRecorder() override;
    DemoRecorder(const DemoRecorder&) = delete;
    DemoRecorder& operator=(const DemoRecorder&) = delete;

    // Streams to `real_path`. The file is written out once per second: after a crash it plays up to the last second.
    grim::Status open_file(const char* real_path, const DemoHeader& header, DemoHashes hashes = DemoHashes::EveryTick);
    // Appends to `out` (tests, in-memory demos). `out` must outlive the recording.
    grim::Status open_memory(grim::Array<u8>* out, const DemoHeader& header, DemoHashes hashes = DemoHashes::EveryTick);
    // Writes the trailer and closes. False on any write error.
    bool finish(u64 final_hash);
    // Closes without a trailer; what was written stays.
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
    void on_tick_end(const GameWorld& world, u32 tick) override;

private:
    static bool file_sink(const void* data, usize size, void* user);
    static bool memory_sink(const void* data, usize size, void* user);

    DemoWriter writer_;
    DemoHashes hashes_ = DemoHashes::EveryTick;
    std::FILE* file_ = nullptr;
    grim::Array<u8>* memory_ = nullptr;
    char path_[1024] = {};
};

struct DemoPlaybackReport {
    u32 ticks = 0;       // ticks re-simulated
    u32 mismatches = 0;  // ticks whose world hash differs from the recording, of those that have one
    u32 first_mismatch_tick = 0;
    u64 final_hash = 0;           // world hash at the end of the demo (0 before)
    u64 recorded_final_hash = 0;  // from the trailer (0 when the demo is incomplete)
    bool complete = false;        // the trailer was read
    f64 seconds = 0.0;            // wall time spent in step()

    // What was played is what was recorded.
    bool matches() const { return mismatches == 0 && (!complete || final_hash == recorded_final_hash); }
};

class DemoPlayback {
public:
    enum class Step { Tick, End, Error };

    // Validates the demo and prepares `world` (see the top of the file). `config` supplies items/surfaces/materials;
    // settings and the seed come from the demo. The bytes must stay alive until end().
    grim::Status begin(GameWorld& world, grim::Span<const u8> bytes, const GameWorldConfig& config);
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
};

}  // namespace game

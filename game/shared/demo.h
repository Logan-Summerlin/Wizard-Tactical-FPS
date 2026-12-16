// GDEM: command-stream demos (PROJECT_PLAN 19.1 "demo record and timedemo";
// docs/design/game.md 10).
//
// A demo stores the world's INPUTS, not its state: the map identity, the
// movement and rules settings, the players, and every UserCmd the server
// executed, tick by tick. Playing a demo re-simulates the map through
// GameWorld, which is deterministic, so the result is bit-identical to the
// recording (every tick carries the world state hash to prove it).
//
// File layout (little-endian, version 1):
//
//   Header
//     u32  magic           'GDEM' (0x4D454447)
//     u32  version         kDemoVersion (1)
//     u32  header_bytes    size of the whole header (forward compatibility)
//     u32  sim_version     kGameSimVersion of the recording build
//     u32  tick_rate       64
//     u32  start_tick      first recorded tick (0: recordings start at a map (re)load)
//     u64  rng_seed        world RNG seed
//     u64  map_checksum    .gbsp header source_checksum
//     u64  move_vars_hash  move_vars_hash(MoveVars at the start)
//     u64  items_hash      ItemTable::sim_hash() (item move speeds)
//     char map_name[64]    NUL-padded
//     u32  movevar_count   kMoveVarCount, then movevar_count x u32 field bits
//     u32  rules_count     kGameRulesFieldCount, then rules_count x u32 field bits (a reader
//                          accepts 8..kGameRulesFieldCount: fields a Phase 1 demo lacks keep their defaults)
//     u32  player_count    <= kMaxPlayers, then per player:
//          u8 slot, u8 team, u8 flags (DemoPlayerFlags), u8 name_len (< 32), name bytes
//   Body: a sequence of ops, each starting with a u8 opcode
//     0x01 Tick         u32 tick                      starts the inputs of a tick
//     0x02 Cmd          u8 slot, UserCmd (20 bytes)   one executed command, in execution order
//     0x03 AddPlayer    u8 slot, u8 team, u8 flags, u8 name_len, name
//     0x04 RemovePlayer u8 slot
//     0x05 MoveVars     u32 count, count x u32        settings changed before this tick
//     0x06 Rules        u32 count, count x u32
//     0x07 Cheats       u8 slot, u16 EntityFlags (kEntNoclip | kEntGod)
//     0x08 TickEnd      u64 world state hash after the tick
//     0x09 KillPlayer   u8 slot                       console "kill" (GameWorld::kill_player)
//     0x0A FireTargets  u8 len (1..63), name          console "ent_fire" (GameWorld::console_fire)
//     0x0B PlayerAction u8 slot, u8 action, u16 arg    give / drop / buy / sell / ready (GameWorld::player_action)
//     0x0C SetPose      u8 slot, u8 parts (DemoPoseParts), 3 x f32 origin, 3 x f32 angles (pitch yaw roll),
//                       floats as their IEEE-754 bits    console "setpos" / "setang" (GameWorld::set_player_pose)
//   Trailer
//     0xFF End          u32 tick_count, u64 final_hash, u64 body_hash, u32 'MEDG'
//                       body_hash: Hasher64 (seed kDemoBodyHashSeed) of every byte of the
//                       file before the body_hash field (header, ops, End opcode,
//                       tick_count and final_hash)
//
// UserCmd serialisation (20 bytes): command_number u32, tick u32, pitch u16,
// yaw u16, forward i8, side i8, up i8, fire_fraction u8, buttons u16,
// item_select u8, interp_ticks u8.
//
// The reader treats the file as hostile: every count, slot and length is
// bounds-checked, unknown opcodes and version mismatches are errors with a
// clear message, and a demo cut short (no trailer, e.g. a crash) can still be
// played up to its last complete tick.
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/hash.h"
#include "engine/core/result.h"
#include "game/shared/game_rules.h"
#include "game/shared/move_vars.h"
#include "game/shared/usercmd.h"

namespace game {

inline constexpr u32 kDemoMagic = 0x4D454447u;         // "GDEM"
inline constexpr u32 kDemoTrailerMagic = 0x4744454Du;  // "MEDG"
inline constexpr u32 kDemoVersion = 1;
inline constexpr u64 kDemoBodyHashSeed = 0x4744454D424F4459ull;  // "GDEMBODY" (grim::Hasher64 seed)
inline constexpr u32 kDemoMaxNameLength = 31;                    // player names
inline constexpr u32 kDemoMaxTargetLength = 63;                  // FireTargets names
inline constexpr usize kDemoMaxHeaderBytes = 64 * 1024;

enum DemoPlayerFlags : u8 {
    kDemoPlayerBot = 1u << 0,
};

// What a SetPose op sets (GameWorld::set_player_pose).
enum DemoPoseParts : u8 {
    kPoseOrigin = 1u << 0,
    kPoseAngles = 1u << 1,
    kPoseAll = kPoseOrigin | kPoseAngles,
};

enum class DemoOpType : u8 {
    None = 0,
    Tick = 0x01,
    Cmd = 0x02,
    AddPlayer = 0x03,
    RemovePlayer = 0x04,
    MoveVars = 0x05,
    Rules = 0x06,
    Cheats = 0x07,
    TickEnd = 0x08,
    KillPlayer = 0x09,
    FireTargets = 0x0A,
    PlayerAction = 0x0B,
    SetPose = 0x0C,
    End = 0xFF,
};

struct DemoPlayerInfo {
    u8 slot = 0;
    u8 team = 0;
    u8 flags = 0;  // DemoPlayerFlags
    grim::FixedString<32> name;
};

struct DemoHeader {
    u32 version = kDemoVersion;
    u32 sim_version = kGameSimVersion;
    u32 tick_rate = static_cast<u32>(grim::kTickRate);
    u32 start_tick = 0;
    u64 rng_seed = 0;
    u64 map_checksum = 0;
    u64 move_vars_hash = 0;
    u64 items_hash = 0;
    grim::FixedString<64> map_name;
    MoveVars move_vars = move_vars_default();
    GameRules rules;
    u32 player_count = 0;
    DemoPlayerInfo players[kMaxPlayers];
};

// One decoded body op. Only the fields of `type` are meaningful.
struct DemoOp {
    DemoOpType type = DemoOpType::None;
    u32 tick = 0;                // Tick
    u8 slot = 0;                 // Cmd, AddPlayer, RemovePlayer, Cheats, KillPlayer, PlayerAction, SetPose
    u8 action = 0;               // PlayerAction (game::PlayerAction)
    u16 arg = 0;                 // PlayerAction (item id + 1 for give/buy/sell)
    u8 pose_parts = 0;           // SetPose (DemoPoseParts)
    grim::Vec3 origin;           // SetPose
    grim::Angles angles;         // SetPose
    u8 team = 0;                 // AddPlayer
    u8 flags = 0;                // AddPlayer (DemoPlayerFlags)
    u16 cheats = 0;              // Cheats (EntityFlags)
    UserCmd cmd{};               // Cmd
    grim::FixedString<64> name;  // AddPlayer (<= 31 chars), FireTargets (<= 63 chars)
    u64 hash = 0;                // TickEnd (world state hash), End (final hash)
    u32 tick_count = 0;          // End
    MoveVars move_vars{};        // MoveVars
    GameRules rules;             // Rules
};

// Fixed-size UserCmd serialisation (exactly kUserCmdWireBytes).
inline constexpr usize kUserCmdWireBytes = 20;
void usercmd_serialize(const UserCmd& cmd, u8 out[kUserCmdWireBytes]);
UserCmd usercmd_deserialize(const u8 in[kUserCmdWireBytes]);

// ---- Writer -------------------------------------------------------------------------------
// Streams a demo through a sink. Ops are staged in an inline 64 KiB buffer
// and handed to the sink when it fills (and on flush/finish), so recording
// never allocates. The sink returns false on an I/O error (sticky: the
// writer stops writing and failed() becomes true).
class DemoWriter {
public:
    using SinkFn = bool (*)(const void* data, usize size, void* user);
    static constexpr usize kStagingBytes = 64 * 1024;

    DemoWriter() = default;
    ~DemoWriter() = default;
    DemoWriter(const DemoWriter&) = delete;
    DemoWriter& operator=(const DemoWriter&) = delete;

    // Starts a demo: writes the header. Returns false if the sink failed.
    bool begin(const DemoHeader& header, SinkFn sink, void* user);
    // Drops any recording state (no trailer, nothing flushed).
    void reset() {
        sink_ = nullptr;
        user_ = nullptr;
        staged_ = 0;
        bytes_ = 0;
        ticks_ = 0;
        active_ = false;
        failed_ = false;
    }
    bool active() const { return active_; }
    bool failed() const { return failed_; }

    void tick(u32 tick);
    void cmd(u8 slot, const UserCmd& cmd);
    void add_player(u8 slot, u8 team, u8 flags, std::string_view name);
    void remove_player(u8 slot);
    void move_vars(const MoveVars& vars);
    void rules(const GameRules& rules);
    void cheats(u8 slot, u16 flags);
    void kill_player(u8 slot);
    void fire_targets(std::string_view targetname);  // 1..63 chars (longer is cut, empty ignored)
    void player_action(u8 slot, u8 action, u16 arg);
    void set_pose(u8 slot, u8 parts, grim::Vec3 origin, grim::Angles angles);
    void tick_end(u64 world_hash);
    // Writes the trailer and flushes; the writer becomes inactive.
    bool finish(u64 final_hash);
    // Hands staged bytes to the sink.
    bool flush();

    u32 ticks_written() const { return ticks_; }
    u64 bytes_written() const { return bytes_; }

private:
    void put(const void* data, usize size);
    template <typename T>
    void put_value(T v) {
        put(&v, sizeof(T));
    }
    void put_name(std::string_view name);

    SinkFn sink_ = nullptr;
    void* user_ = nullptr;
    grim::Hasher64 body_hash_;
    u8 staging_[kStagingBytes];
    usize staged_ = 0;
    u64 bytes_ = 0;
    u32 ticks_ = 0;
    bool active_ = false;
    bool failed_ = false;
};

// ---- Reader -------------------------------------------------------------------------------
// Parses a demo held in memory (the caller keeps the bytes alive).
class DemoReader {
public:
    // Validates the header; positions the cursor at the first body op.
    // Errors: Corrupt (bad magic/sizes), Unsupported (version mismatch).
    grim::Status open(grim::Span<const grim::u8> bytes);
    const DemoHeader& header() const { return header_; }

    // Decodes the next op. Returns false at the end of the body (after End,
    // or at the end of a truncated file) or on an error (see error()).
    bool next(DemoOp* op);
    // Corrupt input found by next() (success when the body ended normally).
    const grim::Status& error() const { return error_; }
    // True once the End op was read (the demo is complete).
    bool complete() const { return complete_; }
    // From the End op (0 until it was read).
    u32 trailer_tick_count() const { return trailer_ticks_; }
    u64 trailer_final_hash() const { return trailer_hash_; }

private:
    bool fail(const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
    // The console-input ops (Cheats, KillPlayer, FireTargets, PlayerAction,
    // SetPose) at pos_ (after the opcode). False: not one of them, or failed().
    bool next_console_op(DemoOpType type, DemoOp* op, bool* handled);

    grim::Span<const grim::u8> bytes_;
    usize pos_ = 0;
    DemoHeader header_;
    grim::Status error_;
    grim::Hasher64 body_hash_;
    u32 trailer_ticks_ = 0;
    u64 trailer_hash_ = 0;
    bool complete_ = false;
    bool done_ = false;
};

}  // namespace game

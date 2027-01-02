// GDEM: command-stream demos. Playing a demo re-simulates the map through GameWorld, which is deterministic, so the
// result is bit-identical to the recording. The world state hash proves it: a recording has it for every tick, or for
// one tick of each second (sv_demo.h).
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
inline constexpr u32 kDemoVersion = 2;
inline constexpr u32 kDemoOldestVersion = 1;                     // still read: it lacks TickEndUnhashed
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
    TickEndUnhashed = 0x0D,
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
    u64 map_hash = 0;  // BspMap::simulation_hash()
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

// ---- Writer ----
// Streams a demo through a sink. Ops are staged in an inline 64 KiB buffer and handed to the sink when it fills (and on
// flush/finish), so recording never allocates.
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
    void tick_end_unhashed();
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

// ---- Reader ----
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

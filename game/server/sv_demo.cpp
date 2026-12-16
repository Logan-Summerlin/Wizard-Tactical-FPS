// Demo recorder and playback (docs/design/game.md 10).
#include "game/server/sv_demo.h"

#include <cstring>

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

namespace game {

DemoHeader demo_header_for_world(const GameWorld& world) {
    DemoHeader h;
    h.sim_version = kGameSimVersion;
    h.tick_rate = static_cast<u32>(grim::kTickRate);
    h.start_tick = world.tick();
    h.rng_seed = world.rng_seed();
    h.map_checksum = world.map_checksum();
    h.move_vars = world.move_vars();
    h.move_vars_hash = move_vars_hash(world.move_vars());
    h.items_hash = world.items().sim_hash();
    h.rules = world.rules();
    h.map_name.assign(world.map_name());
    h.player_count = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = world.player(slot);
        if (!p) continue;
        DemoPlayerInfo& info = h.players[h.player_count++];
        info.slot = static_cast<u8>(slot);
        info.team = p->team;
        info.flags = p->bot ? kDemoPlayerBot : 0;
        info.name.assign(p->name.view());
    }
    return h;
}

// ---- Recorder -----------------------------------------------------------------------------------

DemoRecorder::~DemoRecorder() { abort(); }

bool DemoRecorder::file_sink(const void* data, usize size, void* user) {
    DemoRecorder* self = static_cast<DemoRecorder*>(user);
    return self->file_ && std::fwrite(data, 1, size, self->file_) == size;
}

bool DemoRecorder::memory_sink(const void* data, usize size, void* user) {
    DemoRecorder* self = static_cast<DemoRecorder*>(user);
    if (!self->memory_) return false;
    const usize at = self->memory_->size();
    self->memory_->resize(at + size);
    std::memcpy(self->memory_->data() + at, data, size);
    return true;
}

grim::Status DemoRecorder::open_file(const char* real_path, const DemoHeader& header) {
    abort();
    if (!real_path || !real_path[0]) return grim::make_error(grim::ErrorCode::InvalidArgument, "demo: empty path");
    grim::str_copy(path_, sizeof(path_), real_path);
    grim::str_format(tmp_path_, sizeof(tmp_path_), "%s.tmp", real_path);
    file_ = std::fopen(tmp_path_, "wb");
    if (!file_) return grim::make_error(grim::ErrorCode::Io, "demo: cannot create '%s'", tmp_path_);
    if (!writer_.begin(header, file_sink, this)) {
        abort();
        return grim::make_error(grim::ErrorCode::Io, "demo: cannot write '%s'", tmp_path_);
    }
    return {};
}

grim::Status DemoRecorder::open_memory(grim::Array<u8>* out, const DemoHeader& header) {
    abort();
    if (!out) return grim::make_error(grim::ErrorCode::InvalidArgument, "demo: no output array");
    memory_ = out;
    if (!writer_.begin(header, memory_sink, this)) {
        abort();
        return grim::make_error(grim::ErrorCode::Io, "demo: cannot write to memory");
    }
    return {};
}

bool DemoRecorder::finish(u64 final_hash) {
    if (!writer_.active()) return false;
    bool ok = writer_.finish(final_hash);
    if (file_) {
        ok = std::fflush(file_) == 0 && ok;
        ok = std::fclose(file_) == 0 && ok;
        file_ = nullptr;
        if (ok) {
            std::remove(path_);  // Windows rename does not replace
            if (std::rename(tmp_path_, path_) != 0) {
                grim::log_error("demo: cannot rename '%s' to '%s'", tmp_path_, path_);
                ok = false;
            }
        }
    }
    memory_ = nullptr;
    return ok;
}

void DemoRecorder::abort() {
    if (file_) {
        std::fclose(file_);
        file_ = nullptr;
        std::remove(tmp_path_);
    }
    memory_ = nullptr;
    writer_.reset();
}

// ---- Playback --------------------------------------------------------------------------------------

grim::Status DemoPlayback::begin(GameWorld& world, grim::Span<const u8> bytes, const GameWorldConfig& config) {
    const u64 accept = accept_checksum_;  // one-shot: consumed by this begin()
    end();
    report_ = DemoPlaybackReport{};
    error_ = grim::Status();
    GRIM_TRY(reader_.open(bytes));
    const DemoHeader& h = reader_.header();
    if (h.sim_version != kGameSimVersion) {
        return grim::make_error(grim::ErrorCode::Unsupported,
                                "demo: recorded with simulation version %u, this build simulates version %u",
                                h.sim_version, kGameSimVersion);
    }
    if (h.start_tick != 0) {
        return grim::make_error(grim::ErrorCode::Unsupported, "demo: starts at tick %u (only tick 0 is supported)",
                                h.start_tick);
    }
    GameWorldConfig cfg = config;
    cfg.move_vars = h.move_vars;
    cfg.rules = h.rules;
    cfg.rng_seed = h.rng_seed;
    if (!world.loaded() || world.map_name() != h.map_name.view()) {
        GRIM_TRY(world.load_map(h.map_name.view(), cfg));
    }
    if (world.map_checksum() != h.map_checksum && (accept == 0 || world.map_checksum() != accept)) {
        return grim::make_error(grim::ErrorCode::Unsupported,
                                "demo: map '%s' differs from the recording (checksum %016llx, demo %016llx)",
                                h.map_name.c_str(), static_cast<unsigned long long>(world.map_checksum()),
                                static_cast<unsigned long long>(h.map_checksum));
    }
    const bool relit = world.map_checksum() != h.map_checksum;
    GRIM_TRY(world.restart(cfg));
    if (world.items().sim_hash() != h.items_hash) {
        return grim::make_error(grim::ErrorCode::Unsupported,
                                "demo: item data (defs/items.gdf move speeds) differs from the recording");
    }
    if (move_vars_hash(world.move_vars()) != h.move_vars_hash) {
        grim::log_warn("demo: movement variables hash differs after sanitising; playback may diverge");
    }
    world.set_recorder(nullptr);
    world.set_playback(true);
    for (u32 i = 0; i < h.player_count; ++i) {
        const DemoPlayerInfo& pl = h.players[i];
        if (world.add_player(pl.name.view(), pl.team, (pl.flags & kDemoPlayerBot) != 0, pl.slot) != pl.slot) {
            world.set_playback(false);
            return grim::make_error(grim::ErrorCode::Corrupt, "demo: cannot add player %u (slot %u)", i, pl.slot);
        }
    }
    report_.hashes_comparable = !relit;
    world_ = &world;
    return {};
}

DemoPlayback::Step DemoPlayback::step() {
    if (!world_) return Step::End;
    GameWorld& w = *world_;
    const f64 t0 = grim::time_seconds();
    DemoOp op;
    bool in_tick = false;
    while (reader_.next(&op)) {
        switch (op.type) {
            case DemoOpType::Tick:
                if (in_tick) {
                    error_ = grim::make_error(grim::ErrorCode::Corrupt, "demo: tick %u has no end", op.tick);
                    return Step::Error;
                }
                if (op.tick != w.tick()) {
                    error_ = grim::make_error(grim::ErrorCode::Corrupt, "demo: tick %u recorded where %u was expected",
                                              op.tick, w.tick());
                    return Step::Error;
                }
                in_tick = true;
                break;
            case DemoOpType::Cmd:
                if (!w.set_player_cmd(op.slot, op.cmd)) {
                    error_ = grim::make_error(grim::ErrorCode::Corrupt, "demo: command for empty slot %u at tick %u",
                                              op.slot, w.tick());
                    return Step::Error;
                }
                break;
            case DemoOpType::AddPlayer:
                if (w.add_player(op.name.view(), op.team, (op.flags & kDemoPlayerBot) != 0, op.slot) != op.slot) {
                    error_ = grim::make_error(grim::ErrorCode::Corrupt, "demo: cannot add player in slot %u", op.slot);
                    return Step::Error;
                }
                break;
            case DemoOpType::RemovePlayer: w.remove_player(op.slot); break;
            case DemoOpType::MoveVars: w.set_move_vars(op.move_vars); break;
            case DemoOpType::Rules: w.set_rules(op.rules); break;
            case DemoOpType::Cheats: w.set_player_cheats(op.slot, op.cheats); break;
            case DemoOpType::KillPlayer: w.kill_player(op.slot); break;
            case DemoOpType::FireTargets: w.console_fire(op.name.view()); break;
            case DemoOpType::PlayerAction:
                w.player_action(op.slot, static_cast<PlayerAction>(op.action), op.arg);
                break;
            case DemoOpType::SetPose: w.set_player_pose(op.slot, op.pose_parts, op.origin, op.angles); break;
            case DemoOpType::TickEnd: {
                w.run_tick();
                const u64 hash = w.state_hash();
                if (report_.hashes_comparable && hash != op.hash) {
                    if (report_.mismatches == 0) {
                        report_.first_mismatch_tick = w.tick() - 1;
                        grim::log_warn("demo: world state differs from the recording at tick %u", w.tick() - 1);
                    }
                    ++report_.mismatches;
                }
                report_.final_hash = hash;
                ++report_.ticks;
                report_.seconds += grim::time_seconds() - t0;
                return Step::Tick;
            }
            case DemoOpType::End:
                report_.complete = true;
                report_.recorded_final_hash = op.hash;
                report_.seconds += grim::time_seconds() - t0;
                return Step::End;
            case DemoOpType::None: break;
        }
    }
    report_.seconds += grim::time_seconds() - t0;
    if (!reader_.error()) {
        error_ = reader_.error();
        return Step::Error;
    }
    return Step::End;  // truncated demo: everything complete was played
}

void DemoPlayback::end() {
    if (world_) world_->set_playback(false);
    world_ = nullptr;
    accept_checksum_ = 0;  // an acceptance covers one begin() (the client reuses this object)
}

}  // namespace game

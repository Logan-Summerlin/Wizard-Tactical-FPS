// The traffic of a bot match (see match_traffic.h).
#include "apps/spike_netsim/match_traffic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "engine/core/containers.h"
#include "engine/core/cvar.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "engine/net/connection.h"
#include "game/server/sv_main.h"
#include "game/server/sv_snapshots.h"

namespace {

using grim::f64;
using grim::i32;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;

constexpr u32 kPlayers = 10;
constexpr u32 kTicksPerSecond = static_cast<u32>(grim::kTickRate);
// The header of a connection on which hardly anything is lost: one byte more for 32 packets after each loss.
constexpr u32 kConnectionHeader = 6;

// One player's side of the match.
struct Receiver {
    game::SnapshotStream stream;
    bool arrives[game::kSnapshotBackup] = {};  // whether the snapshot of tick % kSnapshotBackup does
    f64 second = 0.0;                          // bytes in the running second
};

struct Match {
    game::SnapshotSource source;
    Receiver receivers[kPlayers];
    u8 out[game::kNetGameReliableBytes] = {};
    // What was counted.
    u64 snapshots = 0;
    u64 payload = 0;
    u64 reliable = 0;
    u64 full = 0;                                     // snapshots in which not everything had room
    grim::Hasher64 bytes;                             // of everything that was sent
    grim::Array<f64> seconds{grim::MemTag::Network};  // bytes on the wire of each second of each player
};

bool start_match(std::string_view map) {
    game::sv_init(game::ServerConfig{});
    for (const auto& [name, value] :
         {std::pair{"sv_seed", "5"}, std::pair{"sv_maxplayers", "10"}, std::pair{"mp_mode", "sunder"},
          std::pair{"mp_warmup_time", "0"}, std::pair{"bot_difficulty", "2"}, std::pair{"mp_bots", "1"},
          std::pair{"mp_team_size", "5"}}) {
        grim::cvar_set(name, value, grim::CvarSource::Code);
    }
    if (grim::Status st = game::sv_map(map); !st) {
        grim::log_error("spike_netsim: cannot load the map: %s", st.error().message);
        return false;
    }
    game::sv_frame();  // the bots join
    if (game::sv_world()->player_count() != kPlayers) {
        grim::log_error("spike_netsim: %u of %u bots joined", game::sv_world()->player_count(), kPlayers);
        return false;
    }
    return true;
}

// Ticks from a snapshot to the one that can build on it: there, back with the next command, and the next tick.
u32 ticks_until_known(f64 lag_ms) {
    const u32 ticks = static_cast<u32>(std::ceil(2.0 * lag_ms / 1000.0 * kTicksPerSecond)) + 1;
    return std::min(ticks, game::kSnapshotBackup - 1);
}

void play(const MatchTrafficOptions& o, Match* m) {
    game::GameWorld& w = *game::sv_world();
    m->source.begin_gamestate(w);
    for (Receiver& r : m->receivers) {
        r.stream.init();
        r.stream.begin(m->source, w.tick());
    }
    grim::Rng rng(5, 0x54524146);
    const u32 until_known = ticks_until_known(o.lag_ms);
    const u32 ticks = static_cast<u32>(o.seconds * kTicksPerSecond);
    for (u32 n = 1; n <= ticks; ++n) {
        game::sv_frame();
        const u32 tick = w.tick();
        m->source.after_tick(w, true, true);
        for (u32 slot = 0; slot < kPlayers; ++slot) {
            m->source.relevancy().sight().set_delay(slot, 2.0f * o.lag_ms / 1000.0f);
        }
        for (u32 slot = 0; slot < kPlayers; ++slot) {
            Receiver& r = m->receivers[slot];
            const u32 known = tick - until_known;
            if (n > until_known && r.arrives[known % game::kSnapshotBackup]) {
                r.stream.delivered(static_cast<u16>(known));
            }
            game::SnapshotHeader feedback;
            feedback.cmd_buffer = 1;
            feedback.server_frame_us10 = static_cast<u16>(tick);  // never the same: as a measured time
            const game::SnapshotEncodeResult sent =
                r.stream.write(m->source, w, static_cast<i32>(slot), feedback, m->out);
            m->bytes.update(&sent.bytes, sizeof(sent.bytes));
            m->bytes.update(m->out, sent.bytes);
            u32 reliable = 0;
            if (sent.cs_overflow) {
                reliable = r.stream.write_strings(m->source, w, m->out, sizeof(m->out));
                m->bytes.update(m->out, reliable);
            }
            r.stream.sent(static_cast<u16>(tick));
            r.arrives[tick % game::kSnapshotBackup] = rng.next_f32() * 100.0f >= o.loss_pct;
            ++m->snapshots;
            m->payload += sent.bytes;
            m->reliable += reliable;
            m->full += sent.entities_deferred + sent.events_dropped > 0 ? 1u : 0u;
            r.second += grim::net_wire_bytes(sent.bytes + kConnectionHeader + reliable, 1);
            if (n % kTicksPerSecond == 0) {
                m->seconds.push_back(r.second);
                r.second = 0.0;
            }
        }
    }
}

// Prints what was counted; whether it is no more than expected.
bool report(const MatchTrafficOptions& o, Match* m) {
    if (m->seconds.empty()) return false;
    f64 sum = 0.0;
    for (const f64 s : m->seconds) sum += s;
    const f64 kbs = sum / static_cast<f64>(m->seconds.size()) / 1000.0;
    std::sort(m->seconds.begin(), m->seconds.end());
    const f64 busiest = m->seconds[m->seconds.size() * 99 / 100] / 1000.0;
    const f64 snapshots = static_cast<f64>(m->snapshots);
    std::printf(
        "spike_netsim: a match on %.*s, %.0f s, %.0f ms round trip, %.1f%% loss: %.2f kB/s per player on the "
        "wire, %.2f in the busiest 1%% of the seconds\n",
        static_cast<int>(o.map.size()), o.map.data(), o.seconds, 2.0 * static_cast<f64>(o.lag_ms),
        static_cast<f64>(o.loss_pct), kbs, busiest);
    std::printf(
        "  snapshots: %.1f bytes on average, %llu of %.0f too full for everything; %.0f bytes of reliable "
        "strings in all; hash of all bytes %016llx\n",
        static_cast<f64>(m->payload) / snapshots, static_cast<unsigned long long>(m->full), snapshots,
        static_cast<f64>(m->reliable), static_cast<unsigned long long>(m->bytes.digest()));
    const bool pass = o.expect_kbs <= 0.0 || kbs <= o.expect_kbs * 1.05;
    if (o.expect_kbs > 0.0) {
        std::printf("  gate: %s (%.2f kB/s, expected %.2f, at most 5%% more)\n", pass ? "ok" : "FAIL", kbs,
                    o.expect_kbs);
    }
    return pass;
}

}  // namespace

bool match_traffic_run(const MatchTrafficOptions& o) {
    if (!start_match(o.map)) {
        game::sv_shutdown();
        return false;
    }
    Match* m = grim::mem_new<Match>(grim::MemTag::Network);
    play(o, m);
    game::sv_shutdown();
    const bool pass = report(o, m);
    grim::mem_delete(m);
    return pass;
}

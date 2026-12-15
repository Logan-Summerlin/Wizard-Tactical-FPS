// Snapshot ring / acknowledgement handling under hostile delivery (QA
// principles section 6, "Networking: packet loss, latency,
// synchronization"): the real NetServer and NetClient over the loopback
// transport with loss, duplication and jitter large enough to reorder
// packets. Model: the server's own world state, recorded per tick.
//
// Property: whenever a client has applied a new snapshot, the entity set it
// holds for that snapshot tick equals the server's replicated entity states
// of that tick (quantised exactly as the wire quantises them), and its copy
// of its own PlayerState equals the server's for that tick. Delta bases come
// from a 32-frame ring on both sides acknowledged through transport-level
// delivery notices, so any mismatch between what the server thinks the
// client holds and what it really holds shows up as a wrong decoded state.
#include <doctest.h>

#include <map>
#include <vector>

#include "game/shared/net_fields.h"
#include "netsim_test_util.h"

using namespace game;
using namespace netsim_test;

namespace {

struct ServerFrame {
    std::vector<SnapshotEntity> entities;  // quantised, sorted by number
    PlayerState players[kMaxPlayers];
    bool has_player[kMaxPlayers] = {};
};

bool replicated(const EntityState& s) {
    switch (static_cast<EntityType>(s.type)) {
        case EntityType::Info:
        case EntityType::Trigger:
        case EntityType::Light: return s.model_id != 0;  // as sv_net.cpp's replicated_type()
        default: return true;
    }
}

ServerFrame capture(const GameWorld& w) {
    ServerFrame f;
    for (u32 i = 1; i < w.entities().high_water(); ++i) {
        SnapshotEntity e;
        if (!w.fill_entity_state(i, e.state) || !replicated(e.state)) continue;
        e.number = static_cast<u16>(i);
        net_quantize_copy(entity_state_fields(), &e.state, &e.state);
        f.entities.push_back(e);
    }
    for (u32 s = 0; s < kMaxPlayers; ++s) f.has_player[s] = w.fill_player_state(s, f.players[s]);
    return f;
}

struct Totals {
    u64 checked = 0;
    u64 entity_mismatch = 0;
    u64 count_mismatch = 0;
    u64 player_mismatch = 0;
    u64 missing_history = 0;
};

void run_case(u64 seed, f32 lag_ms, f32 jitter_ms, f32 loss_pct, f32 dup_pct, f64 seconds, Totals* out,
              u64* stale, u64* no_base, u64* dups) {
    SimOptions o;
    o.clients = 3;
    o.lag_ms = lag_ms;
    o.loss_pct = loss_pct;
    o.jitter_ms = jitter_ms;
    o.seed = seed;
    Sim sim(o);
    grim::FakeNetSettings fs;
    fs.lag_ms = lag_ms;
    fs.jitter_ms = jitter_ms;
    fs.loss_pct = loss_pct;
    fs.duplicate_pct = dup_pct;
    sim.server_net->set_settings(fs);
    for (auto& n : sim.client_nets) n->set_settings(fs);

    std::map<u32, ServerFrame> history;
    std::vector<u32> last_checked(sim.bots.size(), 0);
    const u32 sub = o.client_fps / 64;
    const u32 steps = static_cast<u32>(seconds * 64.0 + 0.5) * sub;
    for (u32 s = 0; s < steps; ++s) {
        sim.clock.advance(1.0 / (64.0 * sub));
        if (s % sub == 0) {
            sim.server->before_tick(*sim.world);
            sim.world->run_tick();
            sim.server->after_tick(*sim.world);
            history[sim.world->tick()] = capture(*sim.world);
            while (history.size() > 256) history.erase(history.begin());
        }
        for (usize b = 0; b < sim.bots.size(); ++b) {
            sim.bots[b]->update(sim.clock.now());
            const NetClient& c = sim.bots[b]->client();
            if (!c.active()) continue;
            const u32 t = c.latest_snapshot_tick();
            if (t == 0 || t == last_checked[b]) continue;
            last_checked[b] = t;
            const auto it = history.find(t);
            if (it == history.end()) {
                ++out->missing_history;
                continue;
            }
            ++out->checked;
            const ServerFrame& f = it->second;
            const grim::Span<const SnapshotEntity> got = c.latest_entities();
            if (got.size() != f.entities.size()) {
                ++out->count_mismatch;
            } else {
                for (usize i = 0; i < got.size(); ++i) {
                    const bool same = got[i].number == f.entities[i].number &&
                                      net_first_difference(entity_state_fields(), &got[i].state,
                                                           &f.entities[i].state) == nullptr;
                    if (!same) {
                        ++out->entity_mismatch;
                        break;
                    }
                }
            }
            if (c.has_server_player()) {
                const PlayerState& sp = c.server_player();
                const u32 slot = sp.slot;
                const bool same = slot < kMaxPlayers && f.has_player[slot] &&
                                  net_first_difference(player_state_fields(), &sp, &f.players[slot]) == nullptr;
                out->player_mismatch += same ? 0u : 1u;
            }
        }
    }
    CHECK(sim.unexpected_disconnects() == 0);
    for (const auto& b : sim.bots) {
        CHECK(b->client().state() == NetClientState::Active);
        // Reordered or duplicated packets: dropped by the connection (stale) or by the client.
        *stale += b->client().stats().snapshots_stale + b->client().connection_stats().stale_dropped;
        *no_base += b->client().stats().snapshots_no_base;
        CHECK(b->client().stats().snapshots_malformed == 0);
    }
    for (const auto& n : sim.client_nets) *dups += n->counters().duplicated;
    *dups += sim.server_net->counters().duplicated;
}

}  // namespace

TEST_CASE("snapshot ring property: clients hold exactly the server state under loss, duplication and reordering") {
    struct Case {
        f32 lag, jitter, loss, dup;
    };
    const Case cases[] = {
        {0.0f, 0.0f, 0.0f, 0.0f},      // perfect network
        {50.0f, 0.0f, 5.0f, 0.0f},     // loss only
        {40.0f, 35.0f, 3.0f, 10.0f},   // jitter > tick: reordering, plus duplicates
        {100.0f, 60.0f, 15.0f, 15.0f}, // bad network
    };
    for (u64 seed : {1ull, 2ull}) {
        for (const Case& k : cases) {
            CAPTURE(seed);
            CAPTURE(k.lag);
            CAPTURE(k.jitter);
            CAPTURE(k.loss);
            CAPTURE(k.dup);
            Totals t;
            u64 stale = 0, no_base = 0, dups = 0;
            run_case(seed, k.lag, k.jitter, k.loss, k.dup, 8.0, &t, &stale, &no_base, &dups);
            MESSAGE("lag " << k.lag << " jitter " << k.jitter << " loss " << k.loss << "% dup " << k.dup
                           << "%: checked " << t.checked << " snapshots, stale (reordered/duplicate) " << stale
                           << ", no base " << no_base << ", duplicated packets " << dups);
            CHECK(t.checked > 300);
            CHECK(t.missing_history == 0);
            CHECK(t.count_mismatch == 0);
            CHECK(t.entity_mismatch == 0);
            CHECK(t.player_mismatch == 0);
            if (k.jitter > 20.0f) CHECK(stale > 0);  // reordering really happened
            if (k.dup > 0.0f) CHECK(dups > 0);
        }
    }
}

// Tests for engine/net/clock_sync.h: convergence under jitter and drift,
// monotonic output, bounded slew, snaps, command ticks.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/core/rng.h"
#include "engine/net/clock_sync.h"

using namespace grim;

namespace {

// A server whose clock runs `drift` slower than the client's local clock,
// snapshots every tick with a one-way delay of base + U(0, jitter).
struct SimulatedLink {
    f64 clock_offset = 1000.0;  // local time when the server clock reads 0
    f64 drift = 200e-6;         // local clock runs 200 ppm fast
    f64 base_delay = 0.040;
    f64 jitter = 0.020;
    u64 seed = 1234;

    struct Arrival {
        u32 tick;
        f64 local_time;
    };

    f64 local_of(f64 server_time) const { return clock_offset + server_time * (1.0 + drift); }
    f64 server_of(f64 local_time) const { return (local_time - clock_offset) / (1.0 + drift); }

    std::vector<Arrival> arrivals(u32 first_tick, u32 count) const {
        Rng rng(seed);
        std::vector<Arrival> out;
        for (u32 i = 0; i < count; ++i) {
            const u32 tick = first_tick + i;
            const f64 delay = base_delay + jitter * rng.next_f64();
            out.push_back({tick, local_of(static_cast<f64>(tick) / 64.0 + delay)});
        }
        std::stable_sort(out.begin(), out.end(),
                         [](const Arrival& a, const Arrival& b) { return a.local_time < b.local_time; });
        return out;
    }
};

struct RunStats {
    f64 max_error = 0.0;
    f64 mean_abs_error = 0.0;
    f64 min_scale = 1.0;
    f64 max_scale = 1.0;
    bool monotonic = true;
    i64 min_command_lead = 1 << 30;
    i64 max_command_lead = -(1 << 30);
};

// Runs frames at 120 Hz from `start` to `end` (local time), feeding arrivals.
RunStats run(ClockSync& sync, const SimulatedLink& link, const std::vector<SimulatedLink::Arrival>& arrivals, f64 start,
             f64 end, f64 measure_from, f64 rtt, f64 jitter_stat) {
    RunStats st;
    size_t next = 0;
    f64 previous_received = -1e300;
    f64 previous_interp = -1e300;
    f64 error_sum = 0.0;
    int measured = 0;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): a 120 Hz client loop accumulating dt is the scenario
    for (f64 t = start; t < end; t += 1.0 / 120.0) {
        while (next < arrivals.size() && arrivals[next].local_time <= t) {
            sync.add_sample(arrivals[next].tick, arrivals[next].local_time);
            ++next;
        }
        sync.set_rtt(rtt, jitter_stat);
        sync.update(t);
        if (!sync.synced()) continue;
        if (sync.received_server_time() < previous_received || sync.interpolation_time() < previous_interp) {
            st.monotonic = false;
        }
        previous_received = sync.received_server_time();
        previous_interp = sync.interpolation_time();
        if (t < measure_from) continue;
        const f64 truth = link.server_of(t);
        const f64 error = sync.server_time() - truth;
        st.max_error = std::max(st.max_error, std::fabs(error));
        error_sum += std::fabs(error);
        ++measured;
        st.min_scale = std::min(st.min_scale, sync.time_scale());
        st.max_scale = std::max(st.max_scale, sync.time_scale());
        const i64 lead = static_cast<i64>(sync.command_tick()) - static_cast<i64>(std::floor(truth * 64.0));
        st.min_command_lead = std::min(st.min_command_lead, lead);
        st.max_command_lead = std::max(st.max_command_lead, lead);
    }
    st.mean_abs_error = measured ? error_sum / measured : 0.0;
    return st;
}

}  // namespace

TEST_CASE("clock sync: converges on the server clock through jitter and drift") {
    SimulatedLink link;
    ClockSync sync;
    const auto arrivals = link.arrivals(0, 64 * 30);
    const f64 start = link.local_of(0.0);
    // rtt as NetStats would report it: twice the mean one-way delay.
    const RunStats st = run(sync, link, arrivals, start, start + 30.0, start + 3.0, 0.100, 0.006);
    CHECK(st.monotonic);
    CHECK(st.max_error < 0.010);
    CHECK(st.mean_abs_error < 0.004);
    CHECK(st.min_scale >= 0.95 - 1e-12);
    CHECK(st.max_scale <= 1.05 + 1e-12);
    // Command lead = rtt/2 + 2 x jitter + 1 tick of margin ahead of the
    // server's current tick: (0.05 + 0.012) x 64 + 1 = ~5 ticks.
    CHECK(st.min_command_lead >= 4);
    CHECK(st.max_command_lead <= 7);
    // Interpolation runs two ticks behind the received timeline.
    CHECK(sync.received_server_time() - sync.interpolation_time() == doctest::Approx(2.0 / 64.0));
    CHECK(sync.interpolation_tick() == doctest::Approx(sync.interpolation_time() * 64.0));
    CHECK(sync.sample_count() > 64 * 25);
    // Same sign and order of magnitude (the jitter makes the rate noisy).
    CHECK(std::fabs(sync.drift_estimate() - 200e-6) < 60e-6);
}

TEST_CASE("clock sync: drift is tracked exactly without jitter") {
    SimulatedLink link;
    link.jitter = 0.0;
    link.drift = 1000e-6;
    ClockSync sync;
    const auto arrivals = link.arrivals(0, 64 * 60);
    const f64 start = link.local_of(0.0);
    const RunStats st = run(sync, link, arrivals, start, start + 60.0, start + 20.0, 0.080, 0.0);
    CHECK(st.max_error < 0.001);
    CHECK(std::fabs(sync.drift_estimate() - 1000e-6) < 50e-6);
    CHECK(std::fabs(sync.time_scale() - 1.0) < 0.002);
}

TEST_CASE("clock sync: deterministic for identical inputs") {
    SimulatedLink link;
    const auto arrivals = link.arrivals(100, 64 * 5);
    ClockSync a, b;
    const f64 start = link.local_of(100.0 / 64.0);
    run(a, link, arrivals, start, start + 5.0, start, 0.1, 0.005);
    run(b, link, arrivals, start, start + 5.0, start, 0.1, 0.005);
    CHECK(a.received_server_time() == b.received_server_time());
    CHECK(a.drift_estimate() == b.drift_estimate());
    CHECK(a.command_tick() == b.command_tick());
}

TEST_CASE("clock sync: a route change is slewed, a server restart snaps") {
    SimulatedLink link;
    link.jitter = 0.0;
    link.drift = 0.0;
    ClockSync sync;
    auto arrivals = link.arrivals(0, 64 * 10);
    const f64 start = link.local_of(0.0);
    run(sync, link, arrivals, start, start + 10.0, start + 9.0, 0.08, 0.0);
    const f64 before = sync.presented_offset();

    // The one-way delay grows by 60 ms: absorbed at <= 5% per second, no jump.
    SimulatedLink slower = link;
    slower.base_delay += 0.060;
    auto later = slower.arrivals(64 * 10, 64 * 10);
    const RunStats st = run(sync, slower, later, start + 10.0, start + 20.0, start + 10.0, 0.2, 0.0);
    CHECK(st.monotonic);
    CHECK(st.min_scale >= 0.95 - 1e-12);
    CHECK(std::fabs(sync.presented_offset() - before - 0.060) < 0.003);

    // A single snapshot delayed by 400 ms is ignored...
    sync.add_sample(64 * 20, slower.local_of(20.0 + 0.1 + 0.4));
    sync.update(slower.local_of(20.0 + 0.1 + 0.4));
    CHECK(std::fabs(sync.presented_offset() - before - 0.060) < 0.003);
    // ...but a lasting 400 ms change re-seeds the filter and snaps the clock.
    SimulatedLink jumped = slower;
    jumped.base_delay += 0.400;
    auto spikes = jumped.arrivals(64 * 20 + 1, 64 * 2);
    run(sync, jumped, spikes, start + 20.5, start + 22.5, start + 20.5, 0.2, 0.0);
    CHECK(std::fabs(sync.presented_offset() - before - 0.460) < 0.003);

    // The server's tick numbering restarts (map change): reset and resync.
    SimulatedLink restarted = slower;
    restarted.clock_offset = start + 30.0;
    auto fresh = restarted.arrivals(0, 64 * 2);
    const u32 samples_before = sync.sample_count();
    sync.add_sample(fresh[0].tick, fresh[0].local_time);  // looks stale before the reset
    CHECK(sync.sample_count() == samples_before);
    sync.reset();
    const RunStats after = run(sync, restarted, fresh, start + 30.0, start + 32.0, start + 31.0, 0.2, 0.0);
    CHECK(after.max_error < 0.002);
}

TEST_CASE("clock sync: stale samples, reset, command time scale") {
    ClockSync sync;
    CHECK_FALSE(sync.synced());
    CHECK(sync.command_time_scale(10.0) == 1.0);
    sync.add_sample(640, 50.0);  // tick 640 = server time 10 s, seen at local 50 s
    sync.add_sample(600, 50.1);  // older tick: ignored
    sync.add_sample(640, 50.2);  // duplicate: ignored
    CHECK(sync.sample_count() == 1);
    CHECK(sync.newest_tick() == 640);
    sync.set_rtt(0.050, 0.0);
    sync.update(50.0);
    REQUIRE(sync.synced());
    CHECK(sync.received_server_time() == doctest::Approx(10.0));
    CHECK(sync.server_time() == doctest::Approx(10.025));
    CHECK(sync.server_tick() == doctest::Approx(641.6));
    // (10 + 0.05) x 64 + 1 = 644.2 -> 645
    CHECK(sync.command_tick_f() == doctest::Approx(644.2));
    CHECK(sync.command_tick() == 645);
    CHECK(sync.command_time_scale(640.0) > 1.0);                   // behind: speed up
    CHECK(sync.command_time_scale(650.0) < 1.0);                   // ahead: slow down
    CHECK(sync.command_time_scale(0.0) == doctest::Approx(1.05));  // clamped
    CHECK(sync.command_time_scale(644.2) == doctest::Approx(1.0));

    sync.set_rtt(-1.0, 1e9);  // nonsense is clamped
    CHECK(sync.rtt() == 0.0);
    sync.update(std::nan(""));  // ignored
    CHECK(sync.received_server_time() == doctest::Approx(10.0));

    sync.reset();
    CHECK_FALSE(sync.synced());
    CHECK(sync.sample_count() == 0);
    sync.add_sample(5, 1.0);
    CHECK(sync.sample_count() == 1);

    ClockSyncConfig config;
    config.tick_rate = 0;  // sanitised
    config.max_slew = -3.0;
    ClockSync odd(config);
    CHECK(odd.config().tick_rate == 64);
    CHECK(odd.config().max_slew > 0.0);
}

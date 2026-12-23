// Tests for engine/net/clock_sync.h: convergence under jitter and drift, monotonic output, bounded slew, snaps.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/core/rng.h"
#include "engine/net/clock_sync.h"

using namespace grim;

namespace {

// A server whose clock runs `drift` slower than the client's local clock. It sends a snapshot every tick, which takes
// base_delay + U(0, jitter) seconds.
struct Link {
    f64 clock_offset = 1000.0;  // local time when the server clock reads 0
    f64 drift = 0.0;
    f64 base_delay = 0.040;
    f64 jitter = 0.0;

    struct Arrival {
        u32 tick;
        f64 local_time;
    };

    f64 local_of(f64 server_time) const { return clock_offset + server_time * (1.0 + drift); }

    std::vector<Arrival> arrivals(u32 first_tick, u32 count) const {
        Rng rng(1234);
        std::vector<Arrival> out;
        for (u32 tick = first_tick; tick < first_tick + count; ++tick) {
            const f64 delay = base_delay + jitter * static_cast<f64>(rng.next_f32());
            out.push_back({tick, local_of(static_cast<f64>(tick) / 64.0 + delay)});
        }
        std::stable_sort(out.begin(), out.end(),
                         [](const Arrival& a, const Arrival& b) { return a.local_time < b.local_time; });
        return out;
    }
};

struct RunStats {
    f64 max_error = 0.0;
    f64 mean_error = 0.0;
    f64 min_scale = 1.0;
    f64 max_scale = 1.0;
    bool monotonic = true;
};

// Runs a 120 Hz client over the server ticks [first_tick, first_tick + count). Measures the received clock, which should
// read what the server had just sent (`delay` old), after `settle` seconds.
RunStats run(ClockSync& sync, const Link& link, u32 first_tick, u32 count, f64 settle, f64 delay) {
    const std::vector<Link::Arrival> arrivals = link.arrivals(first_tick, count);
    const f64 start = link.local_of(first_tick / 64.0), seconds = count / 64.0;
    RunStats st;
    size_t next = 0;
    f64 previous = -1e300;
    int measured = 0;
    for (int frame = 0; frame < static_cast<int>(seconds * 120.0); ++frame) {
        const f64 t = start + frame / 120.0;
        for (; next < arrivals.size() && arrivals[next].local_time <= t; ++next) {
            sync.add_sample(arrivals[next].tick, arrivals[next].local_time);
        }
        sync.update(t);
        if (!sync.synced()) continue;
        st.monotonic = st.monotonic && sync.received_server_time() >= previous;
        previous = sync.received_server_time();
        st.min_scale = std::min(st.min_scale, sync.time_scale());
        st.max_scale = std::max(st.max_scale, sync.time_scale());
        if (t < start + settle) continue;
        const f64 truth = (t - link.clock_offset) / (1.0 + link.drift) - delay;
        const f64 error = std::fabs(previous - truth);
        st.max_error = std::max(st.max_error, error);
        st.mean_error += error;
        ++measured;
    }
    st.mean_error /= std::max(measured, 1);
    return st;
}

}  // namespace

TEST_CASE("clock sync: converges on the server clock through jitter and drift") {
    Link link;
    link.drift = 200e-6;
    link.jitter = 0.020;
    ClockSync sync, twin;
    const RunStats st = run(sync, link, 0, 64 * 30, 3.0, 0.050);  // the mean delay
    CHECK(st.monotonic);
    CHECK(sync.sample_count() > 64 * 25);
    CHECK(st.max_error < 0.010);
    CHECK(st.mean_error < 0.004);
    CHECK(st.min_scale >= 0.95 - 1e-12);
    CHECK(st.max_scale <= 1.05 + 1e-12);
    CHECK(sync.received_server_time() - sync.interpolation_time() == doctest::Approx(2.0 / 64.0));
    CHECK(sync.interpolation_tick() == doctest::Approx(sync.interpolation_time() * 64.0));
    run(twin, link, 0, 64 * 30, 3.0, 0.050);
    CHECK(twin.received_server_time() == sync.received_server_time());  // deterministic

    // Without jitter even a drift of 1000 ppm is followed closely.
    link.drift = 1000e-6;
    link.jitter = 0.0;
    ClockSync exact;
    CHECK(run(exact, link, 0, 64 * 60, 20.0, 0.040).max_error < 0.001);
    CHECK(std::fabs(exact.time_scale() - 1.0) < 0.002);
}

TEST_CASE("clock sync: a route change is slewed, a server restart snaps") {
    Link link;
    ClockSync sync;
    CHECK(run(sync, link, 0, 640, 5.0, 0.040).max_error < 0.002);
    // The delay grows by 60 ms: absorbed at 5% at most, without a jump.
    link.base_delay = 0.100;
    const RunStats slewed = run(sync, link, 640, 640, 8.0, 0.100);
    CHECK(slewed.monotonic);
    CHECK(slewed.min_scale >= 0.95 - 1e-12);
    CHECK(slewed.max_error < 0.003);
    // One snapshot that comes 400 ms late is ignored...
    const f64 late = link.local_of(1280 / 64.0) + 0.500;
    sync.add_sample(1280, late);
    sync.update(late);
    CHECK(std::fabs(sync.received_server_time() - (late - link.clock_offset - 0.100)) < 0.003);
    // ...but a lasting change of 400 ms re-seeds the filter and snaps the clock.
    link.base_delay = 0.500;
    CHECK(run(sync, link, 1344, 128, 1.0, 0.500).max_error < 0.003);

    // The tick numbers restart (a map change): stale until the reset, then synced again.
    Link restarted;
    restarted.clock_offset = 2000.0;
    const u32 samples = sync.sample_count();
    sync.add_sample(0, 2000.0);
    CHECK(sync.sample_count() == samples);
    sync.reset();
    CHECK_FALSE(sync.synced());
    CHECK(run(sync, restarted, 0, 128, 1.0, 0.040).max_error < 0.002);
}

TEST_CASE("clock sync: stale samples, latency and nonsense input") {
    ClockSync sync;
    CHECK_FALSE(sync.synced());
    sync.add_sample(640, 50.0);  // tick 640 = server time 10 s, seen at local 50 s
    sync.add_sample(600, 50.1);  // an older tick and a duplicate are ignored
    sync.add_sample(640, 50.2);
    CHECK(sync.sample_count() == 1);
    CHECK(sync.newest_tick() == 640);
    sync.set_rtt(0.050);
    sync.update(50.0);
    REQUIRE(sync.synced());
    CHECK(sync.received_server_time() == doctest::Approx(10.0));
    CHECK(sync.server_time() == doctest::Approx(10.025));  // half the round trip later
    CHECK(sync.server_tick() == doctest::Approx(641.6));
    sync.set_rtt(-1.0);
    CHECK(sync.rtt() == 0.0);
    sync.update(std::nan(""));
    CHECK(sync.received_server_time() == doctest::Approx(10.0));

    ClockSyncConfig config;
    config.tick_rate = 0;
    config.max_slew = -3.0;
    const ClockSync odd(config);
    CHECK(odd.config().tick_rate == 64);
    CHECK(odd.config().max_slew > 0.0);
}

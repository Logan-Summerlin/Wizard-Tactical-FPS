// Tests for engine/net/fake_net.h (driven by a manual clock: fast and
// deterministic).
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "engine/core/cvar.h"
#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "net_test_util.h"

using namespace grim;
using namespace net_test;

namespace {

// server <- loopback -> client, with the client side wrapped in conditions.
struct FakePair {
    explicit FakePair(const FakeNetSettings& settings, u64 seed = FakeNetConditions::kDefaultSeed)
        : fake_client(client, seed, &clock) {
        fake_client.set_settings(settings);
        REQUIRE(server.listen(0, 8).ok());
        REQUIRE(fake_client.connect(NetAddress::loopback(), &to_server).ok());
        auto s = drain(server);
        REQUIRE(s.size() == 1);
        to_client = s[0].peer;
        auto c = drain(fake_client);
        REQUIRE(c.size() == 1);
        REQUIRE(c[0].type == NetEventType::Connected);
    }

    // Advances the clock in `step` increments, polling the server each time.
    std::vector<Recorded> run(double seconds, double step = 0.001) {
        std::vector<Recorded> out;
        const int steps = static_cast<int>(std::lround(seconds / step));
        for (int i = 0; i < steps; ++i) {
            clock.advance(step);
            fake_client.flush();
            auto e = drain(server, clock.now());
            out.insert(out.end(), e.begin(), e.end());
        }
        return out;
    }

    ManualNetClock clock{0.0};
    LoopbackHub hub;
    LoopbackTransport server{hub};
    LoopbackTransport client{hub};
    FakeNetConditions fake_client;
    PeerId to_server = kInvalidPeerId;
    PeerId to_client = kInvalidPeerId;
};

int parse_index(const Recorded& r) { return std::stoi(r.text()); }

}  // namespace

TEST_CASE("fake net: no conditions is a transparent pass-through") {
    FakeNetSettings none;
    FakePair p(none);
    for (int i = 0; i < 10; ++i)
        REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Unreliable, std::to_string(i)));
    CHECK(p.fake_client.queued_outgoing() == 0);
    auto e = drain(p.server);
    REQUIRE(e.size() == 10);
    for (int i = 0; i < 10; ++i) CHECK(parse_index(e[static_cast<size_t>(i)]) == i);
}

TEST_CASE("fake net: lag delays delivery by exactly lag_ms") {
    FakeNetSettings s;
    s.lag_ms = 100.0f;
    FakePair p(s);
    REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Unreliable, "0"));
    REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Reliable, "1"));
    CHECK(p.fake_client.queued_outgoing() == 2);
    auto e = p.run(0.2);
    REQUIRE(e.size() == 2);
    for (const auto& r : e) {
        CHECK(r.time >= 0.100 - 1e-9);
        CHECK(r.time <= 0.1011);  // the first 1 ms poll at or after the release time
    }
    CHECK(parse_index(e[0]) == 0);
    CHECK(parse_index(e[1]) == 1);
}

TEST_CASE("fake net: jitter spreads delays uniformly around the lag and may reorder") {
    FakeNetSettings s;
    s.lag_ms = 80.0f;
    s.jitter_ms = 20.0f;
    const int n = 2000;
    // Everything is sent at t = 0, so the arrival time is the delay.
    FakePair q(s, 7);
    for (int i = 0; i < n; ++i)
        REQUIRE(send_text(q.fake_client, q.to_server, NetChannel::Unreliable, std::to_string(i)));
    auto e = q.run(0.2);
    REQUIRE(e.size() == static_cast<size_t>(n));
    double sum = 0.0, lo = 1e9, hi = -1e9;
    int inversions = 0;
    for (size_t i = 0; i < e.size(); ++i) {
        sum += e[i].time;
        lo = std::min(lo, e[i].time);
        hi = std::max(hi, e[i].time);
        if (i > 0 && parse_index(e[i]) < parse_index(e[i - 1])) ++inversions;
    }
    const double mean = sum / n;
    CHECK(std::fabs(mean - 0.080) < 0.002);  // uniform +/-20 ms: sigma of the mean 0.26 ms
    CHECK(lo >= 0.060 - 1e-9);
    CHECK(hi <= 0.100 + 0.0011);
    CHECK(inversions > 100);  // reordered
}

TEST_CASE("fake net: unreliable loss rate matches the setting (fixed seed)") {
    FakeNetSettings s;
    s.loss_pct = 10.0f;
    FakePair p(s);
    const int n = 10000;
    for (int i = 0; i < n; ++i)
        REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Unreliable, std::to_string(i)));
    auto e = p.run(0.01);
    const double delivered = static_cast<double>(e.size());
    const double loss = 1.0 - delivered / n;
    CHECK(std::fabs(loss - 0.10) < 0.01);  // 3 sigma = 0.9%
    CHECK(p.fake_client.counters().dropped == static_cast<u64>(n) - e.size());
    // Survivors keep their order (no jitter).
    for (size_t i = 1; i < e.size(); ++i) CHECK(parse_index(e[i]) > parse_index(e[i - 1]));
}

TEST_CASE("fake net: the same seed gives the same loss pattern") {
    FakeNetSettings s;
    s.loss_pct = 30.0f;
    s.jitter_ms = 5.0f;
    s.lag_ms = 10.0f;
    std::vector<int> pattern[2];
    for (int run = 0; run < 2; ++run) {
        FakePair p(s, 1234);
        for (int i = 0; i < 300; ++i)
            REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Unreliable, std::to_string(i)));
        for (const auto& r : p.run(0.05)) pattern[run].push_back(parse_index(r));
    }
    CHECK(pattern[0] == pattern[1]);
    FakePair other(s, 999);
    std::vector<int> different;
    for (int i = 0; i < 300; ++i)
        REQUIRE(send_text(other.fake_client, other.to_server, NetChannel::Unreliable, std::to_string(i)));
    for (const auto& r : other.run(0.05)) different.push_back(parse_index(r));
    CHECK(different != pattern[0]);
}

TEST_CASE("fake net: reliable messages all arrive, in order, under heavy loss") {
    FakeNetSettings s;
    s.lag_ms = 30.0f;
    s.jitter_ms = 15.0f;
    s.loss_pct = 30.0f;
    FakePair p(s);
    const int n = 500;
    std::vector<Recorded> received;
    for (int i = 0; i < n; ++i) {
        REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Reliable, std::to_string(i)));
        auto e = p.run(0.002);
        received.insert(received.end(), e.begin(), e.end());
    }
    auto rest = p.run(3.0, 0.005);
    received.insert(received.end(), rest.begin(), rest.end());
    REQUIRE(received.size() == static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) CHECK(parse_index(received[static_cast<size_t>(i)]) == i);
    CHECK(p.fake_client.counters().reliable_retransmits > 100);
    CHECK(p.fake_client.counters().dropped == 0);
    CHECK(p.fake_client.queued_outgoing() == 0);
}

TEST_CASE("fake net: duplication creates extra unreliable copies") {
    FakeNetSettings s;
    s.duplicate_pct = 50.0f;
    FakePair p(s);
    const int n = 2000;
    for (int i = 0; i < n; ++i)
        REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Unreliable, std::to_string(i)));
    for (int i = 0; i < 10; ++i) REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Reliable, "r"));
    auto e = p.run(0.01);
    size_t reliable = 0;
    for (const auto& r : e) reliable += r.channel == NetChannel::Reliable ? 1 : 0;
    CHECK(reliable == 10);  // never duplicated
    const double ratio = static_cast<double>(e.size() - reliable) / n;
    CHECK(std::fabs(ratio - 1.5) < 0.04);
    CHECK(p.fake_client.counters().duplicated == e.size() - reliable - static_cast<size_t>(n));
}

TEST_CASE("fake net: disconnect waits for queued messages; events of the peer stop") {
    FakeNetSettings s;
    s.lag_ms = 50.0f;
    FakePair p(s);
    REQUIRE(send_text(p.fake_client, p.to_server, NetChannel::Reliable, "last words"));
    // The server talks to the client meanwhile; the client stops listening.
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "ignored"));
    p.fake_client.disconnect(p.to_server, kNetDisconnectUser + 2);
    CHECK(drain(p.fake_client).empty());
    auto e = p.run(0.1);
    REQUIRE(e.size() == 2);
    CHECK(e[0].text() == "last words");
    CHECK(e[0].time >= 0.050 - 1e-9);
    CHECK(e[0].time <= 0.0511);
    CHECK(e[1].type == NetEventType::Disconnected);
    CHECK(e[1].reason == kNetDisconnectUser + 2);
    CHECK(drain(p.fake_client).empty());
    CHECK_FALSE(send_text(p.fake_client, p.to_server, NetChannel::Reliable, "after"));
}

TEST_CASE("fake net: incoming conditions delay and drop received messages") {
    FakeNetSettings s;
    s.lag_ms = 40.0f;
    s.loss_pct = 20.0f;
    s.incoming = true;
    FakePair p(s);
    // Server -> client traffic is conditioned on receipt by the client.
    const int n = 2000;
    for (int i = 0; i < n; ++i) REQUIRE(send_text(p.server, p.to_client, NetChannel::Unreliable, std::to_string(i)));
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "reliable"));
    std::vector<Recorded> got;
    // One second: enough for the reliable message's emulated retransmissions.
    for (int i = 0; i < 1000; ++i) {
        p.clock.advance(0.001);
        auto e = drain(p.fake_client, p.clock.now());
        got.insert(got.end(), e.begin(), e.end());
    }
    size_t reliable = 0, unreliable = 0;
    for (const auto& r : got) {
        CHECK(r.time >= 0.040 - 1e-9);
        if (r.channel == NetChannel::Reliable) {
            ++reliable;
        } else {
            ++unreliable;
        }
    }
    CHECK(reliable == 1);
    CHECK(std::fabs(static_cast<double>(unreliable) / n - 0.8) < 0.03);

    // A remote disconnect is delivered after the delayed data.
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "before close"));
    p.server.disconnect(p.to_client, kNetDisconnectKicked);
    std::vector<Recorded> tail;
    for (int i = 0; i < 1000; ++i) {
        p.clock.advance(0.001);
        auto e = drain(p.fake_client, p.clock.now());
        tail.insert(tail.end(), e.begin(), e.end());
    }
    REQUIRE(tail.size() == 2);
    CHECK(tail[0].text() == "before close");
    CHECK(tail[1].type == NetEventType::Disconnected);
    CHECK(tail[1].reason == kNetDisconnectKicked);
}

TEST_CASE("fake net: driven by the net_fake* cvars by default") {
    LoopbackHub hub;
    LoopbackTransport server(hub), client(hub);
    ManualNetClock clock;
    FakeNetConditions fake(client, 42, &clock);
    CHECK(fake.uses_cvars());
    Cvar* lag = cvar_find("net_fakelag");
    Cvar* loss = cvar_find("net_fakeloss");
    Cvar* jitter = cvar_find("net_fakejitter");
    REQUIRE(lag);
    REQUIRE(loss);
    REQUIRE(jitter);
    REQUIRE(cvar_find("net_fakedup"));
    REQUIRE(cvar_find("net_fakeincoming"));
    lag->set("50");
    loss->set("2");
    REQUIRE(server.listen(0, 2).ok());
    PeerId to_server = 0;
    REQUIRE(fake.connect(NetAddress::loopback(), &to_server).ok());
    drain(server);
    drain(fake);
    CHECK(fake.settings().lag_ms == 50.0f);
    CHECK(fake.settings().loss_pct == 2.0f);
    REQUIRE(send_text(fake, to_server, NetChannel::Reliable, "x"));
    CHECK(fake.queued_outgoing() == 1);
    lag->reset();
    loss->reset();
    jitter->reset();
    clock.advance(1.0);
    fake.flush();
    CHECK(fake.settings().lag_ms == 0.0f);
    CHECK(fake.queued_outgoing() == 0);
    CHECK(drain(server).size() == 1);

    FakeNetSettings manual;
    manual.lag_ms = 5.0f;
    fake.set_settings(manual);
    CHECK_FALSE(fake.uses_cvars());
    lag->set("100");
    fake.flush();
    CHECK(fake.settings().lag_ms == 5.0f);
    lag->reset();
    char text[256];
    fake.describe(text, sizeof(text));
    CHECK(std::string(text).find("fake(loopback)") != std::string::npos);
}

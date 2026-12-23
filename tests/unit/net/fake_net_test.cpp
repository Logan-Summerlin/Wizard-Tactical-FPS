// Tests for engine/net/fake_net.h, driven by a manual clock.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "engine/core/cvar.h"
#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "net_test_util.h"

using namespace net_test;

namespace {

// A loopback connection with the client's side wrapped in fake conditions.
struct FakePair {
    ManualNetClock clock{0.0};
    LoopbackHub hub;
    LoopbackTransport server{hub};
    LoopbackTransport client{hub};
    FakeNetConditions fake;
    PeerId to_server = kInvalidPeerId;
    PeerId to_client = kInvalidPeerId;

    explicit FakePair(const FakeNetSettings& settings, u64 seed = FakeNetConditions::kDefaultSeed)
        : fake(client, seed, &clock) {
        fake.set_settings(settings);
        connect();
    }
    FakePair() : fake(client, 42, &clock) { connect(); }  // driven by the net_fake* cvars

    void connect() {
        REQUIRE(server.listen(0, 8).ok());
        REQUIRE(fake.connect(NetAddress::loopback(), &to_server).ok());
        const auto s = drain(server);
        REQUIRE(is_single(s, NetEventType::Connected));
        to_client = s[0].event.peer;
        REQUIRE(is_single(drain(fake), NetEventType::Connected));
    }

    // Sends the numbers 0 .. count - 1.
    void send_numbers(int count, NetChannel channel = NetChannel::Unreliable) {
        for (int i = 0; i < count; ++i) REQUIRE(send_text(fake, to_server, channel, std::to_string(i)));
    }

    // Lets time pass in steps of 1 ms; returns what `side` receives.
    std::vector<Recorded> run(double seconds, Transport& side) {
        std::vector<Recorded> out;
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 1000.0)); ++i) {
            clock.advance(0.001);
            fake.flush();
            for (const Recorded& r : drain(side, clock.now())) out.push_back(r);
        }
        return out;
    }
};

FakeNetSettings conditions(f32 lag_ms, f32 jitter_ms = 0.0f, f32 loss_pct = 0.0f, f32 duplicate_pct = 0.0f) {
    FakeNetSettings s;
    s.lag_ms = lag_ms;
    s.jitter_ms = jitter_ms;
    s.loss_pct = loss_pct;
    s.duplicate_pct = duplicate_pct;
    return s;
}

std::vector<int> numbers(const std::vector<Recorded>& events) {
    std::vector<int> out;
    for (const Recorded& r : events) out.push_back(std::stoi(r.text));
    return out;
}

size_t count_reliable(const std::vector<Recorded>& events) {
    return static_cast<size_t>(std::count_if(
        events.begin(), events.end(), [](const Recorded& r) { return r.event.channel == NetChannel::Reliable; }));
}

}  // namespace

TEST_CASE("fake net: lag delays delivery by exactly lag_ms, and no conditions pass everything through") {
    FakePair none(conditions(0.0f));
    none.send_numbers(3);
    CHECK(numbers(drain(none.server)) == std::vector<int>{0, 1, 2});

    FakePair p(conditions(100.0f));
    p.send_numbers(1);
    REQUIRE(send_text(p.fake, p.to_server, NetChannel::Reliable, "1"));
    const auto e = p.run(0.2, p.server);
    CHECK(numbers(e) == std::vector<int>{0, 1});
    for (const Recorded& r : e) {
        CHECK(r.time >= 0.100 - 1e-9);
        CHECK(r.time <= 0.1011);  // the first poll at or after the release time
    }
}

TEST_CASE("fake net: jitter spreads delays uniformly around the lag and may reorder") {
    FakePair p(conditions(80.0f, 20.0f), 7);
    p.send_numbers(2000);  // all at t = 0: the arrival time is the delay
    const auto e = p.run(0.2, p.server);
    REQUIRE(e.size() == 2000);
    double sum = 0.0;
    for (const Recorded& r : e) sum += r.time;
    CHECK(std::fabs(sum / 2000.0 - 0.080) < 0.002);
    CHECK(e.front().time >= 0.060 - 1e-9);
    CHECK(e.back().time <= 0.100 + 0.0011);
    const std::vector<int> order = numbers(e);
    int inversions = 0;
    for (size_t i = 1; i < order.size(); ++i) inversions += order[i] < order[i - 1] ? 1 : 0;
    CHECK(inversions > 100);
}

TEST_CASE("fake net: loss and duplication rates match the settings, and a seed repeats its pattern") {
    FakePair lossy(conditions(0.0f, 0.0f, 10.0f));
    lossy.send_numbers(10000);
    const std::vector<int> survivors = numbers(lossy.run(0.01, lossy.server));
    CHECK(std::fabs(static_cast<double>(survivors.size()) / 10000.0 - 0.90) < 0.01);  // 3 sigma = 0.9%
    CHECK(lossy.fake.counters().dropped == 10000 - survivors.size());
    CHECK(std::is_sorted(survivors.begin(), survivors.end()));

    FakePair doubled(conditions(0.0f, 0.0f, 0.0f, 50.0f));
    doubled.send_numbers(2000);
    doubled.send_numbers(10, NetChannel::Reliable);
    const auto e = doubled.run(0.01, doubled.server);
    CHECK(count_reliable(e) == 10);  // never duplicated
    CHECK(std::fabs(static_cast<double>(e.size() - 10) / 2000.0 - 1.5) < 0.04);
    CHECK(doubled.fake.counters().duplicated == e.size() - 10 - 2000);

    const auto pattern = [](u64 seed) {
        FakePair p(conditions(10.0f, 5.0f, 30.0f), seed);
        p.send_numbers(300);
        return numbers(p.run(0.05, p.server));
    };
    CHECK(pattern(1234) == pattern(1234));
    CHECK(pattern(1234) != pattern(999));
}

TEST_CASE("fake net: reliable messages all arrive, in order, under heavy loss") {
    FakePair p(conditions(30.0f, 15.0f, 30.0f));
    std::vector<Recorded> received;
    std::vector<int> sent;
    for (int i = 0; i < 500; ++i) {
        REQUIRE(send_text(p.fake, p.to_server, NetChannel::Reliable, std::to_string(i)));
        sent.push_back(i);
        for (const Recorded& r : p.run(0.002, p.server)) received.push_back(r);
    }
    for (const Recorded& r : p.run(3.0, p.server)) received.push_back(r);
    CHECK(numbers(received) == sent);
    CHECK(p.fake.counters().reliable_retransmits > 100);
    CHECK(p.fake.counters().dropped == 0);
}

TEST_CASE("fake net: disconnect waits for queued messages; events of the peer stop") {
    FakePair p(conditions(50.0f));
    REQUIRE(send_text(p.fake, p.to_server, NetChannel::Reliable, "last words"));
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "ignored"));
    p.fake.disconnect(p.to_server, kNetDisconnectUser + 2);
    CHECK(drain(p.fake).empty());
    const auto e = p.run(0.1, p.server);
    REQUIRE(e.size() == 2);
    CHECK(e[0].text == "last words");
    CHECK(e[0].time >= 0.050 - 1e-9);
    CHECK(e[0].time <= 0.0511);
    CHECK(is_disconnect(e[1], kNetDisconnectUser + 2));
    CHECK(drain(p.fake).empty());
    CHECK_FALSE(send_text(p.fake, p.to_server, NetChannel::Reliable, "after"));
}

TEST_CASE("fake net: incoming conditions delay and drop received messages") {
    FakeNetSettings s = conditions(40.0f, 0.0f, 20.0f);
    s.incoming = true;
    FakePair p(s);
    for (int i = 0; i < 2000; ++i) REQUIRE(send_text(p.server, p.to_client, NetChannel::Unreliable, "x"));
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "reliable"));
    auto e = p.run(1.0, p.fake);  // enough for the emulated retransmissions of the reliable message
    for (const Recorded& r : e) CHECK(r.time >= 0.040 - 1e-9);
    CHECK(count_reliable(e) == 1);
    CHECK(std::fabs(static_cast<double>(e.size() - 1) / 2000.0 - 0.8) < 0.03);
    // The disconnect of the other side comes after the delayed data.
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "before close"));
    p.server.disconnect(p.to_client, kNetDisconnectKicked);
    e = p.run(1.0, p.fake);
    REQUIRE(e.size() == 2);
    CHECK(e[0].text == "before close");
    CHECK(is_disconnect(e[1], kNetDisconnectKicked));
}

TEST_CASE("fake net: driven by the net_fake* cvars until settings are given") {
    FakePair p;
    for (const char* name : {"net_fakejitter", "net_fakedup", "net_fakeincoming"}) CHECK(cvar_find(name) != nullptr);
    Cvar* lag = cvar_find("net_fakelag");
    Cvar* loss = cvar_find("net_fakeloss");
    REQUIRE(lag);
    REQUIRE(loss);
    lag->set("50");
    loss->set("2");
    REQUIRE(send_text(p.fake, p.to_server, NetChannel::Reliable, "x"));
    CHECK(p.fake.settings().lag_ms == 50.0f);
    CHECK(p.fake.settings().loss_pct == 2.0f);
    CHECK(drain(p.server).empty());
    lag->reset();
    loss->reset();
    p.clock.advance(1.0);
    p.fake.flush();
    CHECK(p.fake.settings().lag_ms == 0.0f);
    CHECK(drain(p.server).size() == 1);

    p.fake.set_settings(conditions(5.0f));
    lag->set("100");
    p.fake.flush();
    CHECK(p.fake.settings().lag_ms == 5.0f);
    lag->reset();
    char text[256];
    p.fake.describe(text, sizeof(text));
    CHECK(std::string(text).find("fake(loopback)") != std::string::npos);
}

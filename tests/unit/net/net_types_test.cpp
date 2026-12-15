// Tests for engine/net/net_types.h and net_stats.h.
#include <doctest.h>

#include <string>

#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"

using namespace grim;

TEST_CASE("NetAddress parses IPv4, localhost and loopback") {
    NetAddress a;
    REQUIRE(NetAddress::parse("127.0.0.1:27015", &a));
    CHECK(a.is_ipv4());
    CHECK(a.ipv4 == 0x7F000001u);
    CHECK(a.port == 27015);

    REQUIRE(NetAddress::parse("  10.1.2.3  ", &a, 1234));
    CHECK(a == NetAddress::from_octets(10, 1, 2, 3, 1234));

    REQUIRE(NetAddress::parse("localhost", &a));
    CHECK(a == NetAddress::localhost(kNetDefaultPort));
    REQUIRE(NetAddress::parse("LocalHost:9", &a));
    CHECK(a == NetAddress::localhost(9));

    REQUIRE(NetAddress::parse("loopback", &a));
    CHECK(a.is_loopback());
    CHECK(a.port == 0);
    REQUIRE(NetAddress::parse("LOOPBACK:3", &a));
    CHECK(a == NetAddress::loopback(3));

    REQUIRE(NetAddress::parse("0.0.0.0:0", &a));
    CHECK(a == NetAddress::any(0));
    REQUIRE(NetAddress::parse("255.255.255.255:65535", &a));
    CHECK(a.ipv4 == 0xFFFFFFFFu);
    CHECK(a.port == 65535);
}

TEST_CASE("NetAddress rejects malformed text and leaves the output alone") {
    const NetAddress sentinel = NetAddress::from_octets(1, 2, 3, 4, 5);
    const char* bad[] = {"",           "   ",         "1.2.3",       "1.2.3.4.5",  "256.1.1.1",   "1.2.3.4:",
                         "1.2.3.4:65536", "1.2.3.4:-1", "1..2.3",     "a.b.c.d",    "1.2.3.4:80x", "::1",
                         "[::1]:80",   "1.2.3.4:1:2", "example.com", "1.2.3.04444", "+1.2.3.4",   "1.2.3.4 :5"};
    for (const char* text : bad) {
        NetAddress a = sentinel;
        CHECK_MESSAGE(!NetAddress::parse(text, &a), text);
        CHECK(a == sentinel);
    }
    CHECK_FALSE(NetAddress::parse("1.2.3.4", nullptr));
}

TEST_CASE("NetAddress formats and round-trips") {
    CHECK(std::string(NetAddress::from_octets(192, 168, 0, 10, 27500).to_string().c_str()) == "192.168.0.10:27500");
    CHECK(std::string(NetAddress::loopback().to_string().c_str()) == "loopback");
    CHECK(std::string(NetAddress::loopback(4).to_string().c_str()) == "loopback:4");
    CHECK(std::string(NetAddress{}.to_string().c_str()) == "none");

    char small[6];
    CHECK(NetAddress::from_octets(10, 0, 0, 1, 80).format(small, sizeof(small)) == 5);
    CHECK(std::string(small) == "10.0.");

    const NetAddress original = NetAddress::from_octets(8, 8, 4, 4, 53);
    NetAddress parsed;
    REQUIRE(NetAddress::parse(original.to_string().c_str(), &parsed));
    CHECK(parsed == original);
}

TEST_CASE("net enum names") {
    CHECK(std::string(net_channel_name(NetChannel::Reliable)) == "reliable");
    CHECK(std::string(net_disconnect_reason_name(kNetDisconnectTimeout)) == "timeout");
    CHECK(std::string(net_disconnect_reason_name(kNetDisconnectUser + 5)) == "user");
    CHECK(std::string(net_disconnect_reason_name(200)) == "unknown");
    CHECK(std::string(net_event_type_name(NetEventType::Received)) == "received");
}

TEST_CASE("ManualNetClock and the real clock") {
    ManualNetClock clock(5.0);
    CHECK(clock.now() == 5.0);
    clock.advance(0.25);
    CHECK(clock.now() == 5.25);
    clock.set(1.0);
    CHECK(clock.now() == 1.0);
    const f64 a = net_real_clock().now();
    const f64 b = net_real_clock().now();
    CHECK(b >= a);
}

TEST_CASE("NetStatsTracker: RTT estimator, loss history and one-second rates") {
    NetStatsTracker t;
    t.reset(100.0);
    t.on_rtt_sample(0.100);
    CHECK(t.stats().rtt_ms == doctest::Approx(100.0));
    CHECK(t.stats().jitter_ms == doctest::Approx(50.0));
    for (int i = 0; i < 200; ++i) t.on_rtt_sample(0.050);
    CHECK(t.stats().rtt_ms == doctest::Approx(50.0).epsilon(0.01));
    CHECK(t.stats().jitter_ms < 1.0f);
    CHECK(t.stats().rtt_samples == 201);

    // Loss: 1 in 4 lost.
    for (int i = 0; i < 400; ++i) t.on_packet_resolved(i % 4 != 0);
    CHECK(t.stats().loss_out_pct == doctest::Approx(25.0).epsilon(0.02));
    CHECK(t.stats().lost_packets == 100);
    CHECK(t.stats().acked_packets == 300);
    // The history holds the last 256 outcomes only: all acked now.
    for (int i = 0; i < 256; ++i) t.on_packet_resolved(true);
    CHECK(t.stats().loss_out_pct == 0.0f);

    // 64 packets of 100 bytes each way per second for 3 seconds.
    f64 now = 100.0;
    for (int i = 0; i < 64 * 3; ++i) {
        t.on_send(100, now);
        t.on_receive(50, now);
        now += 1.0 / 64.0;
    }
    t.update(now);
    CHECK(t.stats().packets_out_per_sec == doctest::Approx(64.0).epsilon(0.05));
    CHECK(t.stats().bytes_out_per_sec == doctest::Approx(6400.0).epsilon(0.05));
    CHECK(t.stats().bytes_in_per_sec == doctest::Approx(3200.0).epsilon(0.05));
    CHECK(t.stats().total_packets_out == 64 * 3);
    CHECK(t.stats().loss_in_pct == 0.0f);

    // Incoming gaps: 1 missing per 9 received -> 10% incoming loss.
    for (int i = 0; i < 64; ++i) {
        t.on_receive(50, now);
        if (i % 9 == 8) t.on_sequence_gap(1, now);
        now += 1.0 / 64.0;
    }
    t.update(now);
    CHECK(t.stats().loss_in_pct == doctest::Approx(100.0 * 7.0 / 71.0).epsilon(0.15));

    // Choke: 16 skipped of 80 opportunities = 20%.
    for (int i = 0; i < 64; ++i) {
        t.on_send(100, now);
        if (i % 4 == 0) t.on_choked(1, now);
        now += 1.0 / 64.0;
    }
    t.update(now);
    CHECK(t.stats().choke_pct == doctest::Approx(20.0).epsilon(0.1));

    // Silence: the window empties.
    t.update(now + 5.0);
    CHECK(t.stats().packets_out_per_sec == 0.0f);
    CHECK(t.stats().bytes_in_per_sec == 0.0f);
}

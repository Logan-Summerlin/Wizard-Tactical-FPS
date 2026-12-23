// Tests for engine/net/net_types.h and net_stats.h.
#include <doctest.h>

#include <string>

#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"

using namespace grim;

namespace {

NetAddress ip(u32 address, u16 port) {
    NetAddress a = NetAddress::any(port);
    a.ipv4 = address;
    return a;
}

}  // namespace

TEST_CASE("NetAddress parses and formats IPv4, localhost and loopback") {
    const struct {
        const char* text;
        NetAddress address;
        const char* formatted;
    } good[] = {
        {"127.0.0.1:27015", ip(0x7F000001, 27015), "127.0.0.1:27015"},
        {"  10.1.2.3  ", ip(0x0A010203, 1234), "10.1.2.3:1234"},
        {"localhost", NetAddress::localhost(1234), "127.0.0.1:1234"},
        {"LocalHost:9", NetAddress::localhost(9), "127.0.0.1:9"},
        {"loopback", NetAddress::loopback(0), "loopback"},
        {"LOOPBACK:3", NetAddress::loopback(3), "loopback:3"},
        {"0.0.0.0:0", NetAddress::any(0), "0.0.0.0:0"},
        {"255.255.255.255:65535", ip(0xFFFFFFFF, 65535), "255.255.255.255:65535"},
    };
    for (const auto& c : good) {
        CAPTURE(c.text);
        NetAddress a;
        REQUIRE(NetAddress::parse(c.text, &a, 1234));
        CHECK(a == c.address);
        CHECK(std::string(a.to_string().c_str()) == c.formatted);
    }
    CHECK(std::string(NetAddress{}.to_string().c_str()) == "none");
    char small[6];
    CHECK(ip(0x0A000001, 80).format(small, sizeof(small)) == 5);
    CHECK(std::string(small) == "10.0.");

    for (const char* text :
         {"", "   ", "1.2.3", "1.2.3.4.5", "256.1.1.1", "1.2.3.4:", "1.2.3.4:65536", "1.2.3.4:-1", "1..2.3", "a.b.c.d",
          "1.2.3.4:80x", "::1", "[::1]:80", "1.2.3.4:1:2", "example.com", "1.2.3.04444", "+1.2.3.4", "1.2.3.4 :5"}) {
        NetAddress a = ip(0x01020304, 5);
        CHECK_MESSAGE(!NetAddress::parse(text, &a), text);
        CHECK(a == ip(0x01020304, 5));  // untouched
    }
    CHECK_FALSE(NetAddress::parse("1.2.3.4", nullptr));
}

TEST_CASE("net enum names and clocks") {
    CHECK(std::string(net_channel_name(NetChannel::Reliable)) == "reliable");
    CHECK(std::string(net_disconnect_reason_name(kNetDisconnectTimeout)) == "timeout");
    CHECK(std::string(net_disconnect_reason_name(kNetDisconnectUser + 5)) == "user");
    CHECK(std::string(net_disconnect_reason_name(200)) == "unknown");
    ManualNetClock clock(5.0);
    clock.advance(0.25);
    CHECK(clock.now() == 5.25);
    clock.set(1.0);
    CHECK(clock.now() == 1.0);
    const f64 before = net_real_clock().now();
    CHECK(net_real_clock().now() >= before);
}

TEST_CASE("NetStatsTracker: RTT estimator, loss history and one-second rates") {
    NetStatsTracker t;
    const NetStats& s = t.stats();
    t.reset(100.0);
    t.on_rtt_sample(0.100);
    CHECK(s.rtt_ms == doctest::Approx(100.0));
    CHECK(s.jitter_ms == doctest::Approx(50.0));
    for (int i = 0; i < 200; ++i) t.on_rtt_sample(0.050);
    CHECK(s.rtt_ms == doctest::Approx(50.0).epsilon(0.01));
    CHECK(s.jitter_ms < 1.0f);
    CHECK(s.rtt_samples == 201);

    for (int i = 0; i < 400; ++i) t.on_packet_resolved(i % 4 != 0);
    CHECK(s.loss_out_pct == doctest::Approx(25.0).epsilon(0.02));
    CHECK(s.lost_packets == 100);
    CHECK(s.acked_packets == 300);
    for (u32 i = 0; i < NetStatsTracker::kLossHistory; ++i) t.on_packet_resolved(true);
    CHECK(s.loss_out_pct == 0.0f);  // the history holds the last outcomes only

    f64 now = 100.0;
    const auto ticks = [&](int count, auto&& tick) {  // 64 Hz
        for (int i = 0; i < count; ++i, now += 1.0 / 64.0) tick(i);
        t.update(now);
    };
    ticks(64 * 3, [&](int) {
        t.on_send(100, now);
        t.on_receive(50, now);
    });
    CHECK(s.packets_out_per_sec == doctest::Approx(64.0).epsilon(0.05));
    CHECK(s.bytes_out_per_sec == doctest::Approx(6400.0).epsilon(0.05));
    CHECK(s.bytes_in_per_sec == doctest::Approx(3200.0).epsilon(0.05));
    CHECK(s.total_packets_out == 64 * 3);
    CHECK(s.loss_in_pct == 0.0f);
    ticks(64, [&](int i) {  // 7 of 71 packets are missing
        t.on_receive(50, now);
        if (i % 9 == 8) t.on_sequence_gap(1, now);
    });
    CHECK(s.loss_in_pct == doctest::Approx(100.0 * 7.0 / 71.0).epsilon(0.15));
    ticks(64, [&](int i) {  // 16 of 80 opportunities to send are skipped
        t.on_send(100, now);
        if (i % 4 == 0) t.on_choked(1, now);
    });
    CHECK(s.choke_pct == doctest::Approx(20.0).epsilon(0.1));
    t.update(now + 5.0);  // silence empties the window
    CHECK(s.packets_out_per_sec == 0.0f);
    CHECK(s.bytes_in_per_sec == 0.0f);
}

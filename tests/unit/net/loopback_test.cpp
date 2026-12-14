// Tests for engine/net/loopback_transport.h.
#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/net/loopback_transport.h"
#include "net_test_util.h"

using namespace grim;
using namespace net_test;

namespace {

struct LoopbackPair {
    LoopbackHub hub;
    LoopbackTransport server{hub};
    LoopbackTransport client{hub};
    PeerId to_server = kInvalidPeerId;
    PeerId to_client = kInvalidPeerId;

    void connect() {
        REQUIRE(server.listen(0, 8).ok());
        REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
        auto s = drain(server);
        REQUIRE(s.size() == 1);
        REQUIRE(s[0].type == NetEventType::Connected);
        to_client = s[0].peer;
        auto c = drain(client);
        REQUIRE(c.size() == 1);
        REQUIRE(c[0].type == NetEventType::Connected);
        REQUIRE(c[0].peer == to_server);
    }
};

}  // namespace

TEST_CASE("loopback: connect, exchange in order on both channels, disconnect") {
    LoopbackPair p;
    p.connect();
    CHECK(p.server.is_server());
    CHECK_FALSE(p.client.is_server());
    CHECK(p.client.is_active());
    CHECK(p.server.peers(nullptr, 0) == 1);
    NetAddress addr;
    CHECK(p.server.peer_address(p.to_client, &addr));
    CHECK(addr.is_loopback());

    // Interleave channels; loopback keeps a single FIFO, so even the order
    // across channels is preserved.
    for (int i = 0; i < 100; ++i) {
        const NetChannel ch = (i % 3 == 0) ? NetChannel::Reliable : NetChannel::Unreliable;
        REQUIRE(send_text(p.client, p.to_server, ch, "msg" + std::to_string(i)));
    }
    auto events = drain(p.server);
    REQUIRE(events.size() == 100);
    for (int i = 0; i < 100; ++i) {
        CHECK(events[static_cast<size_t>(i)].type == NetEventType::Received);
        CHECK(events[static_cast<size_t>(i)].peer == p.to_client);
        CHECK(events[static_cast<size_t>(i)].text() == "msg" + std::to_string(i));
        CHECK(events[static_cast<size_t>(i)].channel ==
              ((i % 3 == 0) ? NetChannel::Reliable : NetChannel::Unreliable));
    }
    // Server -> client.
    REQUIRE(send_text(p.server, p.to_client, NetChannel::Reliable, "welcome"));
    auto c = drain(p.client);
    REQUIRE(c.size() == 1);
    CHECK(c[0].text() == "welcome");

    NetPeerStats stats;
    REQUIRE(p.server.peer_stats(p.to_client, &stats));
    CHECK(stats.packets_in == 100);
    CHECK(stats.packets_out == 1);
    CHECK(stats.bytes_out == 7);

    // Graceful disconnect: data sent before the disconnect still arrives.
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Reliable, "bye"));
    p.client.disconnect(p.to_server, kNetDisconnectUser + 1);
    CHECK_FALSE(p.client.is_active());
    CHECK(drain(p.client).empty());  // no local event
    auto s = drain(p.server);
    REQUIRE(s.size() == 2);
    CHECK(s[0].text() == "bye");
    CHECK(s[1].type == NetEventType::Disconnected);
    CHECK(s[1].reason == kNetDisconnectUser + 1);
    CHECK(p.server.peers(nullptr, 0) == 0);
    CHECK_FALSE(send_text(p.server, p.to_client, NetChannel::Reliable, "late"));
}

TEST_CASE("loopback: event data stays valid until the next poll") {
    LoopbackPair p;
    p.connect();
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Unreliable, "first"));
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Unreliable, "second"));
    NetEvent ev;
    REQUIRE(p.server.poll(&ev));
    // New traffic while the application still looks at the event.
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Unreliable, "third-overwrites?"));
    CHECK(std::string(reinterpret_cast<const char*>(ev.data), ev.size) == "first");
    REQUIRE(p.server.poll(&ev));
    CHECK(std::string(reinterpret_cast<const char*>(ev.data), ev.size) == "second");
    REQUIRE(p.server.poll(&ev));
    CHECK(std::string(reinterpret_cast<const char*>(ev.data), ev.size) == "third-overwrites?");
    CHECK_FALSE(p.server.poll(&ev));
}

TEST_CASE("loopback: many clients, server full, and ids are never reused") {
    LoopbackHub hub;
    LoopbackTransport server(hub);
    REQUIRE(server.listen(0, 2).ok());
    LoopbackTransport a(hub), b(hub), c(hub);
    PeerId pa = 0, pb = 0, pc = 0;
    REQUIRE(a.connect(NetAddress::loopback(), &pa).ok());
    REQUIRE(b.connect(NetAddress::loopback(), &pb).ok());
    REQUIRE(c.connect(NetAddress::loopback(), &pc).ok());
    auto s = drain(server);
    REQUIRE(count_type(s, NetEventType::Connected) == 2);
    const PeerId first_a = s[0].peer;
    CHECK(s[0].peer != s[1].peer);
    CHECK(count_type(drain(a), NetEventType::Connected) == 1);
    CHECK(count_type(drain(b), NetEventType::Connected) == 1);
    auto ce = drain(c);
    REQUIRE(ce.size() == 1);
    CHECK(ce[0].type == NetEventType::Disconnected);
    CHECK(ce[0].reason == kNetDisconnectServerFull);
    CHECK_FALSE(c.is_active());

    // Free a slot, reconnect: the new connection gets a different id.
    a.disconnect(pa, kNetDisconnectClosed);
    s = drain(server);
    REQUIRE(s.size() == 1);
    CHECK(s[0].type == NetEventType::Disconnected);
    REQUIRE(c.connect(NetAddress::loopback(), &pc).ok());
    s = drain(server);
    REQUIRE(s.size() == 1);
    CHECK(s[0].type == NetEventType::Connected);
    CHECK(s[0].peer != first_a);
    CHECK(count_type(drain(c), NetEventType::Connected) == 1);
    // Sending to the stale id fails.
    CHECK_FALSE(send_text(server, first_a, NetChannel::Reliable, "x"));
}

TEST_CASE("loopback: shutdown and destruction notify the other side") {
    LoopbackHub hub;
    auto server = std::make_unique<LoopbackTransport>(hub);
    REQUIRE(server->listen(0, 4).ok());
    LoopbackTransport client(hub), pending(hub);
    PeerId to_server = 0, pending_peer = 0;
    REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
    drain(*server);
    drain(client);
    // A connect request the server never got to process.
    REQUIRE(pending.connect(NetAddress::loopback(), &pending_peer).ok());
    server.reset();  // destroyed: shutdown + detach
    auto c = drain(client);
    REQUIRE(c.size() == 1);
    CHECK(c[0].type == NetEventType::Disconnected);
    CHECK(c[0].reason == kNetDisconnectShutdown);
    auto pe = drain(pending);
    REQUIRE(pe.size() == 1);
    CHECK(pe[0].type == NetEventType::Disconnected);
    CHECK(pe[0].reason == kNetDisconnectShutdown);
    // No server any more.
    CHECK_FALSE(client.connect(NetAddress::loopback(), &to_server).ok());
    CHECK(hub.endpoint_count() == 2);
}

TEST_CASE("loopback: client disconnecting before the accept frees the server slot") {
    LoopbackHub hub;
    LoopbackTransport server(hub), client(hub);
    REQUIRE(server.listen(0, 1).ok());
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
    client.disconnect(to_server, kNetDisconnectClosed);  // before the server polled
    auto s = drain(server);
    REQUIRE(s.size() == 1);
    CHECK(s[0].type == NetEventType::Connected);
    CHECK(drain(client).empty());  // the Accept is answered with a Disconnect
    s = drain(server);
    REQUIRE(s.size() == 1);
    CHECK(s[0].type == NetEventType::Disconnected);
    CHECK(server.peers(nullptr, 0) == 0);
}

TEST_CASE("loopback: misuse is refused") {
    QuietLog quiet;
    LoopbackHub hub;
    LoopbackTransport server(hub), client(hub), other(hub);
    CHECK_FALSE(client.connect(NetAddress::loopback()).ok());  // nobody listening
    REQUIRE(server.listen(0, 4).ok());
    CHECK_FALSE(other.listen(0, 4).ok());  // one server per hub
    CHECK_FALSE(server.connect(NetAddress::loopback()).ok());
    CHECK_FALSE(client.connect(NetAddress::localhost(27500)).ok());
    CHECK_FALSE(server.listen(0, 0).ok());

    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
    CHECK_FALSE(client.connect(NetAddress::loopback()).ok());  // already connected
    // Not accepted yet: sending fails.
    CHECK_FALSE(send_text(client, to_server, NetChannel::Reliable, "early"));
    drain(server);
    drain(client);

    std::vector<u8> big(kNetMaxUnreliableSize + 1, 0xAB);
    CHECK_FALSE(client.send(to_server, NetChannel::Unreliable, big.data(), static_cast<u32>(big.size())));
    CHECK(client.send(to_server, NetChannel::Reliable, big.data(), static_cast<u32>(big.size())));
    std::vector<u8> exact(kNetMaxUnreliableSize, 0xCD);
    CHECK(client.send(to_server, NetChannel::Unreliable, exact.data(), static_cast<u32>(exact.size())));
    CHECK_FALSE(client.send(to_server, NetChannel::Reliable, nullptr, 0));
    CHECK_FALSE(client.send(to_server, NetChannel::Reliable, big.data(), 0));
    std::vector<u8> huge(kNetMaxMessageSize + 1, 1);
    CHECK_FALSE(client.send(to_server, NetChannel::Reliable, huge.data(), static_cast<u32>(huge.size())));
    CHECK_FALSE(send_text(client, 0x12345, NetChannel::Reliable, "nobody"));

    auto s = drain(server);
    REQUIRE(s.size() == 2);
    CHECK(s[0].data == big);
    CHECK(s[1].data == exact);
}

TEST_CASE("loopback: endpoints outliving the hub become inert") {
    auto hub = std::make_unique<LoopbackHub>();
    LoopbackTransport server(*hub), client(*hub);
    REQUIRE(server.listen(0, 2).ok());
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
    drain(server);
    drain(client);
    hub.reset();
    CHECK_FALSE(send_text(client, to_server, NetChannel::Reliable, "x"));
    CHECK_FALSE(server.listen(0, 2).ok());
    drain(server);
    drain(client);
}

TEST_CASE("net_status prints transports and connections") {
    LoopbackHub hub;
    LoopbackTransport server(hub), client(hub);
    REQUIRE(server.listen(0, 4).ok());
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
    drain(server);
    drain(client);
    NetConnection connection;
    NetConnectionConfig config;
    connection.init_client(client, to_server, config, "status test", true);

    std::vector<std::string> lines;
    auto sink = [](LogLevel, const char* line, void* user) {
        static_cast<std::vector<std::string>*>(user)->emplace_back(line);
    };
    log_set_stdout_enabled(false);
    log_add_sink(sink, &lines);
    cmd_execute_string("net_status");
    log_remove_sink(sink, &lines);
    log_set_stdout_enabled(true);
    std::string all;
    for (const auto& l : lines) all += l + "\n";
    CHECK(all.find("loopback endpoint") != std::string::npos);
    CHECK(all.find("(server)") != std::string::npos);
    CHECK(all.find("connection 1: client -> loopback") != std::string::npos);
    CHECK(all.find("[handshaking]") != std::string::npos);
    CHECK(all.find("rtt") != std::string::npos);
    CHECK(all.find("transports") != std::string::npos);
    connection.reset();
}

// Tests for engine/net/loopback_transport.h.
#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "engine/core/cmd.h"
#include "engine/net/loopback_transport.h"
#include "net_test_util.h"

using namespace net_test;

namespace {

// A client connected to a server.
struct LoopbackPair {
    std::unique_ptr<LoopbackHub> hub = std::make_unique<LoopbackHub>();
    std::unique_ptr<LoopbackTransport> server = std::make_unique<LoopbackTransport>(*hub);
    LoopbackTransport client{*hub};
    PeerId to_server = kInvalidPeerId;
    PeerId to_client = kInvalidPeerId;

    LoopbackPair() {
        REQUIRE(server->listen(0, 4).ok());
        REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
        const auto s = drain(*server), c = drain(client);
        REQUIRE(is_single(s, NetEventType::Connected));
        REQUIRE(is_single(c, NetEventType::Connected));
        CHECK(c[0].event.peer == to_server);
        to_client = s[0].event.peer;
    }
};

}  // namespace

TEST_CASE("loopback: connect, exchange in order on both channels, disconnect") {
    LoopbackPair p;
    CHECK(p.server->is_server());
    CHECK_FALSE(p.client.is_server());
    CHECK(p.client.is_active());
    CHECK(p.server->peers(nullptr, 0) == 1);
    NetAddress addr;
    CHECK(p.server->peer_address(p.to_client, &addr));
    CHECK(addr.is_loopback());
    const auto channel_of = [](size_t i) { return i % 3 == 0 ? NetChannel::Reliable : NetChannel::Unreliable; };
    for (size_t i = 0; i < 100; ++i) {
        REQUIRE(send_text(p.client, p.to_server, channel_of(i), "msg" + std::to_string(i)));
    }
    auto events = drain(*p.server);
    REQUIRE(events.size() == 100);
    for (size_t i = 0; i < 100; ++i) {  // one queue for both channels
        CHECK(events[i].event.type == NetEventType::Received);
        CHECK(events[i].event.peer == p.to_client);
        CHECK(events[i].event.channel == channel_of(i));
        CHECK(events[i].text == "msg" + std::to_string(i));
    }
    REQUIRE(send_text(*p.server, p.to_client, NetChannel::Reliable, "welcome"));
    events = drain(p.client);
    REQUIRE(events.size() == 1);
    CHECK(events[0].text == "welcome");
    NetPeerStats stats;
    REQUIRE(p.server->peer_stats(p.to_client, &stats));
    CHECK(stats.packets_in == 100);
    CHECK(stats.packets_out == 1);
    CHECK(stats.bytes_out == 7);

    // Data sent before a disconnect still arrives; the side that disconnects gets no event.
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Reliable, "bye"));
    p.client.disconnect(p.to_server, kNetDisconnectUser + 1);
    CHECK_FALSE(p.client.is_active());
    CHECK(drain(p.client).empty());
    events = drain(*p.server);
    REQUIRE(events.size() == 2);
    CHECK(events[0].text == "bye");
    CHECK(is_disconnect(events[1], kNetDisconnectUser + 1));
    CHECK(p.server->peers(nullptr, 0) == 0);
    CHECK_FALSE(send_text(*p.server, p.to_client, NetChannel::Reliable, "late"));
}

TEST_CASE("loopback: event data stays valid until the next poll") {
    LoopbackPair p;
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Unreliable, "first"));
    NetEvent ev;
    REQUIRE(p.server->poll(&ev));
    REQUIRE(send_text(p.client, p.to_server, NetChannel::Unreliable, "second, longer"));
    CHECK(Recorded(ev, 0.0).text == "first");
    REQUIRE(p.server->poll(&ev));
    CHECK(Recorded(ev, 0.0).text == "second, longer");
    CHECK_FALSE(p.server->poll(&ev));
}

TEST_CASE("loopback: a full server refuses, a free slot is reused and peer ids are not") {
    LoopbackHub hub;
    LoopbackTransport server(hub), a(hub), b(hub), c(hub);
    REQUIRE(server.listen(0, 2).ok());
    PeerId to_server = 0, late = 0;
    REQUIRE(a.connect(NetAddress::loopback(), &to_server).ok());
    REQUIRE(b.connect(NetAddress::loopback()).ok());
    REQUIRE(c.connect(NetAddress::loopback(), &late).ok());
    auto events = drain(server);
    REQUIRE(events.size() == 2);
    const PeerId first = events[0].event.peer;
    CHECK(first != events[1].event.peer);
    CHECK(is_single(drain(a), NetEventType::Connected));
    CHECK(is_single(drain(b), NetEventType::Connected));
    events = drain(c);
    REQUIRE(events.size() == 1);
    CHECK(is_disconnect(events[0], kNetDisconnectServerFull));
    CHECK_FALSE(c.is_active());

    a.disconnect(to_server, kNetDisconnectClosed);
    CHECK(is_single(drain(server), NetEventType::Disconnected));
    REQUIRE(c.connect(NetAddress::loopback(), &late).ok());
    events = drain(server);
    REQUIRE(is_single(events, NetEventType::Connected));
    CHECK(events[0].event.peer != first);
    CHECK(is_single(drain(c), NetEventType::Connected));
    CHECK_FALSE(send_text(server, first, NetChannel::Reliable, "x"));

    // A client that disconnects before it was accepted frees its slot too.
    c.disconnect(late, kNetDisconnectClosed);
    drain(server);
    REQUIRE(a.connect(NetAddress::loopback(), &to_server).ok());
    a.disconnect(to_server, kNetDisconnectClosed);
    CHECK(is_single(drain(server), NetEventType::Connected));
    CHECK(drain(a).empty());
    CHECK(is_single(drain(server), NetEventType::Disconnected));
    CHECK(server.peers(nullptr, 0) == 1);
}

TEST_CASE("loopback: destroying the server or the hub") {
    LoopbackPair p;
    LoopbackTransport pending(*p.hub);
    REQUIRE(pending.connect(NetAddress::loopback()).ok());  // the server never gets to accept this one
    p.server.reset();
    for (LoopbackTransport* t : {&p.client, &pending}) {
        const auto events = drain(*t);
        REQUIRE(events.size() == 1);
        CHECK(is_disconnect(events[0], kNetDisconnectShutdown));
    }
    CHECK_FALSE(p.client.connect(NetAddress::loopback()).ok());

    LoopbackPair q;
    q.hub.reset();  // endpoints that outlive the hub are inert
    CHECK_FALSE(send_text(q.client, q.to_server, NetChannel::Reliable, "x"));
    CHECK_FALSE(q.server->listen(0, 2).ok());
    drain(q.client);
}

TEST_CASE("loopback: misuse and oversized messages are refused") {
    const LogCapture quiet;
    LoopbackHub hub;
    LoopbackTransport server(hub), client(hub), other(hub);
    CHECK_FALSE(client.connect(NetAddress::loopback()).ok());  // nobody listens
    CHECK_FALSE(server.listen(0, 0).ok());
    REQUIRE(server.listen(0, 4).ok());
    CHECK_FALSE(other.listen(0, 4).ok());  // one server per hub
    CHECK_FALSE(server.connect(NetAddress::loopback()).ok());
    CHECK_FALSE(client.connect(NetAddress::localhost(27500)).ok());
    PeerId to_server = 0;
    REQUIRE(client.connect(NetAddress::loopback(), &to_server).ok());
    CHECK_FALSE(client.connect(NetAddress::loopback()).ok());
    CHECK_FALSE(send_text(client, to_server, NetChannel::Reliable, "early"));  // not accepted yet
    drain(server);
    drain(client);

    const std::string datagram(kNetMaxUnreliableSize, 'd'), huge(kNetMaxMessageSize + 1, 'h');
    CHECK_FALSE(send_text(client, to_server, NetChannel::Unreliable, datagram + "+"));
    CHECK_FALSE(send_text(client, to_server, NetChannel::Reliable, huge));
    CHECK_FALSE(send_text(client, to_server, NetChannel::Reliable, ""));
    CHECK_FALSE(client.send(to_server, NetChannel::Reliable, nullptr, 0));
    CHECK_FALSE(send_text(client, 0x12345, NetChannel::Reliable, "nobody"));
    CHECK(send_text(client, to_server, NetChannel::Reliable, datagram + "+"));
    CHECK(send_text(client, to_server, NetChannel::Unreliable, datagram));
    const auto events = drain(server);
    REQUIRE(events.size() == 2);
    CHECK(events[0].text == datagram + "+");
    CHECK(events[1].text == datagram);
}

TEST_CASE("net_status prints transports and connections") {
    LoopbackPair p;
    NetConnection connection;
    connection.init_client(p.client, p.to_server, NetConnectionConfig{}, "status test", true);
    LogCapture log;
    cmd_execute_string("net_status");
    for (const char* part :
         {"loopback endpoint", "(server)", "connection 1: client -> loopback", "[handshaking]", "rtt", "transports"}) {
        CHECK_MESSAGE(log.contains(part), part);
    }
}

// Transport: the module seam between the connection layer and a way of moving
// datagrams (ADR-0008). Implementations:
//
//   LoopbackTransport   in-process queues (listen server, offline play, tests)
//   EnetTransport       UDP through ENet 1.3.18 (Phases 0-2 prototype)
//   FakeNetConditions   decorator adding lag, jitter, loss and duplication to
//                       any other transport (net_fakelag / net_fakeloss / ...)
//
// Model
// -----
// A transport is either a server (listen()) accepting up to max_peers
// connections, or a client (connect()) with at most one connection at a time.
// Every connection is identified by a PeerId. Typical frame:
//
//   NetEvent ev;
//   while (transport.poll(&ev)) {           // never blocks
//       switch (ev.type) { Connected / Received / Disconnected ... }
//   }
//   ... game logic: transport.send(peer, NetChannel::Unreliable, data, size) ...
//   transport.flush();                      // push queued datagrams out now
//
// Contract shared by every implementation
//   * poll() returns one event per call and false when none is pending. The
//     data of a Received event stays valid until the next poll() (or
//     shutdown()) on the same transport.
//   * Unreliable messages may be lost; the transport drops a message older than
//     one already delivered on the unreliable channel of that peer
//     (sequenced). Reliable messages arrive exactly once, in send order, as
//     long as the connection lives. There is no ordering between channels.
//   * send() refuses (returns false, logs an error) unreliable messages larger
//     than kNetMaxUnreliableSize and reliable messages larger than
//     kNetMaxMessageSize, empty messages, unknown peers and peers that are not
//     connected yet.
//   * disconnect(peer, reason) is graceful: messages already sent to the peer
//     are still delivered, then the remote gets Disconnected(reason). The local
//     side gets no event for it and no further events from that peer.
//   * A client's connect() reserves the PeerId of the server connection at
//     once; the Connected event (or Disconnected with a reason, e.g.
//     kNetDisconnectProtocolMismatch / kNetDisconnectServerFull /
//     kNetDisconnectTimeout) follows from poll().
//   * Transports are single-threaded objects: call them from one thread.
//
// Every live transport registers itself in a process-wide list printed by
// the `net_status` console command.
#pragma once

#include "engine/core/result.h"
#include "engine/net/net_types.h"

namespace grim {

class Transport;

namespace net_detail {
// Out-of-line helpers (net_status.cpp). Transport deliberately has no
// out-of-line virtual function ("key function"): its vtable and type info are
// emitted wherever needed, so code built with RTTI (tests) can derive from it
// although the engine is built without.
void register_transport(Transport* transport);
void unregister_transport(Transport* transport);
void describe_transport(const Transport& transport, char* out, usize cap);
}  // namespace net_detail

class Transport {
public:
    Transport() { net_detail::register_transport(this); }
    virtual ~Transport() { net_detail::unregister_transport(this); }
    Transport(const Transport&) = delete;
    Transport& operator=(const Transport&) = delete;

    // Short implementation name for logs ("loopback", "enet", "fake").
    virtual const char* name() const = 0;
    // True when nobody on the path can read the messages (GnsTransport). The
    // game refuses to carry secrets such as rcon over a transport without it.
    virtual bool encrypted() const { return false; }

    // -- Server side -----------------------------------------------------------
    // Starts accepting up to max_peers (1..kNetMaxPeers) connections on
    // `port` (0 = an ephemeral port; see local_address()).
    virtual Status listen(u16 port, u32 max_peers) = 0;

    // -- Client side -----------------------------------------------------------
    // Starts connecting to `address`. On success *out_peer (if given) receives
    // the PeerId the server connection will use in events.
    virtual Status connect(const NetAddress& address, PeerId* out_peer = nullptr) = 0;

    // -- Both ------------------------------------------------------------------
    virtual bool send(PeerId peer, NetChannel channel, const void* data, u32 size) = 0;
    virtual void disconnect(PeerId peer, u32 reason) = 0;
    virtual bool poll(NetEvent* out) = 0;
    virtual void flush() = 0;
    // Closes every connection (remotes get kNetDisconnectShutdown where the
    // transport can tell them) and releases sockets/queues. The object can be
    // used again (listen/connect) afterwards.
    virtual void shutdown() = 0;

    // -- Introspection -----------------------------------------------------------
    virtual bool peer_stats(PeerId peer, NetPeerStats* out) const = 0;
    // True for a known peer (connecting or connected); *out may be nullptr.
    virtual bool peer_address(PeerId peer, NetAddress* out) const = 0;
    // Writes up to `capacity` connected peers; returns how many there are.
    virtual u32 peers(PeerId* out, u32 capacity) const = 0;
    virtual bool is_server() const = 0;
    // Listening, or a client connection exists (connecting or connected).
    virtual bool is_active() const = 0;
    // Bound address (with the real port after listen(0, ...)); kind None
    // when nothing is bound.
    virtual NetAddress local_address() const = 0;
    // One line of implementation details for net_status (no trailing newline).
    virtual void describe(char* out, usize cap) const { net_detail::describe_transport(*this, out, cap); }

    // Next transport in the net_status registry (registration order).
    Transport* next_registered() const { return next_registered_; }

private:
    Transport* next_registered_ = nullptr;
    Transport* prev_registered_ = nullptr;
    friend struct NetRegistry;
};

// Invokes fn for every live transport (main thread; used by net_status).
void net_for_each_transport(void (*fn)(Transport& transport, void* user), void* user);

}  // namespace grim

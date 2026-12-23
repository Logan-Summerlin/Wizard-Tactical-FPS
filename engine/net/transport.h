// ---- Transport: the module seam between the connection layer and a way of moving ----
// datagrams.
#pragma once

#include "engine/core/result.h"
#include "engine/net/net_types.h"

namespace grim {

class Transport;

namespace net_detail {
// Out-of-line helpers (net_status.cpp).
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

    // ---- Server side ----
    // Starts accepting up to max_peers (1..kNetMaxPeers) connections on
    // `port` (0 = an ephemeral port; see local_address()).
    virtual Status listen(u16 port, u32 max_peers) = 0;

    // ---- Client side ----
    // Starts connecting to `address`. On success *out_peer (if given) receives
    // the PeerId the server connection will use in events.
    virtual Status connect(const NetAddress& address, PeerId* out_peer = nullptr) = 0;

    // ---- Both ----
    virtual bool send(PeerId peer, NetChannel channel, const void* data, u32 size) = 0;
    virtual void disconnect(PeerId peer, u32 reason) = 0;
    virtual bool poll(NetEvent* out) = 0;
    virtual void flush() = 0;
    // Closes every connection (remotes get kNetDisconnectShutdown where the transport can tell them) and releases
    // sockets/queues. The object can be used again (listen/connect) afterwards.
    virtual void shutdown() = 0;

    // ---- Introspection ----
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

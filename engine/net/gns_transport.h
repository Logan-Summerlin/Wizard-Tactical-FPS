// GnsTransport: the Transport over GameNetworkingSockets (direct IP, UDP).
// Connections are encrypted and the server challenges the source address
// before it creates a connection; identities are not certified
// (IP_AllowWithoutAuth, ADR-0021). Reliable messages are ordered; unreliable
// ones are sent without Nagle delay and older message numbers are dropped on
// receive. The library runs a service thread; every entry point here takes
// one lock, and callbacks are dispatched from poll(). docs/design/net.md 2.4.
//
// create_udp_transport() returns the UDP transport the `net_transport` cvar
// names (gns, the default, or enet); delete it with mem_delete.
#pragma once
#include "engine/net/transport.h"

namespace grim {
class GnsTransport final : public Transport {
public:
    explicit GnsTransport(NetAddress bind = NetAddress::any());
    ~GnsTransport() override;
    GnsTransport(const GnsTransport&) = delete;
    GnsTransport& operator=(const GnsTransport&) = delete;
    const char* name() const override { return "gns"; }
    bool encrypted() const override { return true; }
    Status listen(u16 port, u32 max_peers) override;
    Status connect(const NetAddress&, PeerId* = nullptr) override;
    bool send(PeerId, NetChannel, const void*, u32) override;
    void disconnect(PeerId, u32) override;
    bool poll(NetEvent*) override;
    void flush() override;
    void shutdown() override;
    bool peer_stats(PeerId, NetPeerStats*) const override;
    bool peer_address(PeerId, NetAddress*) const override;
    u32 peers(PeerId*, u32) const override;
    bool is_server() const override;
    bool is_active() const override;
    NetAddress local_address() const override;

private:
    struct State;
    State* s_;
};
Transport* create_udp_transport(NetAddress bind = NetAddress::any());
}  // namespace grim

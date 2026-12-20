#pragma once
#include "engine/net/transport.h"

namespace grim {
class GnsTransport final : public Transport {
public:
    explicit GnsTransport(NetAddress bind = NetAddress::any());
    ~GnsTransport() override;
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

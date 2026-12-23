// EnetTransport: UDP through ENet 1.3.18 (Phases 0-2 prototype). Poll() services the host with a zero timeout (never
// blocks).
#pragma once

#include <string_view>

#include "engine/net/peer_table.h"
#include "engine/net/transport.h"

// NOLINTBEGIN(bugprone-reserved-identifier): forward declarations must use ENet's own struct tags
struct _ENetHost;
struct _ENetPeer;
struct _ENetPacket;
// NOLINTEND(bugprone-reserved-identifier)

namespace grim {

// "GRM" + transport protocol revision 1.
inline constexpr u32 kEnetDefaultProtocolId = 0x47524D01u;
// IPv6 minimum MTU (1280) minus IPv6 and UDP headers: safe on every path.
inline constexpr u32 kEnetDefaultMtu = 1232;

struct EnetTransportConfig {
    u32 protocol_id = kEnetDefaultProtocolId;
    // Server: interface to bind (the port comes from listen()). any() or
    // localhost() (tests).
    NetAddress bind_address = NetAddress::any();
    u32 timeout_ms = 10000;        // peer dropped after this long without acknowledgements
    u32 timeout_min_ms = 0;        // ENet's minimum timeout (0 = timeout_ms / 2)
    u32 ping_interval_ms = 250;    // keepalive ping of idle peers
    u32 mtu = kEnetDefaultMtu;     // datagram size (576..4096)
    u32 shutdown_linger_ms = 100;  // shutdown(): wait this long for disconnect acknowledgements
};

class EnetTransport final : public Transport {
public:
    explicit EnetTransport(const EnetTransportConfig& config = EnetTransportConfig{});
    ~EnetTransport() override;
    EnetTransport(const EnetTransport&) = delete;
    EnetTransport& operator=(const EnetTransport&) = delete;

    const EnetTransportConfig& config() const { return config_; }

    // NetAddress::parse, then (for host names) a blocking DNS lookup.
    static Result<NetAddress> resolve(std::string_view text, u16 default_port = kNetDefaultPort);

    const char* name() const override { return "enet"; }
    Status listen(u16 port, u32 max_peers) override;
    Status connect(const NetAddress& address, PeerId* out_peer = nullptr) override;
    bool send(PeerId peer, NetChannel channel, const void* data, u32 size) override;
    void disconnect(PeerId peer, u32 reason) override;
    bool poll(NetEvent* out) override;
    void flush() override;
    void shutdown() override;

    bool peer_stats(PeerId peer, NetPeerStats* out) const override;
    bool peer_address(PeerId peer, NetAddress* out) const override;
    u32 peers(PeerId* out, u32 capacity) const override;
    bool is_server() const override { return listening_; }
    bool is_active() const override { return listening_ || server_peer_ != kInvalidPeerId; }
    NetAddress local_address() const override;
    void describe(char* out, usize cap) const override;

    // Messages dropped on receipt (oversized, before accept, unknown channel).
    u64 dropped_messages() const { return dropped_; }

private:
    struct Peer {
        _ENetPeer* enet = nullptr;
        NetAddress address;
        NetPeerStats stats;
        bool accepted = false;  // client: the server's accept arrived (server side: always)
    };

    Status create_host(const NetAddress* bind, u32 peer_count);
    void configure_peer(_ENetPeer* peer) const;
    bool on_connect(_ENetPeer* peer, u32 data, NetEvent* out);
    bool on_receive(_ENetPeer* peer, u8 channel, _ENetPacket* packet, NetEvent* out);
    bool on_disconnect(_ENetPeer* peer, u32 data, NetEvent* out);
    void close_peer(PeerId id, Peer& peer, u32 reason);
    void release_packet();

    EnetTransportConfig config_;
    _ENetHost* host_ = nullptr;
    bool library_ = false;
    bool listening_ = false;
    PeerId server_peer_ = kInvalidPeerId;
    net_detail::PeerTable<Peer> peers_;
    _ENetPacket* current_packet_ = nullptr;  // data of the last Received event
    u64 dropped_ = 0;
    bool service_error_logged_ = false;
};

}  // namespace grim

// EnetTransport: UDP through ENet 1.3.18 (Phases 0-2 prototype, ADR-0008).
//
//   EnetTransportConfig config;               // defaults suit LAN/internet play
//   EnetTransport server(config);
//   server.listen(kNetDefaultPort, 16);       // binds config.bind_address
//
//   EnetTransport client(config);
//   PeerId to_server;
//   client.connect(NetAddress::localhost(kNetDefaultPort), &to_server);
//
// Mapping to ENet
//   * Two ENet channels: 0 = NetChannel::Unreliable (flags 0: ENet's
//     unreliable *sequenced* delivery drops packets older than the newest one
//     received), 1 = NetChannel::Reliable (ENET_PACKET_FLAG_RELIABLE,
//     ordered; ENet fragments messages larger than one datagram).
//   * Datagrams are limited to config.mtu (1232 bytes = the IPv6 minimum MTU
//     minus IP/UDP headers), so an unreliable message of up to
//     kNetMaxUnreliableSize (1200) bytes always fits one datagram; larger
//     unreliable messages are refused with an error instead of being
//     fragmented. Received messages above the limits are dropped.
//   * The client puts config.protocol_id into ENet's connect data. The server
//     refuses a different id (the client gets Disconnected with
//     kNetDisconnectProtocolMismatch) and otherwise sends a small accept
//     message as the first reliable packet; the client reports Connected only
//     when that accept arrives, so Connected always means "accepted".
//   * Disconnect reasons travel in ENet's disconnect data (+1, so that ENet's
//     own 0 means kNetDisconnectTimeout). disconnect() uses
//     enet_peer_disconnect_later: queued messages are delivered first.
//   * Timeouts: a peer that acknowledges nothing for config.timeout_ms is
//     dropped (Disconnected with kNetDisconnectTimeout); ENet pings idle peers
//     every config.ping_interval_ms.
//   * poll() services the host with a zero timeout (never blocks).
//   * shutdown() flushes, disconnects every peer gracefully and services the
//     host for at most config.shutdown_linger_ms so the disconnects (and data
//     sent just before) are acknowledged, then forces what is left.
//
// enet_initialize/enet_deinitialize are reference-counted across instances.
// ENet allocates internally (packets, acknowledgements); it is a prototype
// transport and is replaced by GameNetworkingSockets before release.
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

// EnetTransport: the Transport interface over ENet hosts and peers.
#include "engine/net/enet_transport.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include <cstdint>
#include <cstring>
#include <mutex>

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

namespace grim {

namespace {

// -- Library reference count ----------------------------------------------------

std::mutex g_library_mutex;
u32 g_library_refs = 0;

bool library_acquire() {
    std::lock_guard<std::mutex> lock(g_library_mutex);
    if (g_library_refs == 0) {
        if (enet_initialize() != 0) {
            log_error("enet: enet_initialize failed");
            return false;
        }
    }
    ++g_library_refs;
    return true;
}

void library_release() {
    std::lock_guard<std::mutex> lock(g_library_mutex);
    if (g_library_refs == 0) return;
    if (--g_library_refs == 0) enet_deinitialize();
}

// -- Constants ---------------------------------------------------------------------

constexpr u8 kChannelUnreliable = 0;
constexpr u8 kChannelReliable = 1;
constexpr u32 kEnetChannels = 2;
constexpr u32 kAcceptMagic = 0x43434147u;  // "GACC": first reliable packet from the server
constexpr usize kMaxWaitingData = 4 * kMiB;

// ENet reports 0 for timeouts and resets, so reasons travel as reason + 1.
u32 encode_reason(u32 reason) { return reason == 0xFFFFFFFFu ? reason : reason + 1u; }
u32 decode_reason(u32 data) { return data == 0 ? static_cast<u32>(kNetDisconnectTimeout) : data - 1u; }

PeerId peer_id_of(const ENetPeer* peer) {
    return static_cast<PeerId>(reinterpret_cast<std::uintptr_t>(peer->data));
}
void set_peer_id(ENetPeer* peer, PeerId id) {
    peer->data = reinterpret_cast<void*>(static_cast<std::uintptr_t>(id));
}

NetAddress from_enet(const ENetAddress& a) { return NetAddress::from_ipv4(ENET_NET_TO_HOST_32(a.host), a.port); }

ENetAddress to_enet(const NetAddress& a) {
    ENetAddress out;
    out.host = ENET_HOST_TO_NET_32(a.ipv4);
    out.port = a.port;
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

EnetTransport::EnetTransport(const EnetTransportConfig& config) : config_(config) {
    if (config_.mtu < ENET_PROTOCOL_MINIMUM_MTU) config_.mtu = ENET_PROTOCOL_MINIMUM_MTU;
    if (config_.mtu > ENET_PROTOCOL_MAXIMUM_MTU) config_.mtu = ENET_PROTOCOL_MAXIMUM_MTU;
    if (config_.timeout_ms == 0) config_.timeout_ms = 10000;
    if (config_.timeout_min_ms == 0 || config_.timeout_min_ms > config_.timeout_ms) {
        config_.timeout_min_ms = config_.timeout_ms / 2u;
    }
    if (config_.timeout_min_ms == 0) config_.timeout_min_ms = 1;
}

EnetTransport::~EnetTransport() { shutdown(); }

Status EnetTransport::create_host(const NetAddress* bind, u32 peer_count) {
    if (!library_) {
        if (!library_acquire()) return make_error(ErrorCode::Network, "enet: initialisation failed");
        library_ = true;
    }
    ENetAddress address;
    if (bind) address = to_enet(*bind);
    host_ = enet_host_create(bind ? &address : nullptr, peer_count, kEnetChannels, 0, 0);
    if (!host_) {
        if (bind) {
            const FixedString<32> text = bind->to_string();
            return make_error(ErrorCode::Network, "enet: cannot bind %s (port in use?)", text.c_str());
        }
        return make_error(ErrorCode::Network, "enet: cannot create a client host");
    }
    host_->mtu = config_.mtu;
    host_->maximumPacketSize = kNetMaxMessageSize;
    host_->maximumWaitingData = kMaxWaitingData;
    return {};
}

void EnetTransport::configure_peer(ENetPeer* peer) const {
    enet_peer_timeout(peer, 0, config_.timeout_min_ms, config_.timeout_ms);
    enet_peer_ping_interval(peer, config_.ping_interval_ms);
}

Status EnetTransport::listen(u16 port, u32 max_peers) {
    if (host_) return make_error(ErrorCode::InvalidArgument, "enet: transport already in use; shutdown() first");
    if (max_peers < 1 || max_peers > kNetMaxPeers) {
        return make_error(ErrorCode::InvalidArgument, "enet: max_peers %u out of range 1..%u", max_peers,
                          kNetMaxPeers);
    }
    NetAddress bind = config_.bind_address;
    if (!bind.is_ipv4()) bind = NetAddress::any();
    bind.port = port;
    GRIM_TRY(create_host(&bind, max_peers));
    peers_.init(max_peers);
    listening_ = true;
    log_info("enet: listening on %s (%u peers)", local_address().to_string().c_str(), max_peers);
    return {};
}

Status EnetTransport::connect(const NetAddress& address, PeerId* out_peer) {
    if (listening_) return make_error(ErrorCode::InvalidArgument, "enet: a listening transport cannot connect");
    if (server_peer_ != kInvalidPeerId) {
        return make_error(ErrorCode::InvalidArgument, "enet: already connected; disconnect first");
    }
    if (!address.is_ipv4() || address.port == 0 || address.ipv4 == 0) {
        const FixedString<32> text = address.to_string();
        return make_error(ErrorCode::InvalidArgument, "enet: cannot connect to '%s'", text.c_str());
    }
    if (!host_) {
        // Two ENet peers: a previous connection may still be finishing its
        // graceful disconnect when the next one starts.
        GRIM_TRY(create_host(nullptr, 2));
        peers_.init(1);
    }
    const ENetAddress target = to_enet(address);
    ENetPeer* enet_peer = enet_host_connect(host_, &target, kEnetChannels, config_.protocol_id);
    if (!enet_peer) {
        // Every ENet peer is still disconnecting: drop those (no longer ours).
        for (size_t i = 0; i < host_->peerCount; ++i) {
            ENetPeer* old = &host_->peers[i];
            if (peer_id_of(old) == kInvalidPeerId && old->state != ENET_PEER_STATE_DISCONNECTED) enet_peer_reset(old);
        }
        enet_peer = enet_host_connect(host_, &target, kEnetChannels, config_.protocol_id);
    }
    if (!enet_peer) return make_error(ErrorCode::Network, "enet: no free peer to connect");
    configure_peer(enet_peer);

    Peer* peer = nullptr;
    const PeerId id = peers_.add(&peer);
    if (id == kInvalidPeerId) {
        enet_peer_reset(enet_peer);
        return make_error(ErrorCode::LimitExceeded, "enet: no free peer slot");
    }
    peer->enet = enet_peer;
    peer->address = address;
    peer->accepted = false;
    set_peer_id(enet_peer, id);
    server_peer_ = id;
    if (out_peer) *out_peer = id;
    log_debug("enet: connecting to %s", address.to_string().c_str());
    return {};
}

void EnetTransport::release_packet() {
    if (current_packet_) {
        enet_packet_destroy(current_packet_);
        current_packet_ = nullptr;
    }
}

void EnetTransport::shutdown() {
    release_packet();
    if (host_) {
        enet_host_flush(host_);  // whatever was sent before shutdown goes out first
        peers_.for_each([](PeerId, Peer& peer) {
            if (peer.enet) set_peer_id(peer.enet, kInvalidPeerId);
        });
        // Graceful: disconnect after the queued data and give the disconnects a
        // moment to be acknowledged, so remotes learn the reason without a
        // timeout and receive what was sent just before.
        if (config_.shutdown_linger_ms > 0) {
            peers_.for_each([](PeerId, Peer& peer) {
                if (peer.enet) enet_peer_disconnect_later(peer.enet, encode_reason(kNetDisconnectShutdown));
            });
            const f64 deadline = time_seconds() + static_cast<f64>(config_.shutdown_linger_ms) * 0.001;
            for (;;) {
                bool active = false;
                for (size_t i = 0; i < host_->peerCount; ++i) {
                    if (host_->peers[i].state != ENET_PEER_STATE_DISCONNECTED) active = true;
                }
                if (!active || time_seconds() >= deadline) break;
                ENetEvent event;
                if (enet_host_service(host_, &event, 1) > 0 && event.type == ENET_EVENT_TYPE_RECEIVE) {
                    enet_packet_destroy(event.packet);
                }
            }
        }
        // Whatever is left: an immediate (unacknowledged) disconnect notice for
        // connected peers, a plain reset for those already disconnecting.
        for (size_t i = 0; i < host_->peerCount; ++i) {
            ENetPeer* peer = &host_->peers[i];
            if (peer->state != ENET_PEER_STATE_DISCONNECTED) {
                enet_peer_disconnect_now(peer, encode_reason(kNetDisconnectShutdown));
            }
        }
        enet_host_destroy(host_);
        host_ = nullptr;
    }
    if (peers_.capacity() > 0) peers_.clear();
    listening_ = false;
    server_peer_ = kInvalidPeerId;
    if (library_) {
        library_release();
        library_ = false;
    }
}

// ---------------------------------------------------------------------------
// Traffic
// ---------------------------------------------------------------------------

bool EnetTransport::send(PeerId peer_id, NetChannel channel, const void* data, u32 size) {
    if (data == nullptr || size == 0) {
        log_error("enet: refusing to send an empty message");
        return false;
    }
    if (channel == NetChannel::Unreliable && size > kNetMaxUnreliableSize) {
        log_error("enet: unreliable message of %u bytes exceeds the %u-byte datagram limit", size,
                  kNetMaxUnreliableSize);
        return false;
    }
    if (size > kNetMaxMessageSize) {
        log_error("enet: message of %u bytes exceeds the %u-byte limit", size, kNetMaxMessageSize);
        return false;
    }
    Peer* peer = peers_.find(peer_id);
    if (!peer || !peer->accepted || !peer->enet || peer->enet->state != ENET_PEER_STATE_CONNECTED) return false;
    const bool reliable = channel == NetChannel::Reliable;
    ENetPacket* packet = enet_packet_create(data, size, reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
    if (!packet) return false;
    if (enet_peer_send(peer->enet, reliable ? kChannelReliable : kChannelUnreliable, packet) < 0) {
        enet_packet_destroy(packet);
        return false;
    }
    peer->stats.bytes_out += size;
    peer->stats.packets_out += 1;
    return true;
}

void EnetTransport::close_peer(PeerId id, Peer& peer, u32 reason) {
    if (peer.enet) {
        set_peer_id(peer.enet, kInvalidPeerId);  // later ENet events for it are ignored
        enet_peer_disconnect_later(peer.enet, encode_reason(reason));
    }
    if (id == server_peer_) server_peer_ = kInvalidPeerId;
    peers_.remove(id);
}

void EnetTransport::disconnect(PeerId peer_id, u32 reason) {
    Peer* peer = peers_.find(peer_id);
    if (!peer) return;
    close_peer(peer_id, *peer, reason);
}

void EnetTransport::flush() {
    if (host_) enet_host_flush(host_);
}

bool EnetTransport::poll(NetEvent* out) {
    release_packet();
    if (out == nullptr || host_ == nullptr) return false;
    for (;;) {
        ENetEvent event;
        const int result = enet_host_service(host_, &event, 0);
        if (result < 0) {
            if (!service_error_logged_) {
                log_error("enet: host service failed (socket error)");
                service_error_logged_ = true;
            }
            return false;
        }
        if (result == 0) return false;
        *out = NetEvent{};
        bool produced = false;
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT: produced = on_connect(event.peer, event.data, out); break;
            case ENET_EVENT_TYPE_RECEIVE: produced = on_receive(event.peer, event.channelID, event.packet, out); break;
            case ENET_EVENT_TYPE_DISCONNECT: produced = on_disconnect(event.peer, event.data, out); break;
            case ENET_EVENT_TYPE_NONE: break;
        }
        if (produced) return true;
    }
}

bool EnetTransport::on_connect(ENetPeer* enet_peer, u32 data, NetEvent* out) {
    const NetAddress address = from_enet(enet_peer->address);
    if (!listening_) {
        // Client: the link is up; Connected waits for the server's accept.
        if (peer_id_of(enet_peer) == kInvalidPeerId) enet_peer_disconnect_now(enet_peer, encode_reason(0));
        return false;
    }
    if (data != config_.protocol_id) {
        log_info("enet: refused %s: protocol id %08x, expected %08x", address.to_string().c_str(), data,
                 config_.protocol_id);
        set_peer_id(enet_peer, kInvalidPeerId);
        enet_peer_disconnect_later(enet_peer, encode_reason(kNetDisconnectProtocolMismatch));
        return false;
    }
    Peer* peer = nullptr;
    const PeerId id = peers_.add(&peer);
    if (id == kInvalidPeerId) {  // cannot happen: ENet has exactly max_peers peers
        set_peer_id(enet_peer, kInvalidPeerId);
        enet_peer_disconnect_later(enet_peer, encode_reason(kNetDisconnectServerFull));
        return false;
    }
    configure_peer(enet_peer);
    peer->enet = enet_peer;
    peer->address = address;
    peer->accepted = true;
    set_peer_id(enet_peer, id);

    u8 accept[8];
    std::memcpy(accept, &kAcceptMagic, 4);
    std::memcpy(accept + 4, &config_.protocol_id, 4);
    ENetPacket* packet = enet_packet_create(accept, sizeof(accept), ENET_PACKET_FLAG_RELIABLE);
    if (!packet || enet_peer_send(enet_peer, kChannelReliable, packet) < 0) {
        if (packet) enet_packet_destroy(packet);
        close_peer(id, *peer, kNetDisconnectServerFull);
        return false;
    }
    out->type = NetEventType::Connected;
    out->peer = id;
    out->address = address;
    return true;
}

bool EnetTransport::on_receive(ENetPeer* enet_peer, u8 channel, ENetPacket* packet, NetEvent* out) {
    const PeerId id = peer_id_of(enet_peer);
    Peer* peer = id != kInvalidPeerId ? peers_.find(id) : nullptr;
    if (!peer || peer->enet != enet_peer || channel >= kEnetChannels) {
        ++dropped_;
        enet_packet_destroy(packet);
        return false;
    }
    if (!peer->accepted) {
        // Client: the first reliable packet must be the server's accept.
        if (channel != kChannelReliable) {
            ++dropped_;
            enet_packet_destroy(packet);
            return false;
        }
        u32 magic = 0, protocol = 0;
        const bool valid = packet->dataLength == 8;
        if (valid) {
            std::memcpy(&magic, packet->data, 4);
            std::memcpy(&protocol, packet->data + 4, 4);
        }
        enet_packet_destroy(packet);
        if (!valid || magic != kAcceptMagic || protocol != config_.protocol_id) {
            log_warn("enet: %s sent an invalid accept; disconnecting", peer->address.to_string().c_str());
            out->type = NetEventType::Disconnected;
            out->peer = id;
            out->reason = kNetDisconnectProtocolMismatch;
            out->address = peer->address;
            close_peer(id, *peer, kNetDisconnectProtocolMismatch);
            return true;
        }
        peer->accepted = true;
        out->type = NetEventType::Connected;
        out->peer = id;
        out->address = peer->address;
        log_debug("enet: connected to %s", peer->address.to_string().c_str());
        return true;
    }
    const usize size = packet->dataLength;
    const bool unreliable = channel == kChannelUnreliable;
    if (size == 0 || (unreliable && size > kNetMaxUnreliableSize) || size > kNetMaxMessageSize) {
        ++dropped_;
        enet_packet_destroy(packet);
        return false;
    }
    peer->stats.bytes_in += size;
    peer->stats.packets_in += 1;
    current_packet_ = packet;  // destroyed at the next poll()
    out->type = NetEventType::Received;
    out->peer = id;
    out->channel = unreliable ? NetChannel::Unreliable : NetChannel::Reliable;
    out->address = peer->address;
    out->data = packet->data;
    out->size = static_cast<u32>(size);
    return true;
}

bool EnetTransport::on_disconnect(ENetPeer* enet_peer, u32 data, NetEvent* out) {
    const PeerId id = peer_id_of(enet_peer);
    if (id == kInvalidPeerId) return false;  // refused or closed locally: nobody to tell
    set_peer_id(enet_peer, kInvalidPeerId);
    Peer* peer = peers_.find(id);
    if (!peer || peer->enet != enet_peer) return false;
    out->type = NetEventType::Disconnected;
    out->peer = id;
    out->reason = decode_reason(data);
    out->address = peer->address;
    log_debug("enet: %s disconnected (%s)", peer->address.to_string().c_str(), net_disconnect_reason_name(out->reason));
    if (id == server_peer_) server_peer_ = kInvalidPeerId;
    peers_.remove(id);
    return true;
}

// ---------------------------------------------------------------------------
// Introspection
// ---------------------------------------------------------------------------

bool EnetTransport::peer_stats(PeerId peer_id, NetPeerStats* out) const {
    const Peer* peer = peers_.find(peer_id);
    if (!peer) return false;
    if (out) {
        *out = peer->stats;
        if (peer->enet) {
            out->rtt_ms = static_cast<f32>(peer->enet->roundTripTime);
            out->rtt_variance_ms = static_cast<f32>(peer->enet->roundTripTimeVariance);
            out->packet_loss =
                static_cast<f32>(peer->enet->packetLoss) / static_cast<f32>(ENET_PEER_PACKET_LOSS_SCALE);
            out->mtu = peer->enet->mtu;
        }
    }
    return true;
}

bool EnetTransport::peer_address(PeerId peer_id, NetAddress* out) const {
    const Peer* peer = peers_.find(peer_id);
    if (!peer) return false;
    if (out) *out = peer->address;
    return true;
}

u32 EnetTransport::peers(PeerId* out, u32 capacity) const {
    u32 n = 0;
    peers_.for_each([&](PeerId id, const Peer& peer) {
        if (!peer.accepted) return;
        if (out && n < capacity) out[n] = id;
        ++n;
    });
    return n;
}

NetAddress EnetTransport::local_address() const {
    if (!host_ || !listening_) return NetAddress{};
    return from_enet(host_->address);
}

void EnetTransport::describe(char* out, usize cap) const {
    if (!host_) {
        str_copy(out, cap, "enet idle");
        return;
    }
    const NetAddress local = local_address();
    str_format(out, cap, "enet %s %s, %u/%u peers, mtu %u, protocol %08x, timeout %u ms, dropped %llu",
               listening_ ? "server" : "client", listening_ ? local.to_string().c_str() : "-", peers(nullptr, 0),
               peers_.capacity(), config_.mtu, config_.protocol_id, config_.timeout_ms,
               static_cast<unsigned long long>(dropped_));
}

Result<NetAddress> EnetTransport::resolve(std::string_view text, u16 default_port) {
    NetAddress parsed;
    if (NetAddress::parse(text, &parsed, default_port)) return parsed;

    text = trim(text);
    std::string_view host = text;
    u16 port = default_port;
    const usize colon = text.rfind(':');
    if (colon != std::string_view::npos) {
        host = text.substr(0, colon);
        u32 value = 0;
        if (!parse_u32(text.substr(colon + 1), &value) || value > 65535u) {
            return make_error(ErrorCode::InvalidArgument, "bad port in '%.*s'", static_cast<int>(text.size()),
                              text.data());
        }
        port = static_cast<u16>(value);
    }
    char name[256];
    if (host.empty() || host.size() >= sizeof(name)) {
        return make_error(ErrorCode::InvalidArgument, "bad host name '%.*s'", static_cast<int>(host.size()),
                          host.data());
    }
    str_copy(name, sizeof(name), host);
    if (!library_acquire()) return make_error(ErrorCode::Network, "enet: initialisation failed");
    ENetAddress address;
    address.host = 0;
    address.port = port;
    const int result = enet_address_set_host(&address, name);
    library_release();
    if (result != 0) return make_error(ErrorCode::NotFound, "cannot resolve host '%s'", name);
    return from_enet(address);
}

}  // namespace grim

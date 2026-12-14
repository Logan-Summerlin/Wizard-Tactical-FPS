// LoopbackTransport: in-process message queues between endpoints of a hub.
#include "engine/net/loopback_transport.h"

#include <cstring>
#include <utility>

#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {

// Soft limit: unreliable messages are dropped once a queue holds this much
// (a receiver that stopped polling behaves like a full socket buffer).
constexpr usize kUnreliableQueueLimit = 4 * kMiB;
// Hard limit: reliable sends fail beyond this.
constexpr usize kReliableQueueLimit = 64 * kMiB;
// Initial queue reservation (grows to the high-water mark, then stays).
constexpr usize kInitialQueueBytes = 16 * kKiB;

constexpr usize align8(usize v) { return (v + 7u) & ~static_cast<usize>(7u); }

}  // namespace

// ---------------------------------------------------------------------------
// LoopbackHub
// ---------------------------------------------------------------------------

LoopbackHub::~LoopbackHub() {
    // Endpoints outliving the hub become inert instead of dangling.
    LoopbackTransport* e = first_;
    while (e) {
        LoopbackTransport* next = e->hub_next_;
        e->hub_ = nullptr;
        e->hub_next_ = nullptr;
        e = next;
    }
    first_ = nullptr;
    server_ = nullptr;
}

u32 LoopbackHub::endpoint_count() const {
    u32 n = 0;
    for (const LoopbackTransport* e = first_; e; e = e->hub_next_) ++n;
    return n;
}

void LoopbackHub::attach(LoopbackTransport* endpoint) {
    endpoint->endpoint_id_ = next_endpoint_id_++;
    if (next_endpoint_id_ == 0) next_endpoint_id_ = 1;
    endpoint->hub_next_ = first_;
    first_ = endpoint;
}

void LoopbackHub::detach(LoopbackTransport* endpoint) {
    LoopbackTransport** link = &first_;
    while (*link) {
        if (*link == endpoint) {
            *link = endpoint->hub_next_;
            break;
        }
        link = &(*link)->hub_next_;
    }
    endpoint->hub_next_ = nullptr;
    if (server_ == endpoint) server_ = nullptr;
}

LoopbackTransport* LoopbackHub::find(u32 endpoint_id) const {
    for (LoopbackTransport* e = first_; e; e = e->hub_next_) {
        if (e->endpoint_id_ == endpoint_id) return e;
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// LoopbackTransport
// ---------------------------------------------------------------------------

LoopbackTransport::LoopbackTransport(LoopbackHub& hub)
    : hub_(&hub), inbox_(MemTag::Network), reading_(MemTag::Network) {
    hub.attach(this);
}

LoopbackTransport::~LoopbackTransport() {
    shutdown();
    detach_from_hub();
}

void LoopbackTransport::detach_from_hub() {
    if (hub_) hub_->detach(this);
    hub_ = nullptr;
}

Status LoopbackTransport::listen(u16 port, u32 max_peers) {
    GRIM_UNUSED(port);  // the loopback hub has exactly one server, no ports
    if (!hub_) return make_error(ErrorCode::Network, "loopback: the hub was destroyed");
    if (listening_) return make_error(ErrorCode::InvalidArgument, "loopback: already listening");
    if (server_peer_ != kInvalidPeerId) {
        return make_error(ErrorCode::InvalidArgument, "loopback: a client endpoint cannot listen");
    }
    if (max_peers < 1 || max_peers > kNetMaxPeers) {
        return make_error(ErrorCode::InvalidArgument, "loopback: max_peers %u out of range 1..%u", max_peers,
                          kNetMaxPeers);
    }
    if (hub_->server_ && hub_->server_ != this) {
        return make_error(ErrorCode::Network, "loopback: another endpoint is already the hub's server");
    }
    peers_.init(max_peers);
    inbox_.reserve(kInitialQueueBytes);
    reading_.reserve(kInitialQueueBytes);
    hub_->server_ = this;
    listening_ = true;
    log_debug("loopback: endpoint %u listening (%u peers)", endpoint_id_, max_peers);
    return {};
}

Status LoopbackTransport::connect(const NetAddress& address, PeerId* out_peer) {
    if (!hub_) return make_error(ErrorCode::Network, "loopback: the hub was destroyed");
    if (listening_) return make_error(ErrorCode::InvalidArgument, "loopback: a listening endpoint cannot connect");
    if (server_peer_ != kInvalidPeerId) {
        return make_error(ErrorCode::InvalidArgument, "loopback: already connected; disconnect first");
    }
    if (!address.is_loopback()) {
        const FixedString<32> text = address.to_string();
        return make_error(ErrorCode::InvalidArgument, "loopback: cannot connect to '%s' (use 'loopback')",
                          text.c_str());
    }
    LoopbackTransport* server = hub_->server_;
    if (!server) return make_error(ErrorCode::Network, "loopback: no server is listening");

    if (peers_.capacity() == 0) peers_.init(1);
    inbox_.reserve(kInitialQueueBytes);
    reading_.reserve(kInitialQueueBytes);

    Peer* peer = nullptr;
    const PeerId id = peers_.add(&peer);
    if (id == kInvalidPeerId) return make_error(ErrorCode::LimitExceeded, "loopback: no free peer slot");
    peer->remote_endpoint = server->endpoint_id_;
    peer->address = NetAddress::loopback(static_cast<u16>(server->endpoint_id_));
    server_peer_ = id;
    if (!post(server->endpoint_id_, MsgKind::Connect, NetChannel::Reliable, kInvalidPeerId, id, 0, nullptr, 0)) {
        peers_.remove(id);
        server_peer_ = kInvalidPeerId;
        return make_error(ErrorCode::Network, "loopback: the server queue is full");
    }
    if (out_peer) *out_peer = id;
    return {};
}

bool LoopbackTransport::send(PeerId peer_id, NetChannel channel, const void* data, u32 size) {
    if (data == nullptr || size == 0) {
        log_error("loopback: refusing to send an empty message");
        return false;
    }
    if (channel == NetChannel::Unreliable && size > kNetMaxUnreliableSize) {
        log_error("loopback: unreliable message of %u bytes exceeds the %u-byte datagram limit", size,
                  kNetMaxUnreliableSize);
        return false;
    }
    if (size > kNetMaxMessageSize) {
        log_error("loopback: message of %u bytes exceeds the %u-byte limit", size, kNetMaxMessageSize);
        return false;
    }
    Peer* peer = peers_.find(peer_id);
    if (!peer || !peer->connected) return false;
    const bool delivered = post(peer->remote_endpoint, MsgKind::Data, channel, peer->remote_peer, peer_id, 0, data, size);
    if (!delivered && channel == NetChannel::Reliable) return false;
    // A dropped unreliable message still counts as sent (as on a real link).
    peer->stats.bytes_out += size;
    peer->stats.packets_out += 1;
    return true;
}

void LoopbackTransport::disconnect(PeerId peer_id, u32 reason) {
    Peer* peer = peers_.find(peer_id);
    if (!peer) return;
    if (peer->connected) {
        post(peer->remote_endpoint, MsgKind::Disconnect, NetChannel::Reliable, peer->remote_peer, peer_id, reason,
             nullptr, 0);
    }
    // A connection still waiting for its Accept is answered with a Disconnect
    // when the Accept arrives (see handle()).
    peers_.remove(peer_id);
    if (peer_id == server_peer_) server_peer_ = kInvalidPeerId;
}

void LoopbackTransport::answer_pending(const Array<u8>& queue, usize from) {
    // Connection requests (server) and acceptances (client) that were queued
    // but never processed still need an answer, or the other side would wait
    // for a timeout that loopback does not have.
    usize pos = from;
    while (pos + sizeof(MsgHeader) <= queue.size()) {
        MsgHeader header;
        std::memcpy(&header, queue.data() + pos, sizeof(MsgHeader));
        pos += align8(sizeof(MsgHeader) + header.size);
        if (header.kind == static_cast<u8>(MsgKind::Connect)) {
            post(header.from_endpoint, MsgKind::Reject, NetChannel::Reliable, header.from_peer, kInvalidPeerId,
                 kNetDisconnectShutdown, nullptr, 0);
        } else if (header.kind == static_cast<u8>(MsgKind::Accept)) {
            post(header.from_endpoint, MsgKind::Disconnect, NetChannel::Reliable, header.from_peer, header.to_peer,
                 kNetDisconnectShutdown, nullptr, 0);
        }
    }
}

void LoopbackTransport::shutdown() {
    answer_pending(reading_, read_pos_);
    answer_pending(inbox_, 0);
    peers_.for_each([this](PeerId id, Peer& peer) {
        if (peer.connected) {
            post(peer.remote_endpoint, MsgKind::Disconnect, NetChannel::Reliable, peer.remote_peer, id,
                 kNetDisconnectShutdown, nullptr, 0);
        }
    });
    if (peers_.capacity() > 0) peers_.clear();
    if (hub_ && hub_->server_ == this) hub_->server_ = nullptr;
    listening_ = false;
    server_peer_ = kInvalidPeerId;
    inbox_.reset();
    reading_.reset();
    read_pos_ = 0;
}

bool LoopbackTransport::post(u32 to_endpoint, MsgKind kind, NetChannel channel, PeerId to_peer, PeerId from_peer,
                             u32 reason, const void* data, u32 size) {
    if (!hub_) return false;
    LoopbackTransport* target = hub_->find(to_endpoint);
    if (!target) return false;
    MsgHeader header{};
    header.kind = static_cast<u8>(kind);
    header.channel = static_cast<u8>(channel);
    header.from_endpoint = endpoint_id_;
    header.to_peer = to_peer;
    header.from_peer = from_peer;
    header.reason = reason;
    header.size = size;
    return target->enqueue(header, data);
}

bool LoopbackTransport::enqueue(const MsgHeader& header, const void* data) {
    const usize record = align8(sizeof(MsgHeader) + header.size);
    const usize queued = inbox_.size();
    const bool droppable = header.kind == static_cast<u8>(MsgKind::Data) &&
                           header.channel == static_cast<u8>(NetChannel::Unreliable);
    if (droppable && queued + record > kUnreliableQueueLimit) {
        ++dropped_;
        return false;
    }
    if (queued + record > kReliableQueueLimit) {
        ++dropped_;
        log_error("loopback: endpoint %u queue is full (%zu bytes); is it polled?", endpoint_id_, queued);
        return false;
    }
    inbox_.resize_uninitialized(queued + record);
    u8* dst = inbox_.data() + queued;
    std::memcpy(dst, &header, sizeof(MsgHeader));
    if (header.size) std::memcpy(dst + sizeof(MsgHeader), data, header.size);
    const usize used = sizeof(MsgHeader) + header.size;
    if (record > used) std::memset(dst + used, 0, record - used);
    return true;
}

bool LoopbackTransport::poll(NetEvent* out) {
    if (out == nullptr) return false;
    for (;;) {
        if (read_pos_ >= reading_.size()) {
            // The previous batch is consumed (its data stayed valid until this
            // call); take everything that arrived since.
            reading_.clear();
            read_pos_ = 0;
            if (inbox_.empty()) return false;
            std::swap(reading_, inbox_);
        }
        MsgHeader header;
        std::memcpy(&header, reading_.data() + read_pos_, sizeof(MsgHeader));
        const u8* payload = reading_.data() + read_pos_ + sizeof(MsgHeader);
        read_pos_ += align8(sizeof(MsgHeader) + header.size);
        *out = NetEvent{};
        if (handle(header, payload, out)) return true;
    }
}

bool LoopbackTransport::handle(const MsgHeader& header, const u8* payload, NetEvent* out) {
    const MsgKind kind = static_cast<MsgKind>(header.kind);
    switch (kind) {
        case MsgKind::Connect: {
            if (!listening_) {
                post(header.from_endpoint, MsgKind::Reject, NetChannel::Reliable, header.from_peer, kInvalidPeerId,
                     kNetDisconnectUnreachable, nullptr, 0);
                return false;
            }
            Peer* peer = nullptr;
            const PeerId id = peers_.add(&peer);
            if (id == kInvalidPeerId) {
                post(header.from_endpoint, MsgKind::Reject, NetChannel::Reliable, header.from_peer, kInvalidPeerId,
                     kNetDisconnectServerFull, nullptr, 0);
                return false;
            }
            peer->remote_endpoint = header.from_endpoint;
            peer->remote_peer = header.from_peer;
            peer->connected = true;
            peer->address = NetAddress::loopback(static_cast<u16>(header.from_endpoint));
            if (!post(header.from_endpoint, MsgKind::Accept, NetChannel::Reliable, header.from_peer, id, 0, nullptr,
                      0)) {
                peers_.remove(id);  // the client vanished meanwhile
                return false;
            }
            out->type = NetEventType::Connected;
            out->peer = id;
            out->address = peer->address;
            return true;
        }
        case MsgKind::Accept: {
            Peer* peer = peers_.find(header.to_peer);
            if (!peer || peer->connected || peer->remote_endpoint != header.from_endpoint) {
                // We gave up on this connection before the server accepted it:
                // tell the server so it frees the slot.
                post(header.from_endpoint, MsgKind::Disconnect, NetChannel::Reliable, header.from_peer,
                     header.to_peer, kNetDisconnectClosed, nullptr, 0);
                return false;
            }
            peer->connected = true;
            peer->remote_peer = header.from_peer;
            out->type = NetEventType::Connected;
            out->peer = header.to_peer;
            out->address = peer->address;
            return true;
        }
        case MsgKind::Reject: {
            Peer* peer = peers_.find(header.to_peer);
            if (!peer || peer->connected || peer->remote_endpoint != header.from_endpoint) return false;
            out->type = NetEventType::Disconnected;
            out->peer = header.to_peer;
            out->reason = header.reason;
            out->address = peer->address;
            peers_.remove(header.to_peer);
            if (header.to_peer == server_peer_) server_peer_ = kInvalidPeerId;
            return true;
        }
        case MsgKind::Data: {
            Peer* peer = peers_.find(header.to_peer);
            if (!peer || !peer->connected || peer->remote_peer != header.from_peer ||
                peer->remote_endpoint != header.from_endpoint || header.channel >= kNetChannelCount) {
                return false;
            }
            peer->stats.bytes_in += header.size;
            peer->stats.packets_in += 1;
            out->type = NetEventType::Received;
            out->peer = header.to_peer;
            out->channel = static_cast<NetChannel>(header.channel);
            out->address = peer->address;
            out->data = payload;
            out->size = header.size;
            return true;
        }
        case MsgKind::Disconnect: {
            Peer* peer = peers_.find(header.to_peer);
            if (!peer || peer->remote_endpoint != header.from_endpoint) return false;
            if (peer->connected && peer->remote_peer != header.from_peer) return false;
            out->type = NetEventType::Disconnected;
            out->peer = header.to_peer;
            out->reason = header.reason;
            out->address = peer->address;
            peers_.remove(header.to_peer);
            if (header.to_peer == server_peer_) server_peer_ = kInvalidPeerId;
            return true;
        }
    }
    return false;
}

bool LoopbackTransport::peer_stats(PeerId peer_id, NetPeerStats* out) const {
    const Peer* peer = peers_.find(peer_id);
    if (!peer) return false;
    if (out) *out = peer->stats;
    return true;
}

bool LoopbackTransport::peer_address(PeerId peer_id, NetAddress* out) const {
    const Peer* peer = peers_.find(peer_id);
    if (!peer) return false;
    if (out) *out = peer->address;
    return true;
}

u32 LoopbackTransport::peers(PeerId* out, u32 capacity) const {
    u32 n = 0;
    peers_.for_each([&](PeerId id, const Peer& peer) {
        if (!peer.connected) return;
        if (out && n < capacity) out[n] = id;
        ++n;
    });
    return n;
}

NetAddress LoopbackTransport::local_address() const {
    if (!hub_ || !is_active()) return NetAddress{};
    return NetAddress::loopback(static_cast<u16>(endpoint_id_));
}

void LoopbackTransport::describe(char* out, usize cap) const {
    str_format(out, cap, "loopback endpoint %u%s, %u/%u peers, queued %zu bytes, dropped %llu", endpoint_id_,
               hub_ ? (listening_ ? " (server)" : (server_peer_ ? " (client)" : " (idle)")) : " (hub destroyed)",
               peers(nullptr, 0), peers_.capacity(), inbox_.size(), static_cast<unsigned long long>(dropped_));
}

}  // namespace grim

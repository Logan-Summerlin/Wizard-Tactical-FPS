// GnsTransport (gns_transport.h): peer slots filled from the library's
// connection-status callback, and the choice of the UDP transport.
#include "engine/net/gns_transport.h"
#include <steam/steamnetworkingsockets.h>
#include <mutex>
#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/core/time.h"
#include "engine/net/enet_transport.h"

namespace grim {
namespace {
// A poll on any endpoint can deliver callbacks for every other endpoint.
// Protect the registry and the peer slots across independent polling threads.
std::recursive_mutex dispatch_mutex;
Cvar transport_choice("net_transport", "gns", CVAR_NONE, "UDP transport: gns or enet (unencrypted LAN only)");
struct Peer {
    PeerId id = 0;
    NetAddress address;
    NetPeerStats stats;
    bool connected = false, announced = false, closed = false;
    u32 reason = 0;
    int64 newest = 0;
};
}  // namespace
Transport* create_udp_transport(NetAddress bind) {
    if (transport_choice.view() == "enet") {
        EnetTransportConfig config;
        config.bind_address = bind;
        return mem_new<EnetTransport>(MemTag::Network, config);
    }
    return mem_new<GnsTransport>(MemTag::Network, bind);
}

// RunCallbacks dispatches for all sockets on the calling thread. Route by
// handle, never by a user pointer that could outlive its owner.
struct GnsTransport::State {
    inline static State* first = nullptr;
    inline static f64 linger_until = 0;
    State* next = nullptr;
    NetAddress bind, local;
    HSteamListenSocket listener = 0;
    Peer* slots = nullptr;
    u32 capacity = 0, cursor = 0;
    SteamNetworkingMessage_t* message = nullptr;
    SteamNetworkingConfigValue_t options[3];
    Peer* find(PeerId id) const {
        for (u32 i = 0; i < capacity; ++i)
            if (slots[i].id == id) return slots + i;
        return nullptr;
    }
    static void changed(SteamNetConnectionStatusChangedCallback_t* ev) {
        auto& info = ev->m_info;
        auto id = ev->m_hConn;
        for (auto* s = first; s; s = s->next) {
            auto* p = s->find(id);
            if (!p && s->listener && s->listener == info.m_hListenSocket &&
                info.m_eState == k_ESteamNetworkingConnectionState_Connecting) {
                p = s->find(0);
                if (!p || SteamNetworkingSockets()->AcceptConnection(id) != k_EResultOK) {
                    SteamNetworkingSockets()->CloseConnection(id, 1004, "full", false);
                    return;
                }
                p->id = id;
                p->address = NetAddress::from_ipv4(info.m_addrRemote.GetIPv4(), info.m_addrRemote.m_port);
            }
            if (!p) continue;
            if (info.m_eState == k_ESteamNetworkingConnectionState_Connected) p->connected = true;
            if (info.m_eState == k_ESteamNetworkingConnectionState_ClosedByPeer ||
                info.m_eState == k_ESteamNetworkingConnectionState_ProblemDetectedLocally) {
                p->closed = true;
                p->reason = info.m_eEndReason >= 1000 && info.m_eEndReason < 2000
                                ? static_cast<u32>(info.m_eEndReason - 1000)
                                : static_cast<u32>(kNetDisconnectTimeout);
            }
            return;
        }
    }
    Status init(u32 count) {
        if (slots || count == 0 || count > kNetMaxPeers)
            return make_error(ErrorCode::InvalidArgument, "gns: invalid capacity or active");
        SteamNetworkingErrMsg err{};
        if (!first && !GameNetworkingSockets_Init(nullptr, err)) return make_error(ErrorCode::Network, "gns: %s", err);
        next = first;
        first = this;
        options[0].SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged, reinterpret_cast<void*>(&changed));
        options[1].SetInt32(k_ESteamNetworkingConfig_IP_AllowWithoutAuth, 1);
        options[2].SetInt32(k_ESteamNetworkingConfig_Unencrypted, 0);
        slots = static_cast<Peer*>(mem_alloc(sizeof(Peer) * count, alignof(Peer), MemTag::Network));
        capacity = count;
        for (u32 i = 0; i < count; ++i) new (slots + i) Peer{};
        return {};
    }
};
GnsTransport::GnsTransport(NetAddress bind) : s_(mem_new<State>(MemTag::Network)) { s_->bind = bind; }
GnsTransport::~GnsTransport() {
    shutdown();
    mem_delete(s_);
}
Status GnsTransport::listen(u16 port, u32 max_peers) {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    GRIM_TRY(s_->init(max_peers));
    SteamNetworkingIPAddr ip;
    // GNS requires an explicit port. For listen(0) try dynamic ports,
    // letting the OS arbitrate concurrent binds.
    const u32 start = static_cast<u32>(time_nanoseconds());
    for (u32 i = 0; i < (port ? 1u : 64u) && !s_->listener; ++i) {
        ip.SetIPv4(s_->bind.ipv4, port ? port : static_cast<u16>(49152 + (start + i) % 16384));
        s_->listener = SteamNetworkingSockets()->CreateListenSocketIP(ip, 3, s_->options);
    }
    if (!s_->listener) {
        shutdown();
        return make_error(ErrorCode::Network, "gns: cannot listen");
    }
    SteamNetworkingSockets()->GetListenSocketAddress(s_->listener, &ip);
    s_->local = NetAddress::from_ipv4(s_->bind.ipv4, ip.m_port);
    return {};
}
Status GnsTransport::connect(const NetAddress& addr, PeerId* out) {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    if (!addr.is_ipv4() || !addr.port || !addr.ipv4 || is_active())
        return make_error(ErrorCode::InvalidArgument, "gns: invalid connect");
    if (!s_->slots) {
        GRIM_TRY(s_->init(1));
    }
    SteamNetworkingIPAddr ip;
    ip.SetIPv4(addr.ipv4, addr.port);
    auto id = SteamNetworkingSockets()->ConnectByIPAddress(ip, 3, s_->options);
    if (!id) return make_error(ErrorCode::Network, "gns: cannot connect");
    s_->slots[0].id = id;
    s_->slots[0].address = addr;
    if (out) *out = id;
    return {};
}
bool GnsTransport::send(PeerId id, NetChannel channel, const void* data, u32 size) {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    auto* p = s_->find(id);
    if (static_cast<u32>(channel) >= kNetChannelCount || !id || !p || !p->connected || !data || !size ||
        size > kNetMaxMessageSize || (channel == NetChannel::Unreliable && size > kNetMaxUnreliableSize))
        return false;
    int flags =
        channel == NetChannel::Reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_UnreliableNoNagle;
    if (SteamNetworkingSockets()->SendMessageToConnection(id, data, size, flags, nullptr) != k_EResultOK) return false;
    p->stats.bytes_out += size;
    ++p->stats.packets_out;
    return true;
}
void GnsTransport::disconnect(PeerId id, u32 reason) {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    auto* p = s_->find(id);
    if (!id || !p) return;
    if (p->connected && !p->closed) {
        SteamNetworkingSockets()->FlushMessagesOnConnection(id);
        State::linger_until = time_seconds() + 0.1;
    }
    SteamNetworkingSockets()->CloseConnection(id, 1000 + static_cast<int>(reason % 1000), nullptr, true);
    *p = {};
}
bool GnsTransport::poll(NetEvent* out) {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    if (!s_->slots || !out) return false;
    if (s_->message) {
        s_->message->Release();
        s_->message = nullptr;
    }
    auto* api = SteamNetworkingSockets();
    api->RunCallbacks();
    for (u32 i = 0; i < s_->capacity; ++i) {
        Peer& p = s_->slots[s_->cursor++ % s_->capacity];
        if (!p.id) continue;
        *out = {};
        out->peer = p.id;
        out->address = p.address;
        if (p.connected && !p.announced) {
            p.announced = true;
            out->type = NetEventType::Connected;
            return true;
        }
        if (p.connected && api->ReceiveMessagesOnConnection(p.id, &s_->message, 1) == 1) {
            auto& m = *s_->message;
            const bool reliable = (m.m_nFlags & k_nSteamNetworkingSend_Reliable) != 0;
            if (m.m_cbSize <= 0 ||
                static_cast<u32>(m.m_cbSize) > (reliable ? kNetMaxMessageSize : kNetMaxUnreliableSize) ||
                (!reliable && m.m_nMessageNumber <= p.newest)) {
                m.Release();
                s_->message = nullptr;
                continue;
            }
            if (!reliable) p.newest = m.m_nMessageNumber;
            out->type = NetEventType::Received;
            out->channel = reliable ? NetChannel::Reliable : NetChannel::Unreliable;
            out->data = static_cast<const u8*>(m.m_pData);
            out->size = static_cast<u32>(m.m_cbSize);
            p.stats.bytes_in += out->size;
            ++p.stats.packets_in;
            return true;
        }
        if (p.closed) {
            out->type = NetEventType::Disconnected;
            out->reason = p.reason;
            disconnect(p.id, p.reason);
            return true;
        }
    }
    return false;
}
void GnsTransport::flush() {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    for (u32 i = 0; i < s_->capacity; ++i)
        if (s_->slots[i].connected) SteamNetworkingSockets()->FlushMessagesOnConnection(s_->slots[i].id);
}
void GnsTransport::shutdown() {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    if (!s_->slots) return;
    if (s_->message) s_->message->Release();
    for (u32 i = 0; i < s_->capacity; ++i)
        if (s_->slots[i].id) disconnect(s_->slots[i].id, kNetDisconnectShutdown);
    if (s_->listener) SteamNetworkingSockets()->CloseListenSocket(s_->listener);
    mem_free(s_->slots);
    auto** link = &State::first;
    while (*link != s_) link = &(*link)->next;
    *link = s_->next;
    if (!State::first) {
        // Killing the service thread immediately can discard the final disconnect.
        while (time_seconds() < State::linger_until) sleep_ms(1);
        GameNetworkingSockets_Kill();
    }
    auto bind = s_->bind;
    *s_ = State{};
    s_->bind = bind;
}
bool GnsTransport::peer_stats(PeerId id, NetPeerStats* out) const {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    auto* p = s_->find(id);
    if (!id || !p || !out) return false;
    *out = p->stats;
    SteamNetConnectionRealTimeStatus_t status{};
    if (SteamNetworkingSockets()->GetConnectionRealTimeStatus(id, &status, 0, nullptr) == k_EResultOK) {
        if (status.m_nPing >= 0) out->rtt_ms = static_cast<f32>(status.m_nPing);
        if (status.m_flConnectionQualityLocal >= 0) out->packet_loss = 1 - status.m_flConnectionQualityLocal;
    }
    return true;
}
bool GnsTransport::peer_address(PeerId id, NetAddress* out) const {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    auto* p = s_->find(id);
    if (!id || !p) return false;
    if (out) *out = p->address;
    return true;
}
u32 GnsTransport::peers(PeerId* out, u32 cap) const {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);

    u32 count = 0;
    for (u32 i = 0; i < s_->capacity; ++i)
        if (s_->slots[i].connected) {
            if (out && count < cap) out[count] = s_->slots[i].id;
            ++count;
        }
    return count;
}
bool GnsTransport::is_server() const {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);
    return s_->listener != 0;
}
bool GnsTransport::is_active() const {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);
    return is_server() || (s_->slots && s_->slots[0].id);
}
NetAddress GnsTransport::local_address() const {
    std::lock_guard<std::recursive_mutex> lock(dispatch_mutex);
    return s_->local;
}
}  // namespace grim

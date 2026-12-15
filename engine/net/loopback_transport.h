// LoopbackTransport: in-process transport through a LoopbackHub (no sockets).
//
// Used by the listen server (the local client talks to the in-process
// server), offline practice with bots, Spike C's single-process mode and
// deterministic tests (PROJECT_PLAN 5.3, ADR-0008).
//
//   LoopbackHub hub;                         // outlives its endpoints
//   LoopbackTransport server(hub);
//   server.listen(0, 16);                    // the hub's one server endpoint
//   LoopbackTransport client(hub);           // any number of client endpoints
//   PeerId to_server;
//   client.connect(NetAddress::loopback(), &to_server);
//
// Behaviour
//   * Zero latency: a message sent now is returned by the receiver's next
//     poll(). Delivery is FIFO per endpoint, so order is preserved on both
//     channels (and across them). Add latency, loss and jitter by wrapping an
//     endpoint in FakeNetConditions.
//   * Nothing is lost while the receiver keeps polling. If a receiver stops
//     polling, unreliable messages are dropped once its queue holds more than
//     4 MiB (like a full socket buffer) and reliable sends fail (logged) above
//     64 MiB.
//   * Connected/Disconnected events and their reasons follow the Transport
//     contract; a client whose server endpoint shuts down or is destroyed
//     receives Disconnected(kNetDisconnectShutdown).
//   * Remote addresses are NetAddress::loopback(<endpoint number>).
//
// Threading: the hub and all its endpoints must be used from one thread.
#pragma once

#include "engine/core/array.h"
#include "engine/net/peer_table.h"
#include "engine/net/transport.h"

namespace grim {

class LoopbackTransport;

class LoopbackHub {
public:
    LoopbackHub() = default;
    // Endpoints still attached become inert (every call fails) instead of
    // dangling; destroy endpoints first.
    ~LoopbackHub();
    LoopbackHub(const LoopbackHub&) = delete;
    LoopbackHub& operator=(const LoopbackHub&) = delete;

    u32 endpoint_count() const;
    // The listening endpoint, or nullptr.
    LoopbackTransport* server() const { return server_; }

private:
    friend class LoopbackTransport;

    void attach(LoopbackTransport* endpoint);
    void detach(LoopbackTransport* endpoint);
    LoopbackTransport* find(u32 endpoint_id) const;

    LoopbackTransport* first_ = nullptr;
    LoopbackTransport* server_ = nullptr;
    u32 next_endpoint_id_ = 1;
};

class LoopbackTransport final : public Transport {
public:
    explicit LoopbackTransport(LoopbackHub& hub);
    ~LoopbackTransport() override;
    LoopbackTransport(const LoopbackTransport&) = delete;
    LoopbackTransport& operator=(const LoopbackTransport&) = delete;

    const char* name() const override { return "loopback"; }
    Status listen(u16 port, u32 max_peers) override;
    Status connect(const NetAddress& address, PeerId* out_peer = nullptr) override;
    bool send(PeerId peer, NetChannel channel, const void* data, u32 size) override;
    void disconnect(PeerId peer, u32 reason) override;
    bool poll(NetEvent* out) override;
    void flush() override {}
    void shutdown() override;

    bool peer_stats(PeerId peer, NetPeerStats* out) const override;
    bool peer_address(PeerId peer, NetAddress* out) const override;
    u32 peers(PeerId* out, u32 capacity) const override;
    bool is_server() const override { return listening_; }
    bool is_active() const override { return listening_ || server_peer_ != kInvalidPeerId; }
    NetAddress local_address() const override;
    void describe(char* out, usize cap) const override;

    // Number of this endpoint within its hub (1, 2, ...).
    u32 endpoint_id() const { return endpoint_id_; }
    // Messages dropped because this endpoint's queue was full.
    u64 dropped_messages() const { return dropped_; }

private:
    friend class LoopbackHub;

    enum class MsgKind : u8 { Connect, Accept, Reject, Data, Disconnect };

    // Queue record header; the payload follows, padded to 8 bytes.
    struct MsgHeader {
        u8 kind;
        u8 channel;
        u16 reserved;
        u32 from_endpoint;
        PeerId to_peer;    // receiver-side id (0 for Connect)
        PeerId from_peer;  // sender-side id
        u32 reason;
        u32 size;
    };

    struct Peer {
        u32 remote_endpoint = 0;
        PeerId remote_peer = kInvalidPeerId;  // known once connected
        bool connected = false;
        NetAddress address;
        NetPeerStats stats;
    };

    // Appends a record to the queue of endpoint `to_endpoint`. Returns false
    // when the endpoint is gone or the record was dropped.
    bool post(u32 to_endpoint, MsgKind kind, NetChannel channel, PeerId to_peer, PeerId from_peer, u32 reason,
              const void* data, u32 size);
    bool enqueue(const MsgHeader& header, const void* data);
    bool handle(const MsgHeader& header, const u8* payload, NetEvent* out);
    void answer_pending(const Array<u8>& queue, usize from);
    void detach_from_hub();

    LoopbackHub* hub_ = nullptr;
    LoopbackTransport* hub_next_ = nullptr;
    u32 endpoint_id_ = 0;

    net_detail::PeerTable<Peer> peers_;
    Array<u8> inbox_;    // records written by other endpoints
    Array<u8> reading_;  // records being returned by poll()
    usize read_pos_ = 0;
    bool listening_ = false;
    PeerId server_peer_ = kInvalidPeerId;  // client side
    u64 dropped_ = 0;
};

}  // namespace grim

// FakeNetConditions: a Transport decorator that makes any transport behave
// like a bad network (PROJECT_PLAN 8.11, ADR-0008).
//
//   EnetTransport udp;
//   FakeNetConditions net(udp);              // driven by the net_fake* cvars
//   net.connect(address, &server);           // use `net` exactly like `udp`
//
// Conditions (per message, applied when it is sent, and also when it is
// received if `incoming` is set):
//   * delay: lag_ms +/- jitter_ms (uniform), never negative;
//   * unreliable messages are dropped with probability loss_pct and
//     duplicated with probability duplicate_pct (the copy gets its own delay);
//     jitter may reorder them; the connection layer above drops stale ones;
//   * reliable messages are never dropped or reordered: each emulated loss
//     (probability loss_pct, at most 8 in a row) adds one retransmission delay
//     (reliable_retransmit_ms, or 2 x lag + jitter with a 20 ms floor), and a
//     reliable message is never released before an earlier one to the same
//     peer (head-of-line blocking, like a real retransmission).
//
// Disconnects are ordered after the messages still queued for that peer, and
// events of a peer the application disconnected are suppressed, so the
// Transport contract holds unchanged.
//
// Cvars (each process has its own; client and server can both set them):
//   net_fakelag      one-way delay added to outgoing packets (ms); "net_fakelag 50"
//                    on both ends of a connection adds 100 ms to the round trip
//   net_fakeloss     loss percentage (0..100)
//   net_fakejitter   +/- delay variation (ms)
//   net_fakedup      duplication percentage for unreliable messages
//   net_fakeincoming 1 = also condition received messages
// A decorator follows the cvars until set_settings() switches it to explicit
// settings (tests).
//
// Determinism: all randomness comes from a grim::Rng seeded at construction;
// with a ManualNetClock the drop/delay/reorder pattern is identical on every
// run and platform.
//
// Transport-level statistics (peer_stats) are the inner transport's: they
// describe the real link. NetConnection statistics include the fake
// conditions.
#pragma once

#include "engine/core/array.h"
#include "engine/core/hash_map.h"
#include "engine/core/rng.h"
#include "engine/net/transport.h"

namespace grim {

struct FakeNetSettings {
    f32 lag_ms = 0.0f;
    f32 jitter_ms = 0.0f;
    f32 loss_pct = 0.0f;
    f32 duplicate_pct = 0.0f;
    f32 reliable_retransmit_ms = 0.0f;  // 0 = automatic (2 x lag + jitter, >= 20 ms)
    bool incoming = false;              // also condition received messages

    bool active() const { return lag_ms > 0.0f || jitter_ms > 0.0f || loss_pct > 0.0f || duplicate_pct > 0.0f; }
};

struct FakeNetCounters {
    u64 sent = 0;                  // messages handed to send() by the application
    u64 delayed = 0;               // messages that went through a delay queue (both directions)
    u64 dropped = 0;               // unreliable messages dropped (both directions)
    u64 duplicated = 0;            // unreliable duplicates created
    u64 reliable_retransmits = 0;  // emulated reliable losses (each one adds a retransmit delay)
};

class FakeNetConditions final : public Transport {
public:
    static constexpr u64 kDefaultSeed = 0x5EED0F1A6ull;
    static constexpr u32 kMaxReliableRetransmits = 8;

    // `inner` must outlive this object. `clock` nullptr = real time.
    explicit FakeNetConditions(Transport& inner, u64 seed = kDefaultSeed, const NetClock* clock = nullptr);
    ~FakeNetConditions() override;
    FakeNetConditions(const FakeNetConditions&) = delete;
    FakeNetConditions& operator=(const FakeNetConditions&) = delete;

    // Switches to explicit settings (the cvars are ignored from now on).
    void set_settings(const FakeNetSettings& settings);
    // Follows net_fakelag / net_fakeloss / net_fakejitter / net_fakedup /
    // net_fakeincoming again (the default).
    void use_cvars();
    bool uses_cvars() const { return use_cvars_; }
    const FakeNetSettings& settings() const { return settings_; }
    void reseed(u64 seed) { rng_ = Rng(seed, 0x6E6574ull); }
    const FakeNetCounters& counters() const { return counters_; }
    u32 queued_outgoing() const { return static_cast<u32>(out_.size()); }
    u32 queued_incoming() const { return static_cast<u32>(in_.size()); }
    Transport& inner() const { return inner_; }

    // Transport
    const char* name() const override { return "fake"; }
    bool encrypted() const override { return inner_.encrypted(); }
    Status listen(u16 port, u32 max_peers) override;
    Status connect(const NetAddress& address, PeerId* out_peer = nullptr) override;
    bool send(PeerId peer, NetChannel channel, const void* data, u32 size) override;
    void disconnect(PeerId peer, u32 reason) override;
    bool poll(NetEvent* out) override;
    void flush() override;
    void shutdown() override;
    bool peer_stats(PeerId peer, NetPeerStats* out) const override { return inner_.peer_stats(peer, out); }
    bool peer_address(PeerId peer, NetAddress* out) const override { return inner_.peer_address(peer, out); }
    u32 peers(PeerId* out, u32 capacity) const override { return inner_.peers(out, capacity); }
    bool is_server() const override { return inner_.is_server(); }
    bool is_active() const override { return inner_.is_active(); }
    NetAddress local_address() const override { return inner_.local_address(); }
    void describe(char* out, usize cap) const override;

private:
    static constexpr u32 kNoBuffer = 0xFFFFFFFFu;

    struct Item {
        f64 release = 0.0;
        u64 order = 0;  // FIFO among equal release times
        PeerId peer = kInvalidPeerId;
        u32 reason = 0;
        u32 buffer = kNoBuffer;
        u32 size = 0;
        NetAddress address;
        NetEventType type = NetEventType::None;  // outgoing: Received = data, Disconnected = disconnect action
        NetChannel channel = NetChannel::Unreliable;
    };

    struct PeerState {
        f64 last_reliable_out = 0.0;  // release time of the newest queued outgoing reliable message
        f64 last_out = 0.0;           // newest outgoing release time (any kind)
        f64 last_reliable_in = 0.0;
        f64 last_in = 0.0;
        bool closing = false;  // the application disconnected it; a delayed disconnect is queued
    };

    void refresh_settings();
    f64 now() const { return clock_->now(); }
    bool roll(f32 percent);
    f64 sample_delay();  // seconds
    f64 retransmit_delay() const;
    PeerState& state_for(PeerId peer);
    u32 alloc_buffer(const void* data, u32 size);
    void free_buffer(u32 index);
    void push(Array<Item>& heap, const Item& item);
    Item pop(Array<Item>& heap);
    void pump_outgoing(f64 now);
    void enqueue_outgoing(f64 release, PeerId peer, NetChannel channel, const void* data, u32 size);
    void enqueue_incoming(const NetEvent& event, f64 now);
    bool deliver_due(f64 now, NetEvent* out);
    void purge_incoming(PeerId peer);
    void clear_queues();

    Transport& inner_;
    const NetClock* clock_;
    Rng rng_;
    FakeNetSettings settings_;
    bool use_cvars_ = true;
    FakeNetCounters counters_;

    Array<Item> out_;  // min-heaps on (release, order)
    Array<Item> in_;
    u64 next_order_ = 0;
    HashMap<PeerId, PeerState> peers_;
    Array<Array<u8>> buffers_;
    Array<u32> free_buffers_;
    u32 current_buffer_ = kNoBuffer;  // payload of the last event returned by poll()
};

}  // namespace grim

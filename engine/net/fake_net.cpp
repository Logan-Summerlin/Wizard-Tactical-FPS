// FakeNetConditions: delay queues, loss/duplication and reliable retransmit
// emulation in front of any transport.
#include "engine/net/fake_net.h"

#include <algorithm>
#include <cstring>

#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {

Cvar net_fakelag("net_fakelag", "0", CVAR_NONE,
                 "Fake one-way delay added to outgoing packets in ms (both ends at 50 = 100 ms round trip)", 0.0f,
                 2000.0f);
Cvar net_fakeloss("net_fakeloss", "0", CVAR_NONE,
                  "Fake loss in percent: unreliable packets are dropped, reliable ones delayed as if retransmitted",
                  0.0f, 100.0f);
Cvar net_fakejitter("net_fakejitter", "0", CVAR_NONE, "Fake random +/- variation of the delay in ms", 0.0f, 1000.0f);
Cvar net_fakedup("net_fakedup", "0", CVAR_NONE, "Fake duplication of unreliable packets in percent", 0.0f, 100.0f);
Cvar net_fakeincoming("net_fakeincoming", "0", CVAR_NONE,
                      "1 = net_fakelag/loss/jitter/dup also apply to received packets", 0.0f, 1.0f);

constexpr f64 kMinRetransmitSeconds = 0.020;

// Min-heap order on (release, order): "a after b".
struct Later {
    template <typename T>
    bool operator()(const T& a, const T& b) const {
        if (a.release != b.release) return a.release > b.release;
        return a.order > b.order;
    }
};

}  // namespace

FakeNetConditions::FakeNetConditions(Transport& inner, u64 seed, const NetClock* clock)
    : inner_(inner),
      clock_(clock ? clock : &net_real_clock()),
      out_(MemTag::Network),
      in_(MemTag::Network),
      peers_(MemTag::Network),
      buffers_(MemTag::Network),
      free_buffers_(MemTag::Network) {
    reseed(seed);
    out_.reserve(256);
    in_.reserve(256);
    peers_.reserve(64);
    refresh_settings();
}

FakeNetConditions::~FakeNetConditions() { clear_queues(); }

void FakeNetConditions::set_settings(const FakeNetSettings& settings) {
    settings_ = settings;
    use_cvars_ = false;
}

void FakeNetConditions::use_cvars() {
    use_cvars_ = true;
    refresh_settings();
}

void FakeNetConditions::refresh_settings() {
    if (!use_cvars_) return;
    settings_.lag_ms = net_fakelag.f();
    settings_.loss_pct = net_fakeloss.f();
    settings_.jitter_ms = net_fakejitter.f();
    settings_.duplicate_pct = net_fakedup.f();
    settings_.reliable_retransmit_ms = 0.0f;
    settings_.incoming = net_fakeincoming.b();
}

bool FakeNetConditions::roll(f32 percent) {
    if (!(percent > 0.0f)) return false;
    if (percent >= 100.0f) return true;
    return rng_.next_f32() * 100.0f < percent;
}

f64 FakeNetConditions::sample_delay() {
    f64 ms = settings_.lag_ms > 0.0f ? static_cast<f64>(settings_.lag_ms) : 0.0;
    if (settings_.jitter_ms > 0.0f) {
        ms += static_cast<f64>(rng_.range_f32(-settings_.jitter_ms, settings_.jitter_ms));
    }
    return ms > 0.0 ? ms * 0.001 : 0.0;
}

f64 FakeNetConditions::retransmit_delay() const {
    if (settings_.reliable_retransmit_ms > 0.0f) return static_cast<f64>(settings_.reliable_retransmit_ms) * 0.001;
    const f64 auto_seconds = (2.0 * static_cast<f64>(settings_.lag_ms) + static_cast<f64>(settings_.jitter_ms)) * 0.001;
    return auto_seconds > kMinRetransmitSeconds ? auto_seconds : kMinRetransmitSeconds;
}

FakeNetConditions::PeerState& FakeNetConditions::state_for(PeerId peer) { return peers_.get_or_insert(peer); }

// -- Payload buffers -----------------------------------------------------------

u32 FakeNetConditions::alloc_buffer(const void* data, u32 size) {
    u32 index;
    if (!free_buffers_.empty()) {
        index = free_buffers_.back();
        free_buffers_.pop_back();
    } else {
        index = static_cast<u32>(buffers_.size());
        buffers_.emplace_back(MemTag::Network);
    }
    Array<u8>& buffer = buffers_[index];
    buffer.resize_uninitialized(size);
    if (size) std::memcpy(buffer.data(), data, size);
    return index;
}

void FakeNetConditions::free_buffer(u32 index) {
    if (index == kNoBuffer) return;
    buffers_[index].clear();
    free_buffers_.push_back(index);
}

// -- Heaps ---------------------------------------------------------------------

void FakeNetConditions::push(Array<Item>& heap, const Item& item) {
    heap.push_back(item);
    std::push_heap(heap.begin(), heap.end(), Later{});
}

FakeNetConditions::Item FakeNetConditions::pop(Array<Item>& heap) {
    std::pop_heap(heap.begin(), heap.end(), Later{});
    Item item = heap.back();
    heap.pop_back();
    return item;
}

void FakeNetConditions::clear_queues() {
    for (const Item& item : out_) free_buffer(item.buffer);
    for (const Item& item : in_) free_buffer(item.buffer);
    out_.clear();
    in_.clear();
    free_buffer(current_buffer_);
    current_buffer_ = kNoBuffer;
}

// -- Outgoing ------------------------------------------------------------------

void FakeNetConditions::enqueue_outgoing(f64 release, PeerId peer, NetChannel channel, const void* data, u32 size) {
    Item item;
    item.release = release;
    item.order = next_order_++;
    item.peer = peer;
    item.type = NetEventType::Received;
    item.channel = channel;
    item.size = size;
    item.buffer = alloc_buffer(data, size);
    push(out_, item);
    PeerState& state = state_for(peer);
    if (release > state.last_out) state.last_out = release;
    ++counters_.delayed;
}

void FakeNetConditions::pump_outgoing(f64 now) {
    while (!out_.empty() && out_.front().release <= now) {
        const Item item = pop(out_);
        if (item.type == NetEventType::Disconnected) {
            inner_.disconnect(item.peer, item.reason);
            PeerState* state = peers_.find(item.peer);
            if (state && state->closing) peers_.remove(item.peer);
        } else {
            // The peer may be gone by now; the message is then simply lost.
            inner_.send(item.peer, item.channel, buffers_[item.buffer].data(), item.size);
        }
        free_buffer(item.buffer);
    }
}

bool FakeNetConditions::send(PeerId peer, NetChannel channel, const void* data, u32 size) {
    refresh_settings();
    if (data == nullptr || size == 0) {
        log_error("fake: refusing to send an empty message");
        return false;
    }
    if ((channel == NetChannel::Unreliable && size > kNetMaxUnreliableSize) || size > kNetMaxMessageSize) {
        log_error("fake: %s message of %u bytes exceeds the limit", net_channel_name(channel), size);
        return false;
    }
    const PeerState* existing = peers_.find(peer);
    if (existing && existing->closing) return false;
    if (!inner_.peer_address(peer, nullptr)) return false;  // unknown peer: fail now, not at release
    ++counters_.sent;
    if (!settings_.active() && out_.empty()) return inner_.send(peer, channel, data, size);

    const f64 t = now();
    if (channel == NetChannel::Unreliable) {
        if (roll(settings_.loss_pct)) {
            ++counters_.dropped;
            return true;  // lost on the "network": the sender cannot tell
        }
        enqueue_outgoing(t + sample_delay(), peer, channel, data, size);
        if (roll(settings_.duplicate_pct)) {
            ++counters_.duplicated;
            enqueue_outgoing(t + sample_delay(), peer, channel, data, size);
        }
        return true;
    }

    // Reliable: emulate each lost transmission as one retransmission delay,
    // and never overtake an earlier reliable message to the same peer.
    f64 delay = sample_delay();
    for (u32 i = 0; i < kMaxReliableRetransmits && roll(settings_.loss_pct); ++i) {
        delay += retransmit_delay();
        ++counters_.reliable_retransmits;
    }
    PeerState& state = state_for(peer);
    f64 release = t + delay;
    if (release < state.last_reliable_out) release = state.last_reliable_out;
    state.last_reliable_out = release;
    enqueue_outgoing(release, peer, channel, data, size);
    return true;
}

void FakeNetConditions::disconnect(PeerId peer, u32 reason) {
    PeerState* state = peers_.find(peer);
    if (state && state->closing) return;
    purge_incoming(peer);  // nothing more from this peer reaches the application
    const f64 t = now();
    pump_outgoing(t);
    state = peers_.find(peer);
    if (!state || state->last_out <= t) {
        inner_.disconnect(peer, reason);
        peers_.remove(peer);
        return;
    }
    // Messages to this peer are still "in flight": disconnect after them.
    state->closing = true;
    Item item;
    item.release = state->last_out;
    item.order = next_order_++;
    item.peer = peer;
    item.reason = reason;
    item.type = NetEventType::Disconnected;
    push(out_, item);
}

void FakeNetConditions::flush() {
    refresh_settings();
    pump_outgoing(now());
    inner_.flush();
}

// -- Incoming ------------------------------------------------------------------

void FakeNetConditions::enqueue_incoming(const NetEvent& event, f64 now) {
    PeerState& state = state_for(event.peer);
    const bool condition = settings_.incoming && settings_.active();
    Item item;
    item.order = next_order_++;
    item.peer = event.peer;
    item.reason = event.reason;
    item.address = event.address;
    item.type = event.type;
    item.channel = event.channel;
    item.release = now;

    if (event.type == NetEventType::Received) {
        if (event.channel == NetChannel::Unreliable) {
            if (condition && roll(settings_.loss_pct)) {
                ++counters_.dropped;
                return;
            }
            if (condition) item.release = now + sample_delay();
            if (condition && roll(settings_.duplicate_pct)) {
                ++counters_.duplicated;
                Item copy = item;
                copy.order = next_order_++;
                copy.release = now + sample_delay();
                copy.size = event.size;
                copy.buffer = alloc_buffer(event.data, event.size);
                push(in_, copy);
                if (copy.release > state.last_in) state.last_in = copy.release;
            }
        } else {
            f64 delay = condition ? sample_delay() : 0.0;
            for (u32 i = 0; condition && i < kMaxReliableRetransmits && roll(settings_.loss_pct); ++i) {
                delay += retransmit_delay();
                ++counters_.reliable_retransmits;
            }
            item.release = now + delay;
            if (item.release < state.last_reliable_in) item.release = state.last_reliable_in;
            state.last_reliable_in = item.release;
        }
        item.size = event.size;
        item.buffer = alloc_buffer(event.data, event.size);
        if (condition) ++counters_.delayed;
    } else if (event.type == NetEventType::Disconnected) {
        // After everything already queued for this peer.
        if (item.release < state.last_in) item.release = state.last_in;
    }
    if (item.release > state.last_in) state.last_in = item.release;
    push(in_, item);
}

bool FakeNetConditions::deliver_due(f64 now, NetEvent* out) {
    while (!in_.empty() && in_.front().release <= now) {
        const Item item = pop(in_);
        const PeerState* state = peers_.find(item.peer);
        if (state && state->closing) {
            free_buffer(item.buffer);
            continue;
        }
        *out = NetEvent{};
        out->type = item.type;
        out->peer = item.peer;
        out->channel = item.channel;
        out->reason = item.reason;
        out->address = item.address;
        if (item.buffer != kNoBuffer) {
            out->data = buffers_[item.buffer].data();
            out->size = item.size;
            current_buffer_ = item.buffer;  // released at the next poll()
        }
        if (item.type == NetEventType::Disconnected) peers_.remove(item.peer);
        return true;
    }
    return false;
}

void FakeNetConditions::purge_incoming(PeerId peer) {
    bool removed = false;
    for (usize i = 0; i < in_.size();) {
        if (in_[i].peer == peer) {
            free_buffer(in_[i].buffer);
            in_.erase_swap(i);
            removed = true;
        } else {
            ++i;
        }
    }
    if (removed) std::make_heap(in_.begin(), in_.end(), Later{});
}

bool FakeNetConditions::poll(NetEvent* out) {
    if (out == nullptr) return false;
    free_buffer(current_buffer_);
    current_buffer_ = kNoBuffer;
    refresh_settings();
    const f64 t = now();
    pump_outgoing(t);
    for (;;) {
        if (deliver_due(t, out)) return true;
        NetEvent event;
        if (!inner_.poll(&event)) return false;
        PeerState* state = peers_.find(event.peer);
        if (state && state->closing) continue;  // the application already disconnected it
        const bool condition = settings_.incoming && settings_.active();
        if (!condition && in_.empty()) {
            if (event.type == NetEventType::Connected) state_for(event.peer);
            if (event.type == NetEventType::Disconnected) peers_.remove(event.peer);
            *out = event;
            return true;
        }
        enqueue_incoming(event, t);
    }
}

// -- Lifetime --------------------------------------------------------------------

Status FakeNetConditions::listen(u16 port, u32 max_peers) {
    refresh_settings();
    return inner_.listen(port, max_peers);
}

Status FakeNetConditions::connect(const NetAddress& address, PeerId* out_peer) {
    refresh_settings();
    PeerId peer = kInvalidPeerId;
    GRIM_TRY(inner_.connect(address, &peer));
    peers_.remove(peer);
    state_for(peer);
    if (out_peer) *out_peer = peer;
    return {};
}

void FakeNetConditions::shutdown() {
    clear_queues();
    peers_.clear();
    inner_.shutdown();
}

void FakeNetConditions::describe(char* out, usize cap) const {
    str_format(out, cap,
               "fake(%s) lag %.0f ms jitter %.0f ms loss %.1f%% dup %.1f%%%s%s, queued out %u in %u, dropped %llu",
               inner_.name(), static_cast<f64>(settings_.lag_ms), static_cast<f64>(settings_.jitter_ms),
               static_cast<f64>(settings_.loss_pct), static_cast<f64>(settings_.duplicate_pct),
               settings_.incoming ? " +incoming" : "", use_cvars_ ? " (cvars)" : "", queued_outgoing(),
               queued_incoming(), static_cast<unsigned long long>(counters_.dropped));
}

}  // namespace grim

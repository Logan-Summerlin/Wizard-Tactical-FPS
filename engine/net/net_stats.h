// Per-connection network statistics (PROJECT_PLAN 8.11, net_graph).
//
// NetStats is the read-only snapshot a connection exposes; NetStatsTracker
// is the bookkeeping behind it, fed by NetConnection:
//
//   * RTT: smoothed with the RFC 6298 estimator (srtt += (r - srtt) / 8,
//     rttvar += (|r - srtt| - rttvar) / 4); `jitter_ms` is that mean deviation.
//     Samples come from acknowledged unreliable packets, corrected by the
//     peer's reported ack delay.
//   * Outgoing loss: of our last kLossHistory unreliable packets whose fate is
//     known (acknowledged, or fell out of the 33-packet ack window), the share
//     never acknowledged.
//   * Incoming loss: gaps in the peer's sequence numbers over the last second.
//   * Rates: bytes and packets per second in each direction over the last
//     complete second (10 buckets of 100 ms), counting connection-layer
//     payload bytes (headers included, transport/UDP overhead excluded).
//   * Choke: placeholder for the snapshot rate limiter (Phase 2): the share of
//     send opportunities the sender reported as skipped (note_choked) over the
//     last second.
//
// All time values come from the caller (seconds), so tests are deterministic.
#pragma once

#include "engine/core/types.h"

namespace grim {

struct NetStats {
    f32 rtt_ms = 0.0f;        // smoothed round-trip time (0 until the first sample)
    f32 jitter_ms = 0.0f;     // smoothed mean deviation of the RTT
    f32 rtt_last_ms = 0.0f;   // newest sample
    f32 loss_out_pct = 0.0f;  // our packets the peer never acknowledged
    f32 loss_in_pct = 0.0f;   // the peer's packets that never reached us (last second)
    f32 choke_pct = 0.0f;     // send opportunities skipped by rate limiting (last second)
    f32 bytes_in_per_sec = 0.0f;
    f32 bytes_out_per_sec = 0.0f;
    f32 packets_in_per_sec = 0.0f;
    f32 packets_out_per_sec = 0.0f;
    u64 total_bytes_in = 0;
    u64 total_bytes_out = 0;
    u64 total_packets_in = 0;
    u64 total_packets_out = 0;
    u32 rtt_samples = 0;
    u32 acked_packets = 0;    // unreliable packets acknowledged
    u32 lost_packets = 0;     // unreliable packets declared lost
    u32 stale_dropped = 0;    // out-of-order or duplicate unreliable packets dropped
    u32 malformed = 0;        // packets that failed to parse
};

class NetStatsTracker {
public:
    static constexpr u32 kBuckets = 10;           // per window
    static constexpr f64 kBucketSeconds = 0.1;    // window = 1 s
    static constexpr u32 kLossHistory = 256;      // resolved packets for loss_out_pct

    void reset(f64 now);

    // Traffic (bytes including the connection header).
    void on_send(u32 bytes, f64 now);
    void on_receive(u32 bytes, f64 now);
    // `missing` = sequence numbers skipped before this accepted packet.
    void on_sequence_gap(u32 missing, f64 now);
    void on_rtt_sample(f64 rtt_seconds);
    void on_packet_resolved(bool acked);
    void on_stale();
    void on_malformed();
    void on_choked(u32 count, f64 now);

    // Rotates the rate window and recomputes the derived values in stats().
    void update(f64 now);

    const NetStats& stats() const { return stats_; }

private:
    struct Bucket {
        u32 bytes_in = 0;
        u32 bytes_out = 0;
        u32 packets_in = 0;
        u32 packets_out = 0;
        u32 missing_in = 0;
        u32 choked = 0;
    };

    void advance(f64 now);
    Bucket& current() { return buckets_[current_]; }

    NetStats stats_;
    // kBuckets complete buckets plus the one being filled.
    Bucket buckets_[kBuckets + 1];
    u32 current_ = 0;
    f64 bucket_start_ = 0.0;
    bool have_rtt_ = false;
    f64 srtt_ = 0.0;
    f64 rttvar_ = 0.0;
    u64 loss_bits_[kLossHistory / 64] = {};
    u32 loss_pos_ = 0;
    u32 loss_count_ = 0;   // resolved entries in the history (<= kLossHistory)
    u32 loss_lost_ = 0;    // lost entries among them
};

}  // namespace grim

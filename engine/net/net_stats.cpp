// NetStatsTracker: RTT estimator, loss history and 1-second rate window.
#include "engine/net/net_stats.h"

#include <cmath>

namespace grim {

void NetStatsTracker::reset(f64 now) {
    stats_ = NetStats{};
    for (Bucket& b : buckets_) b = Bucket{};
    current_ = 0;
    bucket_start_ = now;
    have_rtt_ = false;
    srtt_ = 0.0;
    rttvar_ = 0.0;
    for (u64& w : loss_bits_) w = 0;
    loss_pos_ = 0;
    loss_count_ = 0;
    loss_lost_ = 0;
}

void NetStatsTracker::advance(f64 now) {
    if (!(now >= bucket_start_)) {
        // Time went backwards (clock reset): restart the window.
        bucket_start_ = now;
        return;
    }
    const f64 elapsed = now - bucket_start_;
    if (elapsed < kBucketSeconds) return;
    const f64 steps_f = std::floor(elapsed / kBucketSeconds);
    const u32 steps = steps_f > static_cast<f64>(kBuckets + 1) ? kBuckets + 1 : static_cast<u32>(steps_f);
    for (u32 i = 0; i < steps; ++i) {
        current_ = (current_ + 1u) % (kBuckets + 1u);
        buckets_[current_] = Bucket{};
    }
    // Keep the bucket grid aligned (also after long gaps).
    bucket_start_ += steps_f * kBucketSeconds;
}

void NetStatsTracker::on_send(u32 bytes, f64 now) {
    advance(now);
    current().bytes_out += bytes;
    current().packets_out += 1;
    stats_.total_bytes_out += bytes;
    stats_.total_packets_out += 1;
}

void NetStatsTracker::on_receive(u32 bytes, f64 now) {
    advance(now);
    current().bytes_in += bytes;
    current().packets_in += 1;
    stats_.total_bytes_in += bytes;
    stats_.total_packets_in += 1;
}

void NetStatsTracker::on_sequence_gap(u32 missing, f64 now) {
    advance(now);
    current().missing_in += missing;
}

void NetStatsTracker::on_rtt_sample(f64 rtt_seconds) {
    if (!(rtt_seconds >= 0.0)) rtt_seconds = 0.0;  // also rejects NaN
    if (!have_rtt_) {
        srtt_ = rtt_seconds;
        rttvar_ = rtt_seconds * 0.5;
        have_rtt_ = true;
    } else {
        const f64 deviation = std::fabs(rtt_seconds - srtt_);
        rttvar_ += (deviation - rttvar_) * 0.25;
        srtt_ += (rtt_seconds - srtt_) * 0.125;
    }
    stats_.rtt_last_ms = static_cast<f32>(rtt_seconds * 1000.0);
    stats_.rtt_ms = static_cast<f32>(srtt_ * 1000.0);
    stats_.jitter_ms = static_cast<f32>(rttvar_ * 1000.0);
    stats_.rtt_samples += 1;
}

void NetStatsTracker::on_packet_resolved(bool acked) {
    if (acked) {
        stats_.acked_packets += 1;
    } else {
        stats_.lost_packets += 1;
    }
    // Ring of the last kLossHistory outcomes (bit set = lost).
    const u32 word = loss_pos_ / 64u;
    const u64 mask = 1ull << (loss_pos_ % 64u);
    if (loss_count_ == kLossHistory) {
        if (loss_bits_[word] & mask) --loss_lost_;  // the outcome being overwritten
    } else {
        ++loss_count_;
    }
    if (acked) {
        loss_bits_[word] &= ~mask;
    } else {
        loss_bits_[word] |= mask;
        ++loss_lost_;
    }
    loss_pos_ = (loss_pos_ + 1u) % kLossHistory;
    stats_.loss_out_pct = loss_count_ ? 100.0f * static_cast<f32>(loss_lost_) / static_cast<f32>(loss_count_) : 0.0f;
}

void NetStatsTracker::on_stale() { stats_.stale_dropped += 1; }

void NetStatsTracker::on_malformed() { stats_.malformed += 1; }

void NetStatsTracker::on_choked(u32 count, f64 now) {
    advance(now);
    current().choked += count;
}

void NetStatsTracker::update(f64 now) {
    advance(now);
    // Sum the complete buckets (everything except the one being filled).
    u64 bytes_in = 0, bytes_out = 0, packets_in = 0, packets_out = 0, missing = 0, choked = 0;
    for (u32 i = 0; i < kBuckets + 1u; ++i) {
        if (i == current_) continue;
        const Bucket& b = buckets_[i];
        bytes_in += b.bytes_in;
        bytes_out += b.bytes_out;
        packets_in += b.packets_in;
        packets_out += b.packets_out;
        missing += b.missing_in;
        choked += b.choked;
    }
    const f64 window = static_cast<f64>(kBuckets) * kBucketSeconds;
    stats_.bytes_in_per_sec = static_cast<f32>(static_cast<f64>(bytes_in) / window);
    stats_.bytes_out_per_sec = static_cast<f32>(static_cast<f64>(bytes_out) / window);
    stats_.packets_in_per_sec = static_cast<f32>(static_cast<f64>(packets_in) / window);
    stats_.packets_out_per_sec = static_cast<f32>(static_cast<f64>(packets_out) / window);
    const u64 expected_in = packets_in + missing;
    stats_.loss_in_pct = expected_in ? static_cast<f32>(100.0 * static_cast<f64>(missing) / static_cast<f64>(expected_in))
                                     : 0.0f;
    const u64 opportunities = packets_out + choked;
    stats_.choke_pct =
        opportunities ? static_cast<f32>(100.0 * static_cast<f64>(choked) / static_cast<f64>(opportunities)) : 0.0f;
}

}  // namespace grim

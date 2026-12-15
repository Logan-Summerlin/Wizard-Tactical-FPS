// ClockSync: the client's estimate of the server clock (PROJECT_PLAN 8.5-8.6,
// ADR-0007). Pure arithmetic on caller-supplied times: deterministic and
// independent of any transport.
//
// Inputs
//   add_sample(server_tick, local_time)  a snapshot stamped with server tick T
//                                        arrived at local time L (seconds)
//   set_rtt(rtt, jitter)                 smoothed round trip and its deviation
//                                        (NetConnection::stats())
//   update(local_time)                   once per frame, after that frame's samples
//
// Model
//   Server tick T is simulated at server time s = T / tick_rate. Each sample
//   gives an offset o = L - s = (clock difference) + (one-way delay).
//   * Smoothing: the offset is filtered with an exponential average indexed by
//     server time: offset = predicted + offset_gain * (o - predicted), where
//     predicted = offset + drift * (s - s_previous).
//   * Drift (clock-rate difference, d offset / d s): the least-squares slope
//     of the minimum offset of each drift_window seconds of samples over the
//     last drift_windows windows. Minimum-delay samples are the ones least
//     disturbed by jitter, so the rate estimate is robust (tens of ppm under
//     20 ms of jitter). It keeps its previous value until four windows exist,
//     and the fit restarts when a window minimum jumps by more than 10 ms
//     (a route change is a step, not a rate).
//   * Outliers: a sample further than snap_threshold from the prediction is
//     ignored when isolated (a late burst); kResyncOutliers in a row (a route
//     change, a stalled server) re-seed the filter.
//   * Drift correction of the presented clock: the offset the game uses moves
//     toward the filtered one by at most max_slew seconds per second, so time
//     never jumps and never runs backwards (it runs between 0.95x and 1.05x by
//     default); errors above snap_threshold (first sync, re-seed) snap.
//   Call reset() when the server's tick numbering restarts (new connection,
//   map change): ticks that do not increase are ignored as stale.
//
// Outputs (as of the last update)
//   received_server_time  server time of the snapshots arriving now
//                         (local time - presented offset)
//   server_time           estimated current server time: received + rtt / 2
//   interpolation_time    received - interp_ticks / tick_rate: where remote
//                         entities are drawn (cl_interp_ratio, default 2 ticks)
//   command_tick          the tick to stamp on a command sent now so it reaches
//                         the server before that tick runs:
//                         ceil((received + rtt + 2 x jitter) * tick_rate + margin)
//                         i.e. current server tick + rtt/2 + buffer
//   command_time_scale    rate multiplier for the client's command clock that
//                         converges a running client tick onto command_tick
#pragma once

#include "engine/core/types.h"

namespace grim {

struct ClockSyncConfig {
    static constexpr u32 kResyncOutliers = 4;    // consecutive outliers that re-seed the filter
    static constexpr u32 kMaxDriftWindows = 32;  // storage for the drift regression

    u32 tick_rate = 64;                 // server ticks per second (sv_tickrate)
    f64 interp_ticks = 2.0;             // interpolation delay in ticks (cl_interp_ratio)
    f64 command_margin_ticks = 1.0;     // extra ticks of command buffer at the server
    f64 offset_gain = 0.05;             // weight of a new offset sample
    f64 drift_window = 1.0;             // seconds of server time per minimum-offset window
    u32 drift_windows = 16;             // windows in the drift regression (4..kMaxDriftWindows)
    f64 max_drift = 0.005;              // clamp of the estimated rate difference (5000 ppm)
    f64 max_slew = 0.05;                // presented clock rate stays within 1 +/- this
    f64 snap_threshold = 0.25;          // seconds of error that snap instead of slewing
    f64 command_correction_rate = 1.0;  // command_time_scale: fraction of the error corrected per second
};

class ClockSync {
public:
    explicit ClockSync(const ClockSyncConfig& config = ClockSyncConfig{}) : config_(config) { sanitize(); }

    // Takes effect immediately; the sync state is kept.
    void set_config(const ClockSyncConfig& config) {
        config_ = config;
        sanitize();
        if (point_count_ > config_.drift_windows) point_count_ = config_.drift_windows;
        if (point_next_ >= config_.drift_windows) point_next_ = 0;
    }
    const ClockSyncConfig& config() const { return config_; }

    // Forgets all samples (new connection, map change).
    void reset();

    // A snapshot for `server_tick` arrived at `local_time`. Samples whose tick
    // is not newer than the newest one seen are ignored (stale/duplicate).
    void add_sample(u32 server_tick, f64 local_time);
    void set_rtt(f64 rtt_seconds, f64 jitter_seconds = 0.0);
    void update(f64 local_time);

    bool synced() const { return presented_valid_; }
    u32 sample_count() const { return samples_; }
    u32 newest_tick() const { return newest_tick_; }

    f64 received_server_time() const { return received_time_; }
    f64 server_time() const { return received_time_ + rtt_ * 0.5; }
    f64 server_tick() const { return server_time() * static_cast<f64>(config_.tick_rate); }
    f64 interpolation_time() const {
        return received_time_ - config_.interp_ticks / static_cast<f64>(config_.tick_rate);
    }
    f64 interpolation_tick() const { return interpolation_time() * static_cast<f64>(config_.tick_rate); }
    f64 command_tick_f() const;
    u32 command_tick() const;
    // Multiplier for the client's command clock (in [1 - max_slew, 1 + max_slew])
    // given the client's current (fractional) command tick.
    f64 command_time_scale(f64 client_tick) const;

    // Rate of the presented server clock relative to the local clock during
    // the last update (1 when converged).
    f64 time_scale() const { return time_scale_; }
    // Filtered offset (local - server, seconds) at the last update, the offset
    // actually presented, and the estimated drift (d offset / d server time).
    f64 offset_estimate() const { return presented_target_; }
    f64 presented_offset() const { return presented_; }
    f64 drift_estimate() const { return drift_; }
    f64 rtt() const { return rtt_; }

private:
    void sanitize();
    void seed(f64 offset, f64 server_time);
    void track_drift(f64 offset, f64 server_time);
    // The filtered offset extrapolated to the server time seen at local_time.
    f64 filtered_offset(f64 local_time) const {
        return offset_ + drift_ * ((local_time - offset_) - ref_server_time_);
    }

    ClockSyncConfig config_;
    // Offset filter.
    bool filter_valid_ = false;
    f64 offset_ = 0.0;           // at ref_server_time_
    f64 drift_ = 0.0;            // d(offset)/d(server time)
    f64 ref_server_time_ = 0.0;  // server time of the last accepted sample
    u32 outliers_ = 0;           // consecutive outliers
    u32 newest_tick_ = 0;
    u32 samples_ = 0;
    // Drift regression: minimum offset per window.
    bool window_active_ = false;
    f64 window_start_ = 0.0;
    f64 window_min_ = 0.0;
    f64 window_min_time_ = 0.0;
    f64 point_time_[ClockSyncConfig::kMaxDriftWindows] = {};
    f64 point_offset_[ClockSyncConfig::kMaxDriftWindows] = {};
    u32 point_count_ = 0;
    u32 point_next_ = 0;
    // Presented clock.
    bool presented_valid_ = false;
    f64 presented_ = 0.0;
    f64 presented_target_ = 0.0;
    f64 last_update_ = 0.0;
    f64 received_time_ = 0.0;
    f64 time_scale_ = 1.0;
    // Latency.
    f64 rtt_ = 0.0;
    f64 jitter_ = 0.0;
};

}  // namespace grim

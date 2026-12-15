// ClockSync: smoothed server clock with a robust drift estimate and bounded slew.
#include "engine/net/clock_sync.h"

#include <cmath>

namespace grim {

namespace {

f64 clamp(f64 v, f64 lo, f64 hi) { return v < lo ? lo : (v > hi ? hi : v); }

constexpr u32 kMinDriftPoints = 4;
// A window minimum this far from the fitted line is a level shift (route
// change), not drift: the regression restarts so the step is not read as a rate.
constexpr f64 kLevelShift = 0.010;

}  // namespace

void ClockSync::sanitize() {
    if (config_.tick_rate == 0) config_.tick_rate = 64;
    if (!(config_.interp_ticks >= 0.0)) config_.interp_ticks = 0.0;
    if (!(config_.command_margin_ticks >= 0.0)) config_.command_margin_ticks = 0.0;
    config_.offset_gain = clamp(config_.offset_gain, 0.0001, 1.0);
    if (!(config_.drift_window > 0.0)) config_.drift_window = 1.0;
    if (config_.drift_windows < kMinDriftPoints) config_.drift_windows = kMinDriftPoints;
    if (config_.drift_windows > ClockSyncConfig::kMaxDriftWindows) {
        config_.drift_windows = ClockSyncConfig::kMaxDriftWindows;
    }
    config_.max_drift = clamp(config_.max_drift, 0.0, 0.1);
    config_.max_slew = clamp(config_.max_slew, 0.0001, 0.5);
    if (!(config_.snap_threshold > 0.0)) config_.snap_threshold = 0.25;
    if (!(config_.command_correction_rate > 0.0)) config_.command_correction_rate = 1.0;
}

void ClockSync::reset() {
    filter_valid_ = false;
    offset_ = drift_ = ref_server_time_ = 0.0;
    outliers_ = 0;
    newest_tick_ = 0;
    samples_ = 0;
    window_active_ = false;
    point_count_ = point_next_ = 0;
    presented_valid_ = false;
    presented_ = presented_target_ = last_update_ = received_time_ = 0.0;
    time_scale_ = 1.0;
    rtt_ = jitter_ = 0.0;
}

void ClockSync::set_rtt(f64 rtt_seconds, f64 jitter_seconds) {
    rtt_ = rtt_seconds >= 0.0 && rtt_seconds < 10.0 ? rtt_seconds : (rtt_seconds >= 10.0 ? 10.0 : 0.0);
    jitter_ = jitter_seconds >= 0.0 && jitter_seconds < 10.0 ? jitter_seconds : (jitter_seconds >= 10.0 ? 10.0 : 0.0);
}

void ClockSync::seed(f64 offset, f64 server_time) {
    offset_ = offset;
    drift_ = 0.0;
    ref_server_time_ = server_time;
    outliers_ = 0;
    filter_valid_ = true;
    window_active_ = false;
    point_count_ = point_next_ = 0;
    track_drift(offset, server_time);
}

void ClockSync::track_drift(f64 offset, f64 server_time) {
    if (!window_active_) {
        window_active_ = true;
        window_start_ = server_time;
        window_min_ = offset;
        window_min_time_ = server_time;
        return;
    }
    if (server_time - window_start_ < config_.drift_window) {
        if (offset < window_min_) {
            window_min_ = offset;
            window_min_time_ = server_time;
        }
        return;
    }
    // Window complete: store its minimum and refit the slope.
    if (point_count_ > 0) {
        const u32 last = (point_next_ + config_.drift_windows - 1u) % config_.drift_windows;
        const f64 expected = point_offset_[last] + drift_ * (window_min_time_ - point_time_[last]);
        if (std::fabs(window_min_ - expected) > kLevelShift) point_count_ = point_next_ = 0;
    }
    point_time_[point_next_] = window_min_time_;
    point_offset_[point_next_] = window_min_;
    point_next_ = (point_next_ + 1u) % config_.drift_windows;
    if (point_count_ < config_.drift_windows) ++point_count_;
    window_start_ = server_time;
    window_min_ = offset;
    window_min_time_ = server_time;
    if (point_count_ < kMinDriftPoints) return;

    // Least squares on values relative to the first point (precision).
    const f64 t0 = point_time_[0];
    const f64 o0 = point_offset_[0];
    f64 mean_t = 0.0, mean_o = 0.0;
    for (u32 i = 0; i < point_count_; ++i) {
        mean_t += point_time_[i] - t0;
        mean_o += point_offset_[i] - o0;
    }
    mean_t /= static_cast<f64>(point_count_);
    mean_o /= static_cast<f64>(point_count_);
    f64 sxy = 0.0, sxx = 0.0;
    for (u32 i = 0; i < point_count_; ++i) {
        const f64 dt = (point_time_[i] - t0) - mean_t;
        const f64 doff = (point_offset_[i] - o0) - mean_o;
        sxy += dt * doff;
        sxx += dt * dt;
    }
    if (sxx > 0.0) drift_ = clamp(sxy / sxx, -config_.max_drift, config_.max_drift);
}

void ClockSync::add_sample(u32 server_tick, f64 local_time) {
    if (!std::isfinite(local_time)) return;
    if (filter_valid_ && server_tick <= newest_tick_) return;  // stale or duplicate snapshot
    const f64 server_time = static_cast<f64>(server_tick) / static_cast<f64>(config_.tick_rate);
    const f64 sample = local_time - server_time;
    newest_tick_ = server_tick;
    ++samples_;
    if (!filter_valid_) {
        seed(sample, server_time);
        return;
    }
    const f64 predicted = offset_ + drift_ * (server_time - ref_server_time_);
    const f64 residual = sample - predicted;
    if (std::fabs(residual) > config_.snap_threshold) {
        // An isolated spike is ignored; a persistent change re-seeds.
        if (++outliers_ >= ClockSyncConfig::kResyncOutliers) seed(sample, server_time);
        return;
    }
    outliers_ = 0;
    offset_ = predicted + config_.offset_gain * residual;
    ref_server_time_ = server_time;
    track_drift(sample, server_time);
}

void ClockSync::update(f64 local_time) {
    if (!filter_valid_ || !std::isfinite(local_time)) return;
    const f64 target = filtered_offset(local_time);
    presented_target_ = target;
    if (!presented_valid_) {
        presented_ = target;
        presented_valid_ = true;
        time_scale_ = 1.0;
    } else {
        const f64 dt = local_time - last_update_;
        const f64 error = target - presented_;
        if (std::fabs(error) > config_.snap_threshold || dt < 0.0) {
            presented_ = target;
            time_scale_ = 1.0;
        } else {
            const f64 max_step = config_.max_slew * dt;
            const f64 step = clamp(error, -max_step, max_step);
            presented_ += step;
            // received = local - presented: it advances by dt - step.
            time_scale_ = dt > 0.0 ? 1.0 - step / dt : 1.0;
        }
    }
    last_update_ = local_time;
    received_time_ = local_time - presented_;
}

f64 ClockSync::command_tick_f() const {
    const f64 lead = rtt_ + 2.0 * jitter_;
    return (received_time_ + lead) * static_cast<f64>(config_.tick_rate) + config_.command_margin_ticks;
}

u32 ClockSync::command_tick() const {
    const f64 t = std::ceil(command_tick_f());
    if (!(t > 0.0)) return 0;
    if (t >= 4294967295.0) return 0xFFFFFFFFu;
    return static_cast<u32>(t);
}

f64 ClockSync::command_time_scale(f64 client_tick) const {
    if (!presented_valid_) return 1.0;
    // Positive error: the client is behind its target and must run faster.
    const f64 error_seconds = (command_tick_f() - client_tick) / static_cast<f64>(config_.tick_rate);
    return 1.0 + clamp(error_seconds * config_.command_correction_rate, -config_.max_slew, config_.max_slew);
}

}  // namespace grim

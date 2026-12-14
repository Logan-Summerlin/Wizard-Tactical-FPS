// Scalar math: constants, helpers, deterministic trigonometry, quantisation.
//
// Deterministic math (det_*): shared simulation code (game/shared) must use
// these instead of std::sin & co., whose results differ between C runtimes.
// They are implemented in math_det.cpp with explicit range reduction and
// polynomial evaluation in IEEE double precision (exact operations only, no
// FMA contraction: the build uses -ffp-contract=off / /fp:precise), then
// rounded to float, so results are bit-identical on MSVC, GCC and Clang.
//
//   function        domain                 max abs error vs. exact (float)
//   det_sin/cos     |x| <= 1e6 rad         <= 6e-8   (documented bound 1e-6)
//   det_atan2       all finite             <= 2.4e-7 (<= 1 ulp of pi)
//   det_atan        all finite             <= 1.2e-7
//   det_acos/asin   [-1, 1] (clamped)      <= 2.4e-7
//   det_sqrt        x >= 0                 correctly rounded (IEEE)
// Larger |x| for sin/cos is reduced with fmod (exact, deterministic) and
// loses accuracy only because the input itself is coarse. NaN in -> NaN out.
#pragma once

#include <cmath>
#include <type_traits>

#include "engine/core/types.h"

namespace grim {

inline constexpr f32 kPi = 3.14159265358979323846f;
inline constexpr f32 kTwoPi = 6.28318530717958647692f;
inline constexpr f32 kHalfPi = 1.57079632679489661923f;
inline constexpr f32 kDegToRad = kPi / 180.0f;
inline constexpr f32 kRadToDeg = 180.0f / kPi;
inline constexpr f64 kPiD = 3.14159265358979323846;
inline constexpr f32 kEpsilon = 1e-6f;

// ---------------------------------------------------------------------------
// Scalar helpers (templates so integers never silently convert to float)
// ---------------------------------------------------------------------------

template <typename T>
constexpr T min(T a, T b) {
    return b < a ? b : a;
}
template <typename T>
constexpr T max(T a, T b) {
    return a < b ? b : a;
}
template <typename T>
constexpr T clamp(T v, T lo, T hi) {
    return v < lo ? lo : (hi < v ? hi : v);
}
template <typename T>
constexpr T abs(T v) {
    if constexpr (std::is_floating_point_v<T>) {
        return v < T(0) ? -v : (v == T(0) ? T(0) : v);  // also maps -0 to +0
    } else {
        return v < T(0) ? -v : v;
    }
}
constexpr f32 saturate(f32 v) { return clamp(v, 0.0f, 1.0f); }
constexpr f32 lerp(f32 a, f32 b, f32 t) { return a + (b - a) * t; }
constexpr f64 lerp(f64 a, f64 b, f64 t) { return a + (b - a) * t; }
constexpr f32 sign(f32 v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); }
constexpr f32 square(f32 v) { return v * v; }
constexpr f32 deg_to_rad(f32 degrees) { return degrees * kDegToRad; }
constexpr f32 rad_to_deg(f32 radians) { return radians * kRadToDeg; }
inline bool nearly_equal(f32 a, f32 b, f32 tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }
inline bool is_finite(f32 v) { return std::isfinite(v); }

// Rounds half up (floor(v + 0.5)), clamped to the i32 range; NaN maps to 0.
// Independent of the FP rounding mode, so deterministic on every platform.
inline i32 round_to_i32(f32 v) {
    if (!(v == v)) return 0;
    const f64 r = std::floor(static_cast<f64>(v) + 0.5);
    if (r >= 2147483647.0) return 2147483647;
    if (r <= -2147483648.0) return static_cast<i32>(-2147483647 - 1);
    return static_cast<i32>(r);
}

// ---------------------------------------------------------------------------
// Deterministic math (math_det.cpp)
// ---------------------------------------------------------------------------

f32 det_sin(f32 radians);
f32 det_cos(f32 radians);
void det_sincos(f32 radians, f32* out_sin, f32* out_cos);
f32 det_tan(f32 radians);
f32 det_atan(f32 x);
f32 det_atan2(f32 y, f32 x);
f32 det_acos(f32 x);
f32 det_asin(f32 x);
inline f32 det_sqrt(f32 x) { return std::sqrt(x); }  // IEEE-754 requires correct rounding

// ---------------------------------------------------------------------------
// Angles in degrees
// ---------------------------------------------------------------------------

// Wraps to [0, 360).
f32 angle_mod(f32 degrees);
// Wraps to (-180, 180].
f32 angle_normalize180(f32 degrees);
// Signed shortest difference to - from, in (-180, 180].
inline f32 angle_delta(f32 from, f32 to) { return angle_normalize180(to - from); }
// Interpolates along the shortest arc; result in (-180, 180].
inline f32 angle_lerp(f32 from, f32 to, f32 t) { return angle_normalize180(from + angle_delta(from, to) * t); }

// ---------------------------------------------------------------------------
// Quantisation helpers (network and file encodings)
// ---------------------------------------------------------------------------

// Angle in degrees -> 16-bit step (360/65536 degrees), wrapping.
u16 angle_to_u16(f32 degrees);
// 16-bit step -> degrees in [0, 360).
inline f32 u16_to_angle(u16 value) { return static_cast<f32>(value) * (360.0f / 65536.0f); }
// 16-bit step -> degrees in [-180, 180).
inline f32 u16_to_angle_signed(u16 value) {
    return static_cast<f32>(static_cast<i16>(value)) * (360.0f / 65536.0f);
}

// Fixed point: round(v * scale) (e.g. scale 8 = 1/8 unit resolution).
inline i32 quantize_fixed(f32 value, f32 scale) { return round_to_i32(value * scale); }
inline f32 dequantize_fixed(i32 value, f32 scale) { return static_cast<f32>(value) / scale; }

// [min, max] -> 0..2^bits-1 (clamped, round to nearest; endpoints exact).
u32 quantize_range(f32 value, f32 min, f32 max, u32 bits);
f32 dequantize_range(u32 value, f32 min, f32 max, u32 bits);
// [0, 1] -> 0..2^bits-1.
inline u32 quantize_unorm(f32 value, u32 bits) { return quantize_range(value, 0.0f, 1.0f, bits); }
inline f32 dequantize_unorm(u32 value, u32 bits) { return dequantize_range(value, 0.0f, 1.0f, bits); }

}  // namespace grim

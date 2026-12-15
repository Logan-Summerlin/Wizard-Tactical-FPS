// Deterministic trigonometry and scalar helpers (see math_scalar.h).
//
// Method: every function widens its float argument to double, performs range
// reduction and evaluates a truncated Taylor series with Horner's scheme
// using only +, -, *, / and sqrt (all correctly rounded IEEE-754 operations),
// then rounds once to float. With FP contraction disabled (-ffp-contract=off,
// /fp:precise) every compiler must produce the same bits. The truncation
// error of each series is below 1e-13, far under half a float ulp, so the
// float results are within one ulp of the exact values.
//
// The polynomial coefficients are the textbook Taylor coefficients 1/n! and
// (-1)^n/(2n+1); the pi/2 splitting constants are the binary expansion of
// pi/2 cut after 33 bits (hi) plus the double nearest the remainder (lo).
#include <cmath>

#include "engine/core/math_scalar.h"

namespace grim {
namespace {

constexpr f64 kPiOver2Hi = 1.57079632673412561417e+00;  // first 33 bits of pi/2
constexpr f64 kPiOver2Lo = 6.07710050650619224932e-11;  // pi/2 - kPiOver2Hi
constexpr f64 kTwoOverPi = 6.36619772367581382433e-01;
constexpr f64 kTwoPiD = 6.28318530717958647693;
constexpr f64 kPiOver2D = 1.57079632679489661923;
constexpr f64 kPiOver6D = 0.52359877559829887308;
constexpr f64 kSqrt3D = 1.73205080756887729353;
constexpr f64 kTanPiOver12 = 0.26794919243112270647;  // 2 - sqrt(3)

// sin(r) for |r| <= pi/4: Taylor series through r^15 (error < 1e-15).
f64 sin_poly(f64 r) {
    const f64 r2 = r * r;
    f64 p = -1.0 / 1307674368000.0;   // -1/15!
    p = p * r2 + 1.0 / 6227020800.0;  // 1/13!
    p = p * r2 - 1.0 / 39916800.0;    // -1/11!
    p = p * r2 + 1.0 / 362880.0;      // 1/9!
    p = p * r2 - 1.0 / 5040.0;        // -1/7!
    p = p * r2 + 1.0 / 120.0;         // 1/5!
    p = p * r2 - 1.0 / 6.0;           // -1/3!
    return r + r * r2 * p;
}

// cos(r) for |r| <= pi/4: Taylor series through r^16 (error < 1e-16).
f64 cos_poly(f64 r) {
    const f64 r2 = r * r;
    f64 p = 1.0 / 20922789888000.0;    // 1/16!
    p = p * r2 - 1.0 / 87178291200.0;  // -1/14!
    p = p * r2 + 1.0 / 479001600.0;    // 1/12!
    p = p * r2 - 1.0 / 3628800.0;      // -1/10!
    p = p * r2 + 1.0 / 40320.0;        // 1/8!
    p = p * r2 - 1.0 / 720.0;          // -1/6!
    p = p * r2 + 1.0 / 24.0;           // 1/4!
    p = p * r2 - 0.5;                  // -1/2!
    return 1.0 + r2 * p;
}

// Reduces x to r in [-pi/4, pi/4] with x = r + k * pi/2; returns k mod 4.
int reduce(f64 x, f64* r) {
    if (!(std::fabs(x) <= 1.0e6)) {
        // fmod is exact; huge arguments lose accuracy only through the input.
        x = std::fmod(x, kTwoPiD);
    }
    const f64 k = std::floor(x * kTwoOverPi + 0.5);
    *r = (x - k * kPiOver2Hi) - k * kPiOver2Lo;
    // NaN / +-inf input: r is NaN, so every quadrant yields NaN. Converting
    // the NaN k to an integer would be undefined behaviour.
    if (std::isnan(k)) return 0;
    const i64 ki = static_cast<i64>(k);
    return static_cast<int>(ki & 3);
}

f64 sin_d(f64 x) {
    f64 r;
    switch (reduce(x, &r)) {
        case 0: return sin_poly(r);
        case 1: return cos_poly(r);
        case 2: return -sin_poly(r);
        default: return -cos_poly(r);
    }
}

f64 cos_d(f64 x) {
    f64 r;
    switch (reduce(x, &r)) {
        case 0: return cos_poly(r);
        case 1: return -sin_poly(r);
        case 2: return -cos_poly(r);
        default: return sin_poly(r);
    }
}

// atan(t) for |t| <= tan(pi/12) ~ 0.268: series through t^25 (error < 1e-16).
f64 atan_poly(f64 t) {
    const f64 t2 = t * t;
    f64 p = -1.0 / 25.0;
    p = p * t2 + 1.0 / 23.0;
    p = p * t2 - 1.0 / 21.0;
    p = p * t2 + 1.0 / 19.0;
    p = p * t2 - 1.0 / 17.0;
    p = p * t2 + 1.0 / 15.0;
    p = p * t2 - 1.0 / 13.0;
    p = p * t2 + 1.0 / 11.0;
    p = p * t2 - 1.0 / 9.0;
    p = p * t2 + 1.0 / 7.0;
    p = p * t2 - 1.0 / 5.0;
    p = p * t2 + 1.0 / 3.0;
    return t - t * t2 * p;
}

// atan(a) for a in [0, 1].
f64 atan_unit(f64 a) {
    if (a <= kTanPiOver12) return atan_poly(a);
    // atan(a) = pi/6 + atan((a*sqrt3 - 1) / (a + sqrt3)); the argument is in
    // [-0.268, 0.268] for a in [0.268, 1].
    return kPiOver6D + atan_poly((a * kSqrt3D - 1.0) / (a + kSqrt3D));
}

// atan(x) for any finite or infinite x.
f64 atan_d(f64 x) {
    if (x != x) return x;
    const bool negative = x < 0.0;
    const f64 a = negative ? -x : x;
    const f64 result = a <= 1.0 ? atan_unit(a) : kPiOver2D - atan_unit(1.0 / a);
    return negative ? -result : result;
}

f64 atan2_d(f64 y, f64 x) {
    if (x != x || y != y) return x + y;
    const f64 ax = std::fabs(x);
    const f64 ay = std::fabs(y);
    if (ax == 0.0 && ay == 0.0) {
        // Follow the IEEE/C conventions for signed zeros.
        if (std::signbit(x)) return std::signbit(y) ? -kPiD : kPiD;
        return std::signbit(y) ? -0.0 : 0.0;
    }
    f64 angle;
    if (ax >= ay) {
        angle = atan_unit(ay / ax);  // in [0, pi/4]
    } else {
        angle = kPiOver2D - atan_unit(ax / ay);
    }
    if (x < 0.0 || (x == 0.0 && std::signbit(x))) angle = kPiD - angle;
    return y < 0.0 || (y == 0.0 && std::signbit(y)) ? -angle : angle;
}

}  // namespace

f32 det_sin(f32 radians) { return static_cast<f32>(sin_d(static_cast<f64>(radians))); }

f32 det_cos(f32 radians) { return static_cast<f32>(cos_d(static_cast<f64>(radians))); }

void det_sincos(f32 radians, f32* out_sin, f32* out_cos) {
    f64 r;
    const int quadrant = reduce(static_cast<f64>(radians), &r);
    const f64 s = sin_poly(r);
    const f64 c = cos_poly(r);
    f64 sv, cv;
    switch (quadrant) {
        case 0: sv = s, cv = c; break;
        case 1: sv = c, cv = -s; break;
        case 2: sv = -s, cv = -c; break;
        default: sv = -c, cv = s; break;
    }
    if (out_sin) *out_sin = static_cast<f32>(sv);
    if (out_cos) *out_cos = static_cast<f32>(cv);
}

f32 det_tan(f32 radians) {
    const f64 x = static_cast<f64>(radians);
    return static_cast<f32>(sin_d(x) / cos_d(x));
}

f32 det_atan(f32 x) { return static_cast<f32>(atan_d(static_cast<f64>(x))); }

f32 det_atan2(f32 y, f32 x) { return static_cast<f32>(atan2_d(static_cast<f64>(y), static_cast<f64>(x))); }

f32 det_acos(f32 x) {
    if (x != x) return x;
    f64 v = static_cast<f64>(x);
    v = v < -1.0 ? -1.0 : (v > 1.0 ? 1.0 : v);
    // acos(v) = atan2(sqrt(1 - v^2), v); v*v is exact in double for float v.
    return static_cast<f32>(atan2_d(std::sqrt(1.0 - v * v), v));
}

f32 det_asin(f32 x) {
    if (x != x) return x;
    f64 v = static_cast<f64>(x);
    v = v < -1.0 ? -1.0 : (v > 1.0 ? 1.0 : v);
    return static_cast<f32>(atan2_d(v, std::sqrt(1.0 - v * v)));
}

// ---------------------------------------------------------------------------
// Angles and quantisation
// ---------------------------------------------------------------------------

f32 angle_mod(f32 degrees) {
    if (!std::isfinite(degrees)) return 0.0f;
    f64 a = std::fmod(static_cast<f64>(degrees), 360.0);
    if (a < 0.0) a += 360.0;
    f32 r = static_cast<f32>(a);
    if (r >= 360.0f) r = 0.0f;  // rounding of values just below 360
    return r;
}

f32 angle_normalize180(f32 degrees) {
    f32 a = angle_mod(degrees);
    if (a > 180.0f) a -= 360.0f;
    return a;
}

u16 angle_to_u16(f32 degrees) {
    const f32 a = angle_mod(degrees);
    const i32 q = round_to_i32(a * (65536.0f / 360.0f));
    return static_cast<u16>(q & 0xFFFF);
}

u32 quantize_range(f32 value, f32 min, f32 max, u32 bits) {
    if (bits == 0) return 0;
    if (bits > 31) bits = 31;
    const u32 steps = (1u << bits) - 1u;
    if (!(max > min)) return 0;
    if (!(value == value)) value = min;
    const f64 t = (static_cast<f64>(clamp(value, min, max)) - min) / (static_cast<f64>(max) - min);
    const f64 q = std::floor(t * steps + 0.5);
    // An infinite bound makes t NaN (inf / inf): NaN -> integer is UB, quantise it to 0.
    if (!(q > 0.0)) return 0;
    return static_cast<u32>(q > steps ? steps : q);
}

f32 dequantize_range(u32 value, f32 min, f32 max, u32 bits) {
    if (bits == 0) return min;
    if (bits > 31) bits = 31;
    const u32 steps = (1u << bits) - 1u;
    if (value >= steps) return max;
    return static_cast<f32>(static_cast<f64>(min) + (static_cast<f64>(max) - min) * value / steps);
}

}  // namespace grim

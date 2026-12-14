// Deterministic random numbers.
//
//   SplitMix64  seeding / key mixing generator (64-bit output).
//   Pcg32       PCG-XSH-RR 64/32 (O'Neill 2014): small state, good quality,
//               independent streams selected by the increment.
//   Rng         convenience wrapper over Pcg32 used by game code.
//
// Simulation code must draw from streams derived with rng_stream(seed, keys)
// (PROJECT_PLAN 10.5: spread/drift use (match_seed, player, command_number))
// so server and predicting client generate identical sequences. All
// operations are integer arithmetic plus exact float scaling: results are
// identical on every platform and compiler.
#pragma once

#include "engine/core/types.h"

namespace grim {

struct SplitMix64 {
    u64 state = 0;

    constexpr explicit SplitMix64(u64 seed = 0) : state(seed) {}
    constexpr u64 next() {
        state += 0x9e3779b97f4a7c15ull;
        u64 z = state;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
};

struct Pcg32 {
    u64 state = 0x853c49e6748fea9bull;
    u64 increment = 0xda3e39cb94b95bdbull;  // always odd

    constexpr Pcg32() = default;
    constexpr Pcg32(u64 seed_value, u64 stream) { seed(seed_value, stream); }

    constexpr void seed(u64 seed_value, u64 stream) {
        state = 0;
        increment = (stream << 1u) | 1u;
        next();
        state += seed_value;
        next();
    }

    constexpr u32 next() {
        const u64 old = state;
        state = old * 6364136223846793005ull + increment;
        const u32 xorshifted = static_cast<u32>(((old >> 18u) ^ old) >> 27u);
        const u32 rot = static_cast<u32>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }
};

struct Rng {
    Pcg32 pcg;

    constexpr Rng() = default;
    constexpr explicit Rng(u64 seed, u64 stream = 0) : pcg(seed, stream) {}

    constexpr u32 next_u32() { return pcg.next(); }
    constexpr u64 next_u64() {
        const u64 hi = pcg.next();
        return (hi << 32) | pcg.next();
    }
    // Uniform in [0, 1) with 24 bits of precision (exactly representable).
    constexpr f32 next_f32() { return static_cast<f32>(pcg.next() >> 8) * (1.0f / 16777216.0f); }
    // Uniform in [0, 1) with 53 bits of precision.
    constexpr f64 next_f64() { return static_cast<f64>(next_u64() >> 11) * (1.0 / 9007199254740992.0); }
    constexpr bool next_bool() { return (pcg.next() >> 31) != 0; }

    // Uniform in [a, b) (returns a when a == b).
    constexpr f32 range_f32(f32 a, f32 b) { return a + (b - a) * next_f32(); }

    // Uniform integer in [lo, hi] inclusive (unbiased; lo > hi returns lo).
    constexpr i32 range_i32(i32 lo, i32 hi) {
        if (hi <= lo) return lo;
        const u32 span = static_cast<u32>(static_cast<i64>(hi) - static_cast<i64>(lo));  // hi - lo
        if (span == 0xFFFFFFFFu) return static_cast<i32>(pcg.next());
        return static_cast<i32>(static_cast<i64>(lo) + static_cast<i64>(next_below(span + 1)));
    }

    // Uniform in [0, bound) for bound >= 1 (rejection sampling, unbiased).
    constexpr u32 next_below(u32 bound) {
        if (bound <= 1) return 0;
        const u32 threshold = (0u - bound) % bound;  // 2^32 mod bound
        for (;;) {
            const u32 r = pcg.next();
            if (r >= threshold) return r % bound;
        }
    }
};

// Derives an independent deterministic stream from a seed and up to two keys
// (e.g. match seed, entity index, command number). Different key tuples give
// statistically independent sequences.
constexpr Rng rng_stream(u64 seed, u64 key_a, u64 key_b = 0) {
    SplitMix64 mixer(seed);
    u64 a = mixer.next();
    mixer.state ^= key_a * 0xd6e8feb86659fd93ull;
    const u64 b = mixer.next();
    mixer.state ^= key_b * 0xa0761d6478bd642full;
    const u64 c = mixer.next();
    a ^= c;
    Rng rng;
    rng.pcg.seed(a ^ (b << 1), b ^ c);
    return rng;
}

}  // namespace grim

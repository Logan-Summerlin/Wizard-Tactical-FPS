// Bit-exact comparison of plain values (determinism and prediction checks).
//
//   if (!grim::bit_equal(predicted.pm, server.pm)) ++mismatches;
//
// Compares object representations, so +0.0f and -0.0f differ and a NaN equals
// itself when its bits do: exactly what "the simulation produced the same
// state" means for prediction, demos and replays. Use it only on types
// without padding bytes (the game state PODs static_assert their sizes);
// ordinary value equality belongs in operator==.
#pragma once

#include <cstring>
#include <type_traits>

namespace grim {

template <typename T>
inline bool bit_equal(const T& a, const T& b) {
    static_assert(std::is_trivially_copyable_v<T>, "bit_equal compares object representations");
    // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): bit-exact identity is the point (see above)
    return std::memcmp(&a, &b, sizeof(T)) == 0;
}

}  // namespace grim

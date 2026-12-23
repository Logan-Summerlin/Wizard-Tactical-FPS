// Bit-exact comparison of plain values (determinism and prediction checks).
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

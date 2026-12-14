// Fundamental types, platform/compiler macros, assertions and engine-wide
// constants. Every engine and game translation unit includes this header
// (directly or through another core header).
//
// Assertions
// ----------
//   GRIM_ASSERT(cond)              checks cond; on failure logs file:line and the
//                                  expression, then calls the assert handler.
//   GRIM_ASSERTF(cond, fmt, ...)   same, with a printf-style message.
//   GRIM_VERIFY(cond)              ALWAYS evaluates cond (also when asserts are
//                                  disabled) and yields its truth value, so it can
//                                  be used as `if (!GRIM_VERIFY(p)) return;`.
//   GRIM_UNREACHABLE()             reports and aborts; never returns.
//
// Asserts are active in every build unless GRIM_DISABLE_ASSERTS is defined
// (shipping builds). The default handler flushes the log and aborts; tests
// install a recording handler with grim::set_assert_handler(). When a
// handler returns, execution continues after the failed assertion.
#pragma once

#include <cfloat>
#include <cstddef>
#include <cstdint>

// ---------------------------------------------------------------------------
// Platform and compiler detection
// ---------------------------------------------------------------------------
#if defined(_WIN32)
#define GRIM_PLATFORM_WINDOWS 1
#define GRIM_PLATFORM_LINUX 0
#define GRIM_PLATFORM_MACOS 0
#elif defined(__APPLE__)
#define GRIM_PLATFORM_WINDOWS 0
#define GRIM_PLATFORM_LINUX 0
#define GRIM_PLATFORM_MACOS 1
#elif defined(__linux__)
#define GRIM_PLATFORM_WINDOWS 0
#define GRIM_PLATFORM_LINUX 1
#define GRIM_PLATFORM_MACOS 0
#else
#error "Unsupported platform"
#endif

#define GRIM_PLATFORM_POSIX (GRIM_PLATFORM_LINUX || GRIM_PLATFORM_MACOS)

#if defined(_MSC_VER) && !defined(__clang__)
#define GRIM_COMPILER_MSVC 1
#else
#define GRIM_COMPILER_MSVC 0
#endif

#if GRIM_COMPILER_MSVC
#define GRIM_FORCEINLINE __forceinline
#define GRIM_NOINLINE __declspec(noinline)
#define GRIM_PRINTF_FMT(fmt_idx, args_idx)
#define GRIM_DEBUG_BREAK() __debugbreak()
#else
#define GRIM_FORCEINLINE inline __attribute__((always_inline))
#define GRIM_NOINLINE __attribute__((noinline))
#if defined(__MINGW32__)
#define GRIM_PRINTF_FMT(fmt_idx, args_idx) __attribute__((format(gnu_printf, fmt_idx, args_idx)))
#else
// For member functions remember that the implicit `this` is argument 1.
#define GRIM_PRINTF_FMT(fmt_idx, args_idx) __attribute__((format(printf, fmt_idx, args_idx)))
#endif
#if defined(__x86_64__) || defined(__i386__)
#define GRIM_DEBUG_BREAK() __asm__ volatile("int $3")
#else
#define GRIM_DEBUG_BREAK() __builtin_trap()
#endif
#endif

#define GRIM_CONCAT_INNER(a, b) a##b
#define GRIM_CONCAT(a, b) GRIM_CONCAT_INNER(a, b)
#define GRIM_UNIQUE_NAME(prefix) GRIM_CONCAT(prefix, __LINE__)

#define GRIM_UNUSED(x) ((void)(x))

namespace grim {

// ---------------------------------------------------------------------------
// Fixed-width types
// ---------------------------------------------------------------------------
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using f32 = float;
using f64 = double;
using usize = std::size_t;
using isize = std::ptrdiff_t;

static_assert(sizeof(f32) == 4 && sizeof(f64) == 8, "IEEE-754 binary32/binary64 required");
static_assert(sizeof(void*) == 8, "64-bit targets only (PROJECT_PLAN 3.1)");

// ---------------------------------------------------------------------------
// Engine-wide constants
// ---------------------------------------------------------------------------
inline constexpr i32 kTickRate = 64;                     // simulation ticks per second
inline constexpr f64 kTickSeconds = 1.0 / 64.0;          // 15.625 ms
inline constexpr f32 kTickSecondsF = 1.0f / 64.0f;

inline constexpr usize kKiB = 1024;
inline constexpr usize kMiB = 1024 * 1024;

// ---------------------------------------------------------------------------
// Assertion support
// ---------------------------------------------------------------------------

// Called on assertion failure, after the failure was logged. `message` is the
// formatted GRIM_ASSERTF message or an empty string. If the handler returns,
// execution continues after the assertion.
using AssertHandler = void (*)(const char* file, int line, const char* expression, const char* message);

// Installs a handler and returns the previous one. nullptr restores the
// default handler (flush log, break into an attached debugger, abort).
AssertHandler set_assert_handler(AssertHandler handler);

namespace detail {

void assert_failed(const char* file, int line, const char* expression);
void assert_failed_fmt(const char* file, int line, const char* expression, const char* fmt, ...)
    GRIM_PRINTF_FMT(4, 5);
bool verify_failed(const char* file, int line, const char* expression);  // always returns false
[[noreturn]] void unreachable_reached(const char* file, int line);

template <typename T, usize N>
char (&array_count_helper(T (&)[N]))[N];

}  // namespace detail
}  // namespace grim

// Number of elements of a C array (compile error for pointers).
#define GRIM_ARRAY_COUNT(a) (sizeof(::grim::detail::array_count_helper(a)))

#if defined(GRIM_DISABLE_ASSERTS)
#define GRIM_ASSERTS_ENABLED 0
#define GRIM_ASSERT(cond) \
    do {                  \
        (void)sizeof(cond); \
    } while (0)
#define GRIM_ASSERTF(cond, ...) \
    do {                        \
        (void)sizeof(cond);     \
    } while (0)
#define GRIM_VERIFY(cond) (!!(cond))
#else
#define GRIM_ASSERTS_ENABLED 1
#define GRIM_ASSERT(cond)                                                    \
    do {                                                                     \
        if (!(cond)) [[unlikely]] {                                          \
            ::grim::detail::assert_failed(__FILE__, __LINE__, #cond);        \
        }                                                                    \
    } while (0)
#define GRIM_ASSERTF(cond, ...)                                                       \
    do {                                                                              \
        if (!(cond)) [[unlikely]] {                                                   \
            ::grim::detail::assert_failed_fmt(__FILE__, __LINE__, #cond, __VA_ARGS__); \
        }                                                                             \
    } while (0)
#define GRIM_VERIFY(cond) ((cond) ? true : ::grim::detail::verify_failed(__FILE__, __LINE__, #cond))
#endif

#define GRIM_UNREACHABLE() ::grim::detail::unreachable_reached(__FILE__, __LINE__)

// Replacement global operator new / delete for the benchmark executables:
// counts every operator new call so the harness can report allocations per
// operation that bypass the engine's tracked heap (std containers, new
// expressions). The engine's own allocations are counted separately through
// grim::mem_stats (engine/core/memory.h). Benchmark processes only; the
// counter is a relaxed atomic (benchmarks run on one thread).
//
// ThreadSanitizer builds keep the runtime's own operator new / delete: Clang's
// static TSan runtime defines all of them as strong symbols and links them
// with --whole-archive, so a replacement does not link (multiple definition),
// and TSan has to see every allocation anyway. There new_alloc_count() stays 0,
// i.e. only engine allocations are counted (bench.py rejects sanitizer builds).
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>

#include "bench.h"

#if defined(__SANITIZE_THREAD__)
#define GRIM_BENCH_REPLACE_NEW 0
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define GRIM_BENCH_REPLACE_NEW 0
#endif
#endif
#if !defined(GRIM_BENCH_REPLACE_NEW)
#define GRIM_BENCH_REPLACE_NEW 1
#endif

namespace {

std::atomic<std::uint64_t> g_new_calls{0};

#if GRIM_BENCH_REPLACE_NEW
void* counted_alloc(std::size_t size) {
    g_new_calls.fetch_add(1, std::memory_order_relaxed);
    return std::malloc(size == 0 ? 1 : size);
}

void* counted_aligned_alloc(std::size_t size, std::size_t align) {
    g_new_calls.fetch_add(1, std::memory_order_relaxed);
    if (align < sizeof(void*)) align = sizeof(void*);
    if (size == 0) size = 1;
#if defined(_WIN32)
    return _aligned_malloc(size, align);
#else
    // aligned_alloc needs a size that is a multiple of the alignment.
    const std::size_t rounded = (size + align - 1) / align * align;
    return std::aligned_alloc(align, rounded);
#endif
}

void aligned_free(void* p) {
#if defined(_WIN32)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
#endif  // GRIM_BENCH_REPLACE_NEW

}  // namespace

namespace grim_bench {
std::uint64_t new_alloc_count() { return g_new_calls.load(std::memory_order_relaxed); }
}  // namespace grim_bench

#if GRIM_BENCH_REPLACE_NEW
#if !defined(__cpp_sized_deallocation)
// <new> declares the sized forms only when sized deallocation is enabled
// (Clang < 19 has it off by default); declare the replacements so that
// -Wmissing-prototypes sees a prior declaration. With it on (GCC, MSVC) <new>
// already declares them (and -Wredundant-decls would reject a repeat).
void operator delete(void* p, std::size_t) noexcept;
void operator delete[](void* p, std::size_t) noexcept;
void operator delete(void* p, std::size_t, std::align_val_t) noexcept;
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept;
#endif

void* operator new(std::size_t size) {
    if (void* p = counted_alloc(size)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) {
    if (void* p = counted_alloc(size)) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept { return counted_alloc(size); }
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept { return counted_alloc(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }

void* operator new(std::size_t size, std::align_val_t align) {
    if (void* p = counted_aligned_alloc(size, static_cast<std::size_t>(align))) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size, std::align_val_t align) {
    if (void* p = counted_aligned_alloc(size, static_cast<std::size_t>(align))) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t size, std::align_val_t align, const std::nothrow_t&) noexcept {
    return counted_aligned_alloc(size, static_cast<std::size_t>(align));
}
void* operator new[](std::size_t size, std::align_val_t align, const std::nothrow_t&) noexcept {
    return counted_aligned_alloc(size, static_cast<std::size_t>(align));
}
void operator delete(void* p, std::align_val_t) noexcept { aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { aligned_free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { aligned_free(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { aligned_free(p); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { aligned_free(p); }
#endif  // GRIM_BENCH_REPLACE_NEW

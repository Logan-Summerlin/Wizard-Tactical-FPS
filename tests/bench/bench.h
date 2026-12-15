// Grimoire micro-benchmark harness (QA principles section 10; usage in
// tests/bench/README.md). In-house instead of Google Benchmark (ADR-0012:
// minimal vendoring): registration, auto-calibrated iteration counts,
// warm-up, N samples with median / mean / p95 / p99 / min / max / stddev /
// CV, heap allocations per operation and a JSON report with machine,
// compiler and build information.
//
//   #include "bench.h"
//
//   namespace {   // benchmarks are file-local: define them in an unnamed namespace
//   // Workload: what real situation this models (one line or more).
//   GRIM_BENCHMARK(bm_my_thing, "module/my_thing", "one-line workload description") {
//       Fixture f = make_fixture();          // untimed setup (cache expensive ones in a static)
//       for (auto _ : state) {               // timed: state.iterations() operations
//           grim_bench::do_not_optimize(f.run());
//       }
//       state.set_items_per_op(2000);        // optional: report ns per item too
//   }
//   }  // namespace
//
// The body is called several times (calibration, warm-up, each sample), each
// time with a new iteration count. Only the range-for loop is timed; heap
// allocations are counted over the same span (engine tracked heap through
// engine/core/memory.h, and global operator new of the benchmark process).
// Everything runs on the calling thread.
//
// Percentiles are taken over the per-sample means (each sample averages
// state.iterations() operations of ~min-time seconds), not over single
// operations: they describe run-to-run stability, not per-call latency.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

namespace grim_bench {

class State;
using BenchFn = void (*)(State&);

// Registers a benchmark (called from static initialisers by GRIM_BENCHMARK).
// `name` is "module/workload" (unique; [A-Za-z0-9_./:-] only), `workload`
// a short description of the real situation the benchmark represents.
bool register_benchmark(const char* name, const char* workload, BenchFn fn);

// Allocation counters read around the timed loop.
std::uint64_t engine_alloc_count();  // sum of MemStats::total_allocs over every MemTag
std::uint64_t new_alloc_count();     // global operator new / new[] calls in this process

class State {
public:
    // Type of the range-for variable: unused by design ([[maybe_unused]] on the
    // type silences GCC's -Wunused-but-set-variable for `for (auto _ : state)`).
    struct [[maybe_unused]] Value {};

    class Iterator {
    public:
        Iterator(State* state, std::uint64_t remaining) : state_(state), remaining_(remaining) {}
        // By reference: `auto _ = *it` is then a (trivial) copy construction,
        // which the Clang static analyzer does not report as a dead store
        // (clang-analyzer-deadcode.DeadStores flagged every benchmark loop).
        const Value& operator*() const { return kValue; }
        Iterator& operator++() {
            --remaining_;
            return *this;
        }
        bool operator!=(const Iterator& /*end*/) {
            if (remaining_ != 0) return true;
            state_->finish_timing();
            return false;
        }

    private:
        static constexpr Value kValue{};
        State* state_;
        std::uint64_t remaining_;
    };

    // Starts the timer (range-for begin): call only through `for (auto _ : state)`.
    Iterator begin();
    Iterator end() { return Iterator(this, 0); }

    std::uint64_t iterations() const { return iterations_; }

    // Optional per-operation sizes: the report adds ns per item / MB/s.
    void set_items_per_op(double items) { items_per_op_ = items; }
    void set_bytes_per_op(double bytes) { bytes_per_op_ = bytes; }
    // The benchmark cannot run here (e.g. missing content): reported as
    // skipped with the reason, never as passed. Return right after it.
    void skip(const char* reason);
    // The benchmark failed (e.g. setup error or a wrong checksum): reported
    // as an error and the process exits 1. Return right after it.
    void error(const char* message);
    void error(const std::string& message);

    // -- harness internals --------------------------------------------------
    explicit State(std::uint64_t iterations) : iterations_(iterations) {}
    void finish_timing();
    bool loop_ran() const { return loop_ran_; }
    double elapsed_seconds() const { return elapsed_s_; }
    std::uint64_t engine_allocs() const { return engine_allocs_; }
    std::uint64_t new_allocs() const { return new_allocs_; }
    double items_per_op() const { return items_per_op_; }
    double bytes_per_op() const { return bytes_per_op_; }
    const std::string& skip_reason() const { return skip_reason_; }
    const std::string& error_message() const { return error_message_; }

private:
    std::uint64_t iterations_ = 0;
    std::int64_t start_ns_ = 0;
    double elapsed_s_ = 0.0;
    std::uint64_t engine_start_ = 0;
    std::uint64_t new_start_ = 0;
    std::uint64_t engine_allocs_ = 0;
    std::uint64_t new_allocs_ = 0;
    double items_per_op_ = 0.0;
    double bytes_per_op_ = 0.0;
    std::string skip_reason_;
    std::string error_message_;
    bool loop_ran_ = false;
    bool timing_ = false;
};

// ---------------------------------------------------------------------------
// Optimisation barriers (GCC, Clang, MSVC)
// ---------------------------------------------------------------------------
namespace detail {
// Defined out of line (bench.cpp) so MSVC cannot see through it.
void use_char_pointer(char const volatile* p);
}  // namespace detail

// Forces `value` to be computed and stored (the compiler must assume it is
// read). Use on the result of every timed operation.
template <class T>
inline void do_not_optimize(T const& value) {
#if defined(__clang__)
    asm volatile("" : : "r,m"(value) : "memory");
#elif defined(__GNUC__)
    if constexpr (std::is_trivially_copyable_v<T> && sizeof(T) <= sizeof(void*)) {
        asm volatile("" : : "r,m"(value) : "memory");
    } else {
        asm volatile("" : : "m"(value) : "memory");
    }
#else
    detail::use_char_pointer(&reinterpret_cast<char const volatile&>(value));
    _ReadWriteBarrier();
#endif
}

// Same, and the compiler must assume `value` was modified (no hoisting of
// loads out of the loop).
template <class T>
inline void do_not_optimize(T& value) {
#if defined(__clang__)
    asm volatile("" : "+r,m"(value) : : "memory");
#elif defined(__GNUC__)
    if constexpr (std::is_trivially_copyable_v<T> && sizeof(T) <= sizeof(void*)) {
        asm volatile("" : "+m,r"(value) : : "memory");
    } else {
        asm volatile("" : "+m"(value) : : "memory");
    }
#else
    detail::use_char_pointer(&reinterpret_cast<char const volatile&>(value));
    _ReadWriteBarrier();
#endif
}

// Every pending store is visible to memory (writes are not elided).
inline void clobber_memory() {
#if defined(__GNUC__) || defined(__clang__)
    asm volatile("" : : : "memory");
#else
    _ReadWriteBarrier();
#endif
}

}  // namespace grim_bench

// Defines and registers `void fn(grim_bench::State& state)`; the body follows. Use it inside the
// file's unnamed namespace, so that the function and its registration flag stay local to the file.
#define GRIM_BENCHMARK(fn, name, workload)                                                               \
    void fn(::grim_bench::State& state);                                                                 \
    [[maybe_unused]] const bool fn##_registered_ = ::grim_bench::register_benchmark(name, workload, fn); \
    void fn(::grim_bench::State& state)

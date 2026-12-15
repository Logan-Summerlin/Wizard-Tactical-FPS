// Grimoire micro-benchmark harness: registry, calibration, statistics, the
// command line and the JSON report (see bench.h and tests/bench/README.md).
#include "bench.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <fstream>
#include <regex>
#include <string>
#include <thread>
#include <vector>

#include "engine/core/memory.h"

#if defined(__linux__) || defined(__APPLE__)
#include <sys/utsname.h>
#include <unistd.h>
#endif
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#define GRIM_BENCH_CPUID_GNU 1
#elif (defined(_M_X64) || defined(_M_IX86)) && defined(_MSC_VER)
#define GRIM_BENCH_CPUID_MSVC 1
#endif

#ifndef GRIM_BENCH_BUILD_TYPE
#define GRIM_BENCH_BUILD_TYPE "unknown"
#endif
#ifndef GRIM_BENCH_SANITIZE
#define GRIM_BENCH_SANITIZE ""
#endif
#ifndef GRIM_BENCH_COVERAGE
#define GRIM_BENCH_COVERAGE 0
#endif
#ifndef GRIM_BENCH_FUZZ
#define GRIM_BENCH_FUZZ 0
#endif
#ifndef GRIM_BENCH_CXX_FLAGS
#define GRIM_BENCH_CXX_FLAGS ""
#endif
#ifndef GRIM_BENCH_GIT_SHA
#define GRIM_BENCH_GIT_SHA ""
#endif
#ifndef GRIM_BENCH_EXE_NAME
#define GRIM_BENCH_EXE_NAME "grim_bench"
#endif

namespace grim_bench {

namespace detail {
void use_char_pointer(char const volatile* p) { (void)p; }
}  // namespace detail

namespace {

std::int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

struct Entry {
    const char* name;
    const char* workload;
    BenchFn fn;
};

std::vector<Entry>& registry() {
    static std::vector<Entry> entries;
    return entries;
}

bool valid_name(const char* name) {
    if (!name || !*name) return false;
    for (const char* p = name; *p; ++p) {
        const char c = *p;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                        c == '.' || c == '/' || c == ':' || c == '-';
        if (!ok) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Statistics
// ---------------------------------------------------------------------------
struct Stats {
    double median = 0, mean = 0, p95 = 0, p99 = 0, min = 0, max = 0, stddev = 0, cv = 0;
};

// Linear interpolation between closest ranks (type 7, as numpy's default).
double percentile(const std::vector<double>& sorted, double q) {
    if (sorted.empty()) return 0.0;
    if (sorted.size() == 1) return sorted[0];
    const double pos = q * static_cast<double>(sorted.size() - 1);
    const auto lo = static_cast<std::size_t>(std::floor(pos));
    const std::size_t hi = std::min(lo + 1, sorted.size() - 1);
    const double frac = pos - static_cast<double>(lo);
    return sorted[lo] + (sorted[hi] - sorted[lo]) * frac;
}

Stats compute_stats(std::vector<double> v) {
    Stats s;
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    double sum = 0.0;
    for (double x : v) sum += x;
    s.mean = sum / static_cast<double>(v.size());
    double var = 0.0;
    for (double x : v) var += (x - s.mean) * (x - s.mean);
    // Sample standard deviation (n - 1); 0 for a single sample.
    s.stddev = v.size() > 1 ? std::sqrt(var / static_cast<double>(v.size() - 1)) : 0.0;
    s.cv = s.mean > 0.0 ? s.stddev / s.mean : 0.0;
    s.min = v.front();
    s.max = v.back();
    s.median = percentile(v, 0.5);
    s.p95 = percentile(v, 0.95);
    s.p99 = percentile(v, 0.99);
    return s;
}

// ---------------------------------------------------------------------------
// Machine / build context
// ---------------------------------------------------------------------------
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\n' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

std::string read_first_line(const char* path) {
    std::ifstream f(path);
    std::string line;
    if (f && std::getline(f, line)) return trim(line);
    return {};
}

std::string cpu_model() {
#if defined(GRIM_BENCH_CPUID_GNU) || defined(GRIM_BENCH_CPUID_MSVC)
    unsigned int regs[12] = {};
    bool ok = true;
    for (unsigned int i = 0; i < 3 && ok; ++i) {
#if defined(GRIM_BENCH_CPUID_GNU)
        ok = __get_cpuid(0x80000002u + i, &regs[i * 4], &regs[i * 4 + 1], &regs[i * 4 + 2], &regs[i * 4 + 3]) != 0;
#else
        int r[4] = {};
        __cpuid(r, static_cast<int>(0x80000002u + i));
        for (int k = 0; k < 4; ++k) regs[i * 4 + static_cast<unsigned int>(k)] = static_cast<unsigned int>(r[k]);
#endif
    }
    if (ok) {
        char brand[49] = {};
        std::memcpy(brand, regs, 48);
        const std::string s = trim(brand);
        if (!s.empty()) return s;
    }
#endif
#if defined(__linux__)
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.starts_with("model name") || line.starts_with("Model")) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) return trim(line.substr(colon + 1));
        }
    }
#endif
    return "unknown";
}

std::string os_name() {
#if defined(__linux__) || defined(__APPLE__)
    struct utsname u {};
    if (uname(&u) == 0) return std::string(u.sysname) + " " + u.release + " " + u.machine;
    return "posix";
#elif defined(_WIN32)
    return "Windows";
#else
    return "unknown";
#endif
}

std::string host_name() {
#if defined(__linux__) || defined(__APPLE__)
    char buf[256] = {};
    if (gethostname(buf, sizeof(buf) - 1) == 0) return buf;
#endif
    const char* env = std::getenv("COMPUTERNAME");
    return env ? env : "unknown";
}

std::string compiler_name() {
#if defined(__clang__)
    return "clang";
#elif defined(__GNUC__)
    return "gcc";
#elif defined(_MSC_VER)
    return "msvc";
#else
    return "unknown";
#endif
}

std::string compiler_version() {
    char buf[64];
#if defined(__clang__)
    std::snprintf(buf, sizeof(buf), "%d.%d.%d", __clang_major__, __clang_minor__, __clang_patchlevel__);
#elif defined(__GNUC__)
    std::snprintf(buf, sizeof(buf), "%d.%d.%d", __GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
    std::snprintf(buf, sizeof(buf), "%d", _MSC_FULL_VER);
#else
    std::snprintf(buf, sizeof(buf), "unknown");
#endif
    return buf;
}

bool sanitized_build() {
    // NOLINTNEXTLINE(readability-simplify-boolean-expr): the returns below depend on the compiler's sanitizer macros
    if (std::strlen(GRIM_BENCH_SANITIZE) > 0) return true;
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    return true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer)
    return true;
#endif
#endif
    return false;
}

bool ndebug_build() {
#if defined(NDEBUG)
    return true;
#else
    return false;
#endif
}

std::string iso_time_utc() {
    const std::time_t t = std::time(nullptr);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
    return buf;
}

// ---------------------------------------------------------------------------
// JSON output
// ---------------------------------------------------------------------------
std::string json_str(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (u < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", u);
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    out += "\"";
    return out;
}

std::string json_num(double v) {
    if (!std::isfinite(v)) return "null";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    return buf;
}

// ---------------------------------------------------------------------------
// Running
// ---------------------------------------------------------------------------
struct Options {
    std::string filter;
    std::string json_path;
    int samples = 15;
    double min_time = 0.1;  // seconds per sample
    bool list = false;
    bool quiet = false;
};

struct Result {
    const Entry* entry = nullptr;
    std::uint64_t iterations = 0;  // per sample
    std::vector<double> sample_ns;
    Stats stats;
    double engine_allocs_per_op = 0.0;
    double new_allocs_per_op = 0.0;
    double items_per_op = 0.0;
    double bytes_per_op = 0.0;
    double total_seconds = 0.0;
    std::string skipped;
    std::string error;
};

struct RunOnce {
    double seconds = 0.0;
    std::uint64_t engine_allocs = 0;
    std::uint64_t new_allocs = 0;
    double items_per_op = 0.0;
    double bytes_per_op = 0.0;
    std::string skipped;
    std::string error;
};

RunOnce run_once(const Entry& e, std::uint64_t iterations) {
    State st(iterations);
    RunOnce r;
    try {
        e.fn(st);
    } catch (const std::exception& ex) {
        r.error = std::string("exception: ") + ex.what();
        return r;
    }
    if (!st.error_message().empty()) {
        r.error = st.error_message();
        return r;
    }
    if (!st.skip_reason().empty()) {
        r.skipped = st.skip_reason();
        return r;
    }
    if (!st.loop_ran()) {
        r.error = "the benchmark body never ran its timed loop (for (auto _ : state))";
        return r;
    }
    r.seconds = st.elapsed_seconds();
    r.engine_allocs = st.engine_allocs();
    r.new_allocs = st.new_allocs();
    r.items_per_op = st.items_per_op();
    r.bytes_per_op = st.bytes_per_op();
    return r;
}

Result run_benchmark(const Entry& e, const Options& opt) {
    Result res;
    res.entry = &e;
    const std::int64_t t0 = now_ns();
    const double target = opt.min_time;

    // Calibration: grow the iteration count until one run takes at least half
    // the target, then scale it to the target.
    std::uint64_t n = 1;
    RunOnce r;
    for (;;) {
        r = run_once(e, n);
        if (!r.error.empty()) {
            res.error = r.error;
            return res;
        }
        if (!r.skipped.empty()) {
            res.skipped = r.skipped;
            return res;
        }
        if (r.seconds >= target * 0.5 || n >= (1ull << 40)) break;
        double mult = r.seconds > 1e-7 ? (target * 1.2) / r.seconds : 100.0;
        mult = std::clamp(mult, 2.0, 100.0);
        n = static_cast<std::uint64_t>(std::ceil(static_cast<double>(n) * mult));
    }
    if (r.seconds > 0.0) {
        const double scaled = std::round(static_cast<double>(n) * target / r.seconds);
        n = scaled < 1.0 ? 1 : static_cast<std::uint64_t>(scaled);
    }
    res.iterations = n;

    // Warm-up: one untimed run at the final count (caches, branch predictors, page faults).
    r = run_once(e, n);
    if (!r.error.empty()) {
        res.error = r.error;
        return res;
    }

    std::uint64_t engine_allocs = 0, new_allocs = 0, total_iters = 0;
    for (int s = 0; s < opt.samples; ++s) {
        r = run_once(e, n);
        if (!r.error.empty()) {
            res.error = r.error;
            return res;
        }
        res.sample_ns.push_back(r.seconds * 1e9 / static_cast<double>(n));
        engine_allocs += r.engine_allocs;
        new_allocs += r.new_allocs;
        total_iters += n;
        res.items_per_op = r.items_per_op;
        res.bytes_per_op = r.bytes_per_op;
    }
    res.stats = compute_stats(res.sample_ns);
    res.engine_allocs_per_op =
        total_iters ? static_cast<double>(engine_allocs) / static_cast<double>(total_iters) : 0.0;
    res.new_allocs_per_op = total_iters ? static_cast<double>(new_allocs) / static_cast<double>(total_iters) : 0.0;
    res.total_seconds = static_cast<double>(now_ns() - t0) * 1e-9;
    return res;
}

void print_usage() {
    std::printf(
        "usage: %s [--filter REGEX] [--samples N] [--min-time S] [--json PATH] [--list] [--quiet]\n"
        "  --filter REGEX  run benchmarks whose name matches (ECMAScript regex, search)\n"
        "  --samples N     measured samples per benchmark (default 15)\n"
        "  --min-time S    target seconds per sample; iterations are calibrated to it (default 0.1)\n"
        "  --json PATH     write the results as JSON (tests/bench/README.md)\n"
        "  --list          print every benchmark name and workload, run nothing\n"
        "  --quiet         no per-benchmark lines\n"
        "Exit status: 0 ok, 1 a benchmark failed, 2 usage error.\n",
        GRIM_BENCH_EXE_NAME);
}

std::string format_ns(double ns) {
    char buf[32];
    if (ns >= 1e6) {
        std::snprintf(buf, sizeof(buf), "%.3f ms", ns * 1e-6);
    } else if (ns >= 1e3) {
        std::snprintf(buf, sizeof(buf), "%.3f us", ns * 1e-3);
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f ns", ns);
    }
    return buf;
}

double loadavg_1m() {
#if defined(__linux__)
    const std::string s = read_first_line("/proc/loadavg");
    if (!s.empty()) return std::atof(s.c_str());
#endif
    return -1.0;
}

void write_json(const std::string& path, const Options& opt, const std::vector<Result>& results, double load_before,
                double load_after, double wall_seconds) {
    std::string j;
    j += "{\n";
    j += "  \"schema\": \"grim-bench-1\",\n";
    j += "  \"executable\": " + json_str(GRIM_BENCH_EXE_NAME) + ",\n";
    const char* sha_env = std::getenv("GRIM_BENCH_GIT_SHA");
    std::string governor;
#if defined(__linux__)
    governor = read_first_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor");
#endif
    j += "  \"context\": {\n";
    j += "    \"date_utc\": " + json_str(iso_time_utc()) + ",\n";
    j += "    \"host\": " + json_str(host_name()) + ",\n";
    j += "    \"cpu_model\": " + json_str(cpu_model()) + ",\n";
    j += "    \"cpu_logical_cores\": " + std::to_string(std::thread::hardware_concurrency()) + ",\n";
    j += "    \"cpu_governor\": " + json_str(governor) + ",\n";
    j += "    \"os\": " + json_str(os_name()) + ",\n";
    j += "    \"loadavg_1m_before\": " + json_num(load_before) + ",\n";
    j += "    \"loadavg_1m_after\": " + json_num(load_after) + ",\n";
    j += "    \"compiler\": " + json_str(compiler_name()) + ",\n";
    j += "    \"compiler_version\": " + json_str(compiler_version()) + ",\n";
    j += "    \"build_type\": " + json_str(GRIM_BENCH_BUILD_TYPE) + ",\n";
    j += "    \"cxx_flags\": " + json_str(GRIM_BENCH_CXX_FLAGS) + ",\n";
    j += std::string("    \"ndebug\": ") + (ndebug_build() ? "true" : "false") + ",\n";
    j += "    \"sanitize\": " + json_str(GRIM_BENCH_SANITIZE) + ",\n";
    j += std::string("    \"sanitized\": ") + (sanitized_build() ? "true" : "false") + ",\n";
    j += std::string("    \"coverage\": ") + (GRIM_BENCH_COVERAGE ? "true" : "false") + ",\n";
    j += std::string("    \"fuzz\": ") + (GRIM_BENCH_FUZZ ? "true" : "false") + ",\n";
    j += "    \"git_sha\": " + json_str(sha_env && *sha_env ? sha_env : GRIM_BENCH_GIT_SHA) + ",\n";
    j += std::string("    \"git_sha_source\": ") + (sha_env && *sha_env ? "\"environment\"" : "\"configure\"") + ",\n";
    j += "    \"samples\": " + std::to_string(opt.samples) + ",\n";
    j += "    \"min_time_s\": " + json_num(opt.min_time) + ",\n";
    j += "    \"filter\": " + json_str(opt.filter) + ",\n";
    j += "    \"wall_seconds\": " + json_num(wall_seconds) + "\n";
    j += "  },\n";
    j += "  \"benchmarks\": [";
    bool first = true;
    for (const Result& r : results) {
        j += first ? "\n" : ",\n";
        first = false;
        j += "    {\"name\": " + json_str(r.entry->name) + ", \"workload\": " + json_str(r.entry->workload);
        if (!r.error.empty()) {
            j += ", \"error\": " + json_str(r.error) + "}";
            continue;
        }
        if (!r.skipped.empty()) {
            j += ", \"skipped\": " + json_str(r.skipped) + "}";
            continue;
        }
        const Stats& s = r.stats;
        j += ",\n     \"iterations\": " + std::to_string(r.iterations) +
             ", \"samples\": " + std::to_string(r.sample_ns.size()) +
             ", \"total_seconds\": " + json_num(r.total_seconds);
        j += ",\n     \"ns_per_op\": {\"median\": " + json_num(s.median) + ", \"mean\": " + json_num(s.mean) +
             ", \"p95\": " + json_num(s.p95) + ", \"p99\": " + json_num(s.p99) + ", \"min\": " + json_num(s.min) +
             ", \"max\": " + json_num(s.max) + ", \"stddev\": " + json_num(s.stddev) + ", \"cv\": " + json_num(s.cv) +
             "}";
        j += ",\n     \"engine_allocs_per_op\": " + json_num(r.engine_allocs_per_op) +
             ", \"new_allocs_per_op\": " + json_num(r.new_allocs_per_op);
        if (r.items_per_op > 0.0) {
            j += ", \"items_per_op\": " + json_num(r.items_per_op) +
                 ", \"ns_per_item_median\": " + json_num(s.median / r.items_per_op);
        }
        if (r.bytes_per_op > 0.0) {
            j += ", \"bytes_per_op\": " + json_num(r.bytes_per_op) +
                 ", \"mb_per_s_median\": " + json_num(s.median > 0 ? r.bytes_per_op / s.median * 1e3 : 0.0);
        }
        j += ",\n     \"sample_ns\": [";
        for (std::size_t i = 0; i < r.sample_ns.size(); ++i) {
            if (i) j += ", ";
            j += json_num(r.sample_ns[i]);
        }
        j += "]}";
    }
    j += "\n  ]\n}\n";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "%s: cannot write %s\n", GRIM_BENCH_EXE_NAME, path.c_str());
        return;
    }
    std::fwrite(j.data(), 1, j.size(), f);
    std::fclose(f);
}

int run_main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need_value = [&](const char* flag) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s: %s needs a value\n", GRIM_BENCH_EXE_NAME, flag);
                return nullptr;
            }
            return argv[++i];
        };
        if (a == "--filter") {
            const char* v = need_value("--filter");
            if (!v) return 2;
            opt.filter = v;
        } else if (a == "--samples") {
            const char* v = need_value("--samples");
            if (!v) return 2;
            opt.samples = std::atoi(v);
            if (opt.samples < 1 || opt.samples > 10000) {
                std::fprintf(stderr, "%s: --samples must be 1..10000\n", GRIM_BENCH_EXE_NAME);
                return 2;
            }
        } else if (a == "--min-time") {
            const char* v = need_value("--min-time");
            if (!v) return 2;
            opt.min_time = std::atof(v);
            if (!(opt.min_time > 0.0) || opt.min_time > 60.0) {
                std::fprintf(stderr, "%s: --min-time must be in (0, 60] seconds\n", GRIM_BENCH_EXE_NAME);
                return 2;
            }
        } else if (a == "--json") {
            const char* v = need_value("--json");
            if (!v) return 2;
            opt.json_path = v;
        } else if (a == "--list") {
            opt.list = true;
        } else if (a == "--quiet" || a == "-q") {
            opt.quiet = true;
        } else if (a == "--help" || a == "-h") {
            print_usage();
            return 0;
        } else {
            std::fprintf(stderr, "%s: unknown argument '%s'\n", GRIM_BENCH_EXE_NAME, a.c_str());
            print_usage();
            return 2;
        }
    }

    std::vector<const Entry*> selected;
    {
        std::regex rx;
        try {
            rx = std::regex(opt.filter.empty() ? std::string(".*") : opt.filter, std::regex::ECMAScript);
        } catch (const std::regex_error& ex) {
            std::fprintf(stderr, "%s: bad --filter regex: %s\n", GRIM_BENCH_EXE_NAME, ex.what());
            return 2;
        }
        for (const Entry& e : registry()) {
            if (std::regex_search(e.name, rx)) selected.push_back(&e);
        }
        std::sort(selected.begin(), selected.end(),
                  [](const Entry* x, const Entry* y) { return std::strcmp(x->name, y->name) < 0; });
    }
    if (opt.list) {
        for (const Entry* e : selected) std::printf("%-44s %s\n", e->name, e->workload);
        return 0;
    }
    if (selected.empty()) {
        std::fprintf(stderr, "%s: no benchmark matches '%s'\n", GRIM_BENCH_EXE_NAME, opt.filter.c_str());
        return 2;
    }

    const double load_before = loadavg_1m();
    const std::int64_t t0 = now_ns();
    std::vector<Result> results;
    int failures = 0;
    if (!opt.quiet) {
        std::printf("%-44s %12s %12s %7s %10s %9s\n", "benchmark", "median", "p95", "cv", "allocs/op", "iters");
    }
    for (const Entry* e : selected) {
        Result r = run_benchmark(*e, opt);
        if (!r.error.empty()) {
            ++failures;
            std::printf("%-44s ERROR: %s\n", e->name, r.error.c_str());
        } else if (!r.skipped.empty()) {
            std::printf("%-44s SKIPPED: %s\n", e->name, r.skipped.c_str());
        } else if (!opt.quiet) {
            std::printf("%-44s %12s %12s %6.1f%% %10.3g %9llu\n", e->name, format_ns(r.stats.median).c_str(),
                        format_ns(r.stats.p95).c_str(), r.stats.cv * 100.0,
                        r.engine_allocs_per_op + r.new_allocs_per_op, static_cast<unsigned long long>(r.iterations));
        }
        std::fflush(stdout);
        results.push_back(std::move(r));
    }
    const double wall = static_cast<double>(now_ns() - t0) * 1e-9;
    if (!opt.json_path.empty()) write_json(opt.json_path, opt, results, load_before, loadavg_1m(), wall);
    std::printf("%s: %zu benchmark(s), %d failed, %.1f s\n", GRIM_BENCH_EXE_NAME, results.size(), failures, wall);
    return failures ? 1 : 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
bool register_benchmark(const char* name, const char* workload, BenchFn fn) {
    if (!valid_name(name) || !fn) {
        std::fprintf(stderr, "grim_bench: invalid benchmark registration '%s'\n", name ? name : "(null)");
        std::abort();
    }
    for (const Entry& e : registry()) {
        if (std::strcmp(e.name, name) == 0) {
            std::fprintf(stderr, "grim_bench: duplicate benchmark name '%s'\n", name);
            std::abort();
        }
    }
    registry().push_back(Entry{name, workload ? workload : "", fn});
    return true;
}

std::uint64_t engine_alloc_count() {
    std::uint64_t n = 0;
    for (grim::usize t = 0; t < grim::kMemTagCount; ++t) {
        n += static_cast<std::uint64_t>(grim::mem_stats(static_cast<grim::MemTag>(t)).total_allocs);
    }
    return n;
}

State::Iterator State::begin() {
    loop_ran_ = true;
    timing_ = true;
    engine_start_ = engine_alloc_count();
    new_start_ = new_alloc_count();
    start_ns_ = now_ns();
    return Iterator(this, iterations_);
}

void State::finish_timing() {
    if (!timing_) return;
    const std::int64_t end = now_ns();
    timing_ = false;
    elapsed_s_ = static_cast<double>(end - start_ns_) * 1e-9;
    engine_allocs_ = engine_alloc_count() - engine_start_;
    new_allocs_ = new_alloc_count() - new_start_;
}

void State::skip(const char* reason) { skip_reason_ = reason ? reason : "skipped"; }
void State::error(const char* message) { error_message_ = message ? message : "error"; }
void State::error(const std::string& message) { error_message_ = message; }

}  // namespace grim_bench

int main(int argc, char** argv) { return grim_bench::run_main(argc, argv); }

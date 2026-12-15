#include "tools/grimc/grimc_common.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace grimc {

namespace {
bool g_quiet = false;
int g_warnings = 0;
std::vector<std::string>* g_capture = nullptr;

GRIM_PRINTF_FMT(1, 0) std::string vformat(const char* fmt, va_list args) {
    va_list copy;
    va_copy(copy, args);
    const int n = std::vsnprintf(nullptr, 0, fmt, copy);
    va_end(copy);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    std::vsnprintf(s.data(), s.size() + 1, fmt, args);
    return s;
}
}  // namespace

void fail(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::string msg = vformat(fmt, args);
    va_end(args);
    throw Error(msg);
}

std::string format(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::string s = vformat(fmt, args);
    va_end(args);
    return s;
}

void note(const char* fmt, ...) {
    if (g_quiet) return;
    va_list args;
    va_start(args, fmt);
    std::string s = vformat(fmt, args);
    va_end(args);
    std::fprintf(stdout, "%s\n", s.c_str());
    std::fflush(stdout);
}

void warn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::string s = vformat(fmt, args);
    va_end(args);
    ++g_warnings;
    if (g_capture) g_capture->push_back(s);
    if (!g_quiet || !g_capture) {
        std::fprintf(stderr, "warning: %s\n", s.c_str());
        std::fflush(stderr);
    }
}

void set_quiet(bool q) { g_quiet = q; }
bool quiet() { return g_quiet; }
int warning_count() { return g_warnings; }
void reset_warning_count() { g_warnings = 0; }
void set_warning_capture(std::vector<std::string>* sink) { g_capture = sink; }

std::vector<u8> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot open '%s'", path.string().c_str());
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) fail("cannot read '%s'", path.string().c_str());
    in.seekg(0, std::ios::beg);
    std::vector<u8> data(static_cast<size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(data.data()), size))
        fail("cannot read '%s'", path.string().c_str());
    return data;
}

std::string read_text_file(const fs::path& path) {
    const std::vector<u8> bytes = read_file(path);
    return std::string(bytes.begin(), bytes.end());
}

void write_file(const fs::path& path, const void* data, size_t size) {
    if (path.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) fail("cannot write '%s'", path.string().c_str());
    if (size > 0) out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    if (!out) fail("error writing '%s'", path.string().c_str());
}

std::string to_lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string_view trim_view(std::string_view s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::vector<std::string_view> split_ws(std::string_view s) {
    std::vector<std::string_view> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
        const size_t start = i;
        while (i < s.size() && !(s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
        if (i > start) out.push_back(s.substr(start, i - start));
    }
    return out;
}

bool starts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

bool parse_double(std::string_view s, double* out) {
    s = trim_view(s);
    if (s.empty() || s.size() > 64) return false;
    char buf[72];
    std::memcpy(buf, s.data(), s.size());
    buf[s.size()] = '\0';
    char* end = nullptr;
    const double v = std::strtod(buf, &end);
    if (end != buf + s.size() || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

bool parse_int(std::string_view s, int* out) {
    double d = 0;
    if (!parse_double(s, &d) || d != std::floor(d) || d < -2147483648.0 || d > 2147483647.0) return false;
    *out = static_cast<int>(d);
    return true;
}

bool parse_doubles(std::string_view s, double* out, int n) {
    const auto parts = split_ws(s);
    if (static_cast<int>(parts.size()) != n) return false;
    for (int i = 0; i < n; ++i) {
        if (!parse_double(parts[static_cast<size_t>(i)], &out[i])) return false;
    }
    return true;
}

std::string fmt_num(double x) {
    if (std::fabs(x - std::round(x)) < 1e-9) {
        const long long r = std::llround(x);
        return r == 0 ? "0" : std::to_string(r);
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6f", x);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0" || s.empty()) return "0";
    return s;
}

DPlane snap_plane(DPlane p) {
    constexpr double kNormalEps = 1e-6;
    constexpr double kDistEps = 1e-4;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(std::fabs(p.normal[i]) - 1.0) < kNormalEps) {
            const double sign = p.normal[i] > 0 ? 1.0 : -1.0;
            p.normal = DVec3();
            p.normal[i] = sign;
            break;
        }
    }
    const double r = std::round(p.dist);
    if (std::fabs(p.dist - r) < kDistEps) p.dist = r;
    if (p.dist == 0.0) p.dist = 0.0;  // no -0
    return p;
}

}  // namespace grimc

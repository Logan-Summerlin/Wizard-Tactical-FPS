// Fuzz target: `texc --info` (tools/texc/cli.cpp): texc's own .gtex reader
// (header checks, per-mip size validation) and its reference BC1/BC3/BC4
// decoders (decode_level), plus the PNG preview sheet of `--png`. stb_image
// and stb_image_write are third party.
//
// Input: a .gtex file. It is written to a private temporary directory (the
// only filesystem access) and run through texc::run({"texc", "--info", f,
// "--png", p}). texc catches std::exception inside run(), so an unexpected
// exception would be swallowed: every error message must therefore come from
// texc's own validation, which always names the input file; anything else
// (std::bad_alloc, std::length_error, ...) aborts as a finding.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

#include "tests/fuzz/fuzz_common.h"
#include "tools/texc/texc.h"

namespace {

namespace fs = std::filesystem;

void check(bool ok) {
    if (!ok) std::abort();
}

fs::path g_dir;
std::string g_input;
std::string g_png;

void remove_dir() {
    std::error_code ec;
    if (!g_dir.empty()) fs::remove_all(g_dir, ec);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    static std::atomic<int> counter{0};
    g_dir = fs::temp_directory_path() /
            ("grim_fuzz_texc_" + std::to_string(stamp) + "_" + std::to_string(counter.fetch_add(1)));
    std::error_code ec;
    fs::create_directories(g_dir, ec);
    if (ec) std::abort();
    g_input = (g_dir / "input.gtex").string();
    g_png = (g_dir / "preview.png").string();
    std::atexit(&remove_dir);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    {
        std::ofstream f(g_input, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!f) std::abort();
    }
    const char* args[] = {"texc", "--info", g_input.c_str(), "--png", g_png.c_str()};
    std::ostringstream out;
    std::ostringstream err;
    const int rc = texc::run(5, args, out, err);
    if (rc != 0) {
        const std::string msg = err.str();
        check(msg.find(g_input + ":") != std::string::npos);  // texc's own validation, not a stray exception
    }
    std::error_code ec;
    fs::remove(g_png, ec);
    return 0;
}

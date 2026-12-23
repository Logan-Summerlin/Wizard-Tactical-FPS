// Fuzz target: `texc --info --png` (tools/texc/cli.cpp): texc's own .gtex reader, its reference BC decoders and the PNG
// preview sheet. Input: a .gtex file.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "tests/fuzz/fuzz_common.h"
#include "tools/texc/texc.h"

namespace {

namespace fs = std::filesystem;
using grim_fuzz::check;

fs::path g_dir;

void remove_dir() {
    std::error_code ec;
    fs::remove_all(g_dir, ec);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    g_dir = fs::temp_directory_path() / ("grim_fuzz_texc_" + std::to_string(stamp));
    std::error_code ec;
    check(fs::create_directories(g_dir, ec));
    std::atexit(&remove_dir);
    return grim_fuzz::init_logging();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string input = (g_dir / "input.gtex").string();
    const std::string png = (g_dir / "preview.png").string();
    {
        std::ofstream f(input, std::ios::binary | std::ios::trunc);
        f << grim_fuzz::as_text(data, size);
        check(static_cast<bool>(f));
    }
    const char* args[] = {"texc", "--info", input.c_str(), "--png", png.c_str()};
    std::ostringstream out;
    std::ostringstream err;
    if (texc::run(5, args, out, err) != 0) {
        check(err.str().find(input + ":") != std::string::npos);  // texc's own validation, not a stray exception
    }
    std::error_code ec;
    fs::remove(png, ec);
    return 0;
}

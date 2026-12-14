// pakc: .gpk pack builder and inspector. See tools/pakc/pakc.h for the
// commands and docs/design/fs.md for the format and the VFS.
#include <exception>
#include <iostream>

#include "engine/core/log.h"
#include "tools/pakc/pakc.h"

int main(int argc, char** argv) {
    // Engine log output (e.g. mmap fallbacks) goes to the standard streams.
    grim::log_set_colors(false);
    try {
        const int code = pakc::run(argc, argv, std::cout, std::cerr);
        std::cout.flush();
        return code;
    } catch (const std::exception& e) {
        std::cerr << "pakc: " << e.what() << "\n";
        return pakc::kExitError;
    }
}

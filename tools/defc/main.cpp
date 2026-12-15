// defc: the definition compiler. See tools/defc/defc.h for the commands and
// docs/design/entity-schema.md for the schema.
#include <exception>
#include <iostream>

#include "engine/core/log.h"
#include "tools/defc/defc.h"

int main(int argc, char** argv) {
    grim::log_set_colors(false);
    try {
        const int code = defc::run(argc, argv, std::cout, std::cerr);
        std::cout.flush();
        return code;
    } catch (const std::exception& e) {
        std::cerr << "defc: " << e.what() << "\n";
        return defc::kExitError;
    }
}

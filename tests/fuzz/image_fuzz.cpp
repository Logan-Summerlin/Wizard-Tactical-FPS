// Fuzz target: source image decoding (engine/render/texture_codec.h image_decode_rgba8: the dev-build fallback that
// loads textures/x.png or .tga when no .gtex exists). Input: an image file (PNG, TGA, BMP, ... whatever stb_image
// accepts).
#include <cstdint>
#include <cstdlib>

#include "engine/render/texture_codec.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

// Decode limit for fuzzing. A 1024 limit keeps the limit path covered (anything larger is rejected before decoding)
// without the cost.
constexpr int kFuzzMaxSize = 1024;

void check(bool ok) {
    if (!ok) std::abort();
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim::DecodedImage img;
    if (!grim::image_decode_rgba8(size ? data : nullptr, size, "fuzz.img", grim::MemTag::Temp, &img, kFuzzMaxSize)) {
        check(img.pixels.empty() && img.width == 0 && img.height == 0);
        return 0;
    }
    check(img.width >= 1 && img.width <= kFuzzMaxSize && img.height >= 1 && img.height <= kFuzzMaxSize);
    check(img.pixels.size() == static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 4u);
    bool alpha = false;
    for (size_t i = 3; i < img.pixels.size(); i += 4) alpha = alpha || img.pixels[i] != 255;
    check(alpha == img.has_alpha);
    return 0;
}

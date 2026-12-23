// Fuzz target: image_decode_rgba8 (engine/render/texture_codec.h), our wrapper around stb_image. Input: an image file
// (PNG, TGA, BMP, ...).
#include "engine/render/texture_codec.h"
#include "tests/fuzz/fuzz_common.h"

using namespace grim_fuzz;

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    constexpr int kMaxSize = 1024;  // covers the limit path and keeps large images cheap
    grim::DecodedImage img;
    if (!grim::image_decode_rgba8(size ? data : nullptr, size, "fuzz.img", grim::MemTag::Temp, &img, kMaxSize)) {
        check(img.pixels.empty() && img.width == 0 && img.height == 0);
        return 0;
    }
    check(img.width >= 1 && img.width <= kMaxSize && img.height >= 1 && img.height <= kMaxSize);
    check(img.pixels.size() == static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 4u);
    bool alpha = false;
    for (size_t i = 3; i < img.pixels.size(); i += 4) alpha = alpha || img.pixels[i] != 255;
    check(alpha == img.has_alpha);
    return 0;
}

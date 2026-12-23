// Fuzz target: .gtex parsing and the CPU texture path behind it (engine/render/texture_codec.h; no GPU): BC decoding and
// mip generation. Input: a .gtex image.
#include <algorithm>
#include <vector>

#include "engine/formats/gtex.h"
#include "engine/render/texture_codec.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

// Decodes one mip level (block formats) and derives smaller ones from it.
void use_level(const GtexImage& img, i32 face, i32 mip) {
    const i32 w = std::max(img.width >> mip, 1);
    const i32 h = std::max(img.height >> mip, 1);
    const u8* pixels = img.data[face][mip];
    const u32 bytes = img.size[face][mip];
    check(bytes > 0 && bytes == gtex_mip_bytes(img.format, w, h));
    const i32 channels = (img.format == gtex::kFormatBC4 || img.format == gtex::kFormatR8) ? 1 : 4;
    std::vector<u8> decoded(static_cast<usize>(w) * static_cast<usize>(h) * static_cast<usize>(channels));
    if (gtex_format_is_bc(img.format)) {
        // Wrong sizes are rejected, not overrun.
        check(!bc_decode_image(img.format, pixels, bytes, w, h, decoded.data(), decoded.size() - 1));
        check(!bc_decode_image(img.format, pixels, bytes - 1, w, h, decoded.data(), decoded.size()));
        check(bc_decode_image(img.format, pixels, bytes, w, h, decoded.data(), decoded.size()));
        pixels = decoded.data();
    }
    const bool srgb = (img.header.flags & gtex::kFlagSrgb) != 0;
    std::vector<u8> half(static_cast<usize>(std::max(w / 2, 1)) * static_cast<usize>(std::max(h / 2, 1)) *
                         static_cast<usize>(channels));
    mip_downsample(pixels, w, h, channels, srgb, half.data());
    if (mip != 0 || face != 0) return;
    Array<u8> chain(MemTag::Temp);
    i32 count = 0;
    if (mip_build_chain(pixels, w, h, channels, srgb, kTextureMaxMips, MemTag::Temp, &chain, &count)) {
        check(count >= 1 && count <= texture_full_mip_count(w, h));
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    GtexImage img;
    if (!gtex_parse(size ? data : nullptr, size, "fuzz.gtex", &img)) return 0;
    check(img.width >= 1 && img.width <= kTextureMaxSize && img.height >= 1 && img.height <= kTextureMaxSize);
    check(img.mip_count >= 1 && img.mip_count <= texture_full_mip_count(img.width, img.height));
    check(img.face_count == 1 || img.face_count == 6);
    check(gtex_format_name(img.format) != nullptr);
    for (i32 face = 0; face < img.face_count; ++face) {
        for (i32 mip = 0; mip < img.mip_count; ++mip) {
            check(img.data[face][mip] >= data && img.data[face][mip] + img.size[face][mip] <= data + size);
            use_level(img, face, mip);
        }
    }
    return 0;
}

// Fuzz target: .gtex parsing and the CPU texture path behind it
// (engine/render/texture_codec.h; client module, no GPU).
//
// Input: a .gtex image. On a successful parse every mip of every face must
// lie inside the input and have exactly gtex_mip_bytes() bytes; BC mips are
// decoded with bc_decode_image (the fallback for GPUs without S3TC/RGTC),
// uncompressed / decoded mips are downsampled with mip_downsample, and a
// full chain is rebuilt from mip 0 with mip_build_chain (what the loader
// does for textures without stored mips).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "engine/formats/gtex.h"
#include "engine/render/texture_codec.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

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
    GtexImage img;
    if (!gtex_parse(size ? data : nullptr, size, "fuzz.gtex", &img)) return 0;
    check(img.width >= 1 && img.width <= kTextureMaxSize && img.height >= 1 && img.height <= kTextureMaxSize);
    check(img.mip_count >= 1 && img.mip_count <= texture_full_mip_count(img.width, img.height));
    check(img.face_count == 1 || img.face_count == 6);
    check(gtex_format_name(img.format) != nullptr);

    std::vector<u8> decoded;
    std::vector<u8> half;
    const bool bc = gtex_format_is_bc(img.format);
    const i32 channels = (img.format == gtex::kFormatBC4 || img.format == gtex::kFormatR8) ? 1 : 4;
    const bool srgb = (img.header.flags & gtex::kFlagSrgb) != 0;
    for (i32 face = 0; face < img.face_count; ++face) {
        for (i32 mip = 0; mip < img.mip_count; ++mip) {
            const i32 w = (img.width >> mip) > 0 ? (img.width >> mip) : 1;
            const i32 h = (img.height >> mip) > 0 ? (img.height >> mip) : 1;
            const u8* src = img.data[face][mip];
            const u32 bytes = img.size[face][mip];
            check(bytes == gtex_mip_bytes(img.format, w, h));
            check(src >= data && src + bytes <= data + size);
            const usize texels = static_cast<usize>(w) * static_cast<usize>(h);
            const u8* pixels = src;
            if (bc) {
                decoded.assign(texels * static_cast<usize>(channels), 0);
                check(bc_decode_image(img.format, src, bytes, w, h, decoded.data(), decoded.size()));
                // Wrong sizes are rejected, not overrun.
                check(!bc_decode_image(img.format, src, bytes, w, h, decoded.data(), decoded.size() - 1));
                if (bytes > 0)
                    check(!bc_decode_image(img.format, src, bytes - 1, w, h, decoded.data(), decoded.size()));
                pixels = decoded.data();
            }
            const i32 hw = w / 2 > 0 ? w / 2 : 1;
            const i32 hh = h / 2 > 0 ? h / 2 : 1;
            half.assign(static_cast<usize>(hw) * static_cast<usize>(hh) * static_cast<usize>(channels), 0);
            mip_downsample(pixels, w, h, channels, srgb, half.data());
            if (mip == 0 && face == 0) {
                Array<u8> chain(MemTag::Temp);
                i32 count = 0;
                if (mip_build_chain(pixels, w, h, channels, srgb, kTextureMaxMips, MemTag::Temp, &chain, &count)) {
                    check(count >= 1 && count <= texture_full_mip_count(w, h));
                }
            }
        }
    }
    return 0;
}

// texc: the texture pipeline (format choice, resize, palette, gamma-correct
// mips with alpha-coverage preservation), block compression and .gtex output.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

#include "rgbcx.h"
#include "tools/texc/texc.h"

namespace texc {

namespace gtex = grim::gtex;

namespace {

void init_rgbcx() {
    static std::once_flag once;
    std::call_once(once, [] { rgbcx::init(rgbcx::bc1_approx_mode::cBC1Ideal); });
}

bool starts_with(const std::string& s, const char* prefix) { return s.starts_with(prefix); }
bool ends_with(const std::string& s, const char* suffix) {
    const size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

// 4x4 block at (bx, by) with edges replicated (for mips smaller than 4).
void gather_block(const Image& img, int bx, int by, uint8_t out[64]) {
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const int sx = std::min(bx * 4 + x, img.width - 1);
            const int sy = std::min(by * 4 + y, img.height - 1);
            std::memcpy(out + (y * 4 + x) * 4, img.px(sx, sy), 4);
        }
    }
}

uint8_t to_gtex_format(Format f) {
    switch (f) {
        case Format::BC1: return gtex::kFormatBC1;
        case Format::BC3: return gtex::kFormatBC3;
        case Format::BC4: return gtex::kFormatBC4;
        case Format::R8: return gtex::kFormatR8;
        default: return gtex::kFormatRGBA8;
    }
}

}  // namespace

const char* format_name(Format f) {
    switch (f) {
        case Format::Auto: return "auto";
        case Format::BC1: return "bc1";
        case Format::BC3: return "bc3";
        case Format::BC4: return "bc4";
        case Format::RGBA8: return "rgba8";
        case Format::R8: return "r8";
    }
    return "?";
}

Format gtex_to_format(uint8_t f) {
    switch (f) {
        case gtex::kFormatBC1: return Format::BC1;
        case gtex::kFormatBC3: return Format::BC3;
        case gtex::kFormatBC4: return Format::BC4;
        case gtex::kFormatR8: return Format::R8;
        case gtex::kFormatRGBA8: return Format::RGBA8;
        default: return Format::Auto;
    }
}

size_t mip_bytes(Format f, int w, int h) {
    const size_t bw = static_cast<size_t>(std::max(1, (w + 3) / 4));
    const size_t bh = static_cast<size_t>(std::max(1, (h + 3) / 4));
    switch (f) {
        case Format::BC1:
        case Format::BC4: return bw * bh * 8;
        case Format::BC3: return bw * bh * 16;
        case Format::RGBA8: return static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
        case Format::R8: return static_cast<size_t>(w) * static_cast<size_t>(h);
        default: return 0;
    }
}

std::vector<uint8_t> encode_level(const Image& img, Format f, int bc_level) {
    std::vector<uint8_t> out(mip_bytes(f, img.width, img.height));
    const uint32_t level = static_cast<uint32_t>(std::clamp(bc_level, 0, static_cast<int>(rgbcx::MAX_LEVEL)));
    switch (f) {
        case Format::RGBA8:
            std::memcpy(out.data(), img.rgba.data(), out.size());
            return out;
        case Format::R8:
            for (size_t i = 0; i < out.size(); ++i) out[i] = img.rgba[i * 4];
            return out;
        default: break;
    }
    init_rgbcx();
    const int bw = std::max(1, (img.width + 3) / 4), bh = std::max(1, (img.height + 3) / 4);
    const size_t block_size = f == Format::BC3 ? 16 : 8;
    uint8_t block[64];
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            gather_block(img, bx, by, block);
            uint8_t* dst = out.data() + pixel_index(bx, by, bw) * block_size;
            if (f == Format::BC1) {
                // 3-colour blocks allowed, but never the transparent selector:
                // renderers sample BC1 as RGBA.
                rgbcx::encode_bc1(level, dst, block, true, false);
            } else if (f == Format::BC3) {
                rgbcx::encode_bc3_hq(level, dst, block);
            } else {
                rgbcx::encode_bc4_hq(dst, block, 4);
            }
        }
    }
    return out;
}

Image decode_level(const uint8_t* data, size_t size, Format f, int w, int h) {
    if (size < mip_bytes(f, w, h)) throw Error("decode: not enough data");
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
    if (f == Format::RGBA8) {
        std::memcpy(img.rgba.data(), data, img.rgba.size());
        return img;
    }
    if (f == Format::R8) {
        for (size_t i = 0; i < static_cast<size_t>(w) * static_cast<size_t>(h); ++i) {
            img.rgba[i * 4] = img.rgba[i * 4 + 1] = img.rgba[i * 4 + 2] = data[i];
        }
        return img;
    }
    init_rgbcx();
    const int bw = std::max(1, (w + 3) / 4), bh = std::max(1, (h + 3) / 4);
    const size_t block_size = f == Format::BC3 ? 16 : 8;
    uint8_t block[64];
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* src = data + pixel_index(bx, by, bw) * block_size;
            std::memset(block, 255, sizeof(block));
            if (f == Format::BC1) {
                rgbcx::unpack_bc1(src, block, true);
            } else if (f == Format::BC3) {
                rgbcx::unpack_bc3(src, block);
            } else {
                rgbcx::unpack_bc4(src, block, 4);
                for (int i = 0; i < 16; ++i) block[i * 4 + 1] = block[i * 4 + 2] = block[i * 4];
            }
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    const int px = bx * 4 + x, py = by * 4 + y;
                    if (px < w && py < h) std::memcpy(img.px(px, py), block + (y * 4 + x) * 4, 4);
                }
            }
        }
    }
    return img;
}

Texture build_texture(const std::vector<Image>& faces, const std::string& name, const Options& opt) {
    if (faces.size() != 1 && faces.size() != 6) throw Error("a texture has 1 image or 6 cube faces");
    const bool cube = faces.size() == 6;
    Texture tex;
    const bool alpha_test = opt.alpha_test || starts_with(name, "{");
    const bool detail = starts_with(name, "detail_");
    const bool linear = opt.linear >= 0 ? opt.linear == 1
                                        : (detail || ends_with(name, "_mp") || ends_with(name, "_n") ||
                                           ends_with(name, "_mask") || ends_with(name, "_nrm"));
    const bool srgb = !linear;

    // Premultiplied-friendly blended images (additive sprites: RGB <= A in
    // every texel) are filtered in stored space so the lower mips keep
    // RGB <= A; everything else colour is filtered in linear light.
    bool premultiplied = !alpha_test;
    for (const Image& f : faces) {
        if (!premultiplied || !has_alpha(f)) {
            premultiplied = false;
            break;
        }
        for (size_t i = 0; i < f.rgba.size() && premultiplied; i += 4) {
            premultiplied = std::max({f.rgba[i], f.rgba[i + 1], f.rgba[i + 2]}) <= f.rgba[i + 3];
        }
    }
    const bool filter_srgb = srgb && !premultiplied;

    bool any_alpha = false, gray = true;
    for (const Image& f : faces) {
        if (f.width != faces[0].width || f.height != faces[0].height) throw Error("cube faces differ in size");
        any_alpha = any_alpha || has_alpha(f);
        gray = gray && is_grayscale(f);
    }

    Format format = opt.format;
    if (format == Format::Auto) {
        if (detail && gray) {
            format = Format::BC4;
        } else if (alpha_test || any_alpha) {
            format = Format::BC3;
        } else {
            format = Format::BC1;
        }
    }
    const bool single_channel = format == Format::BC4 || format == Format::R8;
    if (format == Format::BC1 && any_alpha) tex.warnings.push_back("BC1 output drops the alpha channel");
    if (single_channel && !gray) tex.warnings.push_back("single-channel output keeps only the red channel");

    // Size: next lower power of two, then the max-size clamp.
    const int src_w = faces[0].width, src_h = faces[0].height;
    int w = floor_pow2(src_w), h = floor_pow2(src_h);
    if (w != src_w || h != src_h) {
        tex.warnings.push_back("non-power-of-two size " + std::to_string(src_w) + "x" + std::to_string(src_h) +
                               " resized to " + std::to_string(w) + "x" + std::to_string(h));
    }
    const int max_size = std::clamp(opt.max_size, 1, 16384);
    while (std::max(w, h) > max_size) {
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
    }
    if (cube && w != h) throw Error("cube map faces must be square");

    // Mip 0 per face: gamma-correct resize, colour bleeding for cut-outs.
    std::vector<Image> mip0(faces.size());
    for (size_t f = 0; f < faces.size(); ++f) {
        if (w == src_w && h == src_h) {
            mip0[f] = faces[f];
        } else {
            mip0[f] = to_8bit(resize_area(to_float(faces[f], filter_srgb), w, h, alpha_test), filter_srgb);
        }
        mip0[f].source_channels = faces[f].source_channels;
        if (alpha_test) bleed_colors(mip0[f]);
    }

    // Palette (colour textures only; one palette shared by all cube faces).
    Palette pal;
    const int requested = opt.palette < 0 ? 256 : std::min(opt.palette, 65536);
    const int palette_n = (single_channel || linear) ? 0 : requested;
    if (opt.palette > 0 && palette_n == 0) tex.warnings.push_back("palette skipped for single-channel/linear data");
    if (palette_n > 0) {
        std::vector<const Image*> list;
        for (const Image& m : mip0) list.push_back(&m);
        pal = build_palette(list, palette_n);
        for (Image& m : mip0) apply_palette(m, pal, opt.dither);
        size_t used = 0;
        for (const Image& m : mip0) used = std::max(used, count_colors(m));
        tex.palette_colors = static_cast<int>(used);
    }

    const int mip_count = opt.mips ? mip_count_for(w, h) : 1;
    tex.data.resize(faces.size());
    for (size_t f = 0; f < faces.size(); ++f) {
        ImageF chain = to_float(mip0[f], filter_srgb);
        const double coverage0 = alpha_test ? alpha_coverage(chain, 0.5f) : 0.0;
        tex.data[f].push_back(encode_level(mip0[f], format, opt.bc_level));
        for (int m = 1; m < mip_count; ++m) {
            chain = downsample(chain, alpha_test);
            ImageF level = chain;
            if (alpha_test) preserve_alpha_coverage(level, 0.5f, coverage0);
            Image img = to_8bit(level, filter_srgb);
            if (palette_n > 0 && opt.mip_palette) apply_palette(img, pal, false);
            tex.data[f].push_back(encode_level(img, format, opt.bc_level));
        }
    }

    gtex::Header& hd = tex.header;
    hd.magic = gtex::kMagic;
    hd.version = gtex::kVersion;
    hd.width = static_cast<uint16_t>(w);
    hd.height = static_cast<uint16_t>(h);
    hd.format = to_gtex_format(format);
    hd.mip_count = static_cast<uint8_t>(mip_count);
    hd.face_count = static_cast<uint8_t>(faces.size());
    hd.reserved = 0;
    hd.flags = 0;
    if (alpha_test) hd.flags |= gtex::kFlagAlphaTest;
    if (cube) hd.flags |= gtex::kFlagCubemap;
    if (opt.fullbright) hd.flags |= gtex::kFlagFullbright;
    if (srgb && !single_channel) hd.flags |= gtex::kFlagSrgb;
    if (!opt.mips) hd.flags |= gtex::kFlagNoMips;
    if (palette_n > 0) hd.flags |= gtex::kFlagPalettized;
    hd.source_width = static_cast<uint32_t>(src_w);
    hd.source_height = static_cast<uint32_t>(src_h);
    tex.format = format;
    return tex;
}

std::vector<uint8_t> serialize_gtex(const Texture& tex) {
    static_assert(sizeof(gtex::Header) == 28, "gtex::Header layout");
    std::vector<uint8_t> out(sizeof(gtex::Header));
    std::memcpy(out.data(), &tex.header, sizeof(gtex::Header));
    for (const auto& face : tex.data) {
        for (const auto& mip : face) {
            const uint32_t size = static_cast<uint32_t>(mip.size());
            const uint8_t* p = reinterpret_cast<const uint8_t*>(&size);
            out.insert(out.end(), p, p + 4);
            out.insert(out.end(), mip.begin(), mip.end());
        }
    }
    return out;
}

}  // namespace texc

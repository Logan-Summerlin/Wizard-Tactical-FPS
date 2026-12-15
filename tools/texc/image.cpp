// texc: image loading, colour space conversion, resampling, mips, alpha
// coverage and colour bleeding.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "stb_image.h"
#include "tools/texc/texc.h"

namespace texc {

namespace {

struct SrgbTable {
    float to_linear[256];
    SrgbTable() {
        for (int i = 0; i < 256; ++i) {
            const double c = i / 255.0;
            to_linear[i] = static_cast<float>(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
        }
    }
};

const SrgbTable& srgb_table() {
    static const SrgbTable table;
    return table;
}

}  // namespace

Image load_image(const std::string& path) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (!pixels) {
        const char* why = stbi_failure_reason();
        throw Error(path + ": cannot load image (" + (why ? why : "unknown error") + ")");
    }
    Image img;
    img.width = w;
    img.height = h;
    img.source_channels = channels;
    img.rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(pixels);
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384) throw Error(path + ": unsupported image size");
    return img;
}

float srgb_to_linear(uint8_t v) { return srgb_table().to_linear[v]; }

uint8_t linear_to_srgb(float v) {
    const double c = std::clamp(static_cast<double>(v), 0.0, 1.0);
    const double s = c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
    return static_cast<uint8_t>(std::lround(std::clamp(s, 0.0, 1.0) * 255.0));
}

ImageF to_float(const Image& img, bool srgb) {
    ImageF f;
    f.width = img.width;
    f.height = img.height;
    f.rgba.resize(img.rgba.size());
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        for (size_t c = 0; c < 3; ++c) {
            f.rgba[i + c] = srgb ? srgb_to_linear(img.rgba[i + c]) : img.rgba[i + c] / 255.0f;
        }
        f.rgba[i + 3] = img.rgba[i + 3] / 255.0f;
    }
    return f;
}

Image to_8bit(const ImageF& src, bool srgb) {
    Image img;
    img.width = src.width;
    img.height = src.height;
    img.rgba.resize(src.rgba.size());
    for (size_t i = 0; i < src.rgba.size(); i += 4) {
        for (size_t c = 0; c < 3; ++c) {
            img.rgba[i + c] = srgb
                                  ? linear_to_srgb(src.rgba[i + c])
                                  : static_cast<uint8_t>(std::lround(std::clamp(src.rgba[i + c], 0.0f, 1.0f) * 255.0f));
        }
        img.rgba[i + 3] = static_cast<uint8_t>(std::lround(std::clamp(src.rgba[i + 3], 0.0f, 1.0f) * 255.0f));
    }
    return img;
}

bool is_grayscale(const Image& img) {
    if (img.source_channels == 1 || img.source_channels == 2) return true;
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        if (img.rgba[i] != img.rgba[i + 1] || img.rgba[i] != img.rgba[i + 2]) return false;
    }
    return true;
}

bool has_alpha(const Image& img) {
    for (size_t i = 3; i < img.rgba.size(); i += 4) {
        if (img.rgba[i] != 255) return true;
    }
    return false;
}

int floor_pow2(int v) {
    int p = 1;
    while (p * 2 <= v) p *= 2;
    return p;
}

int mip_count_for(int w, int h) {
    int n = 1;
    int s = std::max(w, h);
    while (s > 1) {
        s >>= 1;
        ++n;
    }
    return n;
}

// ---------------------------------------------------------------------------
// Resampling
// ---------------------------------------------------------------------------

namespace {

// One-dimensional area resample of `count` lines (stride between samples
// `step`, between lines `line_step`) from n_in to n_out samples; RGBA float.
// Colour is premultiplied by alpha when alpha_weighted.
void resample_axis(const ImageF& in, ImageF& out, bool horizontal, bool alpha_weighted) {
    const int n_in = horizontal ? in.width : in.height;
    const int n_out = horizontal ? out.width : out.height;
    const int lines = horizontal ? in.height : in.width;
    const double ratio = static_cast<double>(n_in) / n_out;
    for (int line = 0; line < lines; ++line) {
        for (int o = 0; o < n_out; ++o) {
            const double x0 = o * ratio, x1 = (o + 1) * ratio;
            double acc[4] = {0, 0, 0, 0};
            double wsum = 0.0, csum = 0.0;
            for (int i = static_cast<int>(std::floor(x0)); i < static_cast<int>(std::ceil(x1)) && i < n_in; ++i) {
                const double w = std::min(x1, i + 1.0) - std::max(x0, static_cast<double>(i));
                if (w <= 0.0) continue;
                const float* p = horizontal ? in.px(i, line) : in.px(line, i);
                const double cw = alpha_weighted ? w * p[3] : w;
                for (int c = 0; c < 3; ++c) acc[c] += cw * p[c];
                acc[3] += w * p[3];
                wsum += w;
                csum += cw;
            }
            float* q = horizontal ? out.px(o, line) : out.px(line, o);
            if (alpha_weighted && csum <= 1e-12) {
                // Fully transparent footprint: plain average of the colour.
                double plain[3] = {0, 0, 0};
                for (int i = static_cast<int>(std::floor(x0)); i < static_cast<int>(std::ceil(x1)) && i < n_in; ++i) {
                    const double w = std::min(x1, i + 1.0) - std::max(x0, static_cast<double>(i));
                    if (w <= 0.0) continue;
                    const float* p = horizontal ? in.px(i, line) : in.px(line, i);
                    for (int c = 0; c < 3; ++c) plain[c] += w * p[c];
                }
                for (int c = 0; c < 3; ++c) q[c] = static_cast<float>(plain[c] / wsum);
            } else {
                for (int c = 0; c < 3; ++c) q[c] = static_cast<float>(acc[c] / (alpha_weighted ? csum : wsum));
            }
            q[3] = static_cast<float>(acc[3] / wsum);
        }
    }
}

}  // namespace

ImageF resize_area(const ImageF& img, int w, int h, bool alpha_weighted) {
    if (w == img.width && h == img.height) return img;
    ImageF tmp;
    tmp.width = w;
    tmp.height = img.height;
    tmp.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(img.height) * 4, 0.0f);
    resample_axis(img, tmp, true, alpha_weighted);
    ImageF out;
    out.width = w;
    out.height = h;
    out.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0.0f);
    resample_axis(tmp, out, false, alpha_weighted);
    return out;
}

ImageF downsample(const ImageF& img, bool alpha_weighted) {
    const int w = std::max(1, img.width / 2), h = std::max(1, img.height / 2);
    return resize_area(img, w, h, alpha_weighted);
}

double alpha_coverage(const ImageF& img, float threshold) {
    const size_t n = img.rgba.size() / 4;
    if (n == 0) return 0.0;
    size_t covered = 0;
    for (size_t i = 0; i < n; ++i) {
        if (img.rgba[i * 4 + 3] >= threshold) ++covered;
    }
    return static_cast<double>(covered) / static_cast<double>(n);
}

double alpha_coverage(const Image& img, float threshold) {
    const size_t n = img.rgba.size() / 4;
    if (n == 0) return 0.0;
    size_t covered = 0;
    for (size_t i = 0; i < n; ++i) {
        if (img.rgba[i * 4 + 3] / 255.0f >= threshold) ++covered;
    }
    return static_cast<double>(covered) / static_cast<double>(n);
}

void preserve_alpha_coverage(ImageF& img, float threshold, double target) {
    // Coverage grows monotonically with the scale: bisect for the scale whose
    // coverage is closest to the target (Castano, "Computing alpha mipmaps").
    auto coverage_at = [&](double scale) {
        size_t covered = 0;
        const size_t n = img.rgba.size() / 4;
        for (size_t i = 0; i < n; ++i) {
            if (std::min(1.0, img.rgba[i * 4 + 3] * scale) >= threshold) ++covered;
        }
        return n ? static_cast<double>(covered) / static_cast<double>(n) : 0.0;
    };
    double lo = 0.0, hi = 4.0;
    while (coverage_at(hi) < target && hi < 1024.0) hi *= 2.0;
    for (int i = 0; i < 32; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (coverage_at(mid) < target) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    const double best = std::fabs(coverage_at(lo) - target) < std::fabs(coverage_at(hi) - target) ? lo : hi;
    for (size_t i = 3; i < img.rgba.size(); i += 4) {
        img.rgba[i] = static_cast<float>(std::min(1.0, img.rgba[i] * best));
    }
}

void bleed_colors(Image& img) {
    const int w = img.width, h = img.height;
    std::vector<uint8_t> known(static_cast<size_t>(w) * static_cast<size_t>(h));
    size_t unknown = 0;
    double avg[3] = {0, 0, 0};
    size_t opaque = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = img.px(x, y);
            const bool k = p[3] >= 128;
            known[pixel_index(x, y, w)] = k;
            if (k) {
                for (int c = 0; c < 3; ++c) avg[c] += p[c];
                ++opaque;
            } else {
                ++unknown;
            }
        }
    }
    if (unknown == 0 || opaque == 0) return;
    // Grow the known region one ring per pass (neighbours wrap: textures tile).
    for (int pass = 0; pass < 64 && unknown > 0; ++pass) {
        std::vector<uint8_t> next = known;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (known[pixel_index(x, y, w)]) continue;
                int sum[3] = {0, 0, 0}, n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = (x + dx + w) % w, ny = (y + dy + h) % h;
                        if (!known[pixel_index(nx, ny, w)]) continue;
                        const uint8_t* q = img.px(nx, ny);
                        for (int c = 0; c < 3; ++c) sum[c] += q[c];
                        ++n;
                    }
                }
                if (n == 0) continue;
                uint8_t* p = img.px(x, y);
                for (int c = 0; c < 3; ++c) p[c] = static_cast<uint8_t>((sum[c] + n / 2) / n);
                next[pixel_index(x, y, w)] = 1;
                --unknown;
            }
        }
        known.swap(next);
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (known[pixel_index(x, y, w)]) continue;
            uint8_t* p = img.px(x, y);
            for (int c = 0; c < 3; ++c) p[c] = static_cast<uint8_t>(std::lround(avg[c] / static_cast<double>(opaque)));
        }
    }
}

}  // namespace texc

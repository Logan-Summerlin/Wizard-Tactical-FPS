// texc: palette quantisation (median cut + k-means in linear RGB).
//
// The period look of PROJECT_PLAN §6.5: every texture is reduced to at most
// N colours (256 by default) before block compression, so the result has the
// slightly posterised, hand-tuned colour of 8-bit-era textures without
// palette lookups at runtime.
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

#include "tools/texc/texc.h"

namespace texc {

namespace {

inline uint32_t rgb_key(const uint8_t* p) { return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2]; }

struct Bin {
    double sum[3] = {0, 0, 0};  // weighted linear colour sum
    double weight = 0.0;
    double mean(int c) const { return weight > 0.0 ? sum[c] / weight : 0.0; }
};

struct Box {
    std::vector<uint32_t> bins;  // indices into the bin array
    double sse = 0.0;            // weighted squared error around the mean
    int axis = 0;                // axis of largest variance
    double mean[3] = {0, 0, 0};
    double weight = 0.0;
};

void analyse(Box& box, const std::vector<Bin>& bins) {
    double w = 0.0, s[3] = {0, 0, 0}, s2[3] = {0, 0, 0};
    for (uint32_t i : box.bins) {
        const Bin& b = bins[i];
        w += b.weight;
        for (int c = 0; c < 3; ++c) {
            const double m = b.mean(c);
            s[c] += b.weight * m;
            s2[c] += b.weight * m * m;
        }
    }
    box.weight = w;
    box.sse = 0.0;
    double best_var = -1.0;
    for (int c = 0; c < 3; ++c) {
        box.mean[c] = w > 0.0 ? s[c] / w : 0.0;
        const double var = w > 0.0 ? s2[c] - s[c] * s[c] / w : 0.0;
        box.sse += std::max(0.0, var);
        if (var > best_var) {
            best_var = var;
            box.axis = c;
        }
    }
}

double dist2(const double* a, const std::array<float, 3>& b) {
    const double d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];
    return d0 * d0 + d1 * d1 + d2 * d2;
}

size_t nearest(const std::vector<std::array<float, 3>>& pal, const double* c) {
    size_t best = 0;
    double best_d = 1e300;
    for (size_t i = 0; i < pal.size(); ++i) {
        const double d = dist2(c, pal[i]);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

}  // namespace

size_t count_colors(const Image& img) {
    std::unordered_set<uint32_t> set;
    for (size_t i = 0; i < img.rgba.size(); i += 4) set.insert(rgb_key(&img.rgba[i]));
    return set.size();
}

Palette build_palette(const std::vector<const Image*>& images, int max_colors) {
    Palette pal;
    if (max_colors <= 0) return pal;
    // Texel weights: alpha (cut-out holes do not steal palette entries); an
    // entirely transparent input falls back to uniform weights.
    bool any_alpha = false;
    for (const Image* img : images) {
        for (size_t i = 3; i < img->rgba.size() && !any_alpha; i += 4) any_alpha = img->rgba[i] > 0;
    }
    auto weight_of = [&](uint8_t a) { return any_alpha ? a / 255.0 : 1.0; };

    // Exact colours first: if they fit, the palette is lossless.
    std::unordered_map<uint32_t, double> exact;
    for (const Image* img : images) {
        for (size_t i = 0; i < img->rgba.size(); i += 4) {
            const double w = weight_of(img->rgba[i + 3]);
            if (w <= 0.0) continue;
            exact[rgb_key(&img->rgba[i])] += w;
            if (exact.size() > static_cast<size_t>(max_colors)) break;
        }
        if (exact.size() > static_cast<size_t>(max_colors)) break;
    }
    if (exact.size() <= static_cast<size_t>(max_colors)) {
        std::vector<uint32_t> keys;
        for (const auto& kv : exact) keys.push_back(kv.first);
        std::sort(keys.begin(), keys.end());
        for (uint32_t k : keys) {
            const std::array<uint8_t, 3> s = {uint8_t(k >> 16), uint8_t(k >> 8), uint8_t(k)};
            pal.srgb.push_back(s);
            pal.linear.push_back({srgb_to_linear(s[0]), srgb_to_linear(s[1]), srgb_to_linear(s[2])});
        }
        return pal;
    }

    // Histogram on 6 bits per channel, accumulating the exact linear colour.
    std::unordered_map<uint32_t, uint32_t> bin_index;
    std::vector<Bin> bins;
    for (const Image* img : images) {
        for (size_t i = 0; i < img->rgba.size(); i += 4) {
            const uint8_t* p = &img->rgba[i];
            const double w = weight_of(p[3]);
            if (w <= 0.0) continue;
            const uint32_t key = (uint32_t(p[0] >> 2) << 12) | (uint32_t(p[1] >> 2) << 6) | uint32_t(p[2] >> 2);
            auto it = bin_index.find(key);
            if (it == bin_index.end()) {
                it = bin_index.emplace(key, static_cast<uint32_t>(bins.size())).first;
                bins.emplace_back();
            }
            Bin& b = bins[it->second];
            for (int c = 0; c < 3; ++c) b.sum[c] += w * srgb_to_linear(p[c]);
            b.weight += w;
        }
    }

    // Median cut: repeatedly split the box with the largest squared error at
    // the weighted median of its widest axis.
    std::vector<Box> boxes(1);
    boxes[0].bins.resize(bins.size());
    std::iota(boxes[0].bins.begin(), boxes[0].bins.end(), 0u);
    analyse(boxes[0], bins);
    while (boxes.size() < static_cast<size_t>(max_colors)) {
        size_t pick = boxes.size();
        double best = 0.0;
        for (size_t i = 0; i < boxes.size(); ++i) {
            if (boxes[i].bins.size() > 1 && boxes[i].sse > best) {
                best = boxes[i].sse;
                pick = i;
            }
        }
        if (pick == boxes.size()) break;
        Box& box = boxes[pick];
        const int axis = box.axis;
        std::sort(box.bins.begin(), box.bins.end(),
                  [&](uint32_t a, uint32_t b) { return bins[a].mean(axis) < bins[b].mean(axis); });
        double acc = 0.0;
        size_t cut = 1;
        for (size_t i = 0; i < box.bins.size(); ++i) {
            acc += bins[box.bins[i]].weight;
            if (acc >= box.weight * 0.5) {
                cut = std::clamp<size_t>(i + 1, 1, box.bins.size() - 1);
                break;
            }
        }
        Box other;
        other.bins.assign(box.bins.begin() + static_cast<std::ptrdiff_t>(cut), box.bins.end());
        box.bins.resize(cut);
        analyse(box, bins);
        analyse(other, bins);
        boxes.push_back(std::move(other));
    }
    std::vector<std::array<float, 3>> centroids;
    for (const Box& b : boxes) {
        centroids.push_back(
            {static_cast<float>(b.mean[0]), static_cast<float>(b.mean[1]), static_cast<float>(b.mean[2])});
    }

    // k-means (Lloyd) refinement over the bins.
    for (int iter = 0; iter < 6; ++iter) {
        std::vector<double> sum(centroids.size() * 3, 0.0), wsum(centroids.size(), 0.0);
        for (const Bin& b : bins) {
            const double c[3] = {b.mean(0), b.mean(1), b.mean(2)};
            const size_t k = nearest(centroids, c);
            for (size_t ch = 0; ch < 3; ++ch) sum[k * 3 + ch] += b.sum[ch];
            wsum[k] += b.weight;
        }
        for (size_t k = 0; k < centroids.size(); ++k) {
            if (wsum[k] <= 0.0) continue;  // keep an unused centroid where it is
            for (size_t ch = 0; ch < 3; ++ch) centroids[k][ch] = static_cast<float>(sum[k * 3 + ch] / wsum[k]);
        }
    }

    // Final colours in sRGB (duplicates after rounding are merged).
    std::unordered_set<uint32_t> seen;
    for (const auto& c : centroids) {
        const std::array<uint8_t, 3> s = {linear_to_srgb(c[0]), linear_to_srgb(c[1]), linear_to_srgb(c[2])};
        const uint32_t key = rgb_key(s.data());
        if (!seen.insert(key).second) continue;
        pal.srgb.push_back(s);
        pal.linear.push_back({srgb_to_linear(s[0]), srgb_to_linear(s[1]), srgb_to_linear(s[2])});
    }
    return pal;
}

void apply_palette(Image& img, const Palette& pal, bool dither) {
    if (pal.srgb.empty()) return;
    if (!dither) {
        std::unordered_map<uint32_t, uint32_t> cache;
        for (size_t i = 0; i < img.rgba.size(); i += 4) {
            uint8_t* p = &img.rgba[i];
            const uint32_t key = rgb_key(p);
            auto it = cache.find(key);
            if (it == cache.end()) {
                const double c[3] = {srgb_to_linear(p[0]), srgb_to_linear(p[1]), srgb_to_linear(p[2])};
                it = cache.emplace(key, static_cast<uint32_t>(nearest(pal.linear, c))).first;
            }
            const auto& s = pal.srgb[it->second];
            p[0] = s[0];
            p[1] = s[1];
            p[2] = s[2];
        }
        return;
    }
    // Floyd-Steinberg in linear light, serpentine scan.
    const int w = img.width, h = img.height;
    std::vector<double> err(static_cast<size_t>(w + 2) * 2 * 3, 0.0);
    auto row_err = [&](int row, int x) { return &err[pixel_index(x + 1, row & 1, w + 2) * 3]; };
    for (int y = 0; y < h; ++y) {
        std::fill(err.begin() + static_cast<std::ptrdiff_t>((y + 1) & 1) * (w + 2) * 3,
                  err.begin() + static_cast<std::ptrdiff_t>(((y + 1) & 1) + 1) * (w + 2) * 3, 0.0);
        const bool rtl = (y & 1) != 0;
        for (int i = 0; i < w; ++i) {
            const int x = rtl ? w - 1 - i : i;
            uint8_t* p = img.px(x, y);
            const double* e = row_err(y, x);
            double c[3];
            for (int ch = 0; ch < 3; ++ch) c[ch] = std::clamp(srgb_to_linear(p[ch]) + e[ch], 0.0, 1.0);
            const size_t k = nearest(pal.linear, c);
            double d[3];
            for (size_t ch = 0; ch < 3; ++ch) d[ch] = c[ch] - pal.linear[k][ch];
            if (p[3] >= 128) {
                const int dir = rtl ? -1 : 1;
                for (int ch = 0; ch < 3; ++ch) {
                    row_err(y, x + dir)[ch] += d[ch] * 7.0 / 16.0;
                    row_err(y + 1, x - dir)[ch] += d[ch] * 3.0 / 16.0;
                    row_err(y + 1, x)[ch] += d[ch] * 5.0 / 16.0;
                    row_err(y + 1, x + dir)[ch] += d[ch] * 1.0 / 16.0;
                }
            }
            p[0] = pal.srgb[k][0];
            p[1] = pal.srgb[k][1];
            p[2] = pal.srgb[k][2];
        }
    }
}

}  // namespace texc

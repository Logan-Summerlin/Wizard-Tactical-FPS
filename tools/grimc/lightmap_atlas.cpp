// Lightmap atlas packing with a skyline packer (see lightmap_atlas.h).
#include "tools/grimc/lightmap_atlas.h"

#include <algorithm>
#include <numeric>

namespace grimc {

SkylinePacker::SkylinePacker(u32 width, u32 height) : width_(width), height_(height) {
    nodes_.push_back(Node{0, 0, width});
}

bool SkylinePacker::fits(size_t index, u32 w, u32 h, u32* out_y) const {
    const u32 x = nodes_[index].x;
    if (x + w > width_) return false;
    u32 y = 0;
    u32 remaining = w;
    for (size_t i = index; remaining > 0; ++i) {
        if (i >= nodes_.size()) return false;
        y = std::max(y, nodes_[i].y);
        if (y + h > height_) return false;
        remaining = nodes_[i].w >= remaining ? 0 : remaining - nodes_[i].w;
    }
    *out_y = y;
    return true;
}

bool SkylinePacker::insert(u32 w, u32 h, u32* out_x, u32* out_y) {
    if (w == 0 || h == 0 || w > width_ || h > height_) return false;
    size_t best = SIZE_MAX;
    u32 best_y = 0, best_top = UINT32_MAX, best_w = UINT32_MAX;
    for (size_t i = 0; i < nodes_.size(); ++i) {
        u32 y = 0;
        if (!fits(i, w, h, &y)) continue;
        const u32 top = y + h;
        if (top < best_top || (top == best_top && nodes_[i].w < best_w)) {
            best = i;
            best_y = y;
            best_top = top;
            best_w = nodes_[i].w;
        }
    }
    if (best == SIZE_MAX) return false;
    const u32 x = nodes_[best].x;
    nodes_.insert(nodes_.begin() + static_cast<std::ptrdiff_t>(best), Node{x, best_y + h, w});
    // Shrink or remove the nodes the new one covers.
    for (size_t i = best + 1; i < nodes_.size();) {
        const u32 prev_end = nodes_[i - 1].x + nodes_[i - 1].w;
        if (nodes_[i].x >= prev_end) break;
        const u32 shrink = prev_end - nodes_[i].x;
        if (nodes_[i].w <= shrink) {
            nodes_.erase(nodes_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            nodes_[i].x += shrink;
            nodes_[i].w -= shrink;
            break;
        }
    }
    // Merge neighbours at the same height.
    for (size_t i = 0; i + 1 < nodes_.size();) {
        if (nodes_[i].y == nodes_[i + 1].y) {
            nodes_[i].w += nodes_[i + 1].w;
            nodes_.erase(nodes_.begin() + static_cast<std::ptrdiff_t>(i + 1));
        } else {
            ++i;
        }
    }
    used_w_ = std::max(used_w_, x + w);
    used_h_ = std::max(used_h_, best_y + h);
    *out_x = x;
    *out_y = best_y;
    return true;
}

std::vector<AtlasPlacement> pack_lightmaps(const std::vector<AtlasRequest>& requests, u32 page_size,
                                           std::vector<AtlasPage>* pages) {
    std::vector<AtlasPlacement> out(requests.size());
    pages->clear();
    std::vector<u32> order(requests.size());
    std::iota(order.begin(), order.end(), 0u);
    std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) {
        const AtlasRequest& ra = requests[a];
        const AtlasRequest& rb = requests[b];
        if (ra.height != rb.height) return ra.height > rb.height;
        if (ra.width != rb.width) return ra.width > rb.width;
        return a < b;
    });

    struct PageState {
        SkylinePacker packer;
        bool dynamic;
        u64 area;
    };
    std::vector<PageState> states;
    for (u32 id : order) {
        const AtlasRequest& r = requests[id];
        if (r.width == 0 || r.height == 0) continue;
        const u32 w = r.width + 2 * kAtlasBorder;
        const u32 h = r.height + 2 * kAtlasBorder;
        if (w > page_size || h > page_size) {
            fail("lightmap block %ux%u (with border) does not fit a %ux%u page", w, h, page_size, page_size);
        }
        bool placed = false;
        for (size_t p = 0; p < states.size() && !placed; ++p) {
            if (states[p].dynamic != r.dynamic) continue;
            u32 x = 0, y = 0;
            if (states[p].packer.insert(w, h, &x, &y)) {
                out[id] = AtlasPlacement{static_cast<i32>(p), x + kAtlasBorder, y + kAtlasBorder};
                states[p].area += static_cast<u64>(w) * h;
                placed = true;
            }
        }
        if (!placed) {
            states.push_back(PageState{SkylinePacker(page_size, page_size), r.dynamic, 0});
            u32 x = 0, y = 0;
            if (!states.back().packer.insert(w, h, &x, &y)) fail("lightmap packer: block does not fit an empty page");
            out[id] = AtlasPlacement{static_cast<i32>(states.size() - 1), x + kAtlasBorder, y + kAtlasBorder};
            states.back().area += static_cast<u64>(w) * h;
        }
    }
    for (const PageState& s : states) {
        AtlasPage page;
        page.width = std::min(page_size, (s.packer.used_width() + 15u) & ~15u);
        page.height = std::min(page_size, (s.packer.used_height() + 15u) & ~15u);
        page.dynamic = s.dynamic;
        page.used_area = s.area;
        pages->push_back(page);
    }
    return out;
}

}  // namespace grimc

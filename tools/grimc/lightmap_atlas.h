// Lightmap atlas packing (skyline bottom-left).
//
// Every lit face contributes one block of lm_w x lm_h luxels. The packer
// reserves a 1-luxel border on each side (rect = (w + 2) x (h + 2)); the
// face's interior block starts at (x + 1, y + 1). Faces whose layers are all
// style 0 go to static pages; faces with any animated style go to separate
// pages flagged dynamic (recomposited at 10 Hz by the renderer).
//
// Pages are page_size x page_size; after packing each page is shrunk to the
// used extent rounded up to a multiple of 16 luxels. Packing is
// deterministic (stable sort by height, then width, then id).
#pragma once

#include <vector>

#include "tools/grimc/grimc_common.h"

namespace grimc {

struct AtlasRequest {
    u32 width = 0;   // interior luxels (without the border)
    u32 height = 0;
    bool dynamic = false;
};

struct AtlasPlacement {
    i32 page = -1;   // -1: not placed
    u32 x = 0;       // interior top-left (border excluded)
    u32 y = 0;
};

struct AtlasPage {
    u32 width = 0;
    u32 height = 0;
    bool dynamic = false;
    u64 used_area = 0;  // luxels covered by padded rects
};

class SkylinePacker {
public:
    SkylinePacker(u32 width, u32 height);
    // Places a w x h rect; returns false if it does not fit.
    bool insert(u32 w, u32 h, u32* out_x, u32* out_y);
    u32 used_width() const { return used_w_; }
    u32 used_height() const { return used_h_; }

private:
    struct Node {
        u32 x, y, w;
    };
    bool fits(size_t index, u32 w, u32 h, u32* out_y) const;
    std::vector<Node> nodes_;
    u32 width_, height_;
    u32 used_w_ = 0, used_h_ = 0;
};

constexpr u32 kAtlasBorder = 1;

// Packs all requests. Throws Error if a block is larger than a page.
std::vector<AtlasPlacement> pack_lightmaps(const std::vector<AtlasRequest>& requests, u32 page_size,
                                           std::vector<AtlasPage>* pages);

}  // namespace grimc

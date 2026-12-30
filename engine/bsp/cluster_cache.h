// The PVS clusters a box touches, kept until the box changes. A server asks for every entity on behalf of every client
// each tick, and most entities never move: with the clusters at hand the answer is a few bit tests instead of a walk of
// the BSP tree.
#pragma once

#include "engine/bsp/bsp_map.h"
#include "engine/core/math.h"

namespace grim {

class ClusterCache {
public:
    static constexpr u32 kCapacity = 20;  // a box that touches more clusters walks the tree

    // Forgets the box (call when the map changes).
    void clear() { valid_ = false; }
    // Whether the box can be seen from any of the `count` clusters: true when BspMap::bounds_visible_from is for one of
    // them. Always true on a map without visibility data.
    bool visible_from(const BspMap& map, const i32* from, u32 count, const Bounds& bounds);

private:
    void rebuild(const BspMap& map, const Bounds& bounds);

    Bounds bounds_;
    i32 clusters_[kCapacity] = {};
    u32 count_ = 0;
    bool valid_ = false;
    bool overflow_ = false;
};

}  // namespace grim

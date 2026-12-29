// The clusters of a box and the visibility test against them (see cluster_cache.h).
#include "engine/bsp/cluster_cache.h"

#include "engine/core/bit_equal.h"

namespace grim {

void ClusterCache::rebuild(const BspMap& map, const Bounds& bounds) {
    bounds_ = bounds;
    valid_ = true;
    overflow_ = false;
    count_ = 0;
    struct Context {
        const BspMap& map;
        ClusterCache& cache;
    } context{.map = map, .cache = *this};
    map.leafs_in_bounds(
        bounds,
        [](i32 leaf, void* user) {
            const Context& c = *static_cast<Context*>(user);
            ClusterCache& cache = c.cache;
            const i32 cluster = c.map.leafs()[static_cast<usize>(leaf)].cluster;
            if (cluster < 0 || cache.overflow_) return;
            for (u32 i = 0; i < cache.count_; ++i) {
                if (cache.clusters_[i] == cluster) return;
            }
            if (cache.count_ == kCapacity) {
                cache.overflow_ = true;
                return;
            }
            cache.clusters_[cache.count_++] = cluster;
        },
        &context);
}

bool ClusterCache::visible_from(const BspMap& map, const i32* from, u32 count, const Bounds& bounds) {
    if (!map.has_vis()) return true;
    if (!valid_ || !bit_equal(bounds_, bounds)) rebuild(map, bounds);
    for (u32 i = 0; i < count; ++i) {
        if (overflow_) {
            if (map.bounds_visible_from(from[i], bounds)) return true;
            continue;
        }
        for (u32 k = 0; k < count_; ++k) {
            if (map.cluster_visible(from[i], clusters_[k])) return true;
        }
    }
    return false;
}

}  // namespace grim

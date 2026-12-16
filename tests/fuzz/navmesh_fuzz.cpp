// Fuzz target: the NavMesh lump loader (engine/nav/nav_mesh.h): the lump
// header, nav_check_tile's validation of the Detour tile, and Detour's own
// initialisation; then, on a mesh that loaded, the queries a bot or a map
// check makes (nearest point, paths, path lengths, raycasts, the
// reachability flood fill, polygon centres) at points derived from the
// mesh's bounds (a PCG stream seeded by the input size).
//
// Input: a NavMesh lump (gbsp::NavMeshHeader + tile). It is copied to a
// 16-byte aligned buffer first, as the map loader's lumps are.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "engine/nav/nav_mesh.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

Vec3 random_point(Rng& rng, const gbsp::NavMeshHeader& h) {
    const Vec3 lo(h.bounds_min[0] - 64.0f, h.bounds_min[1] - 64.0f, h.bounds_min[2] - 64.0f);
    const Vec3 hi(h.bounds_max[0] + 64.0f, h.bounds_max[1] + 64.0f, h.bounds_max[2] + 64.0f);
    if (!finite(lo) || !finite(hi) || !(hi.x > lo.x) || !(hi.y > lo.y) || !(hi.z > lo.z)) {
        return Vec3(rng.range_f32(-4096, 4096), rng.range_f32(-4096, 4096), rng.range_f32(-512, 512));
    }
    return Vec3(rng.range_f32(lo.x, hi.x), rng.range_f32(lo.y, hi.y), rng.range_f32(lo.z, hi.z));
}

void queries(const NavMesh& nav, Rng& rng) {
    const gbsp::NavMeshHeader& h = nav.header();
    Vec3 corners[16];
    for (int i = 0; i < 16; ++i) {
        const Vec3 a = random_point(rng, h);
        const Vec3 b = random_point(rng, h);
        Vec3 on;
        NavPolyRef ref = 0;
        if (nav.find_nearest(a, NavMesh::kDefaultSearchExtents, &on, &ref)) check(ref != 0 && finite(on));
        const NavPath p = nav.find_path(a, b, corners);
        check(p.count <= 16);
        for (u32 k = 0; k < p.count; ++k) check(finite(corners[k]));
        grim_fuzz::consume(nav.path_length(a, b));
        f32 fraction = -1.0f;
        grim_fuzz::consume(nav.raycast(a, b, &fraction));
        check(fraction >= 0.0f && fraction <= 1.0f);
    }
    check(nav.reachable_poly_count(random_point(rng, h)) <= nav.poly_count());
    for (u32 i = 0; i < nav.poly_count() && i < 64; ++i) grim_fuzz::consume(nav.poly_center(i).x);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > (8u << 20)) return 0;
    u8* aligned = static_cast<u8*>(mem_alloc(size ? size : 1, 16, MemTag::Temp));
    if (size) std::memcpy(aligned, data, size);
    {
        NavMesh nav;
        const Status st = nav.load(Span<const u8>(aligned, size));
        check(st.ok() || !nav.loaded());
        if (nav.loaded()) {
            check(nav.poly_count() == nav.header().poly_count);
            Rng rng(static_cast<u64>(size), 11);
            queries(nav, rng);
        }
        // Loading twice (the map reload path) gives the same answer.
        NavMesh again;
        check(again.load(Span<const u8>(aligned, size)).ok() == st.ok());
    }
    mem_free(aligned);
    return 0;
}

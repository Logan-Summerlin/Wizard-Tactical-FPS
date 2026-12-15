// BspMap light grid sampling (gbsp.h LightGridHeader / LightGridCell).
//
// Cell (x, y, z) has its centre at origin + (x, y, z) * cell_size and is
// stored at index x + dims.x * (y + dims.y * z). A sample interpolates the 8
// cell centres around the point (trilinear), clamping the point to the grid's
// centre box at the borders. Cells whose 8 bytes are all zero are "solid"
// (no data, inside walls) and are skipped, renormalising the remaining
// weights, so models next to a wall do not darken. Directions are averaged
// weighted by the directed light's luminance.
#include <cmath>

#include "engine/bsp/bsp_map.h"

namespace grim {

namespace {

constexpr f32 kInvLuxelOne = 1.0f / gbsp::kLuxelOne;

bool cell_is_solid(const gbsp::LightGridCell& c) {
    return (c.ambient[0] | c.ambient[1] | c.ambient[2] | c.directed[0] | c.directed[1] | c.directed[2] | c.dir_lat |
            c.dir_lon) == 0;
}

}  // namespace

Vec3 BspMap::decode_grid_direction(u8 dir_lat, u8 dir_lon) {
    const f32 lat = static_cast<f32>(dir_lat) * (kPi / 255.0f);
    const f32 lon = static_cast<f32>(dir_lon) * (2.0f * kPi / 255.0f) - kPi;
    const f32 s = std::sin(lat);
    return Vec3(s * std::cos(lon), s * std::sin(lon), std::cos(lat));
}

LightSample BspMap::sample_light_grid(Vec3 p) const {
    if (!has_light_grid_) return kNeutralLightSample;
    const gbsp::LightGridHeader& g = light_grid_header_;

    u32 i0[3], i1[3];
    f32 t[3];
    for (int k = 0; k < 3; ++k) {
        f32 f = (p[static_cast<usize>(k)] - g.origin[k]) / g.cell_size[k];
        const f32 hi = static_cast<f32>(g.dims[k] - 1);
        if (!(f > 0.0f)) f = 0.0f;  // also catches NaN
        if (f > hi) f = hi;
        u32 a = static_cast<u32>(f);
        if (a > g.dims[k] - 1) a = g.dims[k] - 1;
        i0[k] = a;
        i1[k] = a + 1 < g.dims[k] ? a + 1 : a;
        t[k] = f - static_cast<f32>(a);
    }

    Vec3 ambient, directed, dir;
    f32 total = 0.0f;
    for (u32 corner = 0; corner < 8; ++corner) {
        const u32 x = (corner & 1u) ? i1[0] : i0[0];
        const u32 y = (corner & 2u) ? i1[1] : i0[1];
        const u32 z = (corner & 4u) ? i1[2] : i0[2];
        const f32 w = ((corner & 1u) ? t[0] : 1.0f - t[0]) * ((corner & 2u) ? t[1] : 1.0f - t[1]) *
                      ((corner & 4u) ? t[2] : 1.0f - t[2]);
        if (w <= 0.0f) continue;
        const usize index =
            static_cast<usize>(x) + static_cast<usize>(g.dims[0]) * (y + static_cast<usize>(g.dims[1]) * z);
        const gbsp::LightGridCell& c = light_grid_cells_[index];
        if (cell_is_solid(c)) continue;
        const Vec3 amb(c.ambient[0], c.ambient[1], c.ambient[2]);
        const Vec3 drc(c.directed[0], c.directed[1], c.directed[2]);
        ambient += amb * w;
        directed += drc * w;
        const f32 lum = 0.299f * drc.x + 0.587f * drc.y + 0.114f * drc.z;
        dir += decode_grid_direction(c.dir_lat, c.dir_lon) * (w * (lum + 1e-3f));
        total += w;
    }
    if (total <= 1e-6f) return kNeutralLightSample;
    const f32 scale = kInvLuxelOne / total;
    LightSample s;
    s.ambient = ambient * scale;
    s.directed = directed * scale;
    s.direction = normalize_or(dir, Vec3(0.0f, 0.0f, 1.0f));
    return s;
}

}  // namespace grim

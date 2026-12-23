// Sky cube map face math: the CPU mirror of shaders/sky.glsl, unit-tested against the face table of
// tools/content_gen/README.md ("Sky cubemap"). Engine axes: +X forward, +Y left, +Z up.
#pragma once

#include <cstring>

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

enum SkyFace : u32 { kSkyFt = 0, kSkyBk, kSkyLf, kSkyRt, kSkyUp, kSkyDn, kSkyFaceCount };

struct SkyFaceAxes {
    Vec3 f, r, t;
};

inline SkyFaceAxes sky_face_axes(u32 face) {
    switch (face) {
        case kSkyFt: return {Vec3(1, 0, 0), Vec3(0, -1, 0), Vec3(0, 0, 1)};
        case kSkyBk: return {Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, 0, 1)};
        case kSkyLf: return {Vec3(0, 1, 0), Vec3(1, 0, 0), Vec3(0, 0, 1)};
        case kSkyRt: return {Vec3(0, -1, 0), Vec3(-1, 0, 0), Vec3(0, 0, 1)};
        case kSkyUp: return {Vec3(0, 0, 1), Vec3(0, 1, 0), Vec3(1, 0, 0)};
        default: return {Vec3(0, 0, -1), Vec3(0, -1, 0), Vec3(1, 0, 0)};
    }
}

struct SkyFaceUv {
    u32 face = 0;
    f32 u = 0.5f;
    f32 v = 0.5f;
};

// README face and (u, v) of direction d (same branches as sky.glsl).
inline SkyFaceUv sky_face_uv(Vec3 d) {
    const f32 ax = d.x < 0 ? -d.x : d.x, ay = d.y < 0 ? -d.y : d.y, az = d.z < 0 ? -d.z : d.z;
    SkyFaceUv out;
    f32 ma, sc, tc;
    if (ax >= ay && ax >= az) {
        ma = ax;
        if (d.x >= 0.0f) {
            out.face = kSkyFt;
            sc = -d.y;
            tc = d.z;
        } else {
            out.face = kSkyBk;
            sc = d.y;
            tc = d.z;
        }
    } else if (ay >= az) {
        ma = ay;
        if (d.y >= 0.0f) {
            out.face = kSkyLf;
            sc = d.x;
            tc = d.z;
        } else {
            out.face = kSkyRt;
            sc = -d.x;
            tc = d.z;
        }
    } else {
        ma = az;
        if (d.z >= 0.0f) {
            out.face = kSkyUp;
            sc = d.y;
            tc = d.x;
        } else {
            out.face = kSkyDn;
            sc = -d.y;
            tc = d.x;
        }
    }
    if (ma < 1e-6f) ma = 1e-6f;
    out.u = 0.5f + 0.5f * sc / ma;
    out.v = 0.5f - 0.5f * tc / ma;
    return out;
}

// Cube lookup vector of engine direction d (sky.glsl).
inline Vec3 sky_lookup_vector(Vec3 d) { return Vec3(d.x, d.z, d.y); }

// README face uploaded as API face `api_face` (0..5 = +X -X +Y -Y +Z -Z).
inline u32 sky_api_face_source(u32 api_face) {
    static constexpr u32 kSource[6] = {kSkyFt, kSkyBk, kSkyUp, kSkyDn, kSkyLf, kSkyRt};
    return kSource[api_face < 6 ? api_face : 0];
}
// True when the API face holds its README image rotated 90 degrees clockwise.
inline bool sky_api_face_rotated(u32 api_face) { return api_face == 2 || api_face == 3; }

// README (face, u, v) stored at (u, v) of API face `api_face` (both in 0..1, v = 0 at the top row). A clockwise
// rotation moves source (x, y) to (1 - y, x), so the texel at (u, v) came from (v, 1 - u).
inline SkyFaceUv sky_api_source(u32 api_face, f32 u, f32 v) {
    SkyFaceUv out;
    out.face = sky_api_face_source(api_face);
    if (sky_api_face_rotated(api_face)) {
        out.u = v;
        out.v = 1.0f - u;
    } else {
        out.u = u;
        out.v = v;
    }
    return out;
}

// Rotates an n x n RGBA8 image 90 degrees clockwise (the source's top row
// becomes the right column): dst(x, y) = src(y, n - 1 - x).
inline void sky_rotate_face_cw(const u8* src, i32 n, u8* dst) {
    for (i32 y = 0; y < n; ++y) {
        for (i32 x = 0; x < n; ++x) {
            const usize si = (static_cast<usize>(n - 1 - x) * static_cast<usize>(n) + static_cast<usize>(y)) * 4u;
            const usize di = (static_cast<usize>(y) * static_cast<usize>(n) + static_cast<usize>(x)) * 4u;
            std::memcpy(dst + di, src + si, 4);
        }
    }
}

// GL / D3D11 cube addressing of a lookup vector g (OpenGL 4.6 table 8.19): API face 0..5 = +X -X +Y -Y +Z -Z and (s, t)
// in 0..1, t = 0 at the first (top) row uploaded.
inline SkyFaceUv sky_api_face_uv(Vec3 g) {
    const f32 ax = g.x < 0 ? -g.x : g.x, ay = g.y < 0 ? -g.y : g.y, az = g.z < 0 ? -g.z : g.z;
    SkyFaceUv out;
    f32 ma, sc, tc;
    if (ax >= ay && ax >= az) {
        ma = ax;
        if (g.x >= 0.0f) {
            out.face = 0;
            sc = -g.z;
            tc = -g.y;
        } else {
            out.face = 1;
            sc = g.z;
            tc = -g.y;
        }
    } else if (ay >= az) {
        ma = ay;
        if (g.y >= 0.0f) {
            out.face = 2;
            sc = g.x;
            tc = g.z;
        } else {
            out.face = 3;
            sc = g.x;
            tc = -g.z;
        }
    } else {
        ma = az;
        if (g.z >= 0.0f) {
            out.face = 4;
            sc = g.x;
            tc = -g.y;
        } else {
            out.face = 5;
            sc = -g.x;
            tc = -g.y;
        }
    }
    if (ma < 1e-6f) ma = 1e-6f;
    out.u = 0.5f * (sc / ma + 1.0f);
    out.v = 0.5f * (tc / ma + 1.0f);
    return out;
}

}  // namespace grim

// texc: cube map face orientation.
//
// Source convention (tools/content_gen/README.md): sky face image k is what a
// viewer at the cube centre sees looking along F_k, image right = R_k, image
// top = T_k; for a direction d on that face
//     u = 0.5 + 0.5 * dot(d, R) / dot(d, F)     (u = 0 at the left edge)
//     v = 0.5 - 0.5 * dot(d, T) / dot(d, F)     (v = 0 at the top row)
//
// Target: the renderer samples the cube with the ENGINE direction d used as
// the GL/D3D lookup vector r = (d.x, d.y, d.z). Per the GL cube map rules
// (OpenGL 4.6 §8.13, table 8.19; D3D11 uses the same layout with rows stored
// top first) the major axis picks the face and
//     face  major  sc    tc
//     +X    +rx    -rz   -ry
//     -X    -rx    +rz   -ry
//     +Y    +ry    +rx   +rz
//     -Y    -ry    +rx   -rz
//     +Z    +rz    +rx   -ry
//     -Z    -rz    -rx   -ry
//     s = 0.5 * (sc / |ma| + 1),  t = 0.5 * (tc / |ma| + 1)
// with s along the stored row and t down the rows (t = 0 = first row).
//
// For every stored texel we invert that mapping to get d, then read the source
// face along the same axis at (u, v). Because the texel centres map onto
// texel centres the result is an exact pixel permutation; the resulting
// per-face transforms (documented in docs/design/content-tools.md) are:
//     +X <- ft transposed        -X <- bk anti-transposed
//     +Y <- lf flipped vertically -Y <- rt flipped horizontally
//     +Z <- up anti-transposed    -Z <- dn transposed
#include <algorithm>
#include <cmath>

#include "tools/texc/texc.h"

namespace texc {

namespace {

struct V3 {
    double x, y, z;
};
inline double dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct SourceFace {
    V3 f, r, t;
};
// ft, bk, lf, rt, up, dn: engine axes +X forward, +Y left, +Z up.
const SourceFace kSourceFaces[6] = {
    {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}},   // ft
    {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}},   // bk
    {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},    // lf
    {{0, -1, 0}, {-1, 0, 0}, {0, 0, 1}},  // rt
    {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}},    // up
    {{0, 0, -1}, {0, -1, 0}, {1, 0, 0}},  // dn
};

// Direction for GL face `face` at sc, tc in [-1, 1] (inverse of the table).
V3 gl_face_direction(int face, double sc, double tc) {
    switch (face) {
        case 0: return {1.0, -tc, -sc};
        case 1: return {-1.0, -tc, sc};
        case 2: return {sc, 1.0, tc};
        case 3: return {sc, -1.0, -tc};
        case 4: return {sc, -tc, 1.0};
        default: return {-sc, -tc, -1.0};
    }
}

}  // namespace

std::array<Image, 6> assemble_cubemap(const std::array<Image, 6>& sky_faces) {
    const int n = sky_faces[0].width;
    for (const Image& img : sky_faces) {
        if (img.width != img.height || img.width != n || n <= 0) {
            throw Error("cube map faces must be square and the same size");
        }
    }
    std::array<Image, 6> out;
    for (int face = 0; face < 6; ++face) {
        // gtex face k (+X,-X,+Y,-Y,+Z,-Z) looks along the same axis as sky face k.
        const SourceFace& sf = kSourceFaces[face];
        const Image& s = sky_faces[static_cast<size_t>(face)];
        Image& dst = out[static_cast<size_t>(face)];
        dst.width = n;
        dst.height = n;
        dst.source_channels = s.source_channels;
        dst.rgba.resize(static_cast<size_t>(n) * static_cast<size_t>(n) * 4);
        for (int row = 0; row < n; ++row) {
            for (int col = 0; col < n; ++col) {
                const double sc = (col + 0.5) / n * 2.0 - 1.0;
                const double tc = (row + 0.5) / n * 2.0 - 1.0;
                const V3 d = gl_face_direction(face, sc, tc);
                const double fd = dot3(d, sf.f);
                const double u = 0.5 + 0.5 * dot3(d, sf.r) / fd;
                const double v = 0.5 - 0.5 * dot3(d, sf.t) / fd;
                const int sx = std::clamp(static_cast<int>(std::floor(u * n)), 0, n - 1);
                const int sy = std::clamp(static_cast<int>(std::floor(v * n)), 0, n - 1);
                const uint8_t* p = s.px(sx, sy);
                uint8_t* q = dst.px(col, row);
                q[0] = p[0];
                q[1] = p[1];
                q[2] = p[2];
                q[3] = p[3];
            }
        }
    }
    return out;
}

}  // namespace texc

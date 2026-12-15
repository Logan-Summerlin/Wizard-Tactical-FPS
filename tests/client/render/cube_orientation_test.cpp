// Cube map orientation: cube_faces_source_to_api (texture_codec.h) must turn
// README-convention sky faces (tools/content_gen/README.md) into API faces
// that the GL/D3D cube rules sample correctly with the ENGINE direction -
// the convention texc --cubemap uses for .gtex cubes.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/core/rng.h"
#include "engine/render/texture_codec.h"

using namespace grim;

namespace {

constexpr int kSize = 16;

// README source faces: view axis F, image right R, image top T.
const double kF[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
const double kR[6][3] = {{0, -1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
const double kT[6][3] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};

double dot(const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Source texel id for direction d (README rules).
int sample_source(const double d[3]) {
    int best = 0;
    double best_dot = -1e9;
    for (int f = 0; f < 6; ++f) {
        const double v = dot(d, kF[f]);
        if (v > best_dot) {
            best_dot = v;
            best = f;
        }
    }
    const double u = 0.5 + 0.5 * dot(d, kR[best]) / best_dot;
    const double v = 0.5 - 0.5 * dot(d, kT[best]) / best_dot;
    const int x = std::min(kSize - 1, std::max(0, static_cast<int>(u * kSize)));
    const int y = std::min(kSize - 1, std::max(0, static_cast<int>(v * kSize)));
    return (best * kSize + y) * kSize + x;
}

// API cube lookup for r = d (OpenGL 4.6 table 8.19; D3D11 is identical).
int sample_api(const std::vector<int> faces[6], const double r[3]) {
    const double ax = std::fabs(r[0]), ay = std::fabs(r[1]), az = std::fabs(r[2]);
    int face;
    double sc, tc, ma;
    if (ax >= ay && ax >= az) {
        face = r[0] > 0 ? 0 : 1;
        ma = ax;
        sc = r[0] > 0 ? -r[2] : r[2];
        tc = -r[1];
    } else if (ay >= az) {
        face = r[1] > 0 ? 2 : 3;
        ma = ay;
        sc = r[0];
        tc = r[1] > 0 ? r[2] : -r[2];
    } else {
        face = r[2] > 0 ? 4 : 5;
        ma = az;
        sc = r[2] > 0 ? r[0] : -r[0];
        tc = -r[1];
    }
    const double s = 0.5 * (sc / ma + 1.0), t = 0.5 * (tc / ma + 1.0);
    const int x = std::min(kSize - 1, std::max(0, static_cast<int>(s * kSize)));
    const int y = std::min(kSize - 1, std::max(0, static_cast<int>(t * kSize)));
    return faces[face][static_cast<size_t>(y) * static_cast<size_t>(kSize) + static_cast<size_t>(x)];
}

}  // namespace

TEST_CASE("cube faces: README source faces become engine-direction API faces") {
    // Each source texel stores its own id in 4 bytes (RGBA = id little endian).
    std::vector<unsigned char> src_bytes[6], dst_bytes[6];
    const u8* src[6];
    u8* dst[6];
    for (int f = 0; f < 6; ++f) {
        src_bytes[f].resize(kSize * kSize * 4);
        dst_bytes[f].assign(kSize * kSize * 4, 0xFF);
        for (int i = 0; i < kSize * kSize; ++i) {
            const int id = f * kSize * kSize + i;
            src_bytes[f][static_cast<size_t>(i) * 4 + 0] = static_cast<unsigned char>(id & 0xFF);
            src_bytes[f][static_cast<size_t>(i) * 4 + 1] = static_cast<unsigned char>((id >> 8) & 0xFF);
            src_bytes[f][static_cast<size_t>(i) * 4 + 2] = 0;
            src_bytes[f][static_cast<size_t>(i) * 4 + 3] = 0;
        }
        src[f] = src_bytes[f].data();
        dst[f] = dst_bytes[f].data();
    }
    cube_faces_source_to_api(src, dst, kSize, 4);

    std::vector<int> api[6];
    for (int f = 0; f < 6; ++f) {
        api[f].resize(kSize * kSize);
        for (int i = 0; i < kSize * kSize; ++i) {
            api[f][static_cast<size_t>(i)] =
                dst_bytes[f][static_cast<size_t>(i) * 4] | (dst_bytes[f][static_cast<size_t>(i) * 4 + 1] << 8);
        }
    }

    // It is a permutation: every source texel appears exactly once.
    std::vector<int> seen(6 * kSize * kSize, 0);
    for (int f = 0; f < 6; ++f)
        for (int id : api[f]) {
            REQUIRE(id >= 0);
            REQUIRE(id < 6 * kSize * kSize);
            ++seen[static_cast<size_t>(id)];
        }
    for (int c : seen) CHECK(c == 1);

    // Named directions: straight ahead is the centre of ft, up is up, ...
    // (Offset slightly: an exact axis hits the corner shared by 4 texels of
    // an even-sized face, where either rounding is correct.)
    const double ahead[3] = {1, 0.013, 0.021}, left[3] = {0.017, 1, 0.011}, up[3] = {0.019, 0.023, 1};
    CHECK(sample_api(api, ahead) == sample_source(ahead));
    CHECK(sample_api(api, left) == sample_source(left));
    CHECK(sample_api(api, up) == sample_source(up));
    CHECK(sample_source(ahead) / (kSize * kSize) == 0);  // ft
    CHECK(sample_source(left) / (kSize * kSize) == 2);   // lf
    CHECK(sample_source(up) / (kSize * kSize) == 4);     // up

    // Random directions away from face edges (where both rules may round to
    // different neighbouring faces): the hardware lookup with the engine
    // direction lands on the same source texel as the README rules.
    Rng rng(0xC0BE);
    int checked = 0;
    for (int i = 0; i < 20000; ++i) {
        double d[3] = {rng.next_f64() * 2.0 - 1.0, rng.next_f64() * 2.0 - 1.0, rng.next_f64() * 2.0 - 1.0};
        const double len = std::sqrt(dot(d, d));
        if (len < 1e-3) continue;
        for (double& c : d) c /= len;
        double a[3] = {std::fabs(d[0]), std::fabs(d[1]), std::fabs(d[2])};
        std::sort(a, a + 3);
        if (a[2] - a[1] < 1e-3) continue;  // too close to a cube edge
        // Avoid texel boundaries, where float rounding may legitimately differ.
        CHECK(sample_api(api, d) == sample_source(d));
        ++checked;
    }
    CHECK(checked > 15000);
}

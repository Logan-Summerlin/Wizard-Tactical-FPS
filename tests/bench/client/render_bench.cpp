// engine/render CPU-side micro-benchmarks (no GPU, no window): BC texture
// decoding (the fallback for GPUs without S3TC/RGTC; the engine has no BC7
// format), mip generation, the light style step (style evaluation +
// lightmap recompositing) and the particle simulation.
#include <cstring>
#include <vector>

#include "bench.h"
#include "engine/core/rng.h"
#include "engine/formats/gbsp.h"
#include "engine/formats/gtex.h"
#include "engine/render/lightmap_build.h"
#include "engine/render/lights.h"
#include "engine/render/particle.h"
#include "engine/render/texture_codec.h"

using namespace grim;

namespace {

constexpr i32 kTexSize = 512;

// Seeded BC data: 4-colour BC1 blocks (c0 > c1, like texc output for opaque
// textures), BC3 = BC4-style alpha + 4-colour BC1, BC4 single channel.
std::vector<u8> make_bc_data(u8 format) {
    const usize bytes = gtex_mip_bytes(format, kTexSize, kTexSize);
    std::vector<u8> data(bytes);
    Rng rng(0xBC0000u + format);
    for (u8& b : data) b = static_cast<u8>(rng.next_u32() & 0xFFu);
    const usize block = format == gtex::kFormatBC3 ? 16 : 8;
    if (format == gtex::kFormatBC1 || format == gtex::kFormatBC3) {
        const usize colour = format == gtex::kFormatBC3 ? 8 : 0;
        for (usize off = 0; off + block <= bytes; off += block) {
            u8* c = &data[off + colour];
            u16 c0 = static_cast<u16>(c[0] | (c[1] << 8));
            u16 c1 = static_cast<u16>(c[2] | (c[3] << 8));
            if (c0 == c1) c0 = static_cast<u16>(c0 ^ 0x8000u);
            if (c0 < c1) {
                const u16 t = c0;
                c0 = c1;
                c1 = t;
            }
            c[0] = static_cast<u8>(c0 & 0xFFu);
            c[1] = static_cast<u8>(c0 >> 8);
            c[2] = static_cast<u8>(c1 & 0xFFu);
            c[3] = static_cast<u8>(c1 >> 8);
        }
    }
    return data;
}

void bench_bc(grim_bench::State& state, u8 format) {
    const std::vector<u8> src = make_bc_data(format);
    const usize dst_bytes = static_cast<usize>(kTexSize) * kTexSize * (format == gtex::kFormatBC4 ? 1u : 4u);
    std::vector<u8> dst(dst_bytes);
    bool ok = true;
    for (auto _ : state) {
        ok &= bc_decode_image(format, src.data(), src.size(), kTexSize, kTexSize, dst.data(), dst.size());
        grim_bench::do_not_optimize(dst[0]);
        grim_bench::clobber_memory();
    }
    if (!ok) state.error("bc_decode_image failed");
    state.set_items_per_op(static_cast<double>(kTexSize) * kTexSize);
    state.set_bytes_per_op(static_cast<double>(dst_bytes));
}

// ---------------------------------------------------------------------------
// Light styles
// ---------------------------------------------------------------------------
// One 10 Hz light style step at the default r_lightstyle_budget (16384
// luxels per frame): the 64 style values are evaluated for the new time,
// then 64 dynamic faces of 16 x 16 luxels with 2 layers (style 0 + one
// animated style) are recomposited into a 1024 x 1024 RGBA8 page.
constexpr u32 kLsFaces = 64;
constexpr u32 kLsW = 16, kLsH = 16, kLsLayers = 2;
constexpr u32 kPageW = 1024;

struct LightStyleFixture {
    std::vector<gbsp::Face> faces;
    std::vector<u8> layers;  // kLsFaces * kLsLayers * kLsW * kLsH * 3
    std::vector<u8> page;
};

LightStyleFixture& lightstyle_fixture() {
    static LightStyleFixture f;
    static const bool built = [] {
        // content/defs/lightstyles.gdf-like patterns (Quake style letters).
        const char* patterns[] = {"mmnmmommommnonmmonqnmmo",
                                  "abcdefghijklmnopqrstuvwxyzyxwvutsrqponmlkjihgfedcba",
                                  "mmmmmaaaaammmmmaaaaaabcdefgabcdefg",
                                  "mamamamamama",
                                  "jklmnopqrstuvwxyzyxwvutsrqponmlkj",
                                  "nmonqnmomnmomomno",
                                  "mmmaaaabcdefgmmmmaaaammmaamm",
                                  "aaaaaaaazzzzzzzz"};
        render_lightstyles_reset();
        for (u32 s = 1; s < kMaxLightStyles; ++s) render_set_lightstyle(s, patterns[s % 8u]);
        Rng rng(0x11647u);
        f.layers.resize(static_cast<usize>(kLsFaces) * kLsLayers * kLsW * kLsH * 3u);
        for (u8& b : f.layers) b = static_cast<u8>(rng.next_below(200));
        for (u32 i = 0; i < kLsFaces; ++i) {
            gbsp::Face face{};
            std::memset(face.styles, gbsp::kStyleUnused, sizeof(face.styles));
            face.styles[0] = 0;
            face.styles[1] = static_cast<u8>(1 + (i % 31u));
            face.lm_x = static_cast<u16>((i % 32u) * (kLsW + 2) + 1);
            face.lm_y = static_cast<u16>((i / 32u) * (kLsH + 2) + 1);
            face.lm_w = static_cast<u16>(kLsW);
            face.lm_h = static_cast<u16>(kLsH);
            f.faces.push_back(face);
        }
        f.page.assign(static_cast<usize>(kPageW) * kPageW * 4u, 0);
        return true;
    }();
    (void)built;
    return f;
}

// ---------------------------------------------------------------------------
// Particles
// ---------------------------------------------------------------------------
// 2000 live particles (a heavy fight: several explosions, sparks and smoke
// trails at once; the pool holds 4096): mixed sprite / pixel kinds, gravity
// 0..1, drag 0.5..3, lives long enough that none expire during a sample.
void spawn_particles(u32 count) {
    particles_clear_all();
    Rng rng(0x9A27u);
    for (u32 i = 0; i < count; ++i) {
        ParticleSpawn p;
        p.origin = Vec3(rng.range_f32(-512, 512), rng.range_f32(-512, 512), rng.range_f32(0, 256));
        p.velocity = Vec3(rng.range_f32(-300, 300), rng.range_f32(-300, 300), rng.range_f32(-50, 400));
        p.sort_origin = p.origin;
        p.life = 1.0e6f;
        p.size_start = rng.range_f32(2, 16);
        p.size_end = rng.range_f32(0, 32);
        p.gravity = rng.range_f32(0.0f, 1.0f);
        p.drag = rng.range_f32(0.5f, 3.0f);
        p.rotation_speed = rng.range_f32(-90.0f, 90.0f);
        p.kind = (i % 3u) == 0 ? ParticleKind::Pixel : ParticleKind::Sprite;
        p.flags = (i % 2u) == 0 ? PARTICLE_ADDITIVE : PARTICLE_ALPHA;
        particle_spawn(p);
    }
}

GRIM_BENCHMARK(bm_bc1, "render/bc1_decode_512",
               "decode a 512x512 BC1 mip to RGBA8: texture load on GPUs without S3TC (software fallback)") {
    bench_bc(state, gtex::kFormatBC1);
}

GRIM_BENCHMARK(bm_bc3, "render/bc3_decode_512",
               "decode a 512x512 BC3 mip (alpha + colour) to RGBA8: alpha-tested / blended textures, fallback") {
    bench_bc(state, gtex::kFormatBC3);
}

GRIM_BENCHMARK(bm_bc4, "render/bc4_decode_512",
               "decode a 512x512 BC4 mip to R8: masks / gloss maps on GPUs without RGTC (fallback)") {
    bench_bc(state, gtex::kFormatBC4);
}

GRIM_BENCHMARK(bm_mip_chain, "render/mip_chain_512_srgb",
               "full sRGB mip chain of a 512x512 RGBA8 image (PNG/TGA loads without precomputed mips)") {
    std::vector<u8> img(static_cast<usize>(kTexSize) * kTexSize * 4u);
    Rng rng(0x313u);
    for (u8& b : img) b = static_cast<u8>(rng.next_u32() & 0xFFu);
    Array<u8> out(MemTag::Temp);
    i32 mips = 0;
    bool ok = true;
    for (auto _ : state) {
        ok &= mip_build_chain(img.data(), kTexSize, kTexSize, 4, true, kTextureMaxMips, MemTag::Temp, &out, &mips);
        grim_bench::do_not_optimize(out.data()[0]);
    }
    if (!ok || mips != 10) state.error("mip_build_chain failed");
}

GRIM_BENCHMARK(bm_lightstyle, "render/lightstyle_step",
               "one 10 Hz light style step: evaluate 64 styles, recomposite 16384 luxels (64 faces x 2 layers)") {
    LightStyleFixture& f = lightstyle_fixture();
    f64 t = 0.0;
    f32 values[kMaxLightStyles];
    for (auto _ : state) {
        t += 0.1;
        render_set_lightstyle_time(t);
        for (u32 s = 0; s < kMaxLightStyles; ++s) values[s] = render_lightstyle_value(s);
        for (u32 i = 0; i < kLsFaces; ++i) {
            const gbsp::Face& face = f.faces[i];
            f32 scale[gbsp::kMaxLightStyles];
            const u32 layers = lightmap_face_layer_scales(face, values, scale);
            const u8* src = &f.layers[static_cast<usize>(i) * kLsLayers * kLsW * kLsH * 3u];
            u8* dst = &f.page[(static_cast<usize>(face.lm_y) * kPageW + face.lm_x) * 4u];
            lightmap_composite_block(src, layers, scale, kLsW, kLsH, dst, static_cast<usize>(kPageW) * 4u);
        }
        grim_bench::do_not_optimize(f.page[0]);
        grim_bench::clobber_memory();
    }
    state.set_items_per_op(static_cast<double>(kLsFaces * kLsW * kLsH));
}

GRIM_BENCHMARK(bm_particles, "render/particles_update_2000",
               "particles_update(1/144 s) with 2000 live particles: per-frame CPU simulation of a heavy fight") {
    if (!particles_init_pool()) {
        state.error("particles_init_pool failed");
        return;
    }
    spawn_particles(2000);
    if (particle_pool_stats().alive != 2000) {
        state.error("could not spawn 2000 particles");
        return;
    }
    for (auto _ : state) {
        particles_update(1.0f / 144.0f);
        grim_bench::clobber_memory();
    }
    if (particle_pool_stats().alive != 2000) state.error("particles expired during the sample");
    state.set_items_per_op(2000.0);
}

}  // namespace
